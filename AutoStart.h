#pragma once

#include <windows.h>

// 开机自启，两种方式可选，默认「计划任务」：
//   计划任务  schtasks.exe /SC ONLOGON /RL LIMITED，当前用户登录时运行，不提权
//   注册表    HKCU\Software\Microsoft\Windows\CurrentVersion\Run 下 GiftForYou
// 两者都只作用于当前用户：不需要管理员、不弹 UAC、不碰 HKLM / 系统目录。
// 自启本身仍是**默认关闭**的，只有显式输命令才会写入。
// 关闭时两种方式一起清，保证任何时候都能完整撤销。

enum class AutoStartMethod
{
    Task,       // 默认：计划任务
    Registry,   // 注册表 Run 项
};

// 查询当前是否已启用（两种方式任一存在就算启用）
bool IsAutoStartEnabled();

// 启用 / 关闭。启用按当前方式创建；关闭无条件清掉两种方式。
// 计划任务创建失败时会自动回退到注册表方式，不让自启静默失效。
bool SetAutoStart(bool enable);

// 启动项 / 任务名，方便用户手动找到并删除
const wchar_t* AutoStartValueName();

AutoStartMethod GetAutoStartMethod();
void            SetAutoStartMethod(AutoStartMethod method);
const wchar_t*  AutoStartMethodName();   // 中文，给控制台显示
const wchar_t*  AutoStartMethodId();     // "task" / "reg"，存配置用
bool            SetAutoStartMethodById(const wchar_t* id);
