#pragma once

#include <windows.h>
#include <functional>
#include "Theme.h"           // ThemeMode

// 主界面「设置」对话框：集中调主按钮强调色、正文默认字号、不透明度、主题模式。
// 用标准控件（编辑框 / 复选框），底部两个自绘按钮，风格和其它弹窗一致。
//
// 对话框不自己改主窗口状态 —— 点「确定」时把四个值通过回调交给主窗口，
// 由主窗口 PostMessage 回 UI 线程统一应用，避免在对话框过程里动 GDI / 窗口样式。

struct SettingsValues
{
    COLORREF accent = 0;    // 0 = 默认蓝
    int textSize = 18;      // 6~96
    int opacity = 100;      // 10~100
    ThemeMode theme = ThemeMode::Light;   // 日间 / 夜间 / 液态玻璃
};

struct SettingsActions
{
    // 由主窗口实现：写配置 + 即时刷新。参数已校验过范围。
    std::function<void(const SettingsValues&)> apply;
};

// 启动时注册一次（读当前配置填充对话框需要）
void ConfigureSettings(SettingsActions actions);

// 模态弹出设置对话框（由主窗口消息循环调用，不在按钮过程里嵌套）
void ShowSettingsDialog(HINSTANCE hInstance, HWND hOwner);
