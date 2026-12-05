// windows.h 的 min/max 宏会撞 std::min/std::max（C2589）
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "framework.h"
#include <atomic>
#include <map>
#include <cmath>
#include <dwmapi.h>
#include <objbase.h>            // WIN32_LEAN_AND_MEAN 排除了 GDI+ 依赖的 OLE 类型
#include <gdiplus.h>
#include "Theme.h"

#pragma comment(lib, "msimg32.lib")     // GradientFill
#pragma comment(lib, "dwmapi.lib")      // DwmSetWindowAttribute
#pragma comment(lib, "gdiplus.lib")     // 液态玻璃波浪绘制

// SetWindowCompositionAttribute 是未公开 API，动态取地址，避免链接期符号缺失。
// Win10 1809+ 支持；用它给 Win32 窗口加真正的亚克力（客户区透视桌面）。
enum AccentState
{
    ACCENT_DISABLED = 0,
    ACCENT_ENABLE_GRADIENT = 1,
    ACCENT_ENABLE_TRANSPARENTGRADIENT = 2,
    ACCENT_ENABLE_BLURBEHIND = 3,
    ACCENT_ENABLE_ACRYLICBLURBEHIND = 4,
};
struct AccentPolicy
{
    AccentState AccentState;
    DWORD       AccentFlags;
    DWORD       GradientColor;   // AABBGGRR
    DWORD       AnimationId;
};
struct WindowCompositionAttributeData
{
    DWORD  Attribute;    // WCA_ACCENT_POLICY = 19
    PVOID  Data;
    SIZE_T SizeOfData;
};
using FnSetWindowCompositionAttribute = BOOL(WINAPI*)(HWND, WindowCompositionAttributeData*);

namespace
{
    constexpr int kDisplayFontPt = 18;

    struct Palette
    {
        COLORREF bgTop, bgBottom;
        COLORREF text, textMuted;
        COLORREF surface, border, grip;
        COLORREF primary, primaryHover, primaryPressed, primaryText;
        COLORREF secondary, secondaryHover, secondaryPressed, secondaryText;
        COLORREF disabledFill, disabledBorder, disabledText;
    };

    // 白天：白底 + 浅蓝灰渐变
    const Palette kLight =
    {
        RGB(0xFF,0xFF,0xFF), RGB(0xE8,0xEF,0xF9),
        RGB(0x1F,0x29,0x37), RGB(0x7A,0x84,0x93),
        RGB(0xFF,0xFF,0xFF), RGB(0xD5,0xDB,0xE3), RGB(0xB6,0xC0,0xCE),
        RGB(0x3B,0x82,0xF6), RGB(0x2F,0x6F,0xE0), RGB(0x24,0x5B,0xC0), RGB(0xFF,0xFF,0xFF),
        RGB(0xFF,0xFF,0xFF), RGB(0xF2,0xF5,0xF9), RGB(0xE6,0xEB,0xF2), RGB(0x33,0x3A,0x45),
        RGB(0xE9,0xED,0xF3), RGB(0xD8,0xDE,0xE7), RGB(0xA0,0xA8,0xB4)
    };

    // 黑天：深蓝灰渐变 + 浅色文字，蓝色适当提亮保证对比度
    const Palette kDark =
    {
        RGB(0x1E,0x24,0x30), RGB(0x11,0x15,0x1C),
        RGB(0xE8,0xED,0xF5), RGB(0x93,0xA0,0xB4),
        RGB(0x22,0x2A,0x38), RGB(0x3A,0x45,0x57), RGB(0x4A,0x56,0x6B),
        RGB(0x4C,0x8D,0xFF), RGB(0x3B,0x7B,0xEC), RGB(0x2F,0x68,0xCC), RGB(0xFF,0xFF,0xFF),
        RGB(0x2A,0x32,0x42), RGB(0x33,0x3D,0x50), RGB(0x3D,0x48,0x5E), RGB(0xE8,0xED,0xF5),
        RGB(0x27,0x2E,0x3B), RGB(0x33,0x3C,0x4B), RGB(0x6B,0x76,0x88)
    };

    // 液态玻璃：浅灰蓝磨砂 + 凸起玻璃面板，深灰文字（参考图的拟物风格）
    const Palette kGlass =
    {
        RGB(0xC3,0xCF,0xDB), RGB(0xA8,0xB8,0xC8),   // 磨砂灰蓝底
        RGB(0x2A,0x33,0x3D), RGB(0x6B,0x7A,0x8A),   // 深灰文字
        RGB(0xE8,0xEE,0xF4), RGB(0xFF,0xFF,0xFF), RGB(0x9A,0xAA,0xBA),
        RGB(0x5B,0x8F,0xC4), RGB(0x4A,0x7E,0xB3), RGB(0x38,0x66,0x99), RGB(0xFF,0xFF,0xFF),
        RGB(0xD8,0xE2,0xEC), RGB(0xEA,0xF0,0xF6), RGB(0xC0,0xCE,0xDC), RGB(0x33,0x3D,0x48),
        RGB(0xC8,0xD4,0xDF), RGB(0xB4,0xC2,0xD0), RGB(0x7E,0x8E,0x9E)
    };

    // 液态玻璃背景缓存：波浪用 GDI+ 画很贵，缓存到位图，尺寸变了才重画。
    // 时钟每秒刷新只 BitBlt，不重画波浪。
    struct GlassCache
    {
        HDC     dc = nullptr;
        HBITMAP bmp = nullptr;
        HGDIOBJ old = nullptr;
        int     w = 0, h = 0;
        ULONG_PTR token = 0;
        bool    gdiplusReady = false;
    };
    GlassCache g_glass;

    void EnsureGdiPlus()
    {
        if (g_glass.gdiplusReady) return;
        Gdiplus::GdiplusStartupInput input;
        Gdiplus::GdiplusStartup(&g_glass.token, &input, nullptr);
        g_glass.gdiplusReady = true;
    }

    void ReleaseGlassCache()
    {
        if (g_glass.dc != nullptr)
        {
            if (g_glass.old != nullptr) SelectObject(g_glass.dc, g_glass.old);
            if (g_glass.bmp != nullptr) DeleteObject(g_glass.bmp);
            DeleteDC(g_glass.dc);
            g_glass.dc = nullptr; g_glass.bmp = nullptr; g_glass.old = nullptr;
        }
        g_glass.w = g_glass.h = 0;
    }

    // 给窗口加/去亚克力（Win10 1809+ 的 SetWindowCompositionAttribute）。
    // enable=true：客户区透视桌面并模糊；false：恢复默认不透明。
    // 必须在窗口所属 UI 线程调用（跨线程调会 DWM 互等死锁）。
    bool ApplyAcrylic(HWND hWnd, bool enable)
    {
        if (hWnd == nullptr || !IsWindow(hWnd)) return false;
        static FnSetWindowCompositionAttribute fn = nullptr;
        static bool resolved = false;
        if (!resolved)
        {
            HMODULE user32 = GetModuleHandleW(L"user32.dll");
            if (user32 != nullptr)
            {
                fn = reinterpret_cast<FnSetWindowCompositionAttribute>(
                    GetProcAddress(user32, "SetWindowCompositionAttribute"));
            }
            resolved = true;
        }
        if (fn == nullptr) return false;   // 系统不支持

        AccentPolicy policy = {};
        policy.AccentState = enable ? ACCENT_ENABLE_ACRYLICBLURBEHIND : ACCENT_DISABLED;
        policy.AccentFlags = 2;
        // 亚克力色调：很淡的白，带低 alpha；AABBGGRR
        policy.GradientColor = enable ? 0x28FFFFFF : 0;
        WindowCompositionAttributeData data = {};
        data.Attribute = 19;         // WCA_ACCENT_POLICY
        data.Data = &policy;
        data.SizeOfData = sizeof(policy);
        return fn(hWnd, &data) != FALSE;
    }

    // 亚克力是否真正生效（生效才让客户区透明，否则降级回自绘方格）
    std::atomic<bool> g_acrylicActive{ false };

    ThemeMode g_mode = ThemeMode::Light;

    // 自定义强调色：0 = 用日/夜各自的默认蓝。
    COLORREF g_accent = 0;

    // 把颜色按百分比提亮（>0）或压暗（<0）。amount 取 -255~255。
    COLORREF ShadeColor(COLORREF color, int amount)
    {
        auto clamp = [](int v) -> BYTE
        {
            if (v < 0) return 0;
            if (v > 255) return 255;
            return static_cast<BYTE>(v);
        };
        return RGB(clamp(GetRValue(color) + amount),
                   clamp(GetGValue(color) + amount),
                   clamp(GetBValue(color) + amount));
    }

    // DWM 深色标题栏的属性号：20 = Win10 20H1+，19 = 更早版本，0 = 这套系统不支持。
    // 探测一次就记住，避免每次切主题都做两次注定失败的跨进程调用。
    std::atomic<int> g_dwmAttribute{ 20 };

    const Palette& Pal()
    {
        if (g_mode == ThemeMode::Glass) return kGlass;
        return IsDarkMode() ? kDark : kLight;
    }

    // COLORREF 的单个通道 -> GradientFill 用的 COLOR16
    COLOR16 ToColor16(BYTE channel)
    {
        return static_cast<COLOR16>(static_cast<WORD>(channel) << 8);
    }

    int SystemDpi()
    {
        HDC hdc = GetDC(nullptr);
        int dpi = GetDeviceCaps(hdc, LOGPIXELSY);
        ReleaseDC(nullptr, hdc);
        return dpi > 0 ? dpi : 96;
    }

    // 画一个凸起玻璃面板：圆角矩形 + 磨砂渐变 + 双层高光边框 + 顶部柔光。
    // 参考图那种「外亮内暗」的立体玻璃块质感。
    // 生成圆角矩形路径（4 段 90° 弧）
    void RoundedPath(Gdiplus::GraphicsPath& path, int x, int y, int w, int h, int radius)
    {
        radius = std::min(radius, std::min(w, h) / 2);
        path.AddArc(x, y, radius * 2, radius * 2, 180, 90);
        path.AddArc(x + w - radius * 2, y, radius * 2, radius * 2, 270, 90);
        path.AddArc(x + w - radius * 2, y + h - radius * 2, radius * 2, radius * 2, 0, 90);
        path.AddArc(x, y + h - radius * 2, radius * 2, radius * 2, 90, 90);
        path.CloseFigure();
    }

    // 复刻 CSS 纯液态玻璃：半透明填充 + 外投影 + 深色模糊内边 +
    // 左上/右下 inset 白高光 + 45° 对角白光泽。CSS 原版见视频源码 styles.css。
    // 当前鼠标屏幕坐标（WM_MOUSEMOVE 更新）。默认放屏幕外，避免初始高光乱跳。
    POINT g_glassCursor = { -10000, -10000 };

    void DrawGlassPanelInternal(Gdiplus::Graphics& g, HWND hWnd,
                                int x, int y, int w, int h,
                                int radius, BYTE alpha)
    {
        if (w <= 0 || h <= 0) return;
        radius = std::min(radius, std::min(w, h) / 2);

        // 外投影 0 4px 8px rgba(0,0,0,0.2)：偏移画一个半透明黑圆角
        Gdiplus::GraphicsPath shadowPath;
        RoundedPath(shadowPath, x, y + 4, w, h, radius);
        Gdiplus::SolidBrush shadow(Gdiplus::Color(45, 0, 0, 0));
        g.FillPath(&shadow, &shadowPath);

        Gdiplus::GraphicsPath path;
        RoundedPath(path, x, y, w, h, radius);

        // 半透明填充 rgba(255,255,255,0.04)：几乎透明，露出下面的方格纹理
        Gdiplus::SolidBrush fill(Gdiplus::Color(20, 255, 255, 255));
        g.FillPath(&fill, &path);

        // 深色模糊内边（CSS :before blur(8px)）：多层递减的深色描边模拟模糊
        Gdiplus::GraphicsPath inner;
        RoundedPath(inner, x + 3, y + 3, w - 6, h - 6, std::max(1, radius - 3));
        for (int i = 0; i < 3; ++i)
        {
            Gdiplus::Pen edge(Gdiplus::Color(90 - i * 25, 20, 20, 25),
                              static_cast<Gdiplus::REAL>(3 - i));
            g.DrawPath(&edge, &inner);
        }

        // 对角白光泽（CSS :after 的 45°）：方向跟随鼠标——玻璃转动视角时高光移动。
        // 面板矩形转屏幕坐标，算鼠标相对面板中心的方向向量。
        float dirX = 1.0f, dirY = 1.0f;   // 默认右下 45°
        if (hWnd != nullptr && IsWindow(hWnd))
        {
            POINT tl = { x, y };
            ClientToScreen(hWnd, &tl);
            const float cx = static_cast<float>(tl.x + w / 2);
            const float cy = static_cast<float>(tl.y + h / 2);
            const float dx = static_cast<float>(g_glassCursor.x) - cx;
            const float dy = static_cast<float>(g_glassCursor.y) - cy;
            const float len = std::sqrt(dx * dx + dy * dy);
            if (len > 1.0f)
            {
                dirX = dx / len;
                dirY = dy / len;
            }
        }
        // 渐变沿鼠标方向：起点在鼠标反侧，终点在鼠标侧
        const float cx = static_cast<float>(x + w / 2);
        const float cy = static_cast<float>(y + h / 2);
        const float half = static_cast<float>(std::max(w, h)) / 2;
        Gdiplus::LinearGradientBrush sheen(
            Gdiplus::PointF(cx - dirX * half, cy - dirY * half),
            Gdiplus::PointF(cx + dirX * half, cy + dirY * half),
            Gdiplus::Color(0, 255, 255, 255), Gdiplus::Color(0, 255, 255, 255));
        Gdiplus::Color stops[] = {
            Gdiplus::Color(200, 255, 255, 255),
            Gdiplus::Color(0, 255, 255, 255),
            Gdiplus::Color(200, 255, 255, 255)
        };
        Gdiplus::REAL positions[] = { 0.0f, 0.5f, 1.0f };
        sheen.SetInterpolationColors(stops, positions, 3);
        g.FillPath(&sheen, &path);

        // inset 白高光：左上、右下各一条，亮度随鼠标方向变（转向哪侧哪侧更亮）
        const BYTE aTL = static_cast<BYTE>(130 + 100 * std::max(0.0f, -(dirX + dirY) / 2));
        const BYTE aBR = static_cast<BYTE>(130 + 100 * std::max(0.0f, (dirX + dirY) / 2));
        Gdiplus::Pen hiTL(Gdiplus::Color(aTL, 255, 255, 255), 1);
        g.DrawArc(&hiTL, x, y, radius * 2, radius * 2, 180, 90);             // 左上
        Gdiplus::Pen hiBR(Gdiplus::Color(aBR, 255, 255, 255), 1);
        g.DrawArc(&hiBR, x + w - radius * 2, y + h - radius * 2,
                  radius * 2, radius * 2, 0, 90);                           // 右下

        // 白色细边（CSS circle-overlay）
        Gdiplus::Pen outline(Gdiplus::Color(50, 255, 255, 255), 1);
        g.DrawPath(&outline, &path);
    }

    // 液态玻璃背景底层：浅灰方格纹理（给玻璃的半透明/模糊提供折射素材，CSS 原版同款）
    void DrawLiquidGlassPattern(HDC hdc, int w, int h)
    {
        EnsureGdiPlus();
        Gdiplus::Graphics g(hdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);

        // 浅灰底
        g.Clear(Gdiplus::Color(255, 243, 243, 243));

        // 55px 方格纹理（CSS body 的 linear-gradient 网格）
        const int grid = 55;
        Gdiplus::Pen gridPen(Gdiplus::Color(255, 225, 225, 225), 1);
        for (int x = 0; x <= w; x += grid)
            g.DrawLine(&gridPen, (Gdiplus::REAL)x, 0.0f, (Gdiplus::REAL)x, (Gdiplus::REAL)h);
        for (int y = 0; y <= h; y += grid)
            g.DrawLine(&gridPen, 0.0f, (Gdiplus::REAL)y, (Gdiplus::REAL)w, (Gdiplus::REAL)y);
    }

    // 背景玻璃光泽层（动态）：整窗对角光泽 + 边缘高光，方向跟随鼠标。
    // 很轻，每次 WM_PAINT 重画，不进缓存。
    void DrawBackgroundGlassSheen(HDC hdc, HWND hWnd, const RECT& rc)
    {
        if (hWnd == nullptr || !IsWindow(hWnd)) return;
        const int w = rc.right - rc.left;
        const int h = rc.bottom - rc.top;
        if (w <= 0 || h <= 0) return;
        EnsureGdiPlus();
        Gdiplus::Graphics g(hdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);

        // 鼠标相对窗口中心的方向（屏幕坐标 -> 客户区）
        POINT pt = g_glassCursor;
        ScreenToClient(hWnd, &pt);
        const float cx = static_cast<float>(w) / 2;
        const float cy = static_cast<float>(h) / 2;
        const float dx = static_cast<float>(pt.x) - cx;
        const float dy = static_cast<float>(pt.y) - cy;
        const float len = std::sqrt(dx * dx + dy * dy);
        float dirX = 1.0f, dirY = 1.0f;
        if (len > 1.0f) { dirX = dx / len; dirY = dy / len; }

        // 对角玻璃光泽：鼠标侧亮、反侧暗的柔和渐变（很淡，不盖住方格）
        const float half = std::max(static_cast<float>(w), static_cast<float>(h));
        Gdiplus::LinearGradientBrush sheen(
            Gdiplus::PointF(cx - dirX * half, cy - dirY * half),
            Gdiplus::PointF(cx + dirX * half, cy + dirY * half),
            Gdiplus::Color(0, 255, 255, 255), Gdiplus::Color(0, 255, 255, 255));
        Gdiplus::Color stops[] = {
            Gdiplus::Color(75, 255, 255, 255),
            Gdiplus::Color(0, 255, 255, 255),
            Gdiplus::Color(95, 255, 255, 255)
        };
        Gdiplus::REAL positions[] = { 0.0f, 0.55f, 1.0f };
        sheen.SetInterpolationColors(stops, positions, 3);
        g.FillRectangle(&sheen, rc.left, rc.top, w, h);

        // 跟随鼠标的高光斑：多层半透明椭圆从大到小叠加，模拟径向渐变（中心亮四周透明）
        if (len > 1.0f)
        {
            const float r = static_cast<float>(std::min(w, h)) * 0.5f;
            for (int layer = 4; layer >= 1; --layer)
            {
                const float lr = r * layer / 4;
                const BYTE a = static_cast<BYTE>(14 + (4 - layer) * 10);
                Gdiplus::SolidBrush spotBrush(Gdiplus::Color(a, 255, 255, 255));
                g.FillEllipse(&spotBrush,
                    (Gdiplus::REAL)(pt.x - lr), (Gdiplus::REAL)(pt.y - lr),
                    (Gdiplus::REAL)(lr * 2), (Gdiplus::REAL)(lr * 2));
            }
        }

        // 窗口四边 inset 高光（跟随鼠标，转向哪侧哪侧亮）
        const BYTE aTop = static_cast<BYTE>(90 + 90 * std::max(0.0f, -dirY));
        const BYTE aBot = static_cast<BYTE>(90 + 90 * std::max(0.0f, dirY));
        const BYTE aLft = static_cast<BYTE>(90 + 90 * std::max(0.0f, -dirX));
        const BYTE aRgt = static_cast<BYTE>(90 + 90 * std::max(0.0f, dirX));
        Gdiplus::Pen pt1(Gdiplus::Color(aTop, 255, 255, 255), 2);
        g.DrawLine(&pt1, (Gdiplus::REAL)rc.left, (Gdiplus::REAL)rc.top,
                   (Gdiplus::REAL)rc.right, (Gdiplus::REAL)rc.top);
        Gdiplus::Pen pb1(Gdiplus::Color(aBot, 255, 255, 255), 2);
        g.DrawLine(&pb1, (Gdiplus::REAL)rc.left, (Gdiplus::REAL)(rc.bottom - 1),
                   (Gdiplus::REAL)rc.right, (Gdiplus::REAL)(rc.bottom - 1));
        Gdiplus::Pen pl1(Gdiplus::Color(aLft, 255, 255, 255), 2);
        g.DrawLine(&pl1, (Gdiplus::REAL)rc.left, (Gdiplus::REAL)rc.top,
                   (Gdiplus::REAL)rc.left, (Gdiplus::REAL)rc.bottom);
        Gdiplus::Pen pr1(Gdiplus::Color(aRgt, 255, 255, 255), 2);
        g.DrawLine(&pr1, (Gdiplus::REAL)(rc.right - 1), (Gdiplus::REAL)rc.top,
                   (Gdiplus::REAL)(rc.right - 1), (Gdiplus::REAL)rc.bottom);
    }

    HFONT MakeFont(int pointSize, int weight)
    {
        NONCLIENTMETRICSW ncm = { sizeof(NONCLIENTMETRICSW) };
        if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0))
        {
            LOGFONTW lf = ncm.lfMessageFont;
            lf.lfHeight = -MulDiv(pointSize, SystemDpi(), 72);
            lf.lfWeight = weight;
            lf.lfQuality = CLEARTYPE_QUALITY;

            HFONT hFont = CreateFontIndirectW(&lf);
            if (hFont != nullptr)
            {
                return hFont;
            }
        }
        return (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    }
}

void SetThemeMode(ThemeMode mode)
{
    g_mode = mode;
}

ThemeMode GetThemeMode()
{
    return g_mode;
}

void ToggleThemeMode()
{
    // 三档循环：日间 → 夜间 → 液态玻璃 → 日间
    switch (g_mode)
    {
    case ThemeMode::Light: g_mode = ThemeMode::Dark;  break;
    case ThemeMode::Dark:  g_mode = ThemeMode::Glass; break;
    default:               g_mode = ThemeMode::Light; break;
    }
}

bool IsDarkMode()
{
    // 液态玻璃用浅底深字，当作非夜间处理
    return g_mode == ThemeMode::Dark;
}

bool IsGlassMode()
{
    return g_mode == ThemeMode::Glass;
}

bool IsAcrylicActive()
{
    return g_acrylicActive.load();
}

void SetAccentColor(COLORREF color)
{
    g_accent = color;
}

COLORREF GetAccentColor()
{
    return g_accent;
}

bool HasCustomAccent()
{
    return g_accent != 0;
}

COLORREF ColorAccent()
{
    return g_accent != 0 ? g_accent : Pal().primary;
}

COLORREF ColorAccentHover()
{
    // 自定义色统一提亮 22；默认色沿用 palette 里精调过的变体
    return g_accent != 0 ? ShadeColor(g_accent, 22) : Pal().primaryHover;
}

COLORREF ColorAccentPressed()
{
    return g_accent != 0 ? ShadeColor(g_accent, -32) : Pal().primaryPressed;
}

void ApplyWindowTheme(HWND hWnd)
{
    if (hWnd == nullptr || !IsWindow(hWnd))
    {
        return;
    }

    // 亚克力(SetWindowCompositionAttribute)已停用：客户区是自绘不透明背景，
    // 亚克力根本透不出来，反而让 DWM 在拖动时把光标合成进窗口位图，出现「两个光标」。
    // 若之前启用过，这里关掉清理状态。
    if (g_acrylicActive.load())
    {
        ApplyAcrylic(hWnd, false);
        g_acrylicActive.store(false);
    }

    const int attr = g_dwmAttribute.load();
    if (attr == 0)
    {
        return;     // 这套系统支持不了深色标题栏，别再浪费一次跨进程调用
    }

    BOOL dark = IsDarkMode() ? TRUE : FALSE;

    if (SUCCEEDED(DwmSetWindowAttribute(hWnd, attr, &dark, sizeof(dark))))
    {
        return;
    }

    // 20 失败就再试 19；两次都失败的话以后直接跳过
    if (attr == 20 && SUCCEEDED(DwmSetWindowAttribute(hWnd, 19, &dark, sizeof(dark))))
    {
        g_dwmAttribute.store(19);
        return;
    }
    g_dwmAttribute.store(0);
}

HFONT UiFont()
{
    static HFONT hFont = nullptr;
    if (hFont == nullptr) hFont = MakeFont(9, FW_NORMAL);
    return hFont;
}

HFONT DisplayFont()
{
    static HFONT hFont = nullptr;
    if (hFont == nullptr) hFont = MakeFont(kDisplayFontPt, FW_NORMAL);
    return hFont;
}

HFONT DisplayFontPt(int pointSize)
{
    // 按字号缓存，避免每行每帧都 CreateFont。字号被限制在合理范围，
    // 缓存条目数量有限（用户最多用几种字号）。
    if (pointSize < 6) pointSize = 6;
    if (pointSize > 96) pointSize = 96;

    static std::map<int, HFONT> cache;
    auto it = cache.find(pointSize);
    if (it != cache.end())
    {
        return it->second;
    }
    HFONT hFont = MakeFont(pointSize, FW_NORMAL);
    cache[pointSize] = hFont;
    return hFont;
}

COLORREF ColorText()               { return Pal().text; }
COLORREF ColorTextMuted()          { return Pal().textMuted; }
COLORREF ColorSurface()            { return Pal().surface; }
COLORREF ColorBackgroundTop()      { return Pal().bgTop; }
COLORREF ColorBackgroundBottom()   { return Pal().bgBottom; }
COLORREF ColorGrip()               { return Pal().grip; }

HBRUSH GetSurfaceBrush()
{
    static HBRUSH hBrush = nullptr;
    static ThemeMode cached = static_cast<ThemeMode>(-1);

    if (hBrush == nullptr || cached != g_mode)
    {
        if (hBrush != nullptr)
        {
            DeleteObject(hBrush);
        }
        hBrush = CreateSolidBrush(ColorSurface());
        cached = g_mode;
    }
    return hBrush;
}

void PaintBackground(HWND hWnd, HDC hdc, const RECT& rc)
{
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;

    // 液态玻璃：画自绘方格底 + 缓存光泽。
    // 注：真亚克力(SetWindowCompositionAttribute)生效时，若要客户区透视桌面，
    // 需把整套 GDI 绘制改成 32bpp alpha + AlphaBlend（GDI 文字在 alpha DC 上会丢失），
    // 属重写级改动。目前保留自绘底，亚克力作用在标题栏/边框区域。
    if (g_mode == ThemeMode::Glass && w > 0 && h > 0)
    {
        if (g_glass.dc == nullptr || g_glass.w != w || g_glass.h != h)
        {
            ReleaseGlassCache();
            g_glass.dc = CreateCompatibleDC(hdc);
            g_glass.bmp = CreateCompatibleBitmap(hdc, w, h);
            if (g_glass.dc != nullptr && g_glass.bmp != nullptr)
            {
                g_glass.old = SelectObject(g_glass.dc, g_glass.bmp);
                DrawLiquidGlassPattern(g_glass.dc, w, h);
                g_glass.w = w;
                g_glass.h = h;
            }
            else
            {
                ReleaseGlassCache();
            }
        }
        if (g_glass.dc != nullptr && g_glass.bmp != nullptr)
        {
            BitBlt(hdc, rc.left, rc.top, w, h, g_glass.dc, 0, 0, SRCCOPY);
            // 叠动态玻璃光泽层（跟随鼠标，很轻），让整个窗口也有玻璃质感
            DrawBackgroundGlassSheen(hdc, hWnd, rc);
            return;
        }
        // 缓存创建失败：退化成普通渐变（下面继续）
    }

    const COLORREF top = ColorBackgroundTop();
    const COLORREF bottom = ColorBackgroundBottom();

    TRIVERTEX vertex[2] = {};
    vertex[0].x = rc.left;  vertex[0].y = rc.top;
    vertex[0].Red   = ToColor16(GetRValue(top));
    vertex[0].Green = ToColor16(GetGValue(top));
    vertex[0].Blue  = ToColor16(GetBValue(top));

    vertex[1].x = rc.right; vertex[1].y = rc.bottom;
    vertex[1].Red   = ToColor16(GetRValue(bottom));
    vertex[1].Green = ToColor16(GetGValue(bottom));
    vertex[1].Blue  = ToColor16(GetBValue(bottom));

    GRADIENT_RECT gradient = { 0, 1 };
    GradientFill(hdc, vertex, 2, &gradient, 1, GRADIENT_FILL_RECT_V);
}

void SetGlassCursor(POINT screenPt)
{
    g_glassCursor = screenPt;
}

void DrawGlassPanel(HWND hWnd, HDC hdc, const RECT& rc, int radius)
{
    if (g_mode != ThemeMode::Glass || rc.right - rc.left <= 0
        || rc.bottom - rc.top <= 0)
    {
        return;
    }
    EnsureGdiPlus();
    Gdiplus::Graphics g(hdc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
    DrawGlassPanelInternal(g, hWnd, rc.left, rc.top,
                           rc.right - rc.left, rc.bottom - rc.top, radius, 190);
}

void DrawRoundedButton(HDC hdc, const RECT& rc, const std::wstring& text,
                       ButtonLook look, bool hover, bool pressed, bool enabled)
{
    const Palette& p = Pal();

    COLORREF fill, border, textColor;
    if (look == ButtonLook::Primary)
    {
        fill = pressed ? ColorAccentPressed() : (hover ? ColorAccentHover() : ColorAccent());
        border = fill;
        textColor = p.primaryText;   // 主按钮文字始终白色（自定义色再深也应配白字）
    }
    else
    {
        fill = pressed ? p.secondaryPressed : (hover ? p.secondaryHover : p.secondary);
        border = p.border;
        textColor = p.secondaryText;
    }

    if (!enabled)
    {
        fill = p.disabledFill;
        border = p.disabledBorder;
        textColor = p.disabledText;
    }

    const int dpi = GetDeviceCaps(hdc, LOGPIXELSY);
    const int radius = MulDiv(8, dpi > 0 ? dpi : 96, 96);

    HBRUSH hBrush = CreateSolidBrush(fill);
    HPEN hPen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ hOldBrush = SelectObject(hdc, hBrush);
    HGDIOBJ hOldPen = SelectObject(hdc, hPen);

    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, radius * 2, radius * 2);

    SelectObject(hdc, hOldPen);
    SelectObject(hdc, hOldBrush);
    DeleteObject(hPen);
    DeleteObject(hBrush);

    HGDIOBJ hOldFont = SelectObject(hdc, UiFont());
    const int oldBkMode = SetBkMode(hdc, TRANSPARENT);
    const COLORREF oldTextColor = SetTextColor(hdc, textColor);

    RECT rcText = rc;
    DrawTextW(hdc, text.c_str(), static_cast<int>(text.size()), &rcText,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SetTextColor(hdc, oldTextColor);
    SetBkMode(hdc, oldBkMode);
    SelectObject(hdc, hOldFont);
}
