#pragma once

#include <windows.h>

// 首次启动时弹一次的「使用说明」卡。
// 只提供信息：告诉收到礼物的人 F12 在哪、怎么退出。
// 不新增任何关闭程序的常规入口，也不泄露蓝屏那个隐藏出口。
// 控制台输入 intro 可以随时再看一次。
void ShowIntroDialog(HINSTANCE hInstance, HWND hParent);
