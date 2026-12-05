#pragma once

#include <windows.h>
#include <string>

// 共享布局尺寸（96 DPI 下的像素），多个模块都要用，所以放在这里
constexpr int kResizeGripPx = 18;          // 右下角缩放把手的边长
constexpr int kTimePanelHeightPx = 76;     // 左上角时间区的高度
constexpr int kTimePanelWidthPx  = 340;    // 左上角时间区的宽度（局部刷新用）

// 外观模块：日间 / 夜间 / 液态玻璃三套配色集中在这里。
// 所有模块都通过下面的函数取颜色，不许自己硬写 RGB，
// 这样切换模式时只要改一个全局变量，整窗立刻跟着变。

enum class ThemeMode
{
    Light,      // 白天
    Dark,       // 黑天
    Glass,      // 液态玻璃（半透明高光 + 系统亚克力背景）
};

// 是否有系统亚克力背景（Win11+，供 MainWindow  Reflect 用）
bool IsGlassMode();
// 真亚克力是否生效（生效时客户区不画背景，让桌面透过来）
bool IsAcrylicActive();

enum class ButtonLook
{
    Primary,        // 实心强调色
    Secondary,      // 描边按钮
};

// 模式切换
void SetThemeMode(ThemeMode mode);
ThemeMode GetThemeMode();
void ToggleThemeMode();
bool IsDarkMode();

// 主按钮强调色（accent）。0 = 用日间/夜间各自的默认蓝。
// 设了自定义色后，hover / pressed 会自动算亮/暗变体。
void SetAccentColor(COLORREF color);     // 传 0 恢复默认
COLORREF GetAccentColor();               // 0 = 用默认
bool HasCustomAccent();

// 让窗口的标题栏一起换成深色/浅色（DWM）。顶层窗口和对话框都该调一次。
void ApplyWindowTheme(HWND hWnd);

// 字体（两种模式共用）
HFONT UiFont();
HFONT DisplayFont();
// 正文可变字号字体（给行内 <<size=N>> 标记用），按字号缓存，N 为点数字号。
HFONT DisplayFontPt(int pointSize);

// 颜色（随当前模式变化）
COLORREF ColorText();               // 正文
COLORREF ColorTextMuted();          // 次要文字
COLORREF ColorSurface();            // 对话框、编辑框背景
COLORREF ColorBackgroundTop();
COLORREF ColorBackgroundBottom();
COLORREF ColorGrip();               // 缩放把手斜纹
COLORREF ColorAccent();             // 主按钮当前强调色（含日/夜默认）
COLORREF ColorAccentHover();
COLORREF ColorAccentPressed();
HBRUSH   GetSurfaceBrush();         // 与 ColorSurface 对应的刷子，切换时自动重建

// 绘制
void PaintBackground(HWND hWnd, HDC hdc, const RECT& rc);
// 液态玻璃主题：设置当前鼠标屏幕坐标（WM_MOUSEMOVE 里调），高光会跟着指针方向变。
void SetGlassCursor(POINT screenPt);

// 液态玻璃主题下画一个玻璃面板（时间区/按钮用），非玻璃模式无操作。
// hWnd 用于把面板矩形转到屏幕坐标算鼠标高光；radius 圆角半径（按钮要和窗口裁剪一致）。
void DrawGlassPanel(HWND hWnd, HDC hdc, const RECT& rc, int radius = 14);
void DrawRoundedButton(HDC hdc, const RECT& rc, const std::wstring& text,
                       ButtonLook look, bool hover, bool pressed, bool enabled = true);
