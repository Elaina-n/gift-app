#pragma once

#include <windows.h>
#include "Theme.h"

// 贴边按钮模块。
// 不是标准 BUTTON 控件，而是自己注册窗口类、自己画的圆角按钮：
// 标准按钮的 3D 凸起边框是 Win95 时代的样子，跟现在的界面风格不搭。
// 按钮是纯图形图标（40x40 正方形，按控件 ID 画不同图标，见 .cpp 的 DrawIcon），
// 不显示文字；功能名放在鼠标悬停的 tooltip 里。
// 模块负责：创建按钮 + 贴到窗口某个边角 + 跟随缩放 + 鼠标反馈 + tooltip。

// 按钮贴在客户区的哪个位置
enum class ButtonCorner
{
    TopRight,       // 右上角
    BottomCenter,   // 底部居中
    BottomRight,    // 右下角
    BelowClock,     // 左上角时间区正下方
};

// 创建按钮并按 corner 摆放好。
// textResId / fallbackText： tooltip 文字的字符串资源 ID 与兜底文字；
// 文字只用于悬停提示，不画在按钮上，由模块自己保存（不依赖窗口标题）。
// 点击时会向父窗口发送和标准按钮一样的 WM_COMMAND（BN_CLICKED）。
HWND CreatePinnedButton(HWND hParent, HINSTANCE hInstance, int id,
                        int textResId, const wchar_t* fallbackText,
                        ButtonCorner corner, ButtonLook look, int rightSlot = 0);

// 重新计算按钮位置，父窗口收到 WM_SIZE 时调用。
// rightSlot：右下角并排放多个按钮时，右边先给它留几个位置（0 = 最右）。
void LayoutPinnedButton(HWND hParent, HWND hButton, ButtonCorner corner, int rightSlot = 0);

// 启用 / 禁用按钮（禁用后变灰、不再响应鼠标和键盘）。
void SetPinnedButtonEnabled(HWND hButton, bool enabled);

// 改 tooltip 文字（比如日间/夜间切换按钮的提示要跟着模式变）。
void SetPinnedButtonText(HWND hButton, const wchar_t* text);
