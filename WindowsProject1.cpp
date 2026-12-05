// WindowsProject1.cpp : 定义应用程序的入口点。
//
// 整个工程采用多文件编程，入口文件只做一件事：把控制权交给主窗口模块。
// 业务逻辑请到对应的模块里找，不要往这个文件里堆代码。
//
//   MainWindow.*    —— 窗口类、消息循环、WndProc（主框架）
//   MainInternal.h  —— 主窗口模块内部共享状态和接口
//   MainActions.cpp —— 主窗口注册给控制台的能力（status / theme / exit ...）
//   MainText.cpp    —— 寄语加载（外部 txt / 内置资源）
//   About.cpp       —— 关于框和版本信息
//   MainPaint.cpp   —— 主窗口绘制（正文区域、双缓冲、时间区局部刷新、右侧文字栏）
//   SizeGrip.cpp    —— 右下角缩放把手
//   Agreement.*     —— 用户协议弹窗（不同意 / 点 × 会招来蓝屏玩笑）
//   History.*       —— 历史对话窗口
//   PinnedButton.*  —— 贴边自绘按钮
//   TextView.*      —— 逐句显示 资源\lines.txt
//   ResourceText.*  —— 资源内 txt 的读取与解码
//   Theme.*         —— 配色、字体、背景绘制
//   TimeDisplay.*   —— 左上角时间（启动/10 秒/每小时自动校时，也可用按钮手动同步）
//   Console.*       —— F12 弹出的调试控制台（窗口本体）
//   ConsoleInternal.h —— 控制台模块内部共享
//   ConsoleHelp.cpp —— 控制台帮助文案（help / ?）
//   ConsoleCommands.cpp —— 控制台各命令的具体实现
//   ConsoleInput.cpp—— 命令解析分派、Tab 补全、↑↓ 历史
//   Config.*        —— %APPDATA% 下的 ini 配置读写
//   Intro.*         —— 首次运行的使用说明卡（控制台 intro 可再看）
//   BlueScreen.*    —— 蓝屏玩笑的窗口过程和公开 API
//   BsdFonts.cpp    —— 蓝屏字体
//   BsdPaint.cpp    —— 蓝屏四套排版（玩笑 / Win10 / 经典 STOP / 重启）
//   BsdAsk.cpp      —— 「同不同意」那一问和流程推进
//   BsdState.cpp    —— 藏光标 / 藏主窗口 / 右下角隐藏出口
//   TaskmgrWatch.*  —— 任务管理器检测玩笑（打开超次数进蓝屏；只检测不结束进程）
//   TaskmgrInternal.h —— 任务管理器模块内部共享
//   TaskmgrTaunt.cpp  —— 嘲讽窗和最后通牒窗

#include "framework.h"
#include "MainWindow.h"

int APIENTRY wWinMain(_In_ HINSTANCE hInstance,
                      _In_opt_ HINSTANCE hPrevInstance,
                      _In_ LPWSTR lpCmdLine,
                      _In_ int nCmdShow)
{
    UNREFERENCED_PARAMETER(hPrevInstance);
    UNREFERENCED_PARAMETER(lpCmdLine);

    return RunApplication(hInstance, nCmdShow);
}
