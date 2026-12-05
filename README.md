# WindowsProject1

一个用 C++ / Win32 API 写的 Windows 桌面小程序，偏整蛊娱乐向：全屏自绘伪蓝屏、会"嘲讽"的任务管理器、图形控制台、扫雷，以及逐句显示的寄语正文。纯原生 Win32 + GDI/GDI+，无第三方框架。

> 本项目仅用于娱乐和恶搞，**不会真的触发系统蓝屏、关机或重启**。所有"蓝屏"都是程序自绘的全屏窗口。

## 功能

- **主界面**：逐句显示的寄语正文（支持富文本标记）、实时时钟与网络校时、右侧自定义文字栏、右下角图形按钮（下一句 / 历史对话 / 切换主题 / 设置 / 扫雷）
- **三档主题**：日间、夜间、液态玻璃（浅灰磨砂 + 高光玻璃质感 + 跟随鼠标的动态高光）
- **伪蓝屏**：自绘全屏蓝屏窗口，多种模式（`stop` / `lock` / `xp` / `exit` / `launch`）
- **任务管理器整蛊**：检测并"嘲讽"系统任务管理器；自写任务管理器可列进程并结束（禁止结束本程序和系统关键进程）
- **扫雷**：初级 / 中级 / 高级 / 自定义棋盘，首次点击安全、计时、胜负判定，踩雷弹整蛊窗
- **图形控制台**：历史对话、设置等
- **启动流程**：免责声明 → 确认 → 用户协议（带强制等待与整蛊）→ 主界面
- **开机自启**：支持任务计划 / 注册表两种方式

## 编译

需要 **Visual Studio 2022**（工具集 `v145`）+ Windows SDK `10.0`。

直接用 VS 打开 `WindowsProject1.slnx`，按 `F7` 生成。Release 使用静态 CRT（`/MT`），不依赖额外运行时。

生成的 exe 在 `x64\Release\`（或 `x86\Release\`）。

> 注意：源文件对编码敏感——`.cpp` / `.h` 为 UTF-8 BOM，`.rc` 为 UTF-16 LE BOM + CRLF。仓库的 `.gitattributes` 已锁定字节不做换行转换，正常 clone 不会破坏。

## 使用

启动后会先走一段免责声明/协议流程，然后进入主界面。

- **主窗口没有常规关闭方式**：× / Alt+F4 / 系统菜单 / 任务栏关闭都被封掉了
- **唯一退出路径**：按 `F12` 打开控制台，输入 `exit`

### 控制台

`F12` 开关控制台，`Tab` 补全，`↑` / `↓` 翻历史，`/?` 看详细帮助。常用命令：

| 命令 | 作用 |
| --- | --- |
| `help` / `/?` | 帮助 |
| `status` | 查看当前状态 |
| `theme` | 切换主题（日间 / 夜间 / 液态玻璃）|
| `opacity <0-100>` | 调整不透明度（`reset` 恢复）|
| `bsod <模式>` | 触发伪蓝屏（`stop` / `lock` / `xp` / `exit` / `launch`）|
| `taskmgr <open\|reset>` | 打开系统任务管理器 / 重置检测次数 |
| `lines reload` | 重新载入寄语文件 |
| `sidebar` / `center` | 控制右侧文字栏 / 中间正文显示 |
| `config` | 查看当前生效配置 |
| `accent` / `autostart` / `install` / `uninstall` | 强调色 / 自启 / 安装 / 卸载 |
| `key` | 访问密钥用法（部分敏感命令需要）|
| `gconsole` / `graphical` | 打开图形控制台 |
| `exit` / `quit` | 退出程序 |

### 正文标记

寄语文字写在 `资源\lines.txt`，或用配置文件 `[text] linesPath` 指向外部 txt。支持的标记：

```
<<color=red>>红字<<color=>>恢复默认
颜色名: red green blue yellow orange purple pink cyan gray black white gold
<<color=#FF5733>>十六进制颜色
<<size=28>>大字<<size=>>恢复默认字号
<<reset>>颜色和字号一起恢复默认
```

不认识的标记原样显示，改完在控制台输 `lines reload` 生效。

## 配置

配置文件：`%APPDATA%\WindowsProject1\config.ini`

| 段 | 键 | 说明 |
| --- | --- | --- |
| `[ui]` | `theme` | 主题：0 日间 / 1 夜间 / 2 液态玻璃 |
| `[ui]` | `opacity` | 不透明度 10~100 |
| `[ui]` | `accentColor` | 主按钮强调色（十六进制，空为默认蓝）|
| `[ui]` | `autoStartMethod` | 自启方式（`task` / `reg`）|
| `[bsod]` | `mode` | 伪蓝屏模式 |
| `[bsod]` | `launch` | `launch` 模式启动的程序路径 |
| `[taskmgr]` | `maxOpens` | 任务管理器检测触发次数 |
| `[text]` | `linesPath` | 外部寄语 txt 路径 |
| `[text]` | `sidebar` | 右侧自定义文字 |
| `[text]` | `textSize` | 正文默认字号 |

访问密钥以哈希存储，不保存明文。

## 项目结构

按功能拆分成多个文件，共享状态走 `MainInternal.h` / `ConsoleInternal.h` / `BsdInternal.h`：

- 主窗口与绘制：`MainWindow.cpp`、`MainPaint.cpp`、`Theme.cpp`、`TextView.cpp`、`TimeDisplay.cpp`、`PinnedButton.cpp`
- 控制台：`Console.cpp`、`ConsoleInput.cpp`、`ConsoleCommands.cpp`、`ConsoleHelp.cpp`、`GraphicalConsole.cpp`
- 伪蓝屏：`BlueScreen.cpp`、`Bsd*.cpp`
- 其它：`Config.cpp`、`TaskmgrWatch.cpp`、`OwnTaskmgr.cpp`、`Minesweeper.cpp`、`Install.cpp` 等
- 图标：`icons_png/`（成品）、`icons_src/`（SVG 源文件，Lucide 开源素材）

## 版本

当前 `v1.5.0`（2026-12-05），完整更新日志在程序内"设置 → 更新日志"查看。

## 免责声明

本项目为个人娱乐作品。伪蓝屏、任务管理器整蛊等功能仅做视觉/交互模拟，不涉及真实的系统破坏操作。使用时请遵守所在地区的法律法规，勿用于恶搞他人或造成他人困扰。
