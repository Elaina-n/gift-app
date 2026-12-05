#pragma once

// Console 模块内部共享的状态和工具。只给本模块的几个 .cpp 用，
// 外部（MainWindow / TimeDisplay）只看 Console.h。

#include "framework.h"
#include "Console.h"

#include <string>
#include <vector>

namespace ConsoleInternal
{
    // ---- 共享状态（定义在 Console.cpp）----
    extern HWND   hConsole;
    extern HWND   hLog;
    extern HWND   hInput;
    extern ConsoleActions actions;
    extern std::vector<std::wstring> pendingLogs;
    extern bool g_authenticated;   // 本次控制台是否已通过打开密码验证
    extern bool g_authPrompted;    // 本次打开是否已经打印过密码提示

    // ---- Console.cpp ----
    HBRUSH BgBrush();
    HFONT  MonoFont();
    void   WriteLine(const std::wstring& line);   // 窗口没开时先攒进 pendingLogs
    void   PrintAuthPrompt();                     // 打印「请输入访问密钥」提示
    void   LockConsole();                         // 重新上锁（每次 F12 显示时调用）

    // ---- ConsoleInput.cpp ----
    // 输入行的子类化过程：回车执行、Tab 补全、↑↓ 历史
    LRESULT CALLBACK InputEditProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);
    void SubclassInput(HWND hInput);              // 挂上 InputEditProc，原过程存 GWLP_USERDATA
    void ResetInputState();                       // 执行命令后复位补全/历史浏览状态

    // ---- ConsoleHelp.cpp ----
    void PrintHelp();                             // help：简短命令列表
    void PrintDetailedHelp();                     // /?：全部命令的详细用法
    void PrintCommandHelp(const std::wstring& name);   // <命令> /?：只看一条

    // ---- ConsoleCommands.cpp ----
    // 每条命令的具体动作；解析与分派在 ConsoleInput.cpp 的 Execute 里
    void ExecuteBsod(const std::wstring& arg);
    void ExecuteOpacity(const std::wstring& arg);
    void ExecuteTaskmgr(const std::wstring& arg);
    void ExecuteSidebar(const std::wstring& arg);
    void ExecuteLines(const std::wstring& arg);
    void ExecuteAutoStart(const std::wstring& arg);
    void ExecuteKey(const std::wstring& arg);   // 访问密钥：查看状态 / reset 恢复默认
    void ExecuteAccent(const std::wstring& arg); // 主按钮强调色：查看 / 设色 / reset
}