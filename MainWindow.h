#pragma once

#include <windows.h>

// 主窗口模块。
// 负责：注册窗口类、创建主窗口和按钮、跑消息循环、处理所有窗口消息。
// 入口文件 WindowsProject1.cpp 只调用 RunApplication()，不掺任何业务逻辑。
int RunApplication(HINSTANCE hInstance, int nCmdShow);
