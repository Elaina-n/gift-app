#include "framework.h"
#include "AutoStart.h"
#include "Install.h"
#include "Config.h"

#include <string>
#include <vector>

namespace
{
    const wchar_t* const kRunKey =
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    const wchar_t* const kValueName = L"GiftForYou";
    const wchar_t* const kTaskName = L"GiftForYou";

    AutoStartMethod g_method = AutoStartMethod::Task;   // 默认计划任务
    bool g_methodLoaded = false;

    // 做过本地安装就指向固定副本，否则指向当前 exe；返回值带首尾引号
    std::wstring ExeCommand()
    {
        const std::wstring installed = InstalledExePath();
        if (!installed.empty() && IsLocallyInstalled())
        {
            return L"\"" + installed + L"\"";
        }

        WCHAR path[MAX_PATH] = L"";
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        return L"\"" + std::wstring(path) + L"\"";
    }

    // schtasks.exe 的 /TR 值需要自带一层引号，路径里的引号要转义成 \"
    std::wstring EscapeQuotes(const std::wstring& text)
    {
        std::wstring out;
        for (wchar_t ch : text)
        {
            if (ch == L'"')
            {
                out += L'\\';
            }
            out += ch;
        }
        return out;
    }

    // 静默跑一次 schtasks.exe（不弹控制台窗口），带回退出码
    bool RunSchTasks(const std::wstring& args, DWORD& exitCode)
    {
        std::wstring cmd = L"schtasks.exe " + args;
        std::vector<wchar_t> buffer(cmd.begin(), cmd.end());
        buffer.push_back(L'\0');

        STARTUPINFOW si = {};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi = {};
        if (!CreateProcessW(nullptr, buffer.data(), nullptr, nullptr, FALSE,
                            CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        {
            return false;
        }

        CloseHandle(pi.hThread);
        WaitForSingleObject(pi.hProcess, 10000);   // 最多等 10 秒
        const BOOL ok = GetExitCodeProcess(pi.hProcess, &exitCode);
        CloseHandle(pi.hProcess);
        return ok != FALSE;
    }

    // ---- 计划任务方式 ----
    bool IsTaskPresent()
    {
        DWORD code = 0;
        const std::wstring args = L"/Query /TN \"" + std::wstring(kTaskName) + L"\"";
        return RunSchTasks(args, code) && code == 0;
    }

    bool CreateTask()
    {
        // /SC ONLOGON 当前用户登录时运行；/RL LIMITED 明确不提权；/F 覆盖同名任务
        const std::wstring args =
            L"/Create /TN \"" + std::wstring(kTaskName) +
            L"\" /TR \"" + EscapeQuotes(ExeCommand()) +
            L"\" /SC ONLOGON /RL LIMITED /F";
        DWORD code = 0;
        return RunSchTasks(args, code) && code == 0;
    }

    bool DeleteTask()
    {
        DWORD code = 0;
        const std::wstring args =
            L"/Delete /TN \"" + std::wstring(kTaskName) + L"\" /F";
        if (!RunSchTasks(args, code) || code != 0)
        {
            // 删除命令没成功（也可能这台机器压根没有 schtasks.exe）：
            // 再确认一次任务是否真的还在，别误报失败
            return !IsTaskPresent();
        }
        return true;
    }

    // ---- 注册表 Run 项方式 ----
    bool IsRunValuePresent()
    {
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE, &hKey)
            != ERROR_SUCCESS)
        {
            return false;
        }
        DWORD type = 0;
        DWORD size = 0;
        const LSTATUS status = RegQueryValueExW(hKey, kValueName, nullptr,
                                                &type, nullptr, &size);
        RegCloseKey(hKey);
        return status == ERROR_SUCCESS && size > 0;
    }

    bool WriteRunValue()
    {
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &hKey)
            != ERROR_SUCCESS)
        {
            return false;
        }
        const std::wstring command = ExeCommand();
        const bool ok = RegSetValueExW(hKey, kValueName, 0, REG_SZ,
                            reinterpret_cast<const BYTE*>(command.c_str()),
                            static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)))
                        == ERROR_SUCCESS;
        RegCloseKey(hKey);
        return ok;
    }

    bool DeleteRunValue()
    {
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &hKey)
            != ERROR_SUCCESS)
        {
            return false;
        }
        const LSTATUS status = RegDeleteValueW(hKey, kValueName);
        RegCloseKey(hKey);
        return status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND;
    }
}

const wchar_t* AutoStartValueName()
{
    return kValueName;
}

AutoStartMethod GetAutoStartMethod()
{
    if (!g_methodLoaded)
    {
        g_method = (LoadAutoStartMethod() == L"reg")
            ? AutoStartMethod::Registry : AutoStartMethod::Task;
        g_methodLoaded = true;
    }
    return g_method;
}

void SetAutoStartMethod(AutoStartMethod method)
{
    g_method = method;
    g_methodLoaded = true;
    SaveAutoStartMethod(method == AutoStartMethod::Registry ? L"reg" : L"task");
}

const wchar_t* AutoStartMethodName()
{
    return GetAutoStartMethod() == AutoStartMethod::Task
        ? L"计划任务" : L"注册表 Run 项";
}

const wchar_t* AutoStartMethodId()
{
    return GetAutoStartMethod() == AutoStartMethod::Task ? L"task" : L"reg";
}

bool SetAutoStartMethodById(const wchar_t* id)
{
    if (id == nullptr)
    {
        return false;
    }
    if (lstrcmpiW(id, L"task") == 0)
    {
        SetAutoStartMethod(AutoStartMethod::Task);
        return true;
    }
    if (lstrcmpiW(id, L"reg") == 0)
    {
        SetAutoStartMethod(AutoStartMethod::Registry);
        return true;
    }
    return false;
}

bool IsAutoStartEnabled()
{
    // 两种方式都查：用户可能切换过方式，别把残留的那一种显示成「未启用」
    return IsRunValuePresent() || IsTaskPresent();
}

bool SetAutoStart(bool enable)
{
    if (!enable)
    {
        // 无条件清两种，不管当前选的是哪种 —— 保证任何时候都能完整撤销
        const bool clearedRun = DeleteRunValue();
        const bool clearedTask = DeleteTask();
        return clearedRun && clearedTask;
    }

    if (GetAutoStartMethod() == AutoStartMethod::Task)
    {
        if (CreateTask())
        {
            return true;
        }
        // 精简系统 / 组策略 / 命令行转义出问题时自动回退，
        // 不让自启静默失效（状态里仍能看到用的是哪种）
        return WriteRunValue();
    }
    return WriteRunValue();
}
