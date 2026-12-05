#include "framework.h"
#include <atomic>
#include <cstdio>
#include <winhttp.h>
#include "Theme.h"
#include "TimeDisplay.h"

// WinHTTP 库不会自动链接
#pragma comment(lib, "winhttp.lib")

namespace
{
    // 状态：0 = 本地时间，1 = 正在联网校准，2 = 已用上网络时间
    // state 最后写入、最先读取（seq_cst），保证读到 2 时两个基准值一定已经写好
    std::atomic<int> g_state{ 0 };
    std::atomic<unsigned long long> g_baseUtc100ns{ 0 };  // FILETIME 单位：100ns
    std::atomic<unsigned long long> g_baseTick{ 0 };
    std::atomic<bool> g_queryRunning{ false };             // 同一时刻只允许一个校时线程
    std::atomic<bool> g_shuttingDown{ false };             // 窗口销毁后不再发起请求 / 投递消息

    constexpr DWORD kNetTimeoutMs = 1000;    // 每个站点各阶段最多等 1 秒

    // 网络时间显示偏移：比标准时间快 1.8 秒（加在基准上）。
    // 100ns 单位：1 秒 = 10,000,000，1.8 秒 = 18,000,000。
    // 只作用于网络校时基准；本地时间路径不受影响。
    constexpr unsigned long long kNetworkOffset100ns = 18000000ULL;

    // 向一个站点发 HEAD 请求，从响应头 Date 取服务器时间（WinHTTP 直接解析成 UTC SYSTEMTIME）
    bool TryQueryHost(const wchar_t* host, SYSTEMTIME& utc)
    {
        HINTERNET hSession = WinHttpOpen(L"WindowsProject1/1.0",
            WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (hSession == nullptr)
        {
            return false;
        }

        WinHttpSetTimeouts(hSession, kNetTimeoutMs, kNetTimeoutMs,
                           kNetTimeoutMs, kNetTimeoutMs);

        HINTERNET hConnect = WinHttpConnect(hSession, host, INTERNET_DEFAULT_HTTP_PORT, 0);
        if (hConnect == nullptr)
        {
            WinHttpCloseHandle(hSession);
            return false;
        }

        HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"HEAD", L"/", nullptr,
            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0);
        if (hRequest == nullptr)
        {
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            return false;
        }

        bool ok = false;
        if (WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                               WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(hRequest, nullptr))
        {
            DWORD size = sizeof(utc);
            ok = WinHttpQueryHeaders(hRequest,
                     WINHTTP_QUERY_DATE | WINHTTP_QUERY_FLAG_SYSTEMTIME,
                     WINHTTP_HEADER_NAME_BY_INDEX,
                     &utc, &size, WINHTTP_NO_HEADER_INDEX) != FALSE;
        }

        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return ok;
    }

    // 后台线程：只调用 Win32 API，不碰界面，也不依赖 CRT 的线程初始化
    DWORD WINAPI QueryTimeThread(LPVOID param)
    {
        HWND hWnd = reinterpret_cast<HWND>(param);
        const int previous = g_state.load();     // 之前是否已经校准过
        // 微软官方时间服务器放第一位：实测对 HTTP HEAD 会返回 Date 头，
        // 现有取头逻辑直接可用。baidu / qq 留作兜底，避免它临时不通就没了网络时间。
        const wchar_t* hosts[] = { L"time.windows.com", L"www.baidu.com", L"www.qq.com" };
        bool gotNetworkTime = false;

        for (const wchar_t* host : hosts)
        {
            SYSTEMTIME utc = {};
            if (!TryQueryHost(host, utc))
            {
                continue;
            }

            FILETIME ft = {};
            if (!SystemTimeToFileTime(&utc, &ft))
            {
                continue;
            }

            ULARGE_INTEGER u = {};
            u.LowPart = ft.dwLowDateTime;
            u.HighPart = ft.dwHighDateTime;

            // 加上 1.8 秒作为显示偏移，让显示比标准时间快 1.8 秒
            g_baseUtc100ns.store(u.QuadPart + kNetworkOffset100ns);
            g_baseTick.store(GetTickCount64());
            g_state.store(2);              // 最后发布状态
            gotNetworkTime = true;
            break;
        }

        if (!gotNetworkTime)
        {
            // 之前校准过就继续用旧基准，别因为一次断网就跳回本地时间
            g_state.store(previous == 2 ? 2 : 0);
        }

        g_queryRunning.store(false);       // 放行下一次定时同步

        // 窗口可能已经被关掉，或程序正在退出：先确认再投递
        if (!g_shuttingDown.load() && IsWindow(hWnd))
        {
            PostMessageW(hWnd, WM_APP_TIME_READY, 0, 0);
        }
        return 0;
    }

    SYSTEMTIME CurrentDisplayTime()
    {
        if (g_state.load() != 2)
        {
            SYSTEMTIME local = {};
            GetLocalTime(&local);
            return local;
        }

        // 网络时间 + 本机经过的毫秒，不依赖系统时钟是否被改过
        const unsigned long long elapsedMs = GetTickCount64() - g_baseTick.load();

        ULARGE_INTEGER u = {};
        u.QuadPart = g_baseUtc100ns.load() + elapsedMs * 10000ULL;

        FILETIME ft = {};
        ft.dwLowDateTime = u.LowPart;
        ft.dwHighDateTime = u.HighPart;

        SYSTEMTIME utc = {};
        if (!FileTimeToSystemTime(&ft, &utc))
        {
            SYSTEMTIME local = {};
            GetLocalTime(&local);
            return local;
        }

        SYSTEMTIME local = {};
        if (!SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local))
        {
            return utc;
        }
        return local;
    }

    const wchar_t* SourceLabel()
    {
        switch (g_state.load())
        {
        case 1:  return L"校准中…";
        case 2:  return L"网络时间";
        default: return L"本地时间";
        }
    }
}

// 发起一次后台校时。可以重复调用；上一次还没结束就直接跳过这次。
static void StartTimeQuery(HWND hWnd)
{
    if (g_shuttingDown.load())
    {
        return;                    // 窗口已经在销毁，别再起线程
    }

    bool expected = false;
    if (!g_queryRunning.compare_exchange_strong(expected, true))
    {
        return;                    // 已有一个校时线程在跑
    }

    // 只有还没有网络时间时才显示「校准中…」；周期重查时不闪
    const int current = g_state.load();
    if (current == 0)
    {
        g_state.store(1);
    }

    HANDLE hThread = CreateThread(nullptr, 0, QueryTimeThread,
                                  reinterpret_cast<LPVOID>(hWnd), 0, nullptr);
    if (hThread != nullptr)
    {
        CloseHandle(hThread);      // 不等它，句柄立即释放
    }
    else
    {
        g_queryRunning.store(false);
        if (current == 0)
        {
            g_state.store(0);      // 线程都没建起来，直接用本地时间
        }
    }
}

// 定时器回调：10 秒那次只补一次（到点先把自己撤掉），1 小时那次周期触发。
static void CALLBACK SyncTimerProc(HWND hWnd, UINT, UINT_PTR idEvent, DWORD)
{
    if (idEvent == kSync10sTimerId)
    {
        KillTimer(hWnd, kSync10sTimerId);
    }
    StartTimeQuery(hWnd);
}

void StartTimeSync(HWND hWnd)
{
    StartTimeQuery(hWnd);          // 启动时立刻查一次，窗口不用等

    SetTimer(hWnd, kSync10sTimerId,  kResyncAfterStartMs, SyncTimerProc);
    SetTimer(hWnd, kSyncHourTimerId, kSyncIntervalMs,     SyncTimerProc);
}

void StopTimeSync(HWND hWnd)
{
    g_shuttingDown.store(true);     // 后台线程结束后别再往已销毁的窗口投递消息
    KillTimer(hWnd, kSync10sTimerId);
    KillTimer(hWnd, kSyncHourTimerId);
}

void SyncTimeNow(HWND hWnd)
{
    StartTimeQuery(hWnd);          // 手动点按钮：立刻再查一次网络时间
}

const wchar_t* GetTimeSourceLabel()
{
    return SourceLabel();
}

void DrawTime(HDC hdc, const RECT& rcClient)
{
    const SYSTEMTIME now = CurrentDisplayTime();

    static const wchar_t* weekdays[] =
    {
        L"周日", L"周一", L"周二", L"周三", L"周四", L"周五", L"周六"
    };
    const wchar_t* weekday = (now.wDayOfWeek < 7) ? weekdays[now.wDayOfWeek] : L"";

    WCHAR szClock[32] = {};
    WCHAR szDetail[96] = {};
    (void)swprintf_s(szClock, L"%02u:%02u:%02u",
               (unsigned)now.wHour, (unsigned)now.wMinute, (unsigned)now.wSecond);
    (void)swprintf_s(szDetail, L"%04u-%02u-%02u  %s   %s",
               (unsigned)now.wYear, (unsigned)now.wMonth, (unsigned)now.wDay,
               weekday, SourceLabel());

    const int dpi = GetDeviceCaps(hdc, LOGPIXELSY);
    const int scale = dpi > 0 ? dpi : 96;
    const int pad = MulDiv(16, scale, 96);
    const int line1 = MulDiv(28, scale, 96);
    const int line2 = MulDiv(20, scale, 96);

    RECT rc = rcClient;
    rc.left += pad;
    rc.right = rc.left + MulDiv(300, scale, 96);
    rc.top += pad;
    rc.bottom = rc.top + line1;

    HGDIOBJ hOldFont = SelectObject(hdc, DisplayFont());
    const int oldBkMode = SetBkMode(hdc, TRANSPARENT);
    const COLORREF oldTextColor = SetTextColor(hdc, ColorText());

    DrawTextW(hdc, szClock, -1, &rc, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(hdc, UiFont());
    SetTextColor(hdc, ColorTextMuted());
    rc.top += line1;
    rc.bottom = rc.top + line2;
    DrawTextW(hdc, szDetail, -1, &rc, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

    SetTextColor(hdc, oldTextColor);
    SetBkMode(hdc, oldBkMode);
    SelectObject(hdc, hOldFont);
}
