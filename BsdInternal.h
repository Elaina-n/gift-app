#pragma once

// BlueScreen 模块内部共享的状态和常量。只给本模块的几个 .cpp 用，
// 外部（MainWindow / Console / TaskmgrWatch）只看 BlueScreen.h。

#include "framework.h"
#include "BlueScreen.h"

#include <string>

namespace Bsd
{
    // ---- 常量 ----
    inline const wchar_t* const kClass = L"WindowsProject1BlueScreenJoke";
    inline const COLORREF kBlue = RGB(0, 120, 215);   // Win10 蓝屏那块蓝

    inline constexpr UINT_PTR kTimer = 0xB5D0;        // 进度
    inline constexpr UINT_PTR kExitTimer = 0xB5D1;    // Exit 模式：定格多久再结束进程
    inline constexpr UINT_PTR kRebootTimer = 0xB5D2;
    inline constexpr UINT_PTR kPage1Timer = 0xB5D3;   // 第 1 张 100% 之后
    inline constexpr UINT_PTR kPage2Timer = 0xB5D4;   // 第 2 张定格之后
    inline constexpr UINT_PTR kAskTimer = 0xB5D5;     // 「同不同意」没人答的超时

    // 进度节奏：250ms 一跳、每跳 1~2；冲到 91% 卡住 kStallTicks 跳，再一口气跳 100%
    inline constexpr UINT kTimerMs = 250;
    inline constexpr UINT kExitHoldMs = 1200;
    inline constexpr int  kStallAtPercent = 91;
    inline constexpr int  kStallTicks = 28;           // 28 × 250ms ≈ 7 秒

    // 蓝屏左下角那块假二维码（125 / 25 模块 = 每格 5 逻辑像素）
    inline constexpr int kQrSizePx = 125;

    // 自动推进的节奏：全程不用人点，到点自己走完
    inline constexpr UINT kPage1HoldMs = 1500;     // 100% 亮一下
    inline constexpr UINT kPage2HoldMs = 3000;     // 第 2 张定格
    inline constexpr UINT kAskTimeoutMs = 6000;    // 那一问没人答就按「不同意」继续
    inline constexpr UINT kRebootStepMs = 90;      // 转圈一帧
    inline constexpr int  kRebootFrames = 34;      // 34 × 90ms ≈ 3 秒

    // 隐藏的出口：右下角小方块里连点够次数。画面上没有任何提示。
    inline constexpr int   kSecretCornerPx = 48;
    inline constexpr int   kSecretNeeded = 5;
    inline constexpr DWORD kSecretGapMs = 1500;

    // ---- 共享状态（定义在 BlueScreen.cpp）----
    extern HWND   hBsd;
    extern HFONT  hSadFont;
    extern HFONT  hBigFont;
    extern HFONT  hBodyFont;
    extern HFONT  hInfoFont;
    extern HFONT  hMonoFont;
    extern HBRUSH hBlue;
    extern int    percent;
    extern int    stallTicks;
    extern bool   finished;
    extern bool   takeover;       // 第二层选了不同意，进入结局态
    extern bool   rebooting;      // 正在演「重新启动」
    extern int    rebootFrame;
    extern bool   cursorHidden;
    extern HWND   hHiddenMain;    // 调用方给的主窗口，结局态要藏起来
    extern bool   mainHidden;
    extern RECT   rcPercent;
    extern bool   hasPercentRect;
    extern BlueScreenMode mode;
    extern int    secretClicks;
    extern DWORD  lastSecretTick;

    // ---- BsdFonts.cpp ----
    int  Dpi(HWND hWnd);
    void EnsureFonts(HWND hWnd);

    // ---- BsdPaint.cpp ----
    // 从 (x, y) 起画一行，返回这行占掉的高度；outRect 带出实际占用矩形
    int Line(HDC hdc, int x, int y, int maxW, HFONT hFont, const std::wstring& text,
             RECT* outRect = nullptr);
    void PaintJoke(HDC hdc, const RECT& rc, int dpi);      // 第 1 张：玩笑版 + 进度
    void PaintWin10(HDC hdc, const RECT& rc, int dpi);     // 倒数第 2 张：真 Win10 排版
    void PaintClassic(HDC hdc, const RECT& rc, int dpi);   // 经典 *** 停止 排版
    void PaintReboot(HDC hdc, const RECT& rc, int dpi);    // 最后一幕：转圈 + 正在重新启动

    // ---- BsdAsk.cpp ----
    void AskAgain(HWND hBsd);       // 第 1 张演完，正中再问一次「同不同意」
    void EnterTakeover(HWND hBsd);  // 始终不同意：藏光标和主窗口，按模式安排下一步
    void StartReboot(HWND hWnd);    // 进入「正在重启」那一幕

    // ---- BsdState.cpp ----
    void HideCursor();
    void RestoreCursor();
    void HideMainWindow();
    void RestoreMainWindow();
    bool SecretClick(HWND hWnd, LPARAM lParam);   // 右下角隐藏出口
}