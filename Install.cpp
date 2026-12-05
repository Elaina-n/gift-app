#include "framework.h"
#include "Install.h"
#include "AutoStart.h"

namespace
{
    const wchar_t* const kDirName = L"GiftForYou";
    const wchar_t* const kExeName = L"gift.exe";

    std::wstring LocalAppDataDir()
    {
        // 不用 CSIDL_LOCALAPPDATA：那个常量要 _WIN32_IE 版本宏才在 shlobj.h 里
        // 定义，本工程没设，会报 C2065。LOCALAPPDATA 是 Vista 起就有的标准
        // 环境变量，直接读最省事，也不依赖 shell32 / 版本宏。
        wchar_t path[MAX_PATH] = L"";
        const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", path, MAX_PATH);
        if (length == 0 || length >= MAX_PATH)
        {
            return L"";     // install 命令会给出「拿不到路径」的明确提示
        }
        return std::wstring(path) + L"\\" + kDirName;
    }
}

std::wstring InstallDirPath()
{
    return LocalAppDataDir();
}

std::wstring InstalledExePath()
{
    const std::wstring dir = InstallDirPath();
    if (dir.empty())
    {
        return L"";
    }
    return dir + L"\\" + kExeName;
}

bool IsLocallyInstalled()
{
    const std::wstring path = InstalledExePath();
    if (path.empty())
    {
        return false;
    }
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

std::wstring InstallToLocal()
{
    const std::wstring dir = InstallDirPath();
    const std::wstring target = InstalledExePath();
    if (dir.empty() || target.empty())
    {
        return L"安装失败：拿不到 %LOCALAPPDATA% 路径";
    }

    WCHAR current[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, current, MAX_PATH);

    // 源就是目标（程序本身已经从固定位置启动）：跳过复制，只补自启
    bool copied = true;
    if (lstrcmpiW(current, target.c_str()) != 0)
    {
        CreateDirectoryW(dir.c_str(), nullptr);   // 已存在就失败，无所谓
        copied = CopyFileW(current, target.c_str(), FALSE) != FALSE;
    }
    if (!copied)
    {
        return L"复制失败：" + std::wstring(current) + L" → " + target +
               L"\r\n（目标文件可能正在运行）";
    }

    // 副本就位后再写启动项：AutoStart 会自动优先指向这个固定副本
    if (!SetAutoStart(true))
    {
        return L"副本已就位，但写启动项失败：" + target;
    }

    return L"已安装到 " + target +
           L"\r\n开机自启已开启（" + AutoStartMethodName() +
           L"，名称 GiftForYou，指向固定副本）";
}

std::wstring UninstallLocal()
{
    // 先撤自启：就算副本一时删不掉，也不会再开机自己跑起来
    const bool regOk = SetAutoStart(false);
    std::wstring text = regOk
        ? L"开机自启已关闭"
        : L"删除启动项失败（也可能本来就没启用）";

    const std::wstring target = InstalledExePath();
    if (target.empty() || !IsLocallyInstalled())
    {
        return text + L"\r\n没有找到本地副本，无需删除";
    }

    if (DeleteFileW(target.c_str()))
    {
        text += L"\r\n本地副本已删除：" + target;
        // 目录非空（比如里面还有别的文件）就留着，不硬删
        RemoveDirectoryW(InstallDirPath().c_str());
    }
    else
    {
        text += L"\r\n副本删不掉（很可能你正从这个副本运行本程序）：" + target +
                L"\r\n请改从原来的 exe 启动后再输一次 uninstall，或手动删掉这个文件。";
    }
    return text;
}
