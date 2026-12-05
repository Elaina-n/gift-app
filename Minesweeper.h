#pragma once

#include <windows.h>

// 扫雷小游戏：从主界面右下角「扫雷」按钮打开的非模态窗口。
// 9x9 棋盘 / 10 个雷，左键翻开、右键插旗，首次点击保证安全。
// 纯游戏，不触发蓝屏等整蛊流程。

void ShowMinesweeper(HINSTANCE hInstance, HWND hOwner);
