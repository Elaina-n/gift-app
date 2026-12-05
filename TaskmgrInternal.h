#pragma once

// 任务管理器检测模块内部共享。只给 TaskmgrWatch.cpp / TaskmgrTaunt.cpp 用，
// 外部（主窗口、控制台）只看 TaskmgrWatch.h。

#include <windows.h>

namespace TaskmgrInternal
{
    // ---- 模块上下文（定义在 TaskmgrWatch.cpp）----
    extern HINSTANCE hInst;      // 创建对话框用
    extern HWND      hMain;      // 主窗口：定时器挂在它上面，嘲讽窗也以它为父

    // ---- TaskmgrTaunt.cpp ----
    // 弹一句「杂鱼」嘲讽（非阻塞，10 秒没人理自动消失）
    void ShowOpenTaunt(int count, int maxOpens);
    // 弹一句自定义嘲讽（同样式，给扫雷踩雷等其它模块复用）
    void ShowCustomTaunt(const wchar_t* text);
    // 本轮最后一次嘲讽之后的「最后通牒」，只有一个「确定」
    void ShowWarnDialog();
    // 进蓝屏前清掉残留的嘲讽窗 / 通牒窗，免得盖在全屏蓝屏后面
    void CloseTauntDialogs();
}
