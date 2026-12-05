#pragma once

#include <windows.h>

// 任务管理器「检测」玩笑（只检测，绝不结束进程）。
// 启动时先查一次，之后每 500ms 枚举一次进程，看 Taskmgr.exe 在不在。
// 每次「不存在 → 存在」计数 +1 并弹一句嘲讽；超过阈值就进蓝屏
// 最后阶段（跳过进度和那一问，立刻第 2 张 + 藏光标主窗口，之后自动演重启）。
// 进蓝屏时计数归零，下一轮重新累计 —— 循环往复，不限触发次数。
// 定时器全程不撤，蓝屏演出期间也照常检查。

// 在主窗口初始化末尾调用一次。hMainWnd 必须是主窗口（定时器挂在它上面，
// 蓝屏流程也要拿它当参数）。之后由主窗口消息循环驱动，无需其它配合。
void StartTaskmgrWatch(HINSTANCE hInstance, HWND hMainWnd);

// 主窗口 WndProc 的 WM_TIMER 里先调它；返回 true 表示这条定时器消息归它管。
bool TaskmgrWatchTimer(WPARAM timerId);

// 触发蓝屏前允许的打开次数（默认 3，即第 4 次打开才触发）。
// 控制台 taskmgr 命令用这两个读写；改完立即生效，已计的次数不清零。
int  GetTaskmgrMaxOpens();
void SetTaskmgrMaxOpens(int count);

// 当前已计的打开次数 / 是否已经触发过（控制台 status 和 taskmgr 显示用）
int  GetTaskmgrOpenCount();
bool IsTaskmgrTriggered();

// 控制台 taskmgr open / 图形控制台用：启动系统的任务管理器。
// 这次启动不计入检测次数，免得用自己的命令也挨嘲讽。
bool LaunchTaskManager();

// 同上，但失败时通过 err 带出错误码（CreateProcess / ShellExecute 的 GetLastError）
bool LaunchTaskManagerWithError(DWORD* err);