#pragma once

#include <windows.h>

// 启动弹窗链的前两环，共用同一个对话框模板和倒计时逻辑：
//   ①免责声明（强看 5 秒）→ ②是否同意确认（强看 3 秒）→ ③用户协议 → 主界面
// 两个窗的「同意」按钮都先禁用并显示倒计时，归零后才可点；
// 点「不同意」/ × / Alt+F4 = 真的关闭程序（ExitProcess）。
//
// 返回值：true = 同意（继续下一环）；false 正常不会返回（不同意时进程已结束）。

// 通用确认窗：caption = 标题，text = 正文，seconds = 强制观看秒数
bool ShowConsentDialog(HINSTANCE hInstance, HWND hParent,
                       const wchar_t* caption, const wchar_t* text, int seconds);

// ①免责声明：5 秒
bool ShowDisclaimerDialog(HINSTANCE hInstance, HWND hParent);

// ②是否同意确认：3 秒
bool ShowAgreeConfirmDialog(HINSTANCE hInstance, HWND hParent);
