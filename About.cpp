#include "MainInternal.h"
#include "WindowsProject1.h"    // IDD_ABOUTBOX / IDC_ABOUT_INFO
#include "Theme.h"
#include "Config.h"

#include <string>
#include <vector>
#include <winver.h>      // GetFileVersionInfo / VerQueryValue（读 exe 自身的版本资源）

#pragma comment(lib, "version.lib")

// 「关于」框：版本、构建日期、配置文件路径。
// 版本号只写在 .rc 的 VS_VERSION_INFO 里，这里从 exe 自身读出来，
// 不会出现源码和资源两处写死、对不上的情况。

namespace
{
    std::wstring GetAppVersionText()
    {
        WCHAR szExe[MAX_PATH] = L"";
        GetModuleFileNameW(nullptr, szExe, MAX_PATH);

        DWORD dummy = 0;
        const DWORD size = GetFileVersionInfoSizeW(szExe, &dummy);
        if (size == 0)
        {
            return L"（未嵌入版本资源）";
        }

        std::vector<BYTE> buffer(size);
        if (!GetFileVersionInfoW(szExe, 0, size, buffer.data()))
        {
            return L"（版本资源读取失败）";
        }

        VS_FIXEDFILEINFO* fixed = nullptr;
        UINT length = 0;
        if (!VerQueryValueW(buffer.data(), L"\\",
                            reinterpret_cast<LPVOID*>(&fixed), &length) ||
            fixed == nullptr || length < sizeof(VS_FIXEDFILEINFO))
        {
            return L"（无版本信息）";
        }

        WCHAR szVersion[64] = L"";
        wsprintfW(szVersion, L"%u.%u.%u.%u",
                  HIWORD(fixed->dwFileVersionMS), LOWORD(fixed->dwFileVersionMS),
                  HIWORD(fixed->dwFileVersionLS), LOWORD(fixed->dwFileVersionLS));
        return szVersion;
    }

    std::wstring GetBuildDateText()
    {
        // __DATE__ 是编译器内置的窄字符串，形如 "Nov  8 2026"，每次编译自动更新
        WCHAR wide[32] = L"";
        MultiByteToWideChar(CP_ACP, 0, __DATE__, -1, wide, _countof(wide));
        return wide;
    }

    INT_PTR CALLBACK AboutProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER(lParam);
        switch (message)
        {
        case WM_INITDIALOG:
            {
                ApplyWindowTheme(hDlg);

                std::wstring info = L"版本    : " + GetAppVersionText();
                info += L"\r\n构建日期: ";
                info += GetBuildDateText();
                info += L"\r\n配置文件: ";
                info += ConfigFilePath();

                // 正文行内标记的用法，和源码里的解析规则保持一致。
                // 标记本身不显示，只作用于写在后面的那一段文字。
                info += L"\r\n\r\n【正文标记用法】（写在 lines.txt 或外部 txt 的句子里）\r\n";
                info += L"  <<color=red>>红字<<color=>>恢复默认\r\n";
                info += L"  颜色名: red green blue yellow orange purple pink cyan gray black white gold\r\n";
                info += L"  <<color=#FF5733>>十六进制颜色\r\n";
                info += L"  <<size=28>>大字<<size=>>恢复默认字号\r\n";
                info += L"  <<reset>>颜色和字号一起恢复默认\r\n";
                info += L"  不认识的标记原样显示；改完输 lines reload 生效\r\n";

                info += L"\r\n【控制台】\r\n";
                info += L"  F12 开关；Tab 补全；↑↓ 历史；输入 /? 看详细用法\r\n";
                info += L"  敏感命令需带访问密钥；输 key 看密钥用法\r\n";

                SetDlgItemTextW(hDlg, IDC_ABOUT_INFO, info.c_str());
                SendDlgItemMessageW(hDlg, IDC_ABOUT_INFO, EM_SETSEL, 0, 0);
                return (INT_PTR)TRUE;
            }

        case WM_CTLCOLORDLG:
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT:
            SetBkColor(reinterpret_cast<HDC>(wParam), ColorSurface());
            SetTextColor(reinterpret_cast<HDC>(wParam), ColorText());
            return reinterpret_cast<INT_PTR>(GetSurfaceBrush());

        case WM_COMMAND:
            if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)
            {
                EndDialog(hDlg, LOWORD(wParam));
                return (INT_PTR)TRUE;
            }
            break;
        }
        return (INT_PTR)FALSE;
    }
}

void MainInternal::ShowAboutDialog(HINSTANCE hInstance, HWND hOwner)
{
    DialogBox(hInstance, MAKEINTRESOURCE(IDD_ABOUTBOX), hOwner, AboutProc);
}
