#include "framework.h"
#include "Resource.h"
#include "Theme.h"
#include "History.h"

namespace
{
    // 把已看过的句子拼成多行文本，前面加上序号方便对照
    std::wstring BuildHistoryText(const std::vector<std::wstring>& lines)
    {
        if (lines.empty())
        {
            return L"（还没有历史对话）";
        }

        std::wstring text;
        for (size_t i = 0; i < lines.size(); ++i)
        {
            text += std::to_wstring(i + 1);
            text += L".  ";
            text += lines[i];
            if (i + 1 < lines.size())
            {
                text += L"\r\n";
            }
        }
        return text;
    }

    INT_PTR CALLBACK HistoryDlgProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
    {
        switch (message)
        {
        case WM_INITDIALOG:
            {
                // lParam 就是调用方传进来的已读句子列表
                const auto* lines = reinterpret_cast<const std::vector<std::wstring>*>(lParam);
                const std::wstring text = (lines != nullptr)
                    ? BuildHistoryText(*lines) : std::wstring(L"（还没有历史对话）");

                SetDlgItemTextW(hDlg, IDC_HISTORY_TEXT, text.c_str());
                SendDlgItemMessageW(hDlg, IDC_HISTORY_TEXT, EM_SETSEL, 0, 0);
                ApplyWindowTheme(hDlg);     // 标题栏跟随日间 / 夜间
            }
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
                const DRAWITEMSTRUCT* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
                if (item != nullptr && item->CtlType == ODT_BUTTON)
                {
                    FillRect(item->hDC, &item->rcItem, GetSurfaceBrush());

                    WCHAR szText[64] = L"";
                    GetWindowTextW(item->hwndItem, szText, _countof(szText));

                    const bool pressed = (item->itemState & ODS_SELECTED) != 0;
                    DrawRoundedButton(item->hDC, item->rcItem, szText,
                                      ButtonLook::Secondary, false, pressed);
                    return (INT_PTR)TRUE;
                }
            }
            break;

        case WM_COMMAND:
            if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)
            {
                EndDialog(hDlg, LOWORD(wParam));
                return (INT_PTR)TRUE;
            }
            break;

        case WM_CLOSE:
            EndDialog(hDlg, IDCANCEL);
            return (INT_PTR)TRUE;
        }
        return (INT_PTR)FALSE;
    }
}

void ShowHistoryDialog(HINSTANCE hInstance, HWND hParent,
                       const std::vector<std::wstring>& lines)
{
    DialogBoxParamW(hInstance, MAKEINTRESOURCEW(IDD_HISTORY), hParent,
                    HistoryDlgProc, reinterpret_cast<LPARAM>(&lines));
}
