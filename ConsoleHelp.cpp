#include "ConsoleInternal.h"

#include <string>

// 控制台的帮助文案：简短列表（help）和详细用法（/?）。
// 文案集中在这里，命令实现在 ConsoleCommands.cpp，输入/分派在 ConsoleInput.cpp。

namespace ConsoleInternal
{
    void PrintHelp()
    {
        WriteLine(L"可用命令:");
        WriteLine(L"  status   查看当前状态");
        WriteLine(L"  theme    切换日间 / 夜间 / 液态玻璃模式");
        WriteLine(L"  sync     立即同步网络时间");
        WriteLine(L"  clear    清空日志");
        WriteLine(L"  hide     隐藏本窗口（也可以再按一次 F12）");
        WriteLine(L"  opacity  查看/调节主窗口透明度（opacity 70 / opacity reset，10~100）");
        WriteLine(L"  accent   改主按钮强调色（accent red / accent #FF5733 / accent reset）");
        WriteLine(L"  bsod     切换第 2 张蓝屏走法（stop / lock / xp / exit / launch，默认 stop）");
        WriteLine(L"  taskmgr  查看/调节任务管理器检测次数，或启动任务管理器");
        WriteLine(L"           （taskmgr 5 / taskmgr open / taskmgr reset，次数 1~99，默认 3）");
        WriteLine(L"  config   打印配置文件路径和当前各项值");
        WriteLine(L"  sidebar  设置右侧文字栏（sidebar 第一行\\n第二行，sidebar clear 清空）");
        WriteLine(L"  center   暂时隐藏/显示中间正文（再输一次恢复，不写配置）");
        WriteLine(L"  intro    重新打开首次运行的使用说明卡");
        WriteLine(L"  about    打开关于框（版本 / 构建日期 / 配置路径）");
        WriteLine(L"  autostart 开关开机自启（on / off / task / reg，默认方式=计划任务）");
        WriteLine(L"  install   复制到 %LOCALAPPDATA% 并开启自启（固定路径，可撤销）");
        WriteLine(L"  uninstall 关闭自启并删除本地副本");
        WriteLine(L"  lines    寄语改用外部 txt（lines <路径> / reload / reset）");
        WriteLine(L"  key      访问密钥状态 / 修改（敏感命令要带密钥，输 key 看用法）");
        WriteLine(L"  gconsole 打开图形控制台（或输 graphical console），打开需再验一次密钥");
        WriteLine(L"  exit     强制结束程序（quit / forcequit 同义，需带密钥，不可撤销）");
        WriteLine(L"");
        WriteLine(L"注意: 打开控制台要输密钥；exit/install/uninstall/autostart 末尾还要再带一次密钥");
        WriteLine(L"输入技巧: Tab 补全命令和参数（多个候选时反复按 Tab 轮换），↑↓ 翻历史命令");
        WriteLine(L"输入 /? 查看全部命令的详细用法；<命令> /? 只看那一条");
    }

    // 详细用法表。/? 输出全部，<命令> /? 输出单条，共用同一份内容，
    // 免得 help 和详情两处写着写着就对不上。
    struct CommandDoc
    {
        const wchar_t* name;
        const wchar_t* detail;      // 可含 \r\n，WriteLine 会一起显示成多行
    };

    const CommandDoc kDocs[] =
    {
        { L"help", L"列出所有命令的简短说明。\r\n"
                   L"  help 或 ?          简短列表\r\n"
                   L"  /?                 全部命令的详细用法\r\n"
                   L"  <命令> /?          只看这一条的详细用法" },

        { L"status", L"显示当前运行状态：主题、时间来源、不透明度、寄语来源、\r\n"
                     L"开机自启（含方式）、本地安装、主窗口状态。" },

        { L"theme", L"在日间 / 夜间 / 液态玻璃三档之间循环切换，改动会立刻写进配置文件。" },

        { L"sync", L"立即发起一次网络校时（后台线程，不卡界面）。\r\n"
                   L"程序本来就会在启动、启动后 10 秒、之后每小时各同步一次。" },

        { L"clear", L"清空控制台日志区，不影响程序状态。" },

        { L"hide", L"收起控制台窗口；再按一次 F12 可以重新打开。" },

        { L"opacity", L"调节主窗口不透明度（别名 trans）。\r\n"
                      L"  opacity              查看当前值\r\n"
                      L"  opacity 70           设为 70%（范围 10~100）\r\n"
                      L"  opacity reset        恢复 100%\r\n"
                      L"不允许调到 0：程序没有常规关闭方式，全透明就找不回来了。" },

        { L"accent", L"改主按钮（例如「下一句」）的强调色，只影响按钮、不动背景/正文。\r\n"
                     L"  accent                  查看当前强调色\r\n"
                     L"  accent red             用颜色名设置\r\n"
                     L"  accent #FF5733         用十六进制设置（也认不带 # 的 RRGGBB）\r\n"
                     L"  accent reset           恢复默认蓝\r\n"
                     L"颜色名: red green blue yellow orange purple pink cyan gray black white gold\r\n"
                     L"hover / 按下变体由基础色自动算明暗；改动立即生效并存进配置。" },

        { L"bsod", L"切换「同不同意」那一问之后第 2 张蓝屏的走法（第 1 张一律玩笑版）。\r\n"
                   L"  bsod                   查看当前模式\r\n"
                   L"  bsod stop|lock|xp|exit|launch 切换（默认 stop）\r\n"
                   L"    stop 真 Win10 中文蓝屏排版，定格常驻\r\n"
                   L"    lock 继续停在玩笑版\r\n"
                   L"    xp   经典 *** 停止: 0x000000F4 排版\r\n"
                   L"    exit Win10 版 + 定格 1 秒后结束本程序\r\n"
                   L"    launch 同 exit，但先启动外部程序再退出本程序\r\n"
                   L"  bsod launch <路径>   设外部程序路径并切到 launch（存 [bsod] launch）\r\n"
                   L"  bsod launch clear    清空路径（没路径时按 exit 直接退出）\r\n"
                   L"蓝屏右下角连点五下可复原；全是自绘，不会真重启或关机。" },

        { L"taskmgr", L"查看 / 调节任务管理器检测的触发次数，或启动任务管理器。\r\n"
                      L"  taskmgr              查看当前阈值、已计次数\r\n"
                      L"  taskmgr 5            阈值设为 5（范围 1~99）\r\n"
                      L"  taskmgr open         启动系统的任务管理器（不计入检测次数）\r\n"
                      L"  taskmgr reset        恢复默认 3\r\n"
                      L"检测只数「新打开」，弹完嘲讽就结束，不会去结束任务管理器；\r\n"
                      L"对方随时可以用它结束本程序。每轮进蓝屏后计数归零重新累计。" },

        { L"config", L"打印配置文件完整路径和当前生效的各项值：\r\n"
                     L"[ui] theme / opacity / seenIntro / autoStartMethod / accentColor、\r\n"
                     L"[bsod] mode / launch、[taskmgr] maxOpens、[text] sidebar / linesPath / textSize。" },

        { L"sidebar", L"设置窗口右侧的自定义文字栏，内容存进配置文件。\r\n"
                      L"  sidebar                  查看当前内容\r\n"
                      L"  sidebar 第一行\\n第二行    设置（\\n 表示换行）\r\n"
                      L"  sidebar clear            清空，文字栏消失" },

        { L"center", L"暂时隐藏 / 显示中间的正文，再输一次恢复。\r\n"
                     L"不写配置，重启程序后恢复显示。" },

        { L"intro", L"重新打开首次运行的「使用说明」卡。" },

        { L"about", L"打开关于框：版本、构建日期、配置文件路径。" },

        { L"autostart", L"开机自启开关，默认关闭、只有显式输入才会写。\r\n"
                        L"  autostart              查看状态和当前方式\r\n"
                        L"  autostart on           启用\r\n"
                        L"  autostart off          关闭（计划任务和注册表启动项一起清）\r\n"
                        L"  autostart task         方式改为计划任务（默认）\r\n"
                        L"  autostart reg          方式改为注册表 Run 项\r\n"
                        L"两种都只作用于当前用户，不需要管理员、不弹 UAC。" },

        { L"install", L"把 exe 副本复制到 %LOCALAPPDATA%\\GiftForYou\\gift.exe，\r\n"
                      L"并让自启指向这个固定路径（原 exe 被移动也不失效）。\r\n"
                      L"默认什么都不做，只有输这条命令才执行。" },

        { L"uninstall", L"关闭自启并删除本地副本，一键撤销 install。\r\n"
                        L"如果正从副本运行本程序，副本会删不掉，控制台会提示怎么办。" },

        { L"lines", L"窗口寄语改用外部 txt，改文案不用重新编译。\r\n"
                    L"  lines                   查看来源、句数和用法\r\n"
                    L"  lines <路径>            指定外部 txt 并存进配置\r\n"
                    L"  lines reload            重读一次（改完 txt 不用重启）\r\n"
                    L"  lines reset             回退到程序内置的那份\r\n"
                    L"相对路径按 exe 所在目录解析；读不到自动回退内置资源。" },

        { L"key", L"访问密钥。默认密钥写死在程序里，可用本命令改成自己的。\r\n"
                  L"  key                       查看状态（只说默认/自定义，不显示明文）\r\n"
                  L"  key <新密钥> <当前密钥>    修改密钥并保存，末尾必须是当前密钥\r\n"
                  L"  key reset <当前密钥>      恢复默认密钥\r\n"
                  L"双重验证：打开控制台要输一次密钥；执行敏感命令\r\n"
                  L"（exit / install / uninstall / autostart）时末尾还要再带一次密钥。\r\n"
                  L"改密钥本身也要带旧密钥，防止临时离开时被人改掉。\r\n"
                  L"配置里只存 SHA-256 哈希，打开 config.ini 也看不到明文；\r\n"
                  L"输入密钥不回显、不进 ↑↓ 历史。\r\n"
                  L"忘记密钥可重编译程序恢复默认，或看源码 AccessKey.cpp。" },

        { L"gconsole", L"打开图形化控制台（也可输 graphical console）。\r\n"
                       L"里面只有常用只读/切换功能：状态、下一句、历史、同步时间、\r\n"
                       L"关于、日夜切换、透明度；没有 exit/install 这些危险操作。\r\n"
                       L"打开时要再输一次访问密钥，验证前功能按钮全部禁用。" },

        { L"exit", L"强制结束程序（别名 quit / forcequit），不可撤销。\r\n"
                   L"用法: exit <当前密钥>（二次验证，末尾必须带密钥）\r\n"
                   L"这是目前唯一的退出途径：标题栏 ×、Alt+F4、系统菜单、\r\n"
                   L"任务栏关闭都已封掉。" },

        { L"/?", L"输出本详细用法；也可写 <命令> /? 只看那一条。" },
    };

    void PrintCommandHelp(const std::wstring& name)
    {
        std::wstring key = name;
        if (key == L"?" || key == L"help")          key = L"help";
        else if (key == L"trans")                   key = L"opacity";
        else if (key == L"quit" || key == L"forcequit") key = L"exit";

        for (const CommandDoc& doc : kDocs)
        {
            if (lstrcmpiW(doc.name, key.c_str()) == 0)
            {
                WriteLine(std::wstring(L"【") + doc.name + L"】");
                WriteLine(doc.detail);
                return;
            }
        }
        WriteLine(L"没有找到命令「" + name + L"」的详细用法，输入 /? 看全部。");
    }

    void PrintDetailedHelp()
    {
        WriteLine(L"========== 控制台详细用法 ==========");
        for (const CommandDoc& doc : kDocs)
        {
            WriteLine(L"");
            WriteLine(std::wstring(L"【") + doc.name + L"】");
            WriteLine(doc.detail);
        }
        WriteLine(L"");
        WriteLine(L"========== 通用 ==========");
        WriteLine(L"F12 开关控制台；Tab 补全命令和参数（多候选反复按 Tab 轮换）；↑↓ 翻历史命令。");
        WriteLine(L"配置文件在 %APPDATA%\\WindowsProject1\\config.ini，输入 config 看完整路径。");
        WriteLine(L"双重验证：打开控制台输密钥，敏感命令末尾还要再带一次密钥；");
        WriteLine(L"gconsole 打开图形控制台（也要验密钥）。程序不提供常规关闭方式，唯一退出途径是 exit。");
    }
}
