#include "MainInternal.h"
#include "Console.h"
#include "Config.h"
#include "Theme.h"
#include "TimeDisplay.h"
#include "AutoStart.h"
#include "Install.h"
#include "Settings.h"

#include <string>

// 把主窗口能做的事情注册给控制台。
// 会改窗口状态、弹模态框或重启打字机的操作，一律 PostMessage 回主窗口的
// 消息循环执行；控制台输入框的过程里只负责发命令，避免嵌套调用和重入。
// 控制台窗口本体在 Console.cpp，命令解析在 ConsoleInput.cpp。

namespace MainInternal
{
    void ConfigureMainActions(HWND hWnd)
    {
        ConsoleActions actions;
        actions.status = []() -> std::wstring
        {
            std::wstring text = L"主题    : ";
            switch (GetThemeMode())
            {
            case ThemeMode::Glass: text += L"液态玻璃"; break;
            case ThemeMode::Dark:  text += L"夜间模式"; break;
            default:               text += L"日间模式"; break;
            }
            text += L"\r\n强调色  : ";
            text += HasCustomAccent() ? L"自定义（见 config）" : L"默认蓝";
            text += L"\r\n时间来源: ";
            text += GetTimeSourceLabel();
            text += L"\r\n不透明度: ";
            text += std::to_wstring(opacityPercent);
            text += L"%";
            text += L"\r\n寄语来源: ";
            text += linesSource;
            text += L"\r\n开机自启: ";
            text += IsAutoStartEnabled() ? L"已启用" : L"未启用";
            text += L"（方式: ";
            text += AutoStartMethodName();
            text += L"）";
            text += L"\r\n本地安装: ";
            text += IsLocallyInstalled() ? L"已安装（副本在 %LOCALAPPDATA%\\GiftForYou）" : L"未安装";
            text += L"\r\n主窗口  : 运行中（无常规关闭方式）";
            return text;
        };
        actions.toggleTheme = [hWnd]()
        {
            ToggleThemeMode();
            SaveThemeConfig();
            RefreshThemeUi(hWnd);
        };
        actions.syncTime = [hWnd]()
        {
            SyncTimeNow(hWnd);
        };
        actions.setOpacity = [](int percent)
        {
            // 投回主窗口消息循环执行，控制台这边只负责发命令
            if (hMainWnd != nullptr && IsWindow(hMainWnd))
            {
                PostMessageW(hMainWnd, WM_APP_SET_OPACITY,
                             static_cast<WPARAM>(percent), 0);
            }
        };
        actions.getOpacity = []() -> int
        {
            return opacityPercent;
        };
        actions.setAccent = [](COLORREF color)
        {
            // 改颜色和重绘都放到 UI 线程，避免在非 UI 线程动 GDI
            if (hMainWnd != nullptr && IsWindow(hMainWnd))
            {
                PostMessageW(hMainWnd, WM_APP_SET_ACCENT,
                             static_cast<WPARAM>(color), 0);
            }
        };
        actions.nextLine = []()
        {
            if (hMainWnd != nullptr && IsWindow(hMainWnd))
            {
                PostMessageW(hMainWnd, WM_APP_NEXT_LINE, 0, 0);
            }
        };
        actions.showHistory = []()
        {
            if (hMainWnd != nullptr && IsWindow(hMainWnd))
            {
                PostMessageW(hMainWnd, WM_APP_SHOW_HISTORY, 0, 0);
            }
        };
        actions.showGraphicalConsole = []()
        {
            if (hMainWnd != nullptr && IsWindow(hMainWnd))
            {
                PostMessageW(hMainWnd, WM_APP_SHOW_GCONSOLE, 0, 0);
            }
        };
        actions.forceExit = []()
        {
            // 命令是在控制台输入框的窗口过程里执行的，不要在调用栈里直接销毁主窗口。
            // 投回消息循环，由 WndProc 的 WM_APP_FORCE_EXIT 统一处理。
            if (hMainWnd != nullptr && IsWindow(hMainWnd))
            {
                PostMessageW(hMainWnd, WM_APP_FORCE_EXIT, 0, 0);
            }
            else
            {
                ExitProcess(0);
            }
        };
        actions.showIntro = []()
        {
            // 说明卡是模态窗口，同样不在输入框的窗口过程里直接弹
            if (hMainWnd != nullptr && IsWindow(hMainWnd))
            {
                PostMessageW(hMainWnd, WM_APP_SHOW_INTRO, 0, 0);
            }
        };
        actions.showAbout = []()
        {
            // 关于框同理，投回消息循环弹，避免嵌套模态循环
            if (hMainWnd != nullptr && IsWindow(hMainWnd))
            {
                PostMessageW(hMainWnd, WM_APP_SHOW_ABOUT, 0, 0);
            }
        };
        actions.reloadLines = []()
        {
            // 重载会换掉 TextView 内容并重启打字机，统一交回 UI 线程做
            if (hMainWnd != nullptr && IsWindow(hMainWnd))
            {
                PostMessageW(hMainWnd, WM_APP_RELOAD_LINES, 0, 0);
            }
        };
        ConfigureConsole(actions);

        // 设置对话框：点确定后把四个值交回主窗口，写配置 + 投回 UI 线程应用
        SettingsActions settings;
        settings.apply = [](const SettingsValues& v)
        {
            // 写配置（纯 ini 操作，不碰 GDI）
            if (v.accent == 0)
            {
                SaveAccentColor(L"");
            }
            else
            {
                WCHAR hex[8] = {};
                wsprintfW(hex, L"%02X%02X%02X",
                          GetRValue(v.accent), GetGValue(v.accent), GetBValue(v.accent));
                SaveAccentColor(hex);
            }
            SaveTextSizeConfig(v.textSize);
            SaveOpacityConfig(v.opacity);
            SetThemeMode(v.theme);
            SaveThemeConfig();

            // 投回 UI 线程应用（都不在对话框过程里直接动窗口/GDI）
            if (hMainWnd != nullptr && IsWindow(hMainWnd))
            {
                PostMessageW(hMainWnd, WM_APP_SET_ACCENT,
                             static_cast<WPARAM>(v.accent), 0);
                PostMessageW(hMainWnd, WM_APP_SET_OPACITY,
                             static_cast<WPARAM>(v.opacity), 0);
                PostMessageW(hMainWnd, WM_APP_RELOAD_LINES, 0, 0);   // 重读文本 → 应用新字号
                RefreshThemeUi(hMainWnd);   // 内部会 PostMessage 刷新配色和 DWM
            }
        };
        ConfigureSettings(settings);
    }
}
