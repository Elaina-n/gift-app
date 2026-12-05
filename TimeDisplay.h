#pragma once

#include <windows.h>
#include "Theme.h"          // 时间区尺寸等共享布局常量

// 左上角时间显示模块。
// 联网校时在后台线程里做：启动时立刻一次、10 秒后补一次、之后每 1 小时一次。
// 窗口立刻就能显示、立刻能点；期间先显示系统时间并标「校准中…」，
// 结果回来后发 WM_APP_TIME_READY 通知刷新。

constexpr UINT kTimeTimerId        = 2;        // 每秒重画一次时间
constexpr UINT kTimeTimerMs        = 1000;

constexpr UINT WM_APP_TIME_READY   = WM_APP + 1;   // 后台校时结束后发回主窗口

// 同步时机：启动立刻一次 → 10 秒后补一次 → 之后每 1 小时一次。
// 用 TIMERPROC 回调，不占用主窗口的 WM_TIMER（那个是每秒刷时钟用的）。
constexpr UINT kSync10sTimerId     = 3;
constexpr UINT kSyncHourTimerId    = 4;
constexpr UINT kResyncAfterStartMs = 10 * 1000;        // 启动成功后 10 秒
constexpr UINT kSyncIntervalMs     = 60 * 60 * 1000;   // 每 1 小时

// 启动整套同步：立刻查一次 + 装好两个定时器。主线程不阻塞。
void StartTimeSync(HWND hWnd);

// 窗口销毁时撤掉两个定时器。
void StopTimeSync(HWND hWnd);

// 手动立刻同步一次（左上角「同步时间」按钮用），走的是同一条后台路径。
void SyncTimeNow(HWND hWnd);

// 当前时间来源的可读文字（校准中 / 网络时间 / 本地时间），给控制台状态用。
const wchar_t* GetTimeSourceLabel();

// 在窗口左上角画时间与来源（校准中 / 网络时间 / 本地时间）。
void DrawTime(HDC hdc, const RECT& rcClient);
