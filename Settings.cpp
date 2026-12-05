#include "framework.h"
#include "Settings.h"
#include "WindowsProject1.h"     // IDD_SETTINGS / IDC_SET_*
#include "Theme.h"
#include "Config.h"
#include "Changelog.h"
#include "Agreement.h"

#include <string>
#include <utility>      // std::move

// 设置对话框：读当前配置填控件，点确定把值交给主窗口应用。
// 强调色填 6 位十六进制（可带 #），留空 = 默认。
// 所有按钮都是 BS_OWNERDRAW，用 Theme::DrawRoundedButton 画成圆角，
// 和协议/关于/说明卡风格一致（程序没启用 ComCtl32 v6，标准按钮会是 Win95 样式）。

namespace
{
    SettingsActions g_actions;
    ThemeMode g_theme = ThemeMode::Light;   // 主题按钮当前档位（自绘，不用 BM_SETCHECK）

    void SetText(HWND hDlg, int id, const std::wstring& text)
    {
        SetDlgItemTextW(hDlg, id, text.c_str());
    }

    std::wstring GetText(HWND hDlg, int id)
    {
        const int len = GetWindowTextLengthW(GetDlgItem(hDlg, id));
        std::wstring buf(static_cast<size_t>(len) + 1, L'\0');
        GetDlgItemTextW(hDlg, id, &buf[0], static_cast<int>(buf.size()));
        buf.resize(len);
        return buf;
    }

    // 主题按钮文字（显示当前档位），三档循环
    const wchar_t* ThemeButtonText()
    {
        switch (g_theme)
        {
        case ThemeMode::Dark:  return L"主题: 夜间模式";
        case ThemeMode::Glass: return L"主题: 液态玻璃";
        default:               return L"主题: 日间模式";
        }
    }

    // 预设色按钮 → 填进编辑框的值 + 按钮底色。
    // value 空串 = 默认（留空）；color = 0 表示按钮用默认描边样式，不填彩色。
    struct Preset { int id; const wchar_t* value; COLORREF color; };
    const Preset kPresets[] =
    {
        { IDC_SET_PRESET_DEFAULT, L"",        0 },
        { IDC_SET_PRESET_RED,     L"#E03A3A", RGB(0xE0,0x3A,0x3A) },
        { IDC_SET_PRESET_GREEN,   L"#2E9E5B", RGB(0x2E,0x9E,0x5B) },
        { IDC_SET_PRESET_BLUE,    L"#3B82F6", RGB(0x3B,0x82,0xF6) },
        { IDC_SET_PRESET_PURPLE,  L"#8B5CC9", RGB(0x8B,0x5C,0xC9) },
        { IDC_SET_PRESET_ORANGE,  L"#E27A22", RGB(0xE2,0x7A,0x22) },
        { IDC_SET_PRESET_CYAN,    L"#1F9EA8", RGB(0x1F,0x9E,0xA8) },
        { IDC_SET_PRESET_PINK,    L"#D95A8C", RGB(0xD9,0x5A,0x8C) },
    };

    const Preset* FindPreset(int id)
    {
        for (const Preset& p : kPresets)
        {
            if (p.id == id) return &p;
        }
        return nullptr;
    }

    // 用指定底色画一个圆角按钮（预设色块），白字居中。
    // 自己画而不是用 DrawRoundedButton，因为它的配色是固定的主题色。
    void DrawColorSwatch(HDC hdc, const RECT& rc, COLORREF fill,
                         const wchar_t* text, bool pressed)
    {
        const int dpi = GetDeviceCaps(hdc, LOGPIXELSY);
        const int radius = MulDiv(6, dpi > 0 ? dpi : 96, 96);

        const COLORREF body = pressed ? RGB(
            static_cast<BYTE>((GetRValue(fill) * 8) / 10),
            static_cast<BYTE>((GetGValue(fill) * 8) / 10),
            static_cast<BYTE>((GetBValue(fill) * 8) / 10)) : fill;

        HBRUSH hBrush = CreateSolidBrush(body);
        HPEN hPen = CreatePen(PS_SOLID, 1, body);
        HGDIOBJ oldBrush = SelectObject(hdc, hBrush);
        HGDIOBJ oldPen = SelectObject(hdc, hPen);
        RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, radius * 2, radius * 2);
        SelectObject(hdc, oldPen);
        SelectObject(hdc, oldBrush);
        DeleteObject(hPen);
        DeleteObject(hBrush);

        HGDIOBJ oldFont = SelectObject(hdc, UiFont());
        const int oldBk = SetBkMode(hdc, TRANSPARENT);
        const COLORREF oldColor = SetTextColor(hdc, RGB(0xFF, 0xFF, 0xFF));
        RECT rcText = rc;
        DrawTextW(hdc, text, -1, &rcText,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SetTextColor(hdc, oldColor);
        SetBkMode(hdc, oldBk);
        SelectObject(hdc, oldFont);
    }

    INT_PTR CALLBACK SettingsProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER(lParam);
        switch (message)
        {
        case WM_INITDIALOG:
            ApplyWindowTheme(hDlg);
            {
                const std::wstring accent = LoadAccentColor();
                SetText(hDlg, IDC_SET_ACCENT, accent.empty() ? L"" : (L"#" + accent));
                SetText(hDlg, IDC_SET_TEXTSIZE, std::to_wstring(LoadTextSizeConfig()));
                SetText(hDlg, IDC_SET_OPACITY, std::to_wstring(LoadOpacityConfig()));
                g_theme = GetThemeMode();
                SetText(hDlg, IDC_SET_DARK, ThemeButtonText());
            }
            return (INT_PTR)TRUE;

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

                    const bool pressed = (item->itemState & ODS_SELECTED) != 0;

                    // 预设色按钮：底色 = 它代表的那种颜色，白字
                    const Preset* preset = FindPreset(static_cast<int>(item->CtlID));
                    if (preset != nullptr && preset->color != 0)
                    {
                        DrawColorSwatch(item->hDC, item->rcItem, preset->color,
                                        szText, pressed);
                        return (INT_PTR)TRUE;
                    }

                    // 其它按钮：确定=实心强调色，其余=描边样式
                    const ButtonLook look = (item->CtlID == IDOK)
                                          ? ButtonLook::Primary : ButtonLook::Secondary;
                    DrawRoundedButton(item->hDC, item->rcItem, szText, look, false, pressed);
                    return (INT_PTR)TRUE;
                }
            }
            break;

        case WM_CTLCOLORDLG:
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT:
            SetBkColor(reinterpret_cast<HDC>(wParam), ColorSurface());
            SetTextColor(reinterpret_cast<HDC>(wParam), ColorText());
            return reinterpret_cast<INT_PTR>(GetSurfaceBrush());

        case WM_COMMAND:
            switch (LOWORD(wParam))
            {
            case IDC_SET_ACCENT_RESET:
                SetText(hDlg, IDC_SET_ACCENT, L"");   // 留空 = 默认
                return (INT_PTR)TRUE;

            case IDC_SET_DARK:
                // 自绘切换按钮：三档循环 日间→夜间→液态玻璃→日间
                switch (g_theme)
                {
                case ThemeMode::Light: g_theme = ThemeMode::Dark;  break;
                case ThemeMode::Dark:  g_theme = ThemeMode::Glass; break;
                default:               g_theme = ThemeMode::Light; break;
                }
                SetText(hDlg, IDC_SET_DARK, ThemeButtonText());
                return (INT_PTR)TRUE;

            case IDC_SET_CHANGELOG:
                // 更新日志：从设置里打开一个只读的可滚动窗口
                ShowChangelogDialog(GetModuleHandleW(nullptr), hDlg);
                return (INT_PTR)TRUE;

            case IDC_SET_AGREEMENT:
                // 直接弹恶搞协议框（不同意变同意 / 调侃 / 蓝屏），不走启动那套免责声明链
                ShowAgreementDialog(GetModuleHandleW(nullptr), hDlg);
                return (INT_PTR)TRUE;

            case IDOK:
                {
                    SettingsValues v;

                    // 强调色：留空 = 默认；非法的提示且不关窗
                    const std::wstring accentText = GetText(hDlg, IDC_SET_ACCENT);
                    if (!accentText.empty())
                    {
                        v.accent = ParseAccentHex(accentText);
                        if (v.accent == 0)
                        {
                            MessageBoxW(hDlg, L"强调色格式不对，请用 6 位十六进制（如 FF5733）",
                                        L"设置", MB_OK | MB_ICONWARNING);
                            return (INT_PTR)TRUE;
                        }
                    }

                    // 字号 / 透明度：范围钳位
                    int textSize = _wtoi(GetText(hDlg, IDC_SET_TEXTSIZE).c_str());
                    if (textSize < 6) textSize = 6;
                    if (textSize > 96) textSize = 96;
                    v.textSize = textSize;

                    int opacity = _wtoi(GetText(hDlg, IDC_SET_OPACITY).c_str());
                    if (opacity < 10) opacity = 10;
                    if (opacity > 100) opacity = 100;
                    v.opacity = opacity;

                    v.theme = g_theme;

                    if (g_actions.apply)
                    {
                        g_actions.apply(v);
                    }
                    EndDialog(hDlg, IDOK);
                }
                return (INT_PTR)TRUE;

            case IDCANCEL:
                EndDialog(hDlg, IDCANCEL);
                return (INT_PTR)TRUE;

            default:
                // 预设色按钮：点一下把色值填进编辑框（用户还能再手改）
                for (const Preset& p : kPresets)
                {
                    if (LOWORD(wParam) == p.id)
                    {
                        SetText(hDlg, IDC_SET_ACCENT, p.value);
                        return (INT_PTR)TRUE;
                    }
                }
                break;
            }
            break;
        }
        return (INT_PTR)FALSE;
    }
}

void ConfigureSettings(SettingsActions actions)
{
    g_actions = std::move(actions);
}

void ShowSettingsDialog(HINSTANCE hInstance, HWND hOwner)
{
    DialogBox(hInstance, MAKEINTRESOURCE(IDD_SETTINGS), hOwner, SettingsProc);
}
