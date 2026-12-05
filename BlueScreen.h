#pragma once

#include <windows.h>

// 「假装死机」的蓝屏界面。只是本程序自己画的一个全屏窗口，
// 不调用任何关机 / 崩溃 / 重启系统的能力，也不影响别的程序。
//
// 两张蓝屏 + 一幕重启：
//   第 1 张   玩笑版（:( + 「杂鱼再不同意你电脑就是我的了o~~~」+ 进度）
//             进度快速涨到 91%，卡约 7 秒，再一口气跳 100%，然后中间问一次「同不同意」
//   倒数第 2 张 选不同意之后换成真 Win10 中文蓝屏的原样（含二维码和终止代码那几行）
//   最后     还是那块蓝，一截转动的点弧 + 「正在重新启动」，约 3 秒，演完一切还原
// 最后一幕只是画面，系统真的重启 / 关机不会发生。

// 第二层「同不同意」里再点不同意之后的走法。
// 只能在 F12 控制台里用 bsod 命令切换，主界面没有任何入口。
enum class BlueScreenMode
{
    Stop,       // 默认：第 2 张换成真 Win10 版排版，定格常驻（右下角连点五下 → 重启那一幕）
    Lock,       // 第 2 张不换，继续停在玩笑版上定格，复原方式同上
    Xp,         // 第 2 张换成经典「*** 停止：0x000000F4」等宽排版，定格常驻
    Exit,       // 第 2 张同样是真 Win10 版，但定格一秒后结束本进程 —— 只有这个程序消失
    Launch,     // 同 Exit 的排版/定格，但先启动 [bsod] launch 里配的外部程序，再结束本进程
};

// 弹出蓝屏（非阻塞）。已经有一块时只把它顶到最前面，不叠第二块。
// hMainWindow：主窗口句柄。进入结局态（用户始终不同意）时连主窗口和鼠标光标
// 一起藏掉，屏幕上只剩这块蓝屏；蓝屏收起时自动恢复。传 nullptr 也照样能跑。
void ShowBlueScreenJoke(HINSTANCE hInstance, HWND hMainWindow = nullptr);

// 直接进蓝屏的最后阶段：跳过第 1 张进度和「同不同意」那一问，
// 立刻换成第 2 张（按当前 bsod 模式）并藏掉光标和主窗口，之后自动演重启。
// 任务管理器检测超次数时走这条 —— 不再从头演一遍。已经有一块时同 ShowBlueScreenJoke。
void ShowBlueScreenFinal(HINSTANCE hInstance, HWND hMainWindow = nullptr);

void SetBlueScreenMode(BlueScreenMode mode);
BlueScreenMode GetBlueScreenMode();

// 当前模式的短名，给控制台显示用
const wchar_t* BlueScreenModeName();

// 蓝屏窗口是否还在（任务管理器检测在蓝屏演出期间暂停，用这个判断）
bool IsBlueScreenActive();
