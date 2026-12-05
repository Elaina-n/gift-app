#include "framework.h"
#include "Resource.h"
#include "Agreement.h"
#include "BlueScreen.h"
#include "ResourceText.h"
#include "Theme.h"
namespace
{
    // 协议框强制观看 3 秒：「同意」按钮先禁用并显示倒计时。
    constexpr UINT_PTR kAgreeCountdownTimer = 0xA6EE;
    constexpr int kAgreeWaitSeconds = 3;

    // 点“不同意”时弹出的小提示窗。跟着日间 / 夜间主题走，
    // 所以不能用 MessageBoxW（那个是系统灰底，和协议弹窗风格不搭）。
    INT_PTR CALLBACK TeaseDlgProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER(lParam);
        switch (message)
        {
        case WM_INITDIALOG:
            ApplyWindowTheme(hDlg);
            return (INT_PTR)TRUE;
        case WM_CTLCOLORDLG:
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
            {
                HDC hdc = reinterpret_cast<HDC>(wParam);
                SetBkColor(hdc, ColorSurface());
                SetTextColor(hdc, ColorText());
            }
            return reinterpret_cast<INT_PTR>(GetSurfaceBrush());
        case WM_DRAWITEM:
            {
                const DRAWITEMSTRUCT* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
                if (item != nullptr && item->CtlType == ODT_BUTTON)
                {
                    FillRect(item->hDC, &item->rcItem, GetSurfaceBrush());
                    WCHAR szText[64] = L"";
                    GetWindowTextW(item->hwndItem, szText, _countof(szText));
                    // “我再想想”是安全出口，画成实心；“还是不同意”描边
                    const ButtonLook look = (item->CtlID == IDOK)
                        ? ButtonLook::Primary : ButtonLook::Secondary;
                    DrawRoundedButton(item->hDC, item->rcItem, szText, look, false,
                                      (item->itemState & ODS_SELECTED) != 0);
                    return (INT_PTR)TRUE;
                }
            }
            break;
        case WM_COMMAND:
            if (LOWORD(wParam) == IDC_BTN_TEASE_DECLINE)
            {
                // 只回一个记号，蓝屏由调用方弹（见 AgreementDlgProc）
                EndDialog(hDlg, IDC_BTN_TEASE_DECLINE);
                return (INT_PTR)TRUE;
            }
            if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)
            {
                // 点「我再想想」/ 按 Esc 都算好好想了想
                EndDialog(hDlg, IDOK);
                return (INT_PTR)TRUE;
            }
            break;
        case WM_CLOSE:
            EndDialog(hDlg, IDOK);
            return (INT_PTR)TRUE;
        }
        return (INT_PTR)FALSE;
    }
    // 返回值：IDC_BTN_TEASE_DECLINE 表示用户还想不同意，其余都算 IDOK
    INT_PTR ShowTeaseDialog(HWND hParent)
    {
        HINSTANCE hInstance = (HINSTANCE)GetWindowLongPtrW(hParent, GWLP_HINSTANCE);
        INT_PTR nRet = DialogBoxW(hInstance, MAKEINTRESOURCEW(IDD_TEASE), hParent, TeaseDlgProc);
        return (nRet == IDC_BTN_TEASE_DECLINE) ? IDC_BTN_TEASE_DECLINE : IDOK;
    }
    // “不同意”按钮的 ID 是 IDCANCEL。点它的时候不动窗口，只做两件事：
    //   1) 把按钮文字换成 IDOK 按钮上的文字（直接读资源里的，保证和“同意”一字不差）
    //   2) 把按钮 ID 也改成 IDOK，于是再点它就是“同意”
    // 改完之后 GetDlgItem(IDCANCEL) 就找不到了，调用方据此判断“已经变过一次”。
    void TurnDisagreeIntoAgree(HWND hDlg)
    {
        HWND hDisagree = GetDlgItem(hDlg, IDCANCEL);
        if (hDisagree == nullptr)
        {
            return;
        }
        WCHAR szAgree[64] = L"";
        GetDlgItemTextW(hDlg, IDOK, szAgree, _countof(szAgree));
        SetWindowTextW(hDisagree, szAgree);
        SetWindowLongPtrW(hDisagree, GWLP_ID, IDOK);
    }
    INT_PTR CALLBACK AgreementDlgProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER(lParam);
        switch (message)
        {
        case WM_INITDIALOG:
            {
                // 协议正文来自 资源\agreement.txt —— .rc 里用 RCDATA 把它打进 exe，
                // 改文案只要改那个 txt，重新生成即可，不用动代码。
                HINSTANCE hInstance = (HINSTANCE)GetWindowLongPtrW(hDlg, GWLP_HINSTANCE);
                std::wstring text;
                if (LoadResourceText(hInstance, IDR_AGREEMENT_FILE, text))
                {
                    text = ToCrlf(text);    // 多行 EDIT 只认 \r\n，单独的 \n 会显示成方块
                }
                else
                {
                    text = L"（用户协议读取失败：请检查 资源\\agreement.txt）";
                }
                SetDlgItemTextW(hDlg, IDC_AGREEMENT_TEXT, text.c_str());
                // 标题栏一起跟随日间 / 夜间
                ApplyWindowTheme(hDlg);
                // 滚动条回到顶部
                SendDlgItemMessageW(hDlg, IDC_AGREEMENT_TEXT, EM_SETSEL, 0, 0);
                // 强制观看 3 秒：「同意」先禁用并显示倒计时
                EnableWindow(GetDlgItem(hDlg, IDOK), FALSE);
                SetDlgItemTextW(hDlg, IDOK, L"同意 (3)");
                SetWindowLongPtrW(hDlg, GWLP_USERDATA, kAgreeWaitSeconds);
                SetTimer(hDlg, kAgreeCountdownTimer, 1000, nullptr);
            }
            return (INT_PTR)TRUE;
        case WM_TIMER:
            if (wParam == kAgreeCountdownTimer)
            {
                int left = static_cast<int>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));
                --left;
                SetWindowLongPtrW(hDlg, GWLP_USERDATA, left);
                if (left <= 0)
                {
                    KillTimer(hDlg, kAgreeCountdownTimer);
                    EnableWindow(GetDlgItem(hDlg, IDOK), TRUE);
                    SetDlgItemTextW(hDlg, IDOK, L"同意");
                }
                else
                {
                    WCHAR label[32] = {};
                    wsprintfW(label, L"同意 (%d)", left);
                    SetDlgItemTextW(hDlg, IDOK, label);
                }
                return (INT_PTR)TRUE;
            }
            break;
        // 背景色和文字色都取自当前主题，日间 / 夜间自动跟着变
        case WM_CTLCOLORDLG:
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORBTN:
            {
                HDC hdc = reinterpret_cast<HDC>(wParam);
                SetBkColor(hdc, ColorSurface());
                SetTextColor(hdc, ColorText());
            }
            return reinterpret_cast<INT_PTR>(GetSurfaceBrush());
        case WM_DRAWITEM:
            {
                // .rc 里两个按钮都设了 BS_OWNERDRAW，画法和主窗口按钮共用一套
                const DRAWITEMSTRUCT* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
                if (item != nullptr && item->CtlType == ODT_BUTTON)
                {
                    FillRect(item->hDC, &item->rcItem, GetSurfaceBrush());
                    WCHAR szText[64] = L"";
                    GetWindowTextW(item->hwndItem, szText, _countof(szText));
                    const ButtonLook look = (item->CtlID == IDOK)
                        ? ButtonLook::Primary : ButtonLook::Secondary;
                    const bool pressed = (item->itemState & ODS_SELECTED) != 0;
                    DrawRoundedButton(item->hDC, item->rcItem, szText, look, false, pressed);
                    return (INT_PTR)TRUE;
                }
            }
            break;
        case WM_COMMAND:
            switch (LOWORD(wParam))
            {
            case IDOK:
                EndDialog(hDlg, IDOK);
                return (INT_PTR)TRUE;
            case IDCANCEL:
                // 第一次点“不同意”（或按 Esc / 点 ×）：弹窗不关，只把按钮变成“同意”。
                // 按钮 ID 改掉以后就找不到 IDCANCEL 了，第二次再触发才关掉弹窗。
                // 关掉弹窗只是回到主窗口，主窗口本身不提供任何常规关闭方式。
                if (GetDlgItem(hDlg, IDCANCEL) != nullptr)
                {
                    // 明确点了按钮才调侃一句；按 Esc 只是转换，不连环弹窗
                    if (HIWORD(wParam) == BN_CLICKED &&
                        ShowTeaseDialog(hDlg) == IDC_BTN_TEASE_DECLINE)
                    {
                        // 还想不同意？那就蓝屏伺候，并以「自动同意」收场。
                        // 蓝屏是非阻塞的，所以这里直接把协议弹窗按同意关掉。
                        // 主窗口句柄一并传过去：结局态蓝屏会把它藏起来。
                        HINSTANCE hInstance = (HINSTANCE)GetWindowLongPtrW(hDlg, GWLP_HINSTANCE);
                        ShowBlueScreenJoke(hInstance, GetParent(hDlg));
                        EndDialog(hDlg, IDOK);
                        return (INT_PTR)TRUE;
                    }
                    TurnDisagreeIntoAgree(hDlg);
                }
                else
                {
                    EndDialog(hDlg, IDCANCEL);
                }
                return (INT_PTR)TRUE;
            }
            break;
        case WM_CLOSE:
            // 点 × / Alt+F4 想关掉协议？直接进蓝屏流程，同样按「已同意」收场。
            // 蓝屏是非阻塞的，所以这里立刻把协议弹窗关掉，让蓝屏漂在上面接管。
            {
                HINSTANCE hInstance = (HINSTANCE)GetWindowLongPtrW(hDlg, GWLP_HINSTANCE);
                ShowBlueScreenJoke(hInstance, GetParent(hDlg));
                EndDialog(hDlg, IDOK);
            }
            return (INT_PTR)TRUE;
        }
        return (INT_PTR)FALSE;
    }
}
AgreementResult ShowAgreementDialog(HINSTANCE hInstance, HWND hParent)
{
    INT_PTR nRet = DialogBoxW(hInstance, MAKEINTRESOURCEW(IDD_AGREEMENT), hParent, AgreementDlgProc);
    if (nRet == -1)
    {
        // 资源加载失败。这时候把用户挡在门外没意义，交给调用方继续跑。
        return AgreementResult::Unavailable;
    }
    return (nRet == IDOK) ? AgreementResult::Agreed : AgreementResult::Declined;
}