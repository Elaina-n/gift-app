#include "ConsoleInternal.h"
#include "GraphicalConsole.h"
#include <utility>

// F12 控制台窗口本体：创建、布局、深色配色、对外 API。
// 命令执行和输入技巧（Tab 补全 / ↑↓ 历史）在 ConsoleInput.cpp。

namespace ConsoleInternal
{
    HWND   hConsole = nullptr;
    HWND   hLog = nullptr;
    HWND   hInput = nullptr;
    ConsoleActions actions;
    std::vector<std::wstring> pendingLogs;
    bool g_authenticated = false;
    bool g_authPrompted = false;
}

namespace
{
    constexpr wchar_t kConsoleClass[] = L"WorkBuddyConsoleWndClass";
    constexpr int kInputHeightPx = 30;
    constexpr int kPadPx = 8;

    // 固定深色控制台风格，不跟着日间/夜间变
    const COLORREF kBg = RGB(0x12, 0x16, 0x1E);
    const COLORREF kFg = RGB(0xC8, 0xD3, 0xE0);

    HFONT g_hFont = nullptr;
    HBRUSH g_hBgBrush = nullptr;
}

namespace ConsoleInternal
{
    HBRUSH BgBrush()
    {
        if (g_hBgBrush == nullptr)
        {
            g_hBgBrush = CreateSolidBrush(kBg);
        }
        return g_hBgBrush;
    }

    HFONT MonoFont()
    {
        if (g_hFont == nullptr)
        {
            g_hFont = CreateFontW(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                  CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
            if (g_hFont == nullptr)
            {
                g_hFont = (HFONT)GetStockObject(SYSTEM_FIXED_FONT);
            }
        }
        return g_hFont;
    }

    void PrintAuthPrompt()
    {
        WriteLine(L"=== 控制台已锁定 ===");
        WriteLine(L"请输入访问密钥后回车解锁（密钥不回显、不进历史）");
        WriteLine(L"忘记密钥可重编译恢复默认，或看源码 AccessKey.cpp");
    }

    void LockConsole()
    {
        g_authenticated = false;
        g_authPrompted = false;
        if (hInput != nullptr && IsWindow(hInput))
        {
            SetWindowTextW(hInput, L"");
            // 密码模式：输入的字符显示成 *
            SendMessageW(hInput, EM_SETPASSWORDCHAR, (WPARAM)L'*', 0);
            InvalidateRect(hInput, nullptr, TRUE);
        }
    }

    void WriteLine(const std::wstring& line)
    {
        if (hLog == nullptr || !IsWindow(hLog))
        {
            pendingLogs.push_back(line);   // 窗口还没开，先攒着
            return;
        }

        const std::wstring text = line + L"\r\n";
        const int length = GetWindowTextLengthW(hLog);
        SendMessageW(hLog, EM_SETSEL, length, length);
        SendMessageW(hLog, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(text.c_str()));
        SendMessageW(hLog, EM_SCROLLCARET, 0, 0);
    }
}

namespace
{
    void LayoutControls(HWND hWnd)
    {
        if (ConsoleInternal::hLog == nullptr || ConsoleInternal::hInput == nullptr)
        {
            return;
        }

        RECT rc;
        GetClientRect(hWnd, &rc);

        HDC hdc = GetDC(hWnd);
        int dpi = GetDeviceCaps(hdc, LOGPIXELSY);
        ReleaseDC(hWnd, hdc);
        if (dpi <= 0) dpi = 96;

        const int pad = MulDiv(kPadPx, dpi, 96);
        const int inputH = MulDiv(kInputHeightPx, dpi, 96);
        const int width = rc.right - pad * 2;

        MoveWindow(ConsoleInternal::hLog, pad, pad, width, rc.bottom - inputH - pad * 3, TRUE);
        MoveWindow(ConsoleInternal::hInput, pad, rc.bottom - inputH - pad, width, inputH, TRUE);
    }

    LRESULT CALLBACK ConsoleProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
    {
        using namespace ConsoleInternal;

        switch (message)
        {
        case WM_CREATE:
            {
                HINSTANCE hInst = reinterpret_cast<CREATESTRUCTW*>(lParam)->hInstance;

                hLog = CreateWindowExW(0, L"EDIT", L"",
                    WS_CHILD | WS_VISIBLE | WS_VSCROLL |
                    ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                    0, 0, 0, 0, hWnd, (HMENU)(INT_PTR)1, hInst, nullptr);

                hInput = CreateWindowExW(0, L"EDIT", L"",
                    WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                    0, 0, 0, 0, hWnd, (HMENU)(INT_PTR)2, hInst, nullptr);

                if (hLog)   SendMessageW(hLog, WM_SETFONT, (WPARAM)MonoFont(), TRUE);
                if (hInput) SendMessageW(hInput, WM_SETFONT, (WPARAM)MonoFont(), TRUE);

                if (hInput != nullptr)
                {
                    SubclassInput(hInput);
                }

                LayoutControls(hWnd);

                // 打开即锁定：输入框设密码模式，先输对密钥才能用
                SendMessageW(hInput, EM_SETPASSWORDCHAR, (WPARAM)L'*', 0);
                PrintAuthPrompt();
                for (const std::wstring& line : pendingLogs)
                {
                    WriteLine(line);
                }
                pendingLogs.clear();
                SetFocus(hInput);
            }
            return 0;

        case WM_SIZE:
            LayoutControls(hWnd);
            return 0;

        case WM_SETFOCUS:
            if (hInput != nullptr) SetFocus(hInput);
            return 0;

        case WM_CTLCOLORDLG:
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT:
            {
                HDC hdc = reinterpret_cast<HDC>(wParam);
                SetBkColor(hdc, kBg);
                SetTextColor(hdc, kFg);
            }
            return reinterpret_cast<INT_PTR>(BgBrush());

        // 和主窗口一致：不提供常规关闭方式，只能 F12 或 hide 命令收起
        case WM_SYSCOMMAND:
            if ((wParam & 0xFFF0) == SC_CLOSE)
            {
                return 0;
            }
            return DefWindowProcW(hWnd, message, wParam, lParam);

        case WM_CLOSE:
            return 0;

        case WM_DESTROY:
            hConsole = nullptr;
            hLog = nullptr;
            hInput = nullptr;
            return 0;
        }
        return DefWindowProcW(hWnd, message, wParam, lParam);
    }

    bool EnsureClass(HINSTANCE hInstance)
    {
        static bool registered = false;
        if (registered) return true;

        WNDCLASSEXW wc = { sizeof(wc) };
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = ConsoleProc;
        wc.hInstance = hInstance;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = ConsoleInternal::BgBrush();
        wc.lpszClassName = kConsoleClass;

        registered = (RegisterClassExW(&wc) != 0);
        return registered;
    }
}

void ConfigureConsole(ConsoleActions actions)
{
    // 同一份能力转发给图形控制台（Graphical Console 命令用）
    ConfigureGraphicalConsole(actions);
    ConsoleInternal::actions = std::move(actions);
}

void ToggleConsoleWindow(HINSTANCE hInstance, HWND hParent)
{
    using namespace ConsoleInternal;

    if (hConsole != nullptr && IsWindow(hConsole))
    {
        if (IsWindowVisible(hConsole))
        {
            ShowWindow(hConsole, SW_HIDE);
            HideGraphicalConsole();     // 两个窗口联动隐藏
        }
        else
        {
            LockConsole();              // 每次重新打开都要求密码
            ShowWindow(hConsole, SW_SHOW);
            ShowGraphicalConsole(hInstance, hParent);  // 两个窗口一起弹出
            SetForegroundWindow(hConsole);
            if (hInput != nullptr) SetFocus(hInput);
        }
        return;
    }

    if (!EnsureClass(hInstance))
    {
        return;
    }

    HWND hWnd = CreateWindowExW(0, kConsoleClass, L"控制台",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 720, 420,
        hParent, nullptr, hInstance, nullptr);
    if (hWnd == nullptr)
    {
        return;
    }

    // 删掉系统菜单里的「关闭」，标题栏 × 会变灰
    HMENU hSysMenu = GetSystemMenu(hWnd, FALSE);
    if (hSysMenu != nullptr)
    {
        DeleteMenu(hSysMenu, SC_CLOSE, MF_BYCOMMAND);
        SetWindowPos(hWnd, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }

    hConsole = hWnd;
    ShowWindow(hWnd, SW_SHOW);
    UpdateWindow(hWnd);
    ShowGraphicalConsole(hInstance, hParent);   // F12 首次打开也一起弹图形控制台
}

void AppendConsoleLog(const std::wstring& line)
{
    ConsoleInternal::WriteLine(line);
}