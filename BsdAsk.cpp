#include "BsdInternal.h"
#include "Resource.h"
#include "Theme.h"

// 蓝屏的流程推进：第 1 张演完正中再问一次「同不同意」；
// 始终不同意就进结局态（藏光标和主窗口），再按模式演重启或结束本程序。

namespace Bsd
{
    // 进入「正在重启」这一幕。之后由 kRebootTimer 数帧，演完自己销毁。
    void StartReboot(HWND hWnd)
    {
        rebooting = true;
        rebootFrame = 0;

        KillTimer(hWnd, kExitTimer);
        SetTimer(hWnd, kRebootTimer, kRebootStepMs, nullptr);

        // 传 FALSE：整屏由 PaintReboot 自己铺蓝，省掉擦背景那一趟闪动
        InvalidateRect(hWnd, nullptr, FALSE);
    }

    INT_PTR CALLBACK AskDlgProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER(lParam);

        switch (message)
        {
        case WM_INITDIALOG:
            ApplyWindowTheme(hDlg);
            // 没人理这一问就自动往下走：按「不同意」处理，整套自己演完
            SetTimer(hDlg, kAskTimer, kAskTimeoutMs, nullptr);
            return (INT_PTR)TRUE;

        case WM_TIMER:
            if (wParam == kAskTimer)
            {
                KillTimer(hDlg, kAskTimer);
                EndDialog(hDlg, IDCANCEL);
                return (INT_PTR)TRUE;
            }
            return (INT_PTR)FALSE;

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

                const ButtonLook look = (item->CtlID == IDOK)
                    ? ButtonLook::Primary : ButtonLook::Secondary;

                DrawRoundedButton(item->hDC, item->rcItem, szText, look, false,
                    (item->itemState & ODS_SELECTED) != 0);
                return (INT_PTR)TRUE;
            }
        }
        break;

        case WM_COMMAND:
            if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)
            {
                KillTimer(hDlg, kAskTimer);
                EndDialog(hDlg, LOWORD(wParam));
                return (INT_PTR)TRUE;
            }
            break;

        case WM_CLOSE:
            // 按 Esc / 点 × 算「同意」：玩笑万一卡住，这是明面上的退路
            KillTimer(hDlg, kAskTimer);
            EndDialog(hDlg, IDOK);
            return (INT_PTR)TRUE;
        }

        return (INT_PTR)FALSE;
    }

    // 注意：这个函数可能把 hBsd 直接销毁，调用之后不许再碰那个句柄
    // 进入第 2 张（倒数第 2 屏）：藏光标和主窗口，然后按模式安排下一步
    void EnterTakeover(HWND hBsdWnd)
    {
        takeover = true;

        HideCursor();
        HideMainWindow();

        InvalidateRect(hBsdWnd, nullptr, TRUE);

        if (mode == BlueScreenMode::Exit || mode == BlueScreenMode::Launch)
        {
            // exit / launch 都是定格一秒后收场：前者直接退出，后者启动外部程序再退出
            UpdateWindow(hBsdWnd);
            SetTimer(hBsdWnd, kExitTimer, kExitHoldMs, nullptr);
        }
        else
        {
            // 定格一会儿，自己接着演重启 —— 不需要谁去点
            SetTimer(hBsdWnd, kPage2Timer, kPage2HoldMs, nullptr);
        }
    }

    void AskAgain(HWND hBsdWnd)
    {
        HINSTANCE hInstance = (HINSTANCE)GetWindowLongPtrW(hBsdWnd, GWLP_HINSTANCE);
        INT_PTR answer = DialogBoxW(hInstance, MAKEINTRESOURCEW(IDD_BSOD_ASK), hBsdWnd, AskDlgProc);

        if (answer != IDCANCEL)
        {
            // 同意，或者对话框压根没弹出来（资源失败）—— 都放行，别把人关在蓝屏里
            DestroyWindow(hBsdWnd);
            return;
        }

        EnterTakeover(hBsdWnd);
    }
}