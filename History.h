#pragma once

#include <windows.h>
#include <string>
#include <vector>

// 历史对话窗口。
// 只展示调用方传进来的句子 —— 调用方负责只把“已经显示过”的传过来，
// 没看过的句子不会出现在这里。
void ShowHistoryDialog(HINSTANCE hInstance, HWND hParent,
                       const std::vector<std::wstring>& lines);
