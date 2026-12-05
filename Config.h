#pragma once

#include <windows.h>
#include <string>

// 用户配置：保存在 %APPDATA%\WindowsProject1\config.ini，
// 用 Win32 自带的 INI 读写（GetPrivateProfileInt / WritePrivateProfileString），
// 不引第三方库。各模块的设置在改动时立刻落盘，下次启动自动恢复。
//
// 目前保存的项：
//   [ui]      theme（0=日间 1=夜间 2=液态玻璃）、opacity（10~100）、seenIntro（说明卡是否已看过）
//   [bsod]    mode（stop / lock / xp / exit / launch）、launch（外部程序路径）
//   [taskmgr] maxOpens（1~99）
//   [text]    sidebar、linesPath（外部寄语 txt 的路径，空则用内置资源）、textSize（正文默认字号）
//   [ui]      accessKey（控制台访问密钥，空则用代码里的默认值；只保护敏感命令）
//
// 用法：启动时 RunApplication 开头调一次 LoadConfig()，
// 之后各模块改设置时调对应的 Save* —— 不用管文件路径。

void LoadConfig();          // 读 INI 并应用到各模块；文件不存在就用默认值
int  LoadOpacityConfig();   // 主窗口启动时单独取不透明度（10~100，默认 100）

// [ui] seenIntro：首次运行的说明卡是否看过。没看过才弹，弹完立刻写 1。
bool LoadIntroSeen();
void SaveIntroSeen();

void SaveThemeConfig();     // [ui] theme
void SaveOpacityConfig(int percent);

// [ui] accentColor：主按钮强调色，十六进制 "RRGGBB"（如 3B82F6），空 = 用默认蓝。
std::wstring LoadAccentColor();
void SaveAccentColor(const std::wstring& hex);   // 传空串 = 删掉配置恢复默认
// 把 "RRGGBB" / "#RRGGBB" 解析成 COLORREF；无效返回 0
COLORREF ParseAccentHex(const std::wstring& text);
void SaveBsodConfig();      // [bsod] mode（读当前 BlueScreenMode）

// [bsod] launch：launch 模式下要启动的外部程序路径，空 = 没配
std::wstring LoadLaunchPath();
void SaveLaunchPath(const std::wstring& path);
void SaveTaskmgrConfig();   // [taskmgr] maxOpens（读当前阈值）

// 控制台 config 命令用：配置文件的完整路径 + 当前生效的各项值
std::wstring ConfigFilePath();
std::wstring ConfigDump();

// [text] sidebar：右侧自定义文字栏。多行用 \n 分隔写在一行里，
// 读出来时转成真正的换行。没配置就是空字符串（不显示文字栏）。
std::wstring LoadSidebarText();
void SaveSidebarText(const std::wstring& text);

// [text] textSize：中间正文的默认字号（点数，6~96，默认 18）。
// 句子里的 <<size=N>> 标记会局部覆盖它；<<size=>> 恢复为这个配置值。
int  LoadTextSizeConfig();
void SaveTextSizeConfig(int pointSize);

// [text] linesPath：窗口正文改用外部 txt 时的路径。
// 留空 / 文件读不到 → 回退到编译进 exe 的 资源\lines.txt。
// 相对路径按 exe 所在目录解析（工作目录不可靠）。
std::wstring LoadLinesPath();
void SaveLinesPath(const std::wstring& path);

// [ui] autoStartMethod：自启方式 "task"（默认，计划任务）/ "reg"（注册表 Run 项）
std::wstring LoadAutoStartMethod();
void SaveAutoStartMethod(const std::wstring& method);