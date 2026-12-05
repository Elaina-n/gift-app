#include "MainInternal.h"
#include "WindowsProject1.h"    // 里面包含 Resource.h（IDR_TEXT_FILE）
#include "Config.h"
#include "ResourceText.h"

#include <string>

// 寄语文本的加载：
//   配置里给了外部 txt 路径就优先读它，读不到自动回退编译进 exe 的资源。
//   相对路径按 exe 所在目录解析 —— 程序的工作目录可能是任意位置，不能依赖。

namespace
{
    std::wstring ResolveLinesPath(const std::wstring& configured)
    {
        std::wstring path = configured;
        // 从资源管理器复制过来的路径常带引号
        while (!path.empty() && (path.front() == L'"' || path.front() == L'\''))
        {
            path.erase(path.begin());
        }
        while (!path.empty() && (path.back() == L'"' || path.back() == L'\''))
        {
            path.pop_back();
        }
        if (path.empty())
        {
            return L"";
        }

        const bool isAbsolute = (path.size() >= 2 && path[1] == L':')
                             || (path.size() >= 2 && path[0] == L'\\' && path[1] == L'\\')
                             || path[0] == L'\\' || path[0] == L'/';
        if (isAbsolute)
        {
            return path;
        }

        WCHAR szExe[MAX_PATH] = L"";
        GetModuleFileNameW(nullptr, szExe, MAX_PATH);
        std::wstring dir(szExe);
        const size_t slash = dir.find_last_of(L"\\/");
        if (slash != std::wstring::npos)
        {
            dir.erase(slash + 1);   // 保留末尾的斜杠
        }
        else
        {
            dir.clear();
        }
        return dir + path;
    }
}

bool MainInternal::LoadLinesIntoView(HINSTANCE hInstance)
{
    const std::wstring configured = LoadLinesPath();
    std::wstring text;
    if (configured.empty())
    {
        linesSource = L"内置资源（config.ini 未配置 linesPath）";
    }
    else
    {
        const std::wstring fullPath = ResolveLinesPath(configured);
        if (LoadFileText(fullPath.c_str(), text) && !text.empty())
        {
            linesSource = L"外部文件: " + fullPath;
        }
        else
        {
            linesSource = L"内置资源（外部文件读不到: " + fullPath + L"）";
        }
    }

    if (text.empty())
    {
        text.clear();
        LoadResourceText(hInstance, IDR_TEXT_FILE, text);   // 兜底：编译进 exe 的那份
    }
    // 正文默认字号从配置注入；句子里的 <<size=N>> 会局部覆盖它。
    // 放在这里让「lines reload」改完配置也能立即生效，不用重启程序。
    textView.SetBaseSizePt(LoadTextSizeConfig());
    return textView.LoadText(text);
}
