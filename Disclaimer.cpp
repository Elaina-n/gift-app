#include "framework.h"
#include "Disclaimer.h"
#include "WindowsProject1.h"     // IDD_DISCLAIMER / IDC_DISC_*
#include "Theme.h"

// 参数化的强制观看确认窗：免责声明（5 秒）和是否同意确认（3 秒）共用。
// 「同意」按钮先禁用并显示倒计时，归零后才可点；不同意直接结束进程。
// 自绘圆角按钮，风格和其它弹窗一致。

namespace
{
    constexpr UINT_PTR kCountdownTimer = 0xD1C1;

    struct ConsentConfig
    {
        const wchar_t* caption;
        const wchar_t* text;
        int seconds;
    };

    INT_PTR CALLBACK ConsentProc(HWND hDlg, UINT message,
                                 WPARAM wParam, LPARAM lParam)
    {
        switch (message)
        {
        case WM_INITDIALOG:
            {
                ApplyWindowTheme(hDlg);
                const ConsentConfig* cfg =
                    reinterpret_cast<const ConsentConfig*>(lParam);
                if (cfg == nullptr)
                {
                    EndDialog(hDlg, IDCANCEL);
                    return (INT_PTR)TRUE;
                }
                SetWindowTextW(hDlg, cfg->caption);
                SetDlgItemTextW(hDlg, IDC_DISC_TEXT, cfg->text);

                HWND hAgree = GetDlgItem(hDlg, IDOK);
                EnableWindow(hAgree, FALSE);
                WCHAR label[32] = {};
                wsprintfW(label, L"同意 (%d)", cfg->seconds);
                SetDlgItemTextW(hDlg, IDOK, label);

                // 剩余秒数存 USERDATA（不用 static，避免第二个窗重入时串值）
                SetWindowLongPtrW(hDlg, GWLP_USERDATA, cfg->seconds);
                SetTimer(hDlg, kCountdownTimer, 1000, nullptr);
            }
            return (INT_PTR)TRUE;

        case WM_TIMER:
            if (wParam == kCountdownTimer)
            {
                int left = static_cast<int>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));
                --left;
                SetWindowLongPtrW(hDlg, GWLP_USERDATA, left);
                if (left <= 0)
                {
                    KillTimer(hDlg, kCountdownTimer);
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
                const DRAWITEMSTRUCT* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
                if (item != nullptr && item->CtlType == ODT_BUTTON)
                {
                    FillRect(item->hDC, &item->rcItem, GetSurfaceBrush());
                    WCHAR szText[64] = L"";
                    GetWindowTextW(item->hwndItem, szText, _countof(szText));
                    const ButtonLook look = (item->CtlID == IDOK)
                                          ? ButtonLook::Primary : ButtonLook::Secondary;
                    const bool disabled = (item->itemState & ODS_DISABLED) != 0;
                    DrawRoundedButton(item->hDC, item->rcItem, szText, look, false,
                                      (item->itemState & ODS_SELECTED) != 0, !disabled);
                    return (INT_PTR)TRUE;
                }
            }
            break;

        case WM_COMMAND:
            if (LOWORD(wParam) == IDOK)
            {
                // 倒计时没结束时按钮禁用，收不到 BN_CLICKED；这里再挡一层
                if (IsWindowEnabled(GetDlgItem(hDlg, IDOK)))
                {
                    KillTimer(hDlg, kCountdownTimer);
                    EndDialog(hDlg, IDOK);
                }
                return (INT_PTR)TRUE;
            }
            if (LOWORD(wParam) == IDCANCEL)
            {
                ExitProcess(0);   // 不同意 = 真关闭程序
            }
            break;

        case WM_CLOSE:
            ExitProcess(0);       // × / Alt+F4 等同不同意
        }
        return (INT_PTR)FALSE;
    }
}

bool ShowConsentDialog(HINSTANCE hInstance, HWND hParent,
                       const wchar_t* caption, const wchar_t* text, int seconds)
{
    ConsentConfig cfg = { caption, text, seconds };
    const INT_PTR ret = DialogBoxParamW(hInstance,
                                        MAKEINTRESOURCEW(IDD_DISCLAIMER),
                                        hParent, ConsentProc,
                                        reinterpret_cast<LPARAM>(&cfg));
    return ret == IDOK;
}

bool ShowDisclaimerDialog(HINSTANCE hInstance, HWND hParent)
{
    return ShowConsentDialog(hInstance, hParent, L"免责声明",
        L"该程序可能会导致你的电脑遭受损失，一切由你自己负责，与作者无关。\r\n"
        L"该软件仅供学习交流使用。\r\n", 5);
}

bool ShowAgreeConfirmDialog(HINSTANCE hInstance, HWND hParent)
{
    return ShowConsentDialog(hInstance, hParent, L"是否同意",
        L"你是否已阅读并同意以上免责声明？\r\n"
        L"同意则继续进入用户协议，不同意将关闭程序。\r\n", 3);
}
