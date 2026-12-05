#pragma once

#include <windows.h>
#include <functional>
#include <string>

// F12 弹出的调试控制台。
// 做成程序内自绘窗口而不是 AllocConsole：系统控制台的 × 会直接终止进程，
// 跟「不提供任何常规关闭方式」冲突；自绘窗口也能直接读程序内部状态。

struct ConsoleActions
{
    std::function<std::wstring()> status;      // 取一段当前状态文字
    std::function<void()>         toggleTheme; // 切换日间 / 夜间
    std::function<void()>         syncTime;    // 立即同步网络时间
    std::function<void()>         forceExit;   // 强制结束程序（绕过所有关闭拦截）
    std::function<void()>         showIntro;   // 重新打开首次运行的使用说明卡
    std::function<void()>         showAbout;   // 打开关于框
    std::function<void()>         reloadLines; // 重读寄语（外部 txt 或回退内置资源）
    std::function<void(int)>      setOpacity;  // 设置主窗口不透明度百分比（10~100）
    std::function<int()>           getOpacity;  // 读取当前不透明度百分比
    std::function<void(COLORREF)>  setAccent;   // 设置主按钮强调色（0 = 恢复默认）
    std::function<void()>         nextLine;    // 显示下一句（图形控制台用）
    std::function<void()>         showHistory; // 打开历史对话窗口（图形控制台用）
    std::function<void()>         showGraphicalConsole; // 打开图形控制台（gconsole 命令）
};

// 主窗口启动时注册一次，把控制台能调用的能力接进来
void ConfigureConsole(ConsoleActions actions);

// F12：没建就建并显示，已显示就隐藏，隐藏就再显示
void ToggleConsoleWindow(HINSTANCE hInstance, HWND hParent);

// 其它模块写一行日志；窗口还没打开时先缓存，打开后补上
void AppendConsoleLog(const std::wstring& line);
