#include "framework.h"
#include "TaskmgrWatch.h"
#include "TaskmgrInternal.h"
#include "BlueScreen.h"

#include <string>
#include <tlhelp32.h>   // CreateToolhelp32Snapshot / Process32FirstW / Process32NextW
#include <shellapi.h>   // ShellExecuteW（CreateProcess 失败时的兜底）

// 任务管理器检测玩笑（检测到后先结束掉进程，再走原有的计数/嘲讽/蓝屏流程）：
//   启动时先查一次，已经开着就直接进处理流程（算第 1 次）；
//   之后每 500ms 枚举一次进程，看 Taskmgr.exe 在不在；
//   「不存在 → 存在」算一次，计数 +1，弹一句嘲讽（文案和窗口在 TaskmgrTaunt.cpp）；
//   累计超过阈值就进蓝屏最后阶段（跳过进度和那一问，立刻第 2 张 +
//   藏光标主窗口，之后自动演重启），同时把计数清零，下一轮从 1 重新攒，
//   形成「攒够 → 蓝屏 → 归零 → 再攒」的循环。
//   本轮最后一次嘲讽弹完之后，还会再补一个只有「确定」的最后通牒窗。
// 检测到之后会先 KillTaskmgrProcesses() 把 Taskmgr.exe 结束掉，
// 再按上述流程计数/嘲讽/蓝屏。
// 定时器全程不撤：蓝屏正在演、或已经触发过蓝屏，也一直检查。

namespace TaskmgrInternal
{
    // 模块上下文：StartTaskmgrWatch 里填好，嘲讽窗也会用
    HINSTANCE hInst = nullptr;
    HWND      hMain = nullptr;
}

namespace
{
    const UINT_PTR kWatchTimer = 0xB5D6;
    const UINT     kWatchStepMs = 500;
    const int      kDefaultMaxOpens = 3;   // 默认第 4 次打开才触发蓝屏

    int    g_openCount = 0;
    int    g_maxOpens = kDefaultMaxOpens;
    bool   g_wasOpen = false;
    bool   g_triggered = false;     // 只给控制台 status / taskmgr 显示「曾经触发过」，不参与抑制

    // taskmgr open 是我们自己启动的，下一次「新出现」不计数。
    // 加个时限，万一启动失败或进程没起来，不会一直压着后面的正常检测。
    bool      g_ignoreNextOpen = false;
    ULONGLONG g_ignoreUntil = 0;

    // 任务管理器的主窗口类名（Win10/Win11 都是这个；标题随语言变，类名不变）
    const wchar_t* const kTaskmgrClass = L"TaskManagerWindow";

    // 每 500ms 拍一次进程快照，看 Taskmgr.exe 在不在。
    // 进程名比窗口类名可靠：Win11 的任务管理器不一定有 TaskManagerWindow 类。
    // 快照失败当作这一轮没查到，下一轮再试，不影响主窗口。
    bool IsTaskmgrProcessRunning()
    {
        HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (hSnap == INVALID_HANDLE_VALUE)
        {
            return false;
        }

        PROCESSENTRY32W entry = {};
        entry.dwSize = sizeof(entry);
        bool found = false;
        if (Process32FirstW(hSnap, &entry))
        {
            do
            {
                if (lstrcmpiW(entry.szExeFile, L"Taskmgr.exe") == 0)
                {
                    found = true;    // 找到就提前收工
                    break;
                }
            } while (Process32NextW(hSnap, &entry));
        }
        CloseHandle(hSnap);
        return found;
    }

    // 强制结束所有正在运行的 Taskmgr.exe 进程。
    // 快照失败就静默返回，不影响后续计数流程。
    void KillTaskmgrProcesses()
    {
        HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (hSnap == INVALID_HANDLE_VALUE)
        {
            return;
        }

        PROCESSENTRY32W entry = {};
        entry.dwSize = sizeof(entry);
        if (Process32FirstW(hSnap, &entry))
        {
            do
            {
                if (lstrcmpiW(entry.szExeFile, L"Taskmgr.exe") == 0)
                {
                    HANDLE hProc = OpenProcess(PROCESS_TERMINATE, FALSE, entry.th32ProcessID);
                    if (hProc)
                    {
                        TerminateProcess(hProc, 0);
                        CloseHandle(hProc);
                    }
                }
            } while (Process32NextW(hSnap, &entry));
        }
        CloseHandle(hSnap);
    }

    bool IsTaskmgrOpen()
    {
        // 主判据是进程是否存在；窗口类名只留作兜底（快照偶尔会失败）。
        // 窗口在则进程必然在，所以这层兜底不会造成误报。
        return IsTaskmgrProcessRunning()
            || FindWindowW(kTaskmgrClass, nullptr) != nullptr;
    }

    // 发现一次打开后的处理：先结束进程，再计数；没超阈值弹嘲讽，超了进蓝屏最后阶段。
    // 启动首查和定时器检测共用这条路径。
    void HandleOpen()
    {
        KillTaskmgrProcesses();     // 先把任务管理器结束掉

        ++g_openCount;
        if (g_openCount > g_maxOpens)
        {
            // 进蓝屏的同时把计数清零：下一轮从 1 开始重新攒，
            // 形成「攒够次数 → 蓝屏 → 归零 → 再攒」的循环。
            // 不清零的话，超过阈值之后每次任务管理器出现都会立刻又进蓝屏，
            // 中间的嘲讽阶段就永远回不来了。
            g_triggered = true;     // 只作状态显示：是否曾经触发过
            g_openCount = 0;        // 重新计数
            TaskmgrInternal::CloseTauntDialogs();
            ShowBlueScreenFinal(TaskmgrInternal::hInst, TaskmgrInternal::hMain);
        }
        else
        {
            TaskmgrInternal::ShowOpenTaunt(g_openCount, g_maxOpens);
            if (g_openCount == g_maxOpens)
            {
                // 本轮最后一次嘲讽之后，再补一个只有「确定」的最后通牒。
                // 下一次检测到任务管理器就轮到蓝屏了。
                TaskmgrInternal::ShowWarnDialog();
            }
        }
    }
}

void StartTaskmgrWatch(HINSTANCE hInstance, HWND hMainWnd)
{
    TaskmgrInternal::hInst = hInstance;
    TaskmgrInternal::hMain = hMainWnd;
    g_openCount = 0;
    g_triggered = false;
    g_ignoreNextOpen = false;

    // 启动后立即查一次：已经开着就直接进处理流程（算第 1 次），
    // 不再当成「基线」跳过 —— 开着任务管理器启动本程序就是往枪口上撞。
    g_wasOpen = IsTaskmgrOpen();
    if (g_wasOpen)
    {
        HandleOpen();
    }

    SetTimer(hMainWnd, kWatchTimer, kWatchStepMs, nullptr);
}

// 由主窗口 WndProc 的 WM_TIMER 转过来。返回 true 表示这条定时器消息已处理。
bool TaskmgrWatchTimer(WPARAM timerId)
{
    if (timerId != kWatchTimer || TaskmgrInternal::hMain == nullptr)
    {
        return false;
    }

    const bool present = IsTaskmgrOpen();
    if (present && !g_wasOpen)
    {
        if (g_ignoreNextOpen && GetTickCount64() <= g_ignoreUntil)
        {
            // 这次是我们用 taskmgr open 自己启动的，不算杂鱼又开了一次
            g_ignoreNextOpen = false;
        }
        else
        {
            // 每一次「进程消失后重新出现」都计数 +1 并走一遍处理：
            // 没到阈值弹嘲讽，到了就进蓝屏并把计数清零，下一轮重新攒。
            HandleOpen();
        }
    }
    // 进程一直还在：不重复计数。
    g_wasOpen = present;
    return true;
}

int GetTaskmgrMaxOpens()
{
    return g_maxOpens;
}

void SetTaskmgrMaxOpens(int count)
{
    g_maxOpens = count;
}

int GetTaskmgrOpenCount()
{
    return g_openCount;
}

bool IsTaskmgrTriggered()
{
    return g_triggered;
}

bool LaunchTaskManagerWithError(DWORD* err)
{
    if (err != nullptr) *err = 0;

    // 这一次是我们自己启动的，别让检测把它算成「杂鱼又开了一次」
    g_ignoreNextOpen = true;
    g_ignoreUntil = GetTickCount64() + 5000;

    WCHAR windir[MAX_PATH] = L"";
    if (GetWindowsDirectoryW(windir, _countof(windir)) == 0)
    {
        g_ignoreNextOpen = false;
        if (err != nullptr) *err = GetLastError();
        return false;
    }

    // 32 位构建在 64 位系统上会被重定向到 SysWOW64，那里没有 taskmgr.exe；
    // Sysnative 是给 32 位进程访问真正 System32 的别名。
    std::wstring exe = std::wstring(windir) + L"\\System32\\taskmgr.exe";
    BOOL isWow64 = FALSE;
    if (IsWow64Process(GetCurrentProcess(), &isWow64) && isWow64)
    {
        exe = std::wstring(windir) + L"\\Sysnative\\taskmgr.exe";
    }

    // CreateProcessW 的命令行参数必须是可写缓冲区，不能直接传 c_str()。
    WCHAR cmdLine[MAX_PATH] = L"";
    wcsncpy_s(cmdLine, _countof(cmdLine), exe.c_str(), _TRUNCATE);

    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    if (CreateProcessW(exe.c_str(), cmdLine, nullptr, nullptr, FALSE,
                       0, nullptr, nullptr, &si, &pi))
    {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return true;
    }

    const DWORD createErr = GetLastError();

    // 兜底：ShellExecute 走系统关联启动，能覆盖 CreateProcess 受策略限制的情况
    const INT_PTR ret = reinterpret_cast<INT_PTR>(
        ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
    if (ret > 32)
    {
        return true;
    }

    g_ignoreNextOpen = false;
    if (err != nullptr) *err = (ret <= 32 && ret > 0) ? static_cast<DWORD>(ret) : createErr;
    return false;
}

bool LaunchTaskManager()
{
    return LaunchTaskManagerWithError(nullptr);
}