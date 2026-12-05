// windows.h 会定义 min/max 宏，和 std::min/std::max 冲突（C2589）。
// 必须在包含 windows.h 之前定义 NOMINMAX；本工程无预编译头，放在这里即可。
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "framework.h"
#include <new>
#include <string>
#include <cstring>              // memcpy（复制资源到内存流）
#include <algorithm>            // std::min / std::max
#include <commctrl.h>           // tooltip
// framework.h 定义了 WIN32_LEAN_AND_MEAN，排除了 GDI+ 依赖的 OLE 类型
// （PROPID / ImageType 等），必须先补 objbase.h 再包含 gdiplus.h，否则一片 C2065/C4430。
#include <objbase.h>
#include <gdiplus.h>            // 从资源加载 PNG 图标

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "gdiplus.lib")
#include "Theme.h"
#include "PinnedButton.h"
#include "Resource.h"           // IDC_BTN_* 图标映射

namespace
{
    constexpr wchar_t kButtonClass[] = L"PinnedButtonWndClass";

    // 96 DPI 下的尺寸，其它 DPI 按比例放大（改成正方形图标按钮）
    constexpr int kMargin = 8;      // 距客户区边缘的距离
    constexpr int kWidth  = 40;
    constexpr int kHeight = 40;
    constexpr int kRadius = 10;     // 圆角半径

    // GDI+ 图标资源缓存（12 个 PNG：6 功能 × 深色/白色）
    struct IconCache
    {
        Gdiplus::Image* images[12] = {};
        bool inited = false;
        ULONG_PTR token = 0;
    };
    IconCache g_icons;

    void EnsureGdiPlus()
    {
        if (g_icons.inited) return;
        Gdiplus::GdiplusStartupInput input;
        Gdiplus::GdiplusStartup(&g_icons.token, &input, nullptr);
        g_icons.inited = true;
    }

    // 从 RCDATA 加载 PNG 资源并缓存；返回 nullptr 表示资源不存在。
    // PNG 存在 RCDATA 里（不是 RT_BITMAP），所以走 FindResource + 内存流 + FromStream。
    Gdiplus::Image* GetIcon(HINSTANCE hInst, int resId)
    {
        EnsureGdiPlus();
        const int index = resId - IDR_ICON_NEXT_DARK;   // 资源 ID 连续 200~211
        if (index < 0 || index >= 12) return nullptr;
        if (g_icons.images[index] != nullptr)
        {
            return g_icons.images[index];
        }

        HRSRC hRes = FindResourceW(hInst, MAKEINTRESOURCEW(resId), RT_RCDATA);
        if (hRes == nullptr) return nullptr;
        HGLOBAL hGlobal = LoadResource(hInst, hRes);
        if (hGlobal == nullptr) return nullptr;
        DWORD size = SizeofResource(hInst, hRes);
        void* data = LockResource(hGlobal);
        if (data == nullptr || size == 0) return nullptr;

        // 复制一份到可移动内存，CreateStreamOnHGlobal 才能接管
        HGLOBAL hCopy = GlobalAlloc(GMEM_MOVEABLE, size);
        if (hCopy == nullptr) return nullptr;
        void* dst = GlobalLock(hCopy);
        if (dst == nullptr)
        {
            GlobalFree(hCopy);
            return nullptr;
        }
        std::memcpy(dst, data, size);
        GlobalUnlock(hCopy);

        IStream* stream = nullptr;
        if (CreateStreamOnHGlobal(hCopy, TRUE, &stream) != S_OK)
        {
            GlobalFree(hCopy);
            return nullptr;
        }
        g_icons.images[index] = Gdiplus::Image::FromStream(stream);
        stream->Release();   // Image 会自己复制数据，流可以释放
        return g_icons.images[index];
    }

    // 每个按钮自己的状态，挂在 GWLP_USERDATA 上
    struct ButtonState
    {
        ButtonLook look = ButtonLook::Secondary;
        std::wstring text;          // 保留文字作 tooltip
        bool hover = false;
        bool pressed = false;
        bool enabled = true;
        HWND tooltip = nullptr;     // 悬停提示窗
    };

    int GetWindowDpi(HWND hWnd)
    {
        HDC hdc = GetDC(hWnd);
        int dpi = GetDeviceCaps(hdc, LOGPIXELSX);
        ReleaseDC(hWnd, hdc);
        return dpi > 0 ? dpi : 96;
    }

    ButtonState* GetState(HWND hWnd)
    {
        return reinterpret_cast<ButtonState*>(GetWindowLongPtrW(hWnd, GWLP_USERDATA));
    }

    bool IsEnabled(HWND hWnd)
    {
        const ButtonState* state = GetState(hWnd);
        return state == nullptr || state->enabled;
    }

    // 光标是否还在按钮里（判断“按下后拖出去再松手”不算点击）
    bool IsCursorInside(HWND hWnd)
    {
        POINT pt = {};
        GetCursorPos(&pt);

        RECT rc;
        GetWindowRect(hWnd, &rc);
        return PtInRect(&rc, pt) != FALSE;
    }

    // 和标准按钮一样，往父窗口发 WM_COMMAND
    void NotifyParent(HWND hWnd)
    {
        HWND hParent = GetParent(hWnd);
        if (hParent == nullptr)
        {
            return;
        }
        const int id = GetDlgCtrlID(hWnd);
        SendMessageW(hParent, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), reinterpret_cast<LPARAM>(hWnd));
    }

    // 画简约线条图标（纯几何，不依赖字体/图片）。
    // 所有图标用主题文字色画，禁用时变灰。坐标以按钮中心 cx/cy 和半径 s 为基准。
    // 控件 ID → 图标资源 ID（深色 + 白色两套）
    void IconResIds(int id, int& dark, int& white)
    {
        switch (id)
        {
        case IDC_BTN_NEXT_LINE:   dark = IDR_ICON_NEXT_DARK;   white = IDR_ICON_NEXT_WHITE;   break;
        case IDC_BTN_HISTORY:     dark = IDR_ICON_HISTORY_DARK; white = IDR_ICON_HISTORY_WHITE; break;
        case IDC_BTN_THEME:       dark = IDR_ICON_THEME_DARK;   white = IDR_ICON_THEME_WHITE;   break;
        case IDC_BTN_SETTINGS:    dark = IDR_ICON_SETTINGS_DARK; white = IDR_ICON_SETTINGS_WHITE; break;
        case IDC_BTN_MINESWEEPER: dark = IDR_ICON_MINE_DARK;    white = IDR_ICON_MINE_WHITE;    break;
        case IDC_BTN_SYNC_TIME:   dark = IDR_ICON_SYNC_DARK;    white = IDR_ICON_SYNC_WHITE;    break;
        default:                  dark = IDR_ICON_SETTINGS_DARK; white = IDR_ICON_SETTINGS_WHITE; break;
        }
    }

    // 用 GDI+ 把 PNG 图标画到按钮中央（透明底，缩放适配按钮）
    void DrawIcon(HWND hWnd, HDC hdc, const RECT& rc, int id, bool useWhite,
                  bool enabled)
    {
        HINSTANCE hInst = (HINSTANCE)GetWindowLongPtrW(hWnd, GWLP_HINSTANCE);
        int darkId = 0, whiteId = 0;
        IconResIds(id, darkId, whiteId);
        Gdiplus::Image* img = GetIcon(hInst, useWhite ? whiteId : darkId);
        if (img == nullptr) return;

        const int side = std::min(rc.right - rc.left, rc.bottom - rc.top);
        const int pad = std::max(6, side / 9);
        const int dst = side - 2 * pad;
        const int x = rc.left + (rc.right - rc.left - dst) / 2;
        const int y = rc.top + (rc.bottom - rc.top - dst) / 2;

        Gdiplus::Graphics g(hdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        if (enabled)
        {
            g.DrawImage(img, x, y, dst, dst);
        }
        else
        {
            // 禁用态：半透明（alpha 0.35）
            Gdiplus::ImageAttributes attr;
            Gdiplus::ColorMatrix cm = {};
            cm.m[0][0] = cm.m[1][1] = cm.m[2][2] = 1.0f;
            cm.m[3][3] = 0.35f;
            cm.m[4][4] = 1.0f;
            attr.SetColorMatrix(&cm);
            g.DrawImage(img,
                        Gdiplus::Rect(x, y, dst, dst),
                        0, 0, img->GetWidth(), img->GetHeight(),
                        Gdiplus::UnitPixel, &attr);
        }
    }

    void PaintButton(HWND hWnd)
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);

        RECT rc;
        GetClientRect(hWnd, &rc);

        const ButtonState* state = GetState(hWnd);
        const ButtonState fallback;     // 状态没挂上时的兜底

        const ButtonLook look    = (state != nullptr) ? state->look : fallback.look;
        const bool hover         = (state != nullptr) && state->hover;
        const bool pressed       = (state != nullptr) && state->pressed;
        const bool enabled       = (state == nullptr) || state->enabled;

        if (IsGlassMode())
        {
            // 液态玻璃按钮：用共用的 CSS 款玻璃绘制，圆角和窗口裁剪一致
            const int rad = MulDiv(kRadius, GetWindowDpi(hWnd), 96);
            DrawGlassPanel(hWnd, hdc, rc, rad);
            if (hover || pressed)
            {
                EnsureGdiPlus();
                Gdiplus::Graphics g(hdc);
                g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
                const int w = rc.right - rc.left;
                const int h = rc.bottom - rc.top;
                Gdiplus::GraphicsPath path;
                path.AddArc(rc.left, rc.top, rad * 2, rad * 2, 180, 90);
                path.AddArc(rc.left + w - rad * 2, rc.top, rad * 2, rad * 2, 270, 90);
                path.AddArc(rc.left + w - rad * 2, rc.top + h - rad * 2, rad * 2, rad * 2, 0, 90);
                path.AddArc(rc.left, rc.top + h - rad * 2, rad * 2, rad * 2, 90, 90);
                path.CloseFigure();
                Gdiplus::SolidBrush overlay(pressed
                    ? Gdiplus::Color(50, 90, 110, 135)
                    : Gdiplus::Color(35, 255, 255, 255));
                g.FillPath(&overlay, &path);
            }
        }
        else
        {
            // 其它主题：空文字画圆角背景（边框/hover/禁用态全交给主题）
            DrawRoundedButton(hdc, rc, L"", look, hover, pressed, enabled);
        }
        // 液态玻璃是浅色磨砂面板，所有图标都用深色；其它主题主按钮用白色
        const bool useWhite = (look == ButtonLook::Primary && !IsGlassMode());
        DrawIcon(hWnd, hdc, rc, GetDlgCtrlID(hWnd), useWhite, enabled);

        EndPaint(hWnd, &ps);
    }

    LRESULT CALLBACK ButtonProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
    {
        switch (message)
        {
        case WM_NCCREATE:
            {
                // look 通过 CreateWindow 的 lpCreateParams 传进来
                auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
                auto* state = new (std::nothrow) ButtonState();
                if (state != nullptr)
                {
                    state->look = static_cast<ButtonLook>(
                        reinterpret_cast<INT_PTR>(cs->lpCreateParams));
                    if (cs->lpszName != nullptr)
                    {
                        state->text = cs->lpszName;
                    }
                    // 图标按钮没文字，挂 tooltip 显示功能名
                    HWND tip = CreateWindowExW(0, TOOLTIPS_CLASSW, nullptr,
                        WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                        CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                        nullptr, nullptr, cs->hInstance, nullptr);
                    if (tip != nullptr)
                    {
                        TTTOOLINFOW ti = {};
                        ti.cbSize = sizeof(ti);
                        ti.uFlags = TTF_SUBCLASS;
                        ti.hwnd = hWnd;
                        ti.uId = 0;
                        ti.lpszText = const_cast<wchar_t*>(state->text.c_str());
                        GetClientRect(hWnd, &ti.rect);
                        SendMessageW(tip, TTM_ADDTOOLW, 0,
                                     reinterpret_cast<LPARAM>(&ti));
                        state->tooltip = tip;
                    }
                }
                SetWindowLongPtrW(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
            }
            return TRUE;

        case WM_NCDESTROY:
            if (ButtonState* state = GetState(hWnd))
            {
                if (state->tooltip != nullptr) DestroyWindow(state->tooltip);
            }
            delete GetState(hWnd);
            SetWindowLongPtrW(hWnd, GWLP_USERDATA, 0);
            break;

        case WM_ERASEBKGND:
            return 1;       // 全部在 WM_PAINT 里画，擦背景只会闪

        case WM_PAINT:
            PaintButton(hWnd);
            return 0;

        case WM_MOUSEMOVE:
            if (IsGlassMode())
            {
                // 玻璃高光跟随鼠标：更新指针、重画按钮，也让父窗口背景光泽跟着变
                POINT pt = { LOWORD(lParam), HIWORD(lParam) };
                ClientToScreen(hWnd, &pt);
                SetGlassCursor(pt);
                InvalidateRect(hWnd, nullptr, FALSE);
                HWND hParent = GetParent(hWnd);
                if (hParent != nullptr) InvalidateRect(hParent, nullptr, FALSE);
            }
            if (ButtonState* state = GetState(hWnd); state != nullptr && state->enabled && !state->hover)
            {
                state->hover = true;

                TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hWnd, 0 };
                TrackMouseEvent(&tme);
                InvalidateRect(hWnd, nullptr, TRUE);
            }
            break;

        case WM_MOUSELEAVE:
            if (ButtonState* state = GetState(hWnd); state != nullptr)
            {
                state->hover = false;
                state->pressed = false;
                InvalidateRect(hWnd, nullptr, TRUE);
            }
            break;

        case WM_LBUTTONDOWN:
            if (IsEnabled(hWnd))
            {
                if (ButtonState* state = GetState(hWnd))
                {
                    state->pressed = true;
                    SetCapture(hWnd);
                    InvalidateRect(hWnd, nullptr, TRUE);
                }
            }
            break;

        case WM_LBUTTONUP:
            if (ButtonState* state = GetState(hWnd))
            {
                const bool wasPressed = state->pressed;
                state->pressed = false;
                ReleaseCapture();
                InvalidateRect(hWnd, nullptr, TRUE);

                if (IsEnabled(hWnd) && wasPressed && IsCursorInside(hWnd))
                {
                    NotifyParent(hWnd);
                }
            }
            break;

        case WM_KEYDOWN:
            if (IsEnabled(hWnd) && (wParam == VK_SPACE || wParam == VK_RETURN))
            {
                NotifyParent(hWnd);
                return 0;
            }
            break;

        case WM_SETCURSOR:
            if (!IsEnabled(hWnd))
            {
                SetCursor(LoadCursor(nullptr, IDC_ARROW));   // 禁用时别再显示手型
                return TRUE;
            }
            break;

        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            InvalidateRect(hWnd, nullptr, TRUE);
            break;

        default:
            break;
        }

        return DefWindowProcW(hWnd, message, wParam, lParam);
    }

    // 注册窗口类，只注册一次
    bool EnsureButtonClass(HINSTANCE hInstance)
    {
        static bool registered = false;
        if (registered)
        {
            return true;
        }

        WNDCLASSEXW wc = { sizeof(wc) };
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = ButtonProc;
        wc.hInstance = hInstance;
        wc.hCursor = LoadCursor(nullptr, IDC_HAND);
        wc.lpszClassName = kButtonClass;

        registered = (RegisterClassExW(&wc) != 0);
        return registered;
    }
}

HWND CreatePinnedButton(HWND hParent, HINSTANCE hInstance, int id,
                        int textResId, const wchar_t* fallbackText,
                        ButtonCorner corner, ButtonLook look, int rightSlot)
{
    if (!EnsureButtonClass(hInstance))
    {
        return nullptr;
    }

    // tooltip 文字优先取资源字符串，取不到就用调用方给的兜底文字
    std::wstring label;
    WCHAR szText[128] = L"";
    if (textResId != 0 && LoadStringW(hInstance, textResId, szText, _countof(szText)) > 0)
    {
        label = szText;
    }
    if (label.empty() && fallbackText != nullptr)
    {
        label = fallbackText;
    }

    HWND hButton = CreateWindowExW(0, kButtonClass, label.c_str(),
        WS_CHILD | WS_VISIBLE | WS_TABSTOP,
        0, 0, 0, 0, hParent, (HMENU)(INT_PTR)id, hInstance,
        reinterpret_cast<LPVOID>(static_cast<INT_PTR>(look)));

    if (hButton == nullptr)
    {
        return nullptr;
    }

    // tooltip 文字自己存一份，不再回头去问窗口要文本（自绘控件里拿窗口文字曾出过问题）
    if (ButtonState* state = GetState(hButton))
    {
        state->text = label;
    }

    LayoutPinnedButton(hParent, hButton, corner, rightSlot);
    InvalidateRect(hButton, nullptr, TRUE);

    return hButton;
}

void LayoutPinnedButton(HWND hParent, HWND hButton, ButtonCorner corner, int rightSlot)
{
    if (hParent == nullptr || hButton == nullptr || !IsWindow(hButton))
    {
        return;
    }

    RECT rcClient;
    GetClientRect(hParent, &rcClient);

    const int dpi = GetWindowDpi(hParent);
    const int margin = MulDiv(kMargin, dpi, 96);
    const int width  = MulDiv(kWidth, dpi, 96);
    const int height = MulDiv(kHeight, dpi, 96);
    const int radius = MulDiv(kRadius, dpi, 96);

    int x = margin;
    int y = margin;

    switch (corner)
    {
    case ButtonCorner::TopRight:
        x = rcClient.right - margin - width;
        y = margin;
        break;

    case ButtonCorner::BottomCenter:
        x = (rcClient.right - width) / 2;
        y = rcClient.bottom - margin - height;
        break;

    case ButtonCorner::BottomRight:
        // 右下角并排放几个按钮：每往左挪一格，就多空出一个按钮宽 + 间距。
        // y 再往上让出缩放把手的高度，否则按钮会压住把手。
        x = rcClient.right - margin - width
            - (rightSlot > 0 ? rightSlot : 0) * (width + margin);
        y = rcClient.bottom - margin - height - MulDiv(kResizeGripPx, dpi, 96);
        break;

    case ButtonCorner::BelowClock:
        // 紧贴左上角时间区下方，x 用 2 倍边距，正好和时间文字左对齐
        x = margin * 2;
        y = MulDiv(kTimePanelHeightPx, dpi, 96);
        break;
    }

    // 窗口被拖得很窄 / 很矮时，别让按钮跑到客户区外面
    if (x < margin)
    {
        x = margin;
    }
    if (y < margin)
    {
        y = margin;
    }

    MoveWindow(hButton, x, y, width, height, TRUE);

    // 用窗口区域把方角裁掉，圆角外面露出的是父窗口的背景，看着才像圆角按钮
    if (HRGN hRgn = CreateRoundRectRgn(0, 0, width + 1, height + 1, radius * 2, radius * 2))
    {
        if (SetWindowRgn(hButton, hRgn, TRUE) == 0)
        {
            DeleteObject(hRgn);
        }
    }
}

void SetPinnedButtonEnabled(HWND hButton, bool enabled)
{
    if (hButton == nullptr || !IsWindow(hButton))
    {
        return;
    }

    if (ButtonState* state = GetState(hButton))
    {
        state->enabled = enabled;
        if (!enabled)
        {
            state->hover = false;
            state->pressed = false;
        }
    }
    InvalidateRect(hButton, nullptr, TRUE);
}

void SetPinnedButtonText(HWND hButton, const wchar_t* text)
{
    if (hButton == nullptr || !IsWindow(hButton) || text == nullptr)
    {
        return;
    }

    if (ButtonState* state = GetState(hButton))
    {
        state->text = text;
        if (state->tooltip != nullptr)
        {
            TTTOOLINFOW ti = {};
            ti.cbSize = sizeof(ti);
            ti.hwnd = hButton;
            ti.uId = 0;
            ti.lpszText = const_cast<wchar_t*>(state->text.c_str());
            SendMessageW(state->tooltip, TTM_UPDATETIPTEXTW, 0,
                         reinterpret_cast<LPARAM>(&ti));
        }
    }
    SetWindowTextW(hButton, text);
    InvalidateRect(hButton, nullptr, TRUE);
}
