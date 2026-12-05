#pragma once

#include <windows.h>

// 内置更新日志。文本写死在程序里（Changelog.cpp），改版本时改那份文本即可。
// 从「设置」对话框里的「更新日志」按钮打开，弹一个可滚动的只读窗口。

// 日志全文（\r\n 分隔的多行文本）
const wchar_t* GetChangelogText();

// 模态弹出更新日志窗口
void ShowChangelogDialog(HINSTANCE hInstance, HWND hOwner);
