#pragma once

#include <windows.h>
#include "Console.h"

// 「Graphical Console」命令打开的图形化控制台。
// 只放常用只读 / 切换功能（状态、日夜、校时、下一句、历史、关于、透明度），
// 不放 exit / install / uninstall 这些危险操作。
// 打开时必须再输一次访问密钥，验证通过后才启用功能按钮。
//
// 由 Console.cpp 在 ConfigureConsole 时把同一份 ConsoleActions 转发进来，
// 图形控制台不自己读配置、不直接改主窗口，全部走回调。

void ConfigureGraphicalConsole(const ConsoleActions& actions);

// 显示 / 隐藏（非模态，和文本控制台联动）
void ShowGraphicalConsole(HINSTANCE hInstance, HWND hOwner);
void HideGraphicalConsole();
