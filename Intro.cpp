#include "framework.h"
#include "Resource.h"
#include "Theme.h"
#include "Intro.h"

// 和协议 / 历史窗用同一套画法：主题底色 + 自绘圆角按钮，
// 不用 MessageBoxW（系统灰底，和现代化过的窗口不搭）。

namespace
{
    const wchar_t* IntroText()
    {
        return L"欢迎使用「学长给你们的礼物」！\r\n"
               L"\r\n"
               L"· 按 F12 打开控制台，主题、透明度等设置都在里面\r\n"
               L"· 想退出程序：在控制台里输入 exit\r\n"
               L"· 右下角是「下一句 / 历史对话」，右上角是「用户协议」\r\n"
               L"\r\n"
               L"这只是个玩笑程序，不会真的重启电脑，也不会改动系统。\r\n"
               L"\r\n"
               L"（这张卡片只在第一次启动时出现；控制台输入 intro 可以再看）";
    }

    INT_PTR CALLBACK IntroDlgProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER(lParam);

        switch (message)
        {
        case WM_INITDIALOG:
            ApplyWindowTheme(hDlg);
            SetDlgItemTextW(hDlg, IDC_INTRO_TEXT, IntroText());
            // 多行 EDIT 回到顶部，别一打开就滚到中间
            SendDlgItemMessageW(hDlg, IDC_INTRO_TEXT, EM_SETSEL, 0, 0);
            return (INT_PTR)TRUE;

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
                const DRAWITEMSTRUCT* item =
                    reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
                if (item != nullptr && item->CtlType == ODT_BUTTON)
                {
                    // 先把方角那块填成窗口底色，圆角外面才不会留脏像素
                    FillRect(item->hDC, &item->rcItem, GetSurfaceBrush());

                    WCHAR szText[64] = L"";
                    GetWindowTextW(item->hwndItem, szText, _countof(szText));
                    DrawRoundedButton(item->hDC, item->rcItem, szText,
                                      ButtonLook::Primary, false,
                                      (item->itemState & ODS_SELECTED) != 0);
                    return (INT_PTR)TRUE;
                }
            }
            break;

        case WM_COMMAND:
            if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)
            {
                EndDialog(hDlg, IDOK);
                return (INT_PTR)TRUE;
            }
            break;

        case WM_CLOSE:
            // 关掉说明卡只是回到主窗口，不算退出程序
            EndDialog(hDlg, IDOK);
            return (INT_PTR)TRUE;
        }

        return (INT_PTR)FALSE;
    }
}

void ShowIntroDialog(HINSTANCE hInstance, HWND hParent)
{
    DialogBoxW(hInstance, MAKEINTRESOURCEW(IDD_INTRO), hParent, IntroDlgProc);
}
