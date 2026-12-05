#include "BsdInternal.h"
#include "Config.h"         // LoadLaunchPath（launch 模式要启动的程序）
#include <shellapi.h>       // ShellExecuteW

// 蓝屏玩笑的窗口过程和对外 API。整个界面就是一个全屏 WS_POPUP：
// 类背景刷负责那块蓝，正文在 WM_PAINT 里按阶段分派给 BsdPaint 的四套排版。
//
// 故意做成非阻塞 —— 创建完立即返回，让上层协议弹窗顺势关掉（以“自动同意”收场），
// 蓝屏自己漂在最上面。这样避免在模态对话框里再套一层模态消息循环。
//
// 键盘和鼠标都不让关它：进度跑到 100% 后自动再问一次“同不同意”，
// 收场只走那一个问题窗；选不同意就按控制台的 bsod 模式定住或结束本程序。
//
// 仿真是照着真蓝屏的节奏做的：进度快速涨到 91%，卡住约 7 秒（真蓝屏那种
// 「快 → 卡很久 → 突然到底」），左下角还有一块装饰用的二维码。
//
// 模块划分：
//   BsdInternal.h —— 共享状态和常量
//   BsdFonts.cpp  —— 五套字体
//   BsdPaint.cpp  —— 四套排版（玩笑 / Win10 / 经典 STOP / 重启）
//   BsdAsk.cpp    —— 「同不同意」那一问和流程推进
//   BsdState.cpp  —— 藏光标 / 藏主窗口 / 右下角隐藏出口

namespace Bsd
{
    HWND   hBsd = nullptr;
    HFONT  hSadFont = nullptr;
    HFONT  hBigFont = nullptr;
    HFONT  hBodyFont = nullptr;
    HFONT  hInfoFont = nullptr;
    HFONT  hMonoFont = nullptr;
    HBRUSH hBlue = nullptr;
    int    percent = 0;
    int    stallTicks = 0;
    bool   finished = false;
    bool   takeover = false;
    bool   rebooting = false;
    int    rebootFrame = 0;
    bool   cursorHidden = false;
    HWND   hHiddenMain = nullptr;
    bool   mainHidden = false;
    RECT   rcPercent = {};
    bool   hasPercentRect = false;
    BlueScreenMode mode = BlueScreenMode::Stop;
    int    secretClicks = 0;
    DWORD  lastSecretTick = 0;

    // 四套排版按阶段分派：重启那一幕 > 结局态（按模式选版）> 玩笑版
    void Paint(HWND hWnd)
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);

        RECT rc;
        GetClientRect(hWnd, &rc);

        EnsureFonts(hWnd);
        const int dpi = Dpi(hWnd);

        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(255, 255, 255));

        if (rebooting)
        {
            PaintReboot(hdc, rc, dpi);
        }
        else if (takeover && mode == BlueScreenMode::Xp)
        {
            PaintClassic(hdc, rc, dpi);
        }
        else if (takeover && mode != BlueScreenMode::Lock)
        {
            // 始终不同意 → 换成真 Win10 那张；lock 模式则继续停在玩笑版上
            PaintWin10(hdc, rc, dpi);
        }
        else
        {
            PaintJoke(hdc, rc, dpi);
        }

        EndPaint(hWnd, &ps);
    }

    LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
    {
        switch (message)
        {
        case WM_PAINT:
            Paint(hWnd);
            return 0;

        // 点这块蓝屏不激活它：焦点一直留在主窗口，关掉后不会出现焦点丢了的情况
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;

        // 键盘一律无视（消息吞掉，不转给 DefWindowProc，免得它替我们做默认处理）
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
        case WM_CHAR:
            return 0;

        // 鼠标也一律无视，只有右下角那块隐藏区域连点够次数才收
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDBLCLK:
        case WM_MBUTTONDBLCLK:
            if (SecretClick(hWnd, lParam))
            {
                // 已经演到结局态的话，先补一幕「重新启动」再收，整套才像走完了一遍
                if (takeover)
                {
                    StartReboot(hWnd);
                }
                else
                {
                    DestroyWindow(hWnd);
                }
            }
            return 0;

        case WM_CLOSE:
            // Alt+F4 之类的关闭也吞掉，键盘这条路不通
            return 0;

        case WM_TIMER:
            // 第 1 张定格到点 → 弹那一问（问完可能直接销毁窗口，之后别碰 hWnd）
            if (wParam == kPage1Timer)
            {
                KillTimer(hWnd, kPage1Timer);
                AskAgain(hWnd);
                return 0;
            }

            // 第 2 张定格到点 → 自动演重启
            if (wParam == kPage2Timer)
            {
                KillTimer(hWnd, kPage2Timer);
                StartReboot(hWnd);
                return 0;
            }

            if (wParam == kExitTimer)
            {
                KillTimer(hWnd, kExitTimer);

                // launch 模式：先启动配置的外部程序，再结束本进程。
                // 没配路径就什么都不启动，直接退出（和 exit 模式一样）。
                if (Bsd::mode == BlueScreenMode::Launch)
                {
                    const std::wstring launch = LoadLaunchPath();
                    if (!launch.empty())
                    {
                        ShellExecuteW(nullptr, L"open", launch.c_str(), nullptr, nullptr,
                                      SW_SHOWNORMAL);
                    }
                }

                ExitProcess(0);     // 只结束本程序；系统和其它程序都不碰
                return 0;
            }

            // 「重新启动」那一幕：数帧转圈，演完销毁窗口（还原光标和主窗口在 WM_DESTROY）
            if (wParam == kRebootTimer)
            {
                if (++rebootFrame >= kRebootFrames)
                {
                    KillTimer(hWnd, kRebootTimer);
                    DestroyWindow(hWnd);
                    return 0;
                }

                RECT rcScreen;
                GetClientRect(hWnd, &rcScreen);
                InvalidateRect(hWnd, &rcScreen, FALSE);     // 整屏由 PaintReboot 自己铺
                return 0;
            }

            if (wParam == kTimer && !finished)
            {
                // 还没到 91%：每跳涨 1~2，慢慢往上爬
                if (percent < kStallAtPercent)
                {
                    percent += 1 + static_cast<int>(GetTickCount() % 2);
                    if (percent > kStallAtPercent)
                    {
                        percent = kStallAtPercent;    // 别一步跨过 91%
                    }

                    if (hasPercentRect)
                    {
                        InvalidateRect(hWnd, &rcPercent, TRUE);
                    }
                    else
                    {
                        InvalidateRect(hWnd, nullptr, TRUE);
                    }
                    return 0;
                }

                // 91% 卡住：真蓝屏就是「快 → 卡很久 → 突然到底」，这里装那个卡很久。
                // 这几跳数字没变，不用重画。
                if (++stallTicks < kStallTicks)
                {
                    return 0;
                }
                stallTicks = 0;

                // 卡够时间，一口气冲到 100%
                percent = 100;
                finished = true;
                KillTimer(hWnd, kTimer);

                // 100% 亮一下，时间到自动往下走（弹那一问），全程不用人点
                InvalidateRect(hWnd, nullptr, TRUE);
                SetTimer(hWnd, kPage1Timer, kPage1HoldMs, nullptr);
            }
            return 0;

        case WM_DESTROY:
            KillTimer(hWnd, kTimer);
            KillTimer(hWnd, kExitTimer);
            KillTimer(hWnd, kRebootTimer);
            KillTimer(hWnd, kPage1Timer);
            KillTimer(hWnd, kPage2Timer);

            // 结局态被收掉（右下角连点五下）时，把光标和主窗口都还回去
            RestoreCursor();
            RestoreMainWindow();

            if (hBsd == hWnd)
            {
                hBsd = nullptr;
                takeover = false;
                rebooting = false;
                rebootFrame = 0;
                finished = false;
                percent = 0;
                stallTicks = 0;
                hasPercentRect = false;
                secretClicks = 0;
                hHiddenMain = nullptr;
            }
            return 0;
        }

        return DefWindowProcW(hWnd, message, wParam, lParam);
    }

    void RegisterClass(HINSTANCE hInstance)
    {
        static bool s_registered = false;
        if (s_registered)
        {
            return;
        }

        if (hBlue == nullptr)
        {
            hBlue = CreateSolidBrush(kBlue);
        }

        WNDCLASSEXW wc = { sizeof(WNDCLASSEXW) };
        wc.lpfnWndProc = WndProc;
        wc.hInstance = hInstance;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = hBlue;
        wc.lpszClassName = kClass;

        if (RegisterClassExW(&wc) != 0)
        {
            s_registered = true;
        }
    }
}

void ShowBlueScreenJoke(HINSTANCE hInstance, HWND hMainWindow)
{
    Bsd::RegisterClass(hInstance);

    // 记下主窗口：结局态要把它藏起来，收起蓝屏时再显示回来
    if (hMainWindow != nullptr)
    {
        Bsd::hHiddenMain = hMainWindow;
    }

    // 已经有一块蓝屏：顶到最前就够了，不叠第二块，也不重新从头跑进度
    if (Bsd::hBsd != nullptr && IsWindow(Bsd::hBsd))
    {
        SetWindowPos(Bsd::hBsd, HWND_TOPMOST, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        return;
    }

    // 盖满主显示器；WS_EX_TOOLWINDOW 是为了不在任务栏多出一个按钮
    const int cx = GetSystemMetrics(SM_CXSCREEN);
    const int cy = GetSystemMetrics(SM_CYSCREEN);

    HWND hWnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        Bsd::kClass, L"系统错误",
        WS_POPUP | WS_VISIBLE,
        0, 0, cx, cy,
        nullptr, nullptr, hInstance, nullptr);
    if (hWnd == nullptr)
    {
        return;
    }

    Bsd::hBsd = hWnd;
    Bsd::percent = 0;
    Bsd::stallTicks = 0;
    Bsd::finished = false;
    Bsd::takeover = false;
    Bsd::rebooting = false;
    Bsd::rebootFrame = 0;
    Bsd::hasPercentRect = false;
    Bsd::secretClicks = 0;

    Bsd::EnsureFonts(hWnd);
    SetTimer(hWnd, Bsd::kTimer, Bsd::kTimerMs, nullptr);

    // 故意不抢焦点：焦点留在主窗口，键盘消息到不了这块蓝屏，
    // 于是「按任意键」天然无效，F12 控制台那条路也不受影响。
    InvalidateRect(hWnd, nullptr, TRUE);
}

void ShowBlueScreenFinal(HINSTANCE hInstance, HWND hMainWindow)
{
    Bsd::RegisterClass(hInstance);

    if (hMainWindow != nullptr)
    {
        Bsd::hHiddenMain = hMainWindow;
    }

    // 已经有一块：不叠第二块。还在跑进度/那一问的话直接推进到结局态
    if (Bsd::hBsd != nullptr && IsWindow(Bsd::hBsd))
    {
        SetWindowPos(Bsd::hBsd, HWND_TOPMOST, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        if (!Bsd::takeover && !Bsd::rebooting)
        {
            KillTimer(Bsd::hBsd, Bsd::kTimer);
            KillTimer(Bsd::hBsd, Bsd::kPage1Timer);
            Bsd::percent = 100;
            Bsd::finished = true;
            Bsd::EnterTakeover(Bsd::hBsd);
        }
        return;
    }

    const int cx = GetSystemMetrics(SM_CXSCREEN);
    const int cy = GetSystemMetrics(SM_CYSCREEN);

    HWND hWnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        Bsd::kClass, L"系统错误",
        WS_POPUP | WS_VISIBLE,
        0, 0, cx, cy,
        nullptr, nullptr, hInstance, nullptr);
    if (hWnd == nullptr)
    {
        return;
    }

    Bsd::hBsd = hWnd;
    Bsd::percent = 100;
    Bsd::stallTicks = 0;
    Bsd::finished = true;
    Bsd::takeover = false;
    Bsd::rebooting = false;
    Bsd::rebootFrame = 0;
    Bsd::hasPercentRect = false;
    Bsd::secretClicks = 0;

    Bsd::EnsureFonts(hWnd);

    // 不跑进度、不问那一问，直接进第 2 张（藏光标和主窗口，之后自动演重启）
    Bsd::EnterTakeover(hWnd);
}

void SetBlueScreenMode(BlueScreenMode mode)
{
    Bsd::mode = mode;
}

BlueScreenMode GetBlueScreenMode()
{
    return Bsd::mode;
}

const wchar_t* BlueScreenModeName()
{
    switch (Bsd::mode)
    {
    case BlueScreenMode::Stop:
    default:                   return L"stop";
    case BlueScreenMode::Lock: return L"lock";
    case BlueScreenMode::Xp:   return L"xp";
    case BlueScreenMode::Exit: return L"exit";
    case BlueScreenMode::Launch: return L"launch";
    }
}

bool IsBlueScreenActive()
{
    return Bsd::hBsd != nullptr && IsWindow(Bsd::hBsd);
}