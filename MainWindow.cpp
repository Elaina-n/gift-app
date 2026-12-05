// MainWindow.cpp : 主窗口的启动、消息分发和窗口管理。
//
// 绘制和界面相关代码拆到了同模块的其它文件：
//   MainInternal.h  —— 模块内共享状态和接口
//   MainPaint.cpp   —— 正文区域、双缓冲绘制、时间区局部刷新、右侧文字栏
//   SizeGrip.cpp    —— 右下角缩放把手
//   MainActions.cpp —— 注册给控制台的能力
//   MainText.cpp    —— 寄语加载（外部 txt / 内置资源）
//   About.cpp       —— 关于框和版本信息
//
// 依赖的功能模块：
//   Agreement.*     —— 用户协议弹窗（启动四连链的最后一环）
//   Disclaimer.*    —— 免责声明 + 是否同意确认窗（启动四连链前两环）
//   History.*       —— 历史对话窗口
//   PinnedButton.*  —— 贴边自绘图标按钮（纯图标 + 悬停提示）
//   TextView.*      —— 逐句显示 资源\lines.txt
//   Theme.*         —— 配色、字体、背景
//   TimeDisplay.*   —— 左上角时间（优先联网）
//   Console.*       —— F12 文本控制台
//   GraphicalConsole.* —— 图形控制台（状态/下一句/设置/两个任务管理器入口）
//   Intro.*         —— 首次运行的使用说明卡
//   Settings.*      —— 设置对话框（外观/字号/透明度等）
//   BlueScreen.*    —— 自绘全屏蓝屏玩笑（不调用真蓝屏 API）
//   TaskmgrWatch.*  —— 任务管理器检测玩笑（嘲讽 / 计数 / 进蓝屏）
//   OwnTaskmgr.*    —— 自写任务管理器（真列进程 + 真结束，带搜索）
//   Minesweeper.*   —— 扫雷小游戏（三档难度 + 自定义）

#include "MainInternal.h"
#include "WindowsProject1.h"     // 里面包含 Resource.h
#include "MainWindow.h"
#include "Agreement.h"
#include "Disclaimer.h"
#include "Minesweeper.h"
#include "History.h"
#include "PinnedButton.h"
#include "Theme.h"
#include "TimeDisplay.h"
#include "Console.h"
#include "Config.h"         // SaveAccentColor（accent 命令）
#include "Settings.h"       // 设置对话框
#include "GraphicalConsole.h" // 图形控制台
#include "Intro.h"
#include "BlueScreen.h"
#include "TaskmgrWatch.h"
#include "Config.h"

#include <string>

#define MAX_LOADSTRING 100

// 正文打字机：一帧出一个字。ID 5 不和时钟(2)、时间同步(3/4)、
// 任务管理器(0xB5D6)、蓝屏(0xB5Dx) 任何一个撞。
static constexpr UINT kTypeTimerId = 5;
static constexpr UINT kTypeTimerMs = 60;

// 96 DPI 下的最小窗口尺寸（这是整个窗口，含标题栏和边框）。
// 再小的话右下角图标按钮会挤到一起、正文也放不下。
static constexpr int kMinWindowWidth  = 640;
static constexpr int kMinWindowHeight = 440;

namespace MainInternal
{
    int uiDpi = 96;
    TextView textView;
    HWND hBtnSyncTime = nullptr;
    HWND hBtnNextLine = nullptr;
    HWND hMainWnd = nullptr;
    std::wstring sidebarText;
    std::wstring linesSource = L"内置资源";
    bool showCenterText = true;
    int  opacityPercent = 100;
}

// 只在本文件用的状态
static HINSTANCE hInst;                          // 当前实例
static WCHAR szTitle[MAX_LOADSTRING];            // 标题栏文本
static WCHAR szWindowClass[MAX_LOADSTRING];      // 主窗口类名
static HWND hBtnHistory;                         // “下一句”左边“历史对话”
static HWND hBtnTheme;                           // 主题切换（日间 / 夜间 / 液态玻璃）
static HWND hBtnSettings;                        // 右下角「设置」按钮
static HWND hBtnMinesweeper;                     // 右下角「扫雷」按钮

// 前向声明
static ATOM             MyRegisterClass(HINSTANCE hInstance);
static BOOL             InitInstance(HINSTANCE, int);
static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
static void             LimitMinWindowSize(HWND, MINMAXINFO*);

int RunApplication(HINSTANCE hInstance, int nCmdShow)
{
    // 单实例：多开会同时跑好几套任务管理器监视器、好几块全屏蓝屏，互相打架。
    // Local\ 命名空间只在当前登录会话内互斥，不会跨用户误伤。
    HANDLE hMutex = CreateMutexW(nullptr, TRUE,
                                 L"Local\\WindowsProject1_Gift_SingleInstance");
    if (hMutex != nullptr && GetLastError() == ERROR_ALREADY_EXISTS)
    {
        WCHAR szExistingClass[MAX_LOADSTRING] = L"";
        LoadStringW(hInstance, IDC_WINDOWSPROJECT1, szExistingClass, MAX_LOADSTRING);
        HWND hExisting = FindWindowW(szExistingClass, nullptr);
        if (hExisting != nullptr)
        {
            if (IsIconic(hExisting))
            {
                ShowWindow(hExisting, SW_RESTORE);
            }
            ShowWindow(hExisting, SW_SHOW);     // 蓝屏流程可能把主窗口藏起来了
            SetForegroundWindow(hExisting);     // 被前台锁挡住时，至少闪一下让人看见
            FlashWindow(hExisting, TRUE);
        }
        CloseHandle(hMutex);        // 真正持有 Mutex 的是最先启动的那个实例
        return 0;
    }
    // 这里故意不 CloseHandle：句柄是裸值，只要不关，进程活着就一直持有它，
    // 互斥才一直生效；进程退出时由系统自动回收，不会泄漏。
    // CreateMutexW 失败（返回 nullptr）时照常启动，只是没有互斥保护而已。

    // 先读用户配置（主题 / 蓝屏模式 / 检测次数），后面建窗口直接用上
    LoadConfig();

    // 取一次系统 DPI，后面最小尺寸、缩放把手、正文区域都按它换算
    HDC hScreenDc = GetDC(nullptr);
    MainInternal::uiDpi = GetDeviceCaps(hScreenDc, LOGPIXELSY);
    ReleaseDC(nullptr, hScreenDc);
    if (MainInternal::uiDpi <= 0)
    {
        MainInternal::uiDpi = 96;
    }

    // 初始化全局字符串
    LoadStringW(hInstance, IDS_APP_TITLE, szTitle, MAX_LOADSTRING);
    LoadStringW(hInstance, IDC_WINDOWSPROJECT1, szWindowClass, MAX_LOADSTRING);
    MyRegisterClass(hInstance);

    // 执行应用程序初始化
    if (!InitInstance(hInstance, nCmdShow))
    {
        return FALSE;
    }

    HACCEL hAccelTable = LoadAccelerators(hInstance, MAKEINTRESOURCE(IDC_WINDOWSPROJECT1));

    MSG msg;
    while (GetMessage(&msg, nullptr, 0, 0))
    {
        if (!TranslateAccelerator(MainInternal::hMainWnd, hAccelTable, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }

    return (int)msg.wParam;
}

//
//  函数: MyRegisterClass()
//
static ATOM MyRegisterClass(HINSTANCE hInstance)
{
    WNDCLASSEXW wcex = {};
    wcex.cbSize = sizeof(WNDCLASSEX);

    wcex.style          = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc    = WndProc;
    wcex.hInstance      = hInstance;
    wcex.hIcon          = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_WINDOWSPROJECT1));
    wcex.hCursor        = LoadCursor(nullptr, IDC_ARROW);
    wcex.hbrBackground  = (HBRUSH)(COLOR_WINDOW + 1);
    wcex.lpszMenuName   = nullptr;      // 不挂系统菜单：功能都在按钮上，深色下白菜单栏也不搭
    wcex.lpszClassName  = szWindowClass;
    wcex.hIconSm        = LoadIcon(wcex.hInstance, MAKEINTRESOURCE(IDI_SMALL));

    return RegisterClassExW(&wcex);
}

//
//  函数: InitInstance(HINSTANCE, int)
//
static BOOL InitInstance(HINSTANCE hInstance, int nCmdShow)
{
    using namespace MainInternal;

    hInst = hInstance;

    // WS_CLIPCHILDREN：父窗口重绘时跳过子窗口区域，否则整块 BitBlt 会把按钮盖掉
    HWND hWnd = CreateWindowW(szWindowClass, szTitle, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, 0, CW_USEDEFAULT, 0, nullptr, nullptr, hInstance, nullptr);
    if (!hWnd)
    {
        return FALSE;
    }
    hMainWnd = hWnd;   // 加速键统一发到这里；控制台改完设置也用它触发重画

    // 从系统菜单里删掉「关闭」：标题栏的 × 会变灰，Alt+F4 / 任务栏关闭也走这条命令
    HMENU hSysMenu = GetSystemMenu(hWnd, FALSE);
    if (hSysMenu != nullptr)
    {
        DeleteMenu(hSysMenu, SC_CLOSE, MF_BYCOMMAND);
        // 让非客户区重算一次，× 立刻显示为不可用
        SetWindowPos(hWnd, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }

    // 时间区正下方的手动校时按钮
    hBtnSyncTime = CreatePinnedButton(hWnd, hInstance, IDC_BTN_SYNC_TIME,
                                      IDS_BTN_SYNC_TIME, L"同步时间",
                                      ButtonCorner::BelowClock, ButtonLook::Secondary);

    // 右下角图标按钮并排：最右是主操作「下一句」，往左依次是历史/夜间/设置/扫雷
    // 按钮只画图标，功能名走 tooltip（见 PinnedButton.cpp）
    hBtnNextLine = CreatePinnedButton(hWnd, hInstance, IDC_BTN_NEXT_LINE,
                                      IDS_BTN_NEXT_LINE, L"下一句",
                                      ButtonCorner::BottomRight, ButtonLook::Primary, 0);
    hBtnHistory = CreatePinnedButton(hWnd, hInstance, IDC_BTN_HISTORY,
                                     IDS_BTN_HISTORY, L"历史对话",
                                     ButtonCorner::BottomRight, ButtonLook::Secondary, 1);
    hBtnTheme = CreatePinnedButton(hWnd, hInstance, IDC_BTN_THEME,
                                   IDS_BTN_THEME, L"夜间模式",
                                   ButtonCorner::BottomRight, ButtonLook::Secondary, 2);
    hBtnSettings = CreatePinnedButton(hWnd, hInstance, IDC_BTN_SETTINGS,
                                      IDS_BTN_SETTINGS, L"设置",
                                      ButtonCorner::BottomRight, ButtonLook::Secondary, 3);
    hBtnMinesweeper = CreatePinnedButton(hWnd, hInstance, IDC_BTN_MINESWEEPER,
                                         IDS_BTN_MINESWEEPER, L"扫雷",
                                         ButtonCorner::BottomRight, ButtonLook::Secondary, 4);

    // 寄语优先读配置里指定的外部 txt，读不到自动用编译进 exe 的那份
    LoadLinesIntoView(hInstance);
    SetPinnedButtonEnabled(hBtnNextLine, !textView.IsAtEnd());

    // 右侧自定义文字栏：从配置文件读，没配就不显示
    sidebarText = LoadSidebarText();

    ShowWindow(hWnd, nCmdShow);
    UpdateWindow(hWnd);

    // 恢复上次的不透明度（配置里读，越界已在 Config 里挡掉）
    opacityPercent = LoadOpacityConfig();
    if (opacityPercent < 100)
    {
        ApplyOpacity(hWnd);
    }

    RefreshThemeUi(hWnd);        // 应用当前主题（标题栏、按钮 tooltip、颜色）

    // 把控制台能调用的能力接进来（F12 打开的调试窗口）
    ConfigureMainActions(hWnd);

    // 联网校时放后台线程：启动立刻一次、10 秒后补一次、之后每小时一次
    StartTimeSync(hWnd);

    SetTimer(hWnd, kTimeTimerId, kTimeTimerMs, nullptr);   // 时钟每秒重画

    // 启动四连弹窗链：①免责声明（强看 5 秒）→ ②是否同意确认（强看 3 秒）
    // → ③用户协议（强看 3 秒，不同意走原有玩笑逻辑）→ ④主界面。
    // 前两环不同意都直接 ExitProcess，同意才继续。
    if (!ShowDisclaimerDialog(hInstance, hWnd))
    {
        return 0;   // 兜底：不同意时内部已 ExitProcess，正常不会走到
    }
    if (!ShowAgreeConfirmDialog(hInstance, hWnd))
    {
        return 0;
    }
    ShowAgreementDialog(hInstance, hWnd);

    // 说明卡只在第一次启动、且此刻没有蓝屏演出时弹。
    // 协议窗点 × 会拉起全屏置顶蓝屏，那种情况下弹说明卡会被盖住，
    // 而它又是模态窗口，看着像卡死 —— 这次先跳过，不写标记，下次启动再弹。
    if (!LoadIntroSeen() && !IsBlueScreenActive())
    {
        ShowIntroDialog(hInstance, hWnd);
        SaveIntroSeen();
    }

    // 打字机等所有模态弹窗关掉、主界面真正露出来才开始：
    // 否则协议窗开着的那几秒里，正文会在背后悄悄打完，用户看不到效果。
    if (textView.IsTyping())
    {
        SetTimer(hWnd, kTypeTimerId, kTypeTimerMs, nullptr);
    }

    // 任务管理器检测：打开超过阈值就进蓝屏流程
    StartTaskmgrWatch(hInstance, hWnd);
    return TRUE;
}

//
//  LimitMinWindowSize：处理 WM_GETMINMAXINFO，限制窗口能被拖到的最小尺寸
//
static void LimitMinWindowSize(HWND hWnd, MINMAXINFO* info)
{
    UNREFERENCED_PARAMETER(hWnd);
    if (info == nullptr)
    {
        return;
    }

    // ptMinTrackSize 是用户拖动边框时能缩到的最小尺寸
    info->ptMinTrackSize.x = MulDiv(kMinWindowWidth,  MainInternal::uiDpi, 96);
    info->ptMinTrackSize.y = MulDiv(kMinWindowHeight, MainInternal::uiDpi, 96);
}

//
//  RefreshThemeUi：主题切换后把能看到的都刷新一遍
//
// 注意：DwmSetWindowAttribute 必须在窗口所属的 UI 线程里调用。
// 跨线程调用时 DWM 会同步回调窗口线程，两边互等就会让窗口「未响应」，
// 强杀进程后 DWM 合成层还可能留下窗口残影。
// 所以这里不直接调，也不开线程，只 PostMessage 让消息循环空闲时自己执行。
void MainInternal::RefreshThemeUi(HWND hWnd)
{
    // 主题按钮的 tooltip 显示「点击后的下一档」（三档循环：日间→夜间→液态玻璃→日间）
    switch (GetThemeMode())
    {
    case ThemeMode::Light: SetPinnedButtonText(hBtnTheme, L"夜间模式"); break;
    case ThemeMode::Dark:  SetPinnedButtonText(hBtnTheme, L"液态玻璃"); break;
    default:               SetPinnedButtonText(hBtnTheme, L"日间模式"); break;
    }

    // 纯 GDI 重画：失效矩形 + 交给消息循环绘制，不做同步强制重绘，
    // 避免在按钮的 SendMessage 调用栈里嵌套 WM_PAINT
    InvalidateRect(hWnd, nullptr, FALSE);

    HWND buttons[] = { hBtnNextLine, hBtnHistory, hBtnTheme, hBtnSettings, hBtnMinesweeper, hBtnSyncTime };
    for (HWND button : buttons)
    {
        if (button != nullptr)
        {
            InvalidateRect(button, nullptr, FALSE);
        }
    }

    // DWM 属性设置回到 UI 线程，但延后到点击处理结束之后，不占点击路径
    PostMessageW(hWnd, WM_APP_APPLY_DWM_THEME, 0, 0);
}

//
//  ApplyOpacity：分层窗口的 LWA_ALPHA 会让整个主窗口（含所有子按钮）一起透明
//
void MainInternal::ApplyOpacity(HWND hWnd)
{
    // WS_EX_LAYERED 只需挂一次，之后改 alpha 就够了
    const LONG_PTR exStyle = GetWindowLongPtrW(hWnd, GWL_EXSTYLE);
    if ((exStyle & WS_EX_LAYERED) == 0)
    {
        SetWindowLongPtrW(hWnd, GWL_EXSTYLE, exStyle | WS_EX_LAYERED);
        SetWindowPos(hWnd, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }

    const BYTE alpha = static_cast<BYTE>(MulDiv(opacityPercent, 255, 100));
    SetLayeredWindowAttributes(hWnd, 0, alpha, LWA_ALPHA);
}

//
//  函数: WndProc(HWND, UINT, WPARAM, LPARAM)
//
// 液态玻璃：鼠标（客户区/标题栏）移动时更新高光位置并重画。
// 拖动窗口期间跳过——拖动时 DWM 用缓存位图移动窗口，此时重绘会让客户区内容错位。
static bool g_windowMoving = false;
static void UpdateGlassCursor(HWND hWnd, int screenX, int screenY)
{
    if (!IsGlassMode() || g_windowMoving) return;
    POINT pt = { screenX, screenY };
    SetGlassCursor(pt);
    InvalidateRect(hWnd, nullptr, FALSE);
}

static LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    using namespace MainInternal;

    switch (message)
    {
    case WM_COMMAND:
        {
            const int wmId = LOWORD(wParam);
            switch (wmId)
            {
            case IDC_BTN_NEXT_LINE:
                if (textView.ShowNextLine())
                {
                    // 新的一句从第一个字重新打；定时器可能已经停了，重新装一次
                    SetTimer(hWnd, kTypeTimerId, kTypeTimerMs, nullptr);
                }
                SetPinnedButtonEnabled(hBtnNextLine, !textView.IsAtEnd());
                {
                    // 换句只重画正文区，时间区和按钮不受影响
                    RECT rcText = TextArea(hWnd);
                    InvalidateRect(hWnd, &rcText, FALSE);
                }
                break;
            case IDC_BTN_SYNC_TIME:
                // 点一下立刻手动校准；按钮临时变「同步中…」，校时结束自动恢复
                SetPinnedButtonText(hBtnSyncTime, L"同步中…");
                SyncTimeNow(hWnd);
                break;
            case IDC_BTN_THEME:
                ToggleThemeMode();
                SaveThemeConfig();
                RefreshThemeUi(hWnd);
                break;
            case IDC_BTN_HISTORY:
                ShowHistoryDialog(hInst, hWnd, textView.GetSeenLines());
                break;
            case IDC_BTN_SETTINGS:
                // 模态框不在按钮点击的调用栈里直接弹，投回消息循环
                PostMessageW(hWnd, WM_APP_SHOW_SETTINGS, 0, 0);
                break;
            case IDC_BTN_MINESWEEPER:
                // 扫雷：非模态游戏窗口，可直接弹
                ShowMinesweeper(hInst, hWnd);
                break;
            case IDM_CONSOLE:
                // F12（加速键表里登记的）切换控制台显示 / 隐藏
                ToggleConsoleWindow(hInst, hWnd);
                break;
            case IDM_ABOUT:
                // 菜单没了，但加速键表里的 Alt+/ 还能打开关于框
                ShowAboutDialog(hInst, hWnd);
                break;
            default:
                return DefWindowProc(hWnd, message, wParam, lParam);
            }
        }
        break;

    // 不提供任何常规关闭方式。
    // WM_SYSCOMMAND 里的 SC_CLOSE 覆盖：标题栏 ×、Alt+F4、系统菜单「关闭」、任务栏关闭。
    // 其它系统命令（最小化/最大化/移动/缩放）必须照样交给默认处理，否则窗口会失灵。
    case WM_SYSCOMMAND:
        if ((wParam & 0xFFF0) == SC_CLOSE)
        {
            return 0;
        }
        return DefWindowProc(hWnd, message, wParam, lParam);

    case WM_CLOSE:
        return 0;       // 兜底：外部直接发 WM_CLOSE 也不放行

    case WM_NCHITTEST:
        {
            // 先让系统做默认判断；只有落在客户区里、且命中右下角把手时才接管
            LRESULT hit = DefWindowProc(hWnd, message, wParam, lParam);
            if (hit == HTCLIENT)
            {
                // lParam 是屏幕坐标，转成 short 才能正确处理多显示器上的负坐标
                const int x = (int)(short)LOWORD(lParam);
                const int y = (int)(short)HIWORD(lParam);
                if (MainInternal::HitTest(hWnd, x, y))
                {
                    return HTBOTTOMRIGHT;   // 系统原生拖拽缩放，光标自动变成斜向双箭头
                }
            }
            return hit;
        }

    case WM_GETMINMAXINFO:
        LimitMinWindowSize(hWnd, reinterpret_cast<MINMAXINFO*>(lParam));
        return 0;

    case WM_SIZE:
        LayoutPinnedButton(hWnd, hBtnSyncTime, ButtonCorner::BelowClock);
        LayoutPinnedButton(hWnd, hBtnNextLine, ButtonCorner::BottomRight, 0);
        LayoutPinnedButton(hWnd, hBtnHistory, ButtonCorner::BottomRight, 1);
        LayoutPinnedButton(hWnd, hBtnTheme, ButtonCorner::BottomRight, 2);
        LayoutPinnedButton(hWnd, hBtnSettings, ButtonCorner::BottomRight, 3);
        LayoutPinnedButton(hWnd, hBtnMinesweeper, ButtonCorner::BottomRight, 4);
        break;

    case WM_TIMER:
        if (TaskmgrWatchTimer(wParam))
        {
            return 0;
        }
        if (wParam == kTypeTimerId)
        {
            const bool stillTyping = textView.TickTypewriter();
            // 只让正文区失效：时间、按钮、右侧文字栏都不跟着重画。
            // center 命令把正文藏起来时连这一步也省掉，别空转重绘。
            if (showCenterText)
            {
                RECT rcText = TextArea(hWnd);
                InvalidateRect(hWnd, &rcText, FALSE);
            }
            if (!stillTyping)
            {
                KillTimer(hWnd, kTypeTimerId);      // 打完就停表，别一直空转
            }
            return 0;
        }
        if (wParam == kTimeTimerId)
        {
            InvalidateTime(hWnd);          // 只刷时间那一小块
        }
        break;

    case WM_APP_TIME_READY:
        InvalidateTime(hWnd);                            // 刷新时间来源标注
        SetPinnedButtonText(hBtnSyncTime, L"同步时间");  // 手动同步后恢复 tooltip 文字
        AppendConsoleLog(std::wstring(L"时间同步完成 · ") + GetTimeSourceLabel());
        return 0;

    case WM_APP_APPLY_DWM_THEME:
        // 在窗口所属线程里调用 DWM，避免跨线程互等造成假死
        ApplyWindowTheme(hWnd);
        return 0;

    case WM_APP_FORCE_EXIT:
        // 直接销毁窗口，不经过 WM_CLOSE / SC_CLOSE，绕开「禁止关闭」的拦截。
        // WM_DESTROY 会做 StopTimeSync / KillTimer / PostQuitMessage，之后进程正常结束。
        DestroyWindow(hWnd);
        return 0;

    case WM_APP_SET_OPACITY:
        // 透明度调节也投回 UI 线程，避免分层窗口样式在嵌套调用栈里被改动
        opacityPercent = static_cast<int>(wParam);
        ApplyOpacity(hWnd);
        SaveOpacityConfig(opacityPercent);
        return 0;

    case WM_APP_SHOW_INTRO:
        // 控制台 intro 命令：在主窗口的消息循环里弹，不在输入框过程里嵌套
        ShowIntroDialog(hInst, hWnd);
        return 0;

    case WM_APP_RELOAD_LINES:
        // 控制台 lines 命令：改完外部 txt 立刻重读，不用重启、更不用重新编译
        LoadLinesIntoView(hInst);
        SetPinnedButtonEnabled(hBtnNextLine, !textView.IsAtEnd());
        if (textView.IsTyping())
        {
            SetTimer(hWnd, kTypeTimerId, kTypeTimerMs, nullptr);
        }
        else
        {
            KillTimer(hWnd, kTypeTimerId);
        }
        InvalidateRect(hWnd, nullptr, FALSE);
        return 0;

    case WM_APP_SET_ACCENT:
        // 控制台 accent 命令：改主按钮强调色，wParam = COLORREF（0 = 恢复默认）
        {
            const COLORREF color = static_cast<COLORREF>(wParam);
            SetAccentColor(color);
            if (color == 0)
            {
                SaveAccentColor(L"");       // 恢复默认
            }
            else
            {
                WCHAR hex[8] = {};
                wsprintfW(hex, L"%02X%02X%02X",
                          GetRValue(color), GetGValue(color), GetBValue(color));
                SaveAccentColor(hex);       // 形如 3B82F6
            }
            RefreshThemeUi(hWnd);
        }
        return 0;

    case WM_APP_NEXT_LINE:
        // 图形控制台「下一句」：和点按钮走同一段逻辑
        if (textView.ShowNextLine())
        {
            SetTimer(hWnd, kTypeTimerId, kTypeTimerMs, nullptr);
        }
        SetPinnedButtonEnabled(hBtnNextLine, !textView.IsAtEnd());
        {
            RECT rcText = TextArea(hWnd);
            InvalidateRect(hWnd, &rcText, FALSE);
        }
        return 0;

    case WM_APP_SHOW_HISTORY:
        // 图形控制台「历史对话」：在主窗口消息循环里弹，避免嵌套模态
        ShowHistoryDialog(hInst, hWnd, textView.GetSeenLines());
        return 0;

    case WM_APP_SHOW_GCONSOLE:
        // gconsole 命令：在主窗口消息循环里弹图形控制台
        ShowGraphicalConsole(hInst, hWnd);
        return 0;

    case WM_APP_SHOW_SETTINGS:
        // 设置按钮：在主窗口消息循环里弹设置框，不在按钮过程里嵌套模态循环
        ShowSettingsDialog(hInst, hWnd);
        return 0;

    case WM_APP_SHOW_ABOUT:
        // 控制台 about 命令：在主窗口消息循环里弹关于框
        ShowAboutDialog(hInst, hWnd);
        return 0;

    case WM_MOUSEMOVE:
        // 液态玻璃：客户区鼠标移动，转屏幕坐标更新高光
        if (IsGlassMode())
        {
            POINT pt = { LOWORD(lParam), HIWORD(lParam) };
            ClientToScreen(hWnd, &pt);
            UpdateGlassCursor(hWnd, pt.x, pt.y);
        }
        return 0;

    case WM_NCMOUSEMOVE:
        // 标题栏/边框（非客户区）鼠标移动：lParam 本身就是屏幕坐标，
        // 拖动窗口时鼠标在标题栏，走的是这条消息，高光也要跟着走。
        // 仍交给 DefWindowProc 处理非客户区 hover/命中。
        if (IsGlassMode())
        {
            UpdateGlassCursor(hWnd, (int)(short)LOWORD(lParam),
                                     (int)(short)HIWORD(lParam));
        }
        return DefWindowProc(hWnd, message, wParam, lParam);

    case WM_ENTERSIZEMOVE:
        // 开始拖动/缩放：暂停玻璃重绘，避免 DWM 缓存位图和客户区重绘错位
        g_windowMoving = true;
        return 0;

    case WM_EXITSIZEMOVE:
        // 拖动结束：恢复重绘，整窗重画一次修正内容位置
        g_windowMoving = false;
        if (IsGlassMode()) InvalidateRect(hWnd, nullptr, FALSE);
        return 0;

    case WM_ERASEBKGND:
        return 1;       // 背景都在 WM_PAINT 里整块画，先擦一遍只会闪

    case WM_PAINT:
        MainInternal::Paint(hWnd);
        break;

    case WM_DESTROY:
        StopTimeSync(hWnd);
        KillTimer(hWnd, kTimeTimerId);
        KillTimer(hWnd, kTypeTimerId);
        PostQuitMessage(0);
        break;

    default:
        return DefWindowProc(hWnd, message, wParam, lParam);
    }
    return 0;
}

