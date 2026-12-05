#include "framework.h"
#include "Config.h"
#include "Theme.h"
#include "BlueScreen.h"
#include "TaskmgrWatch.h"
#include "AccessKey.h"

#include <shlobj.h>
#include <cstdio>       // swscanf_s（解析强调色十六进制）
#include <string>

#pragma comment(lib, "shell32.lib")   // SHGetFolderPathW

// 配置文件落在 %APPDATA%\WindowsProject1\config.ini。
// 读不到 / 值越界就用默认，绝不因为配置坏了让程序起不来。

namespace
{
    wchar_t g_iniPath[MAX_PATH] = L"";

    const wchar_t* IniPath()
    {
        if (g_iniPath[0] != L'\0')
        {
            return g_iniPath;
        }

        wchar_t appData[MAX_PATH] = L"";
        if (FAILED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr,
                                    SHGFP_TYPE_CURRENT, appData)))
        {
            return nullptr;     // 连 APPDATA 都拿不到，这次就不读不写
        }

        std::wstring dir = std::wstring(appData) + L"\\WindowsProject1";
        CreateDirectoryW(dir.c_str(), nullptr);   // 已存在就失败，无所谓
        lstrcpynW(g_iniPath, (dir + L"\\config.ini").c_str(), MAX_PATH);
        return g_iniPath;
    }

    void WriteInt(const wchar_t* section, const wchar_t* key, int value)
    {
        const wchar_t* path = IniPath();
        if (path == nullptr)
        {
            return;
        }
        wchar_t szValue[16] = L"";
        wsprintfW(szValue, L"%d", value);
        WritePrivateProfileStringW(section, key, szValue, path);
    }

    void WriteString(const wchar_t* section, const wchar_t* key, const wchar_t* value)
    {
        const wchar_t* path = IniPath();
        if (path != nullptr)
        {
            WritePrivateProfileStringW(section, key, value, path);
        }
    }

    int ReadInt(const wchar_t* section, const wchar_t* key, int fallback, int minVal, int maxVal)
    {
        const wchar_t* path = IniPath();
        if (path == nullptr)
        {
            return fallback;
        }
        const int value = GetPrivateProfileIntW(section, key, fallback, path);
        return (value < minVal || value > maxVal) ? fallback : value;
    }
}

void LoadConfig()
{
    const wchar_t* path = IniPath();
    if (path == nullptr)
    {
        return;
    }

    // [ui] theme：0=日间 1=夜间 2=液态玻璃
    const int themeVal = ReadInt(L"ui", L"theme", 0, 0, 2);
    SetThemeMode(themeVal == 2 ? ThemeMode::Glass
                 : (themeVal == 1 ? ThemeMode::Dark : ThemeMode::Light));

    // [ui] accentColor：主按钮强调色，空/无效 = 默认蓝
    SetAccentColor(ParseAccentHex(LoadAccentColor()));

    // [bsod] mode：按名字读，认不出的就用默认 stop
    wchar_t szMode[16] = L"";
    GetPrivateProfileStringW(L"bsod", L"mode", L"stop", szMode, _countof(szMode), path);
    if (lstrcmpiW(szMode, L"lock") == 0)      SetBlueScreenMode(BlueScreenMode::Lock);
    else if (lstrcmpiW(szMode, L"xp") == 0)   SetBlueScreenMode(BlueScreenMode::Xp);
    else if (lstrcmpiW(szMode, L"exit") == 0) SetBlueScreenMode(BlueScreenMode::Exit);
    else if (lstrcmpiW(szMode, L"launch") == 0) SetBlueScreenMode(BlueScreenMode::Launch);
    else                                    SetBlueScreenMode(BlueScreenMode::Stop);

    // [taskmgr] maxOpens
    SetTaskmgrMaxOpens(ReadInt(L"taskmgr", L"maxOpens", 3, 1, 99));
}
int LoadOpacityConfig()
{
    return ReadInt(L"ui", L"opacity", 100, 10, 100);
}

bool LoadIntroSeen()
{
    return ReadInt(L"ui", L"seenIntro", 0, 0, 1) == 1;
}

void SaveIntroSeen()
{
    WriteInt(L"ui", L"seenIntro", 1);
}

void SaveThemeConfig()
{
    // 0=日间 1=夜间 2=液态玻璃
    const ThemeMode mode = GetThemeMode();
    WriteInt(L"ui", L"theme",
             mode == ThemeMode::Glass ? 2 : (mode == ThemeMode::Dark ? 1 : 0));
}

COLORREF ParseAccentHex(const std::wstring& text)
{
    std::wstring s = text;
    if (!s.empty() && s[0] == L'#') s.erase(s.begin());
    if (s.size() != 6) return 0;
    for (wchar_t ch : s)
    {
        const bool hex = (ch >= L'0' && ch <= L'9')
                      || (ch >= L'a' && ch <= L'f')
                      || (ch >= L'A' && ch <= L'F');
        if (!hex) return 0;
    }
    int r = 0, g = 0, b = 0;
    if (swscanf_s(s.c_str(), L"%02x%02x%02x", &r, &g, &b) != 3) return 0;
    return RGB(r, g, b);
}

std::wstring LoadAccentColor()
{
    const wchar_t* path = IniPath();
    if (path == nullptr) return L"";
    wchar_t buf[32] = L"";
    GetPrivateProfileStringW(L"ui", L"accentColor", L"", buf, _countof(buf), path);
    std::wstring value(buf);
    // 只接受合法的 6 位十六进制；无效就当没配
    return ParseAccentHex(value) == 0 ? std::wstring() : value;
}

void SaveAccentColor(const std::wstring& hex)
{
    WriteString(L"ui", L"accentColor", hex.empty() ? nullptr : hex.c_str());
}

void SaveOpacityConfig(int percent)
{
    WriteInt(L"ui", L"opacity", percent);
}

void SaveBsodConfig()
{
    WriteString(L"bsod", L"mode", BlueScreenModeName());
}

std::wstring LoadLaunchPath()
{
    const wchar_t* path = IniPath();
    if (path == nullptr) return L"";
    wchar_t buf[MAX_PATH] = L"";
    GetPrivateProfileStringW(L"bsod", L"launch", L"", buf, _countof(buf), path);
    return buf;
}

void SaveLaunchPath(const std::wstring& path)
{
    WriteString(L"bsod", L"launch", path.empty() ? nullptr : path.c_str());
}

void SaveTaskmgrConfig()
{
    WriteInt(L"taskmgr", L"maxOpens", GetTaskmgrMaxOpens());
}

// INI 的值只能写一行，多行文本把换行编码成 \n 两个字符存进去，读时还原。
std::wstring LoadSidebarText()
{
    const wchar_t* path = IniPath();
    if (path == nullptr)
    {
        return L"";
    }

    wchar_t buf[2048] = L"";
    GetPrivateProfileStringW(L"text", L"sidebar", L"", buf, _countof(buf), path);

    std::wstring text;
    for (const wchar_t* p = buf; *p != L'\0'; ++p)
    {
        if (p[0] == L'\\' && p[1] == L'n')
        {
            text += L'\n';
            ++p;
        }
        else
        {
            text += *p;
        }
    }
    return text;
}

void SaveSidebarText(const std::wstring& text)
{
    std::wstring encoded;    for (wchar_t ch : text)
    {
        if (ch == L'\r')
        {
            continue;               // \r\n 和单独的 \r 都统一成 \n
        }
        if (ch == L'\n')
        {
            encoded += L"\\n";
        }
        else
        {
            encoded += ch;
        }
    }
    WriteString(L"text", L"sidebar", encoded.c_str());
}

// 中间正文默认字号：6~96，越界/没配都用 18（和 Theme 的默认一致）
int LoadTextSizeConfig()
{
    return ReadInt(L"text", L"textSize", 18, 6, 96);
}

void SaveTextSizeConfig(int pointSize)
{
    WriteInt(L"text", L"textSize", pointSize);
}

// 外部寄语 txt 的路径只存字符串，不在这里判断文件是否存在 ——
// 存在与否由主窗口加载时决定，读不到自动回退内置资源。
std::wstring LoadLinesPath()
{
    const wchar_t* path = IniPath();
    if (path == nullptr)
    {
        return L"";
    }

    wchar_t buf[1024] = L"";
    GetPrivateProfileStringW(L"text", L"linesPath", L"", buf, _countof(buf), path);
    return std::wstring(buf);
}

void SaveLinesPath(const std::wstring& value)
{
    WriteString(L"text", L"linesPath", value.c_str());
}

std::wstring LoadAutoStartMethod()
{
    const wchar_t* path = IniPath();
    if (path == nullptr)
    {
        return L"task";
    }
    wchar_t buf[32] = L"";
    GetPrivateProfileStringW(L"ui", L"autoStartMethod", L"task",
                             buf, _countof(buf), path);
    // 认不出的值一律按默认的计划任务处理
    return (lstrcmpiW(buf, L"reg") == 0) ? std::wstring(L"reg") : std::wstring(L"task");
}

void SaveAutoStartMethod(const std::wstring& method)
{
    WriteString(L"ui", L"autoStartMethod", method.c_str());
}

std::wstring ConfigFilePath()
{
    const wchar_t* path = IniPath();
    return path != nullptr ? std::wstring(path) : L"（拿不到 APPDATA 路径）";
}

// 打印当前内存里生效的值，不是文件里写了什么 —— 没写过的项显示默认值，
// 这样用户看到的就是程序实际在用的配置。opacity 例外：它存在主窗口那边，
// 这里读文件（文件没写就是默认 100，和主窗口启动时取的一样）。
std::wstring ConfigDump()
{
    std::wstring text = L"路径: " + ConfigFilePath() + L"\r\n";
    text += L"[ui]\r\n";
    text += L"  theme    = ";
    {
        const ThemeMode mode = GetThemeMode();
        text += mode == ThemeMode::Glass ? L"2（液态玻璃）"
              : (mode == ThemeMode::Dark ? L"1（夜间）" : L"0（日间）");
    }
    text += L"\r\n  opacity  = " + std::to_wstring(LoadOpacityConfig()) + L"\r\n";
    text += L"  seenIntro= ";
    text += LoadIntroSeen() ? L"1（说明卡已看过）" : L"0（下次启动会弹说明卡）";
    text += L"\r\n  autoStartMethod = " + LoadAutoStartMethod() + L"\r\n";
    const std::wstring accent = LoadAccentColor();
    text += L"  accentColor = ";
    text += accent.empty() ? L"（默认蓝）" : (L"#" + accent);
    text += L"\r\n";
    // 密钥只显示是否被改过，绝不回显明文；配置里存的也是哈希
    text += L"  accessKey   = ";
    text += IsAccessKeyCustomized() ? L"（已自定义，仅存哈希）" : L"（默认）";
    text += L"\r\n";
    text += L"[bsod]\r\n";
    text += L"  mode     = " + std::wstring(BlueScreenModeName()) + L"\r\n";
    const std::wstring launch = LoadLaunchPath();
    text += L"  launch   = " + (launch.empty() ? L"（未配置）" : launch) + L"\r\n";
    text += L"[taskmgr]\r\n";
    text += L"  maxOpens = " + std::to_wstring(GetTaskmgrMaxOpens());

    // [text] sidebar：换行显示成 \n，和文件里存的形式一致
    text += L"\r\n[text]\r\n";
    text += L"  textSize = " + std::to_wstring(LoadTextSizeConfig()) + L"（正文默认字号）\r\n";
    const std::wstring linesPath = LoadLinesPath();
    text += L"  linesPath= " + (linesPath.empty() ? std::wstring(L"（空，用内置资源）") : linesPath) + L"\r\n";
    std::wstring shown;
    for (wchar_t ch : LoadSidebarText())
    {
        if (ch == L'\n')      shown += L"\\n";
        else if (ch != L'\r') shown += ch;
    }
    text += L"  sidebar  = " + (shown.empty() ? L"（空，不显示）" : shown);
    return text;
}