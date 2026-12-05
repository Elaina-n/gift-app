#pragma once

// 主窗口模块内部共享。只给 MainWindow.cpp / MainPaint.cpp / SizeGrip.cpp
// / MainActions.cpp / MainText.cpp / About.cpp 用。

#include "framework.h"
#include "TextView.h"
#include <string>

namespace MainInternal
{
    // ---- 共享状态（定义在 MainWindow.cpp）----
    extern int uiDpi;                 // 启动时取一次，各处复用
    extern TextView textView;         // 逐句显示的正文
    extern HWND hBtnSyncTime;         // 时间下方的「同步时间」
    extern HWND hBtnNextLine;         // 右下角最右“下一句”
    extern HWND hMainWnd;             // 主窗口句柄（控制台改完设置后用它触发重画）
    extern std::wstring sidebarText;  // 右侧自定义文字栏（配置文件 [text] sidebar）
    extern std::wstring linesSource;  // 当前正文来自外部文件还是内置资源（控制台显示用）
    extern bool showCenterText;       // 中间正文是否显示（控制台 center 命令临时切换，不存配置）
    extern int  opacityPercent;       // 主窗口不透明度 10~100（控制台命令可改，存配置）

    // ---- 自定义消息（都投回主窗口的 UI 线程消息循环执行）----
    // WM_APP+1 是 TimeDisplay.h 的 WM_APP_TIME_READY，这里从 +2 开始。
    inline constexpr UINT WM_APP_APPLY_DWM_THEME = WM_APP + 2;
    inline constexpr UINT WM_APP_FORCE_EXIT      = WM_APP + 3;
    inline constexpr UINT WM_APP_SET_OPACITY     = WM_APP + 4;   // wParam = 百分比 10~100
    inline constexpr UINT WM_APP_SHOW_INTRO      = WM_APP + 5;   // 控制台 intro 命令投回来
    inline constexpr UINT WM_APP_RELOAD_LINES    = WM_APP + 6;   // 控制台 lines 命令：重读寄语
    inline constexpr UINT WM_APP_SHOW_ABOUT      = WM_APP + 7;   // 控制台 about 命令：打开关于框
    inline constexpr UINT WM_APP_SET_ACCENT      = WM_APP + 8;   // 控制台 accent 命令：改主按钮强调色，wParam = COLORREF
    inline constexpr UINT WM_APP_SHOW_SETTINGS   = WM_APP + 9;   // 设置按钮：弹设置对话框
    inline constexpr UINT WM_APP_NEXT_LINE       = WM_APP + 10;  // 图形控制台：下一句
    inline constexpr UINT WM_APP_SHOW_HISTORY    = WM_APP + 11;  // 图形控制台：历史对话
    inline constexpr UINT WM_APP_SHOW_GCONSOLE   = WM_APP + 12;  // gconsole 命令：打开图形控制台

    // ---- MainPaint.cpp ----
    RECT TextArea(HWND hWnd);         // 正文能画在哪块区域（避开按钮、时间区和文字栏）
    void Paint(HWND hWnd);            // WM_PAINT：双缓冲整窗绘制
    void InvalidateTime(HWND hWnd);   // 只让左上角时间那一小块失效
    void DrawSidebar(HWND hWnd, HDC hdc, const RECT& rcClient);   // 右侧自定义文字栏

    // ---- SizeGrip.cpp ----
    bool HitTest(HWND hWnd, int screenX, int screenY);   // 命中右下角把手？
    void Draw(HDC hdc, const RECT& rc);                  // 画那三条斜纹

    // ---- MainWindow.cpp ----
    void RefreshThemeUi(HWND hWnd);   // 主题切换后刷新标题栏、按钮文字和配色
    void ApplyOpacity(HWND hWnd);     // 按 opacityPercent 设置分层窗口 alpha

    // ---- MainText.cpp ----
    // 载入寄语：优先配置里的外部 txt，失败回退编译进 exe 的资源
    bool LoadLinesIntoView(HINSTANCE hInstance);

    // ---- MainActions.cpp ----
    // 把主窗口能力注册给控制台（status / theme / opacity / exit / lines ...）
    void ConfigureMainActions(HWND hWnd);

    // ---- About.cpp ----
    void ShowAboutDialog(HINSTANCE hInstance, HWND hOwner);
}