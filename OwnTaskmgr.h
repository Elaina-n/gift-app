#pragma once

#include <windows.h>

// 自写的任务管理器：真列系统进程，真能结束选中的进程。
// 非模态窗口，可和文本控制台 / 图形控制台并存。
// 出于安全，禁止结束本程序自身和系统关键进程（结束会失败并提示）。

void ShowOwnTaskmgr(HINSTANCE hInstance, HWND hOwner);
