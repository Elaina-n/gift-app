#include "ConsoleInternal.h"
#include "BlueScreen.h"
#include "TaskmgrWatch.h"
#include "Config.h"
#include "MainInternal.h"
#include "AutoStart.h"
#include "AccessKey.h"

#include <string>

// 各条控制台命令的具体实现。命令的解析和分派在 ConsoleInput.cpp，
// 帮助文案在 ConsoleHelp.cpp，这里只放「执行一条命令要做什么」。

namespace ConsoleInternal
{
    // bsod：蓝屏玩笑的收场方式，只能在这里改，主界面没有任何入口
    void ExecuteBsod(const std::wstring& arg)
    {
        if (arg.empty())
        {
            WriteLine(L"当前蓝屏模式: " + std::wstring(BlueScreenModeName()));
            WriteLine(L"用法: bsod stop / lock / xp / exit / launch");
            WriteLine(L"第 1 张蓝屏（玩笑版 + 进度）所有模式都一样，");
            WriteLine(L"这里改的是「同不同意」那一问之后的第 2 张：");
            WriteLine(L"  stop  默认：换成真 Win10 中文蓝屏那版排版，定格常驻");
            WriteLine(L"  lock  不换，继续停在玩笑版上定格");
            WriteLine(L"  xp    换成经典「*** 停止: 0x000000F4」等宽排版");
            WriteLine(L"  exit  也是 Win10 那版，但定格一秒后结束本程序，桌面不受影响");
            WriteLine(L"  launch 同 exit，但先启动 [bsod] launch 配的外部程序再退出");
            WriteLine(L"          bsod launch <路径>  设路径并切到 launch 模式");
            WriteLine(L"          bsod launch clear   清空路径（没路径时只退出，不启动）");
            WriteLine(L"复原方式：右下角连点五下（之后演一幕「重新启动」）。");
            WriteLine(L"全是自绘画面，进度卡在 91%、藏光标和主窗口、最后那个重启，");
            WriteLine(L"都不会真的重启或关机系统。");
        }
        else if (arg == L"lock")
        {
            SetBlueScreenMode(BlueScreenMode::Lock);
            SaveBsodConfig();
            WriteLine(L"蓝屏模式已设为 lock（第 2 张继续用玩笑版定格）");
        }
        else if (arg == L"stop")
        {
            SetBlueScreenMode(BlueScreenMode::Stop);
            SaveBsodConfig();
            WriteLine(L"蓝屏模式已设为 stop（第 2 张换成真 Win10 那版）");
        }
        else if (arg == L"xp")
        {
            SetBlueScreenMode(BlueScreenMode::Xp);
            SaveBsodConfig();
            WriteLine(L"蓝屏模式已设为 xp（第 2 张换成经典 *** 停止 排版）");
        }
        else if (arg == L"exit")
        {
            SetBlueScreenMode(BlueScreenMode::Exit);
            SaveBsodConfig();
            WriteLine(L"蓝屏模式已设为 exit（不同意之后本程序自己结束，只影响本进程）");
        }
        else if (arg.rfind(L"launch", 0) == 0)
        {
            // bsod launch           → 切到 launch 模式（不改路径）
            // bsod launch <路径>    → 设路径并切到 launch 模式
            // bsod launch clear     → 清空路径
            const size_t space = arg.find_first_of(L" \t");
            const std::wstring sub = (space == std::wstring::npos)
                                   ? std::wstring() : arg.substr(space + 1);
            if (!sub.empty())
            {
                if (sub == L"clear")
                {
                    SaveLaunchPath(L"");
                    WriteLine(L"launch 路径已清空（没路径时按 exit 处理，只退出不启动）");
                }
                else
                {
                    SaveLaunchPath(sub);
                    WriteLine(L"launch 路径已设为: " + sub);
                }
            }
            SetBlueScreenMode(BlueScreenMode::Launch);
            SaveBsodConfig();
            const std::wstring path = LoadLaunchPath();
            WriteLine(L"蓝屏模式已设为 launch（定格一秒后"
                      + (path.empty() ? std::wstring(L"直接退出") : (L"启动 " + path + L" 再退出"))
                      + L"）");
        }
        else
        {
            WriteLine(L"没这个模式: " + arg + L"（stop / lock / xp / exit / launch）");
        }
    }

    // opacity / trans：主窗口透明度
    void ExecuteOpacity(const std::wstring& arg)
    {
        if (arg.empty())
        {
            const int current = actions.getOpacity ? actions.getOpacity() : 100;
            WriteLine(L"当前不透明度: " + std::to_wstring(current) + L"%");
            WriteLine(L"用法: opacity <10-100>  或 opacity reset");
        }
        else if (arg == L"reset")
        {
            if (actions.setOpacity)
            {
                actions.setOpacity(100);
                WriteLine(L"不透明度已恢复为 100%");
            }
            else
            {
                WriteLine(L"（透明度接口未注册）");
            }
        }
        else
        {
            const int percent = _wtoi(arg.c_str());
            if (percent < 10 || percent > 100)
            {
                WriteLine(L"范围应为 10~100（不允许全透明，否则窗口会找不到）");
            }
            else if (actions.setOpacity)
            {
                actions.setOpacity(percent);
                WriteLine(L"不透明度设为 " + std::to_wstring(percent) + L"%");
            }
            else
            {
                WriteLine(L"（透明度接口未注册）");
            }
        }
    }

    // taskmgr：检测次数 / 启动任务管理器（只检测不关闭，超次数进蓝屏最后阶段）
    void ExecuteTaskmgr(const std::wstring& arg)
    {
        if (arg.empty())
        {
            WriteLine(L"任务管理器检测: 打开超过 " + std::to_wstring(GetTaskmgrMaxOpens())
                      + L" 次进蓝屏最后阶段（当前已计 " + std::to_wstring(GetTaskmgrOpenCount()) + L" 次）");
            if (IsTaskmgrTriggered())
            {
                WriteLine(L"本局已经触发过蓝屏（计数已归零，之后仍会继续检测）");
            }
            WriteLine(L"用法: taskmgr <1-99> / taskmgr open / taskmgr reset");
            WriteLine(L"只检测、不结束任务管理器；改完立即生效，已计的次数不清零");
        }
        else if (arg == L"open")
        {
            if (LaunchTaskManager())
            {
                WriteLine(L"已启动任务管理器（这次不算检测次数，可以直接用它结束本程序）");
            }
            else
            {
                WriteLine(L"启动任务管理器失败（可能被系统策略拦了）");
            }
        }
        else if (arg == L"reset")
        {
            SetTaskmgrMaxOpens(3);
            SaveTaskmgrConfig();
            WriteLine(L"检测次数已恢复为默认 3（第 4 次打开触发）");
        }
        else
        {
            const int count = _wtoi(arg.c_str());
            if (count < 1 || count > 99)
            {
                WriteLine(L"范围应为 1~99");
            }
            else
            {
                SetTaskmgrMaxOpens(count);
                SaveTaskmgrConfig();
                WriteLine(L"检测次数设为 " + std::to_wstring(count)
                          + L"（第 " + std::to_wstring(count + 1) + L" 次打开触发）");
            }
        }
    }

    // sidebar：右侧自定义文字栏，文本存配置文件 [text] sidebar，\n 换行
    void ExecuteSidebar(const std::wstring& arg)
    {
        if (arg.empty())
        {
            if (MainInternal::sidebarText.empty())
            {
                WriteLine(L"文字栏当前为空（不显示）");
            }
            else
            {
                WriteLine(L"当前文字栏内容:");
                WriteLine(MainInternal::sidebarText);
            }
            WriteLine(L"用法: sidebar 第一行\\n第二行  （\\n 换行）");
            WriteLine(L"      sidebar clear  清空并不再显示");
            return;
        }

        if (arg == L"clear")
        {
            MainInternal::sidebarText.clear();
        }
        else
        {
            // 输入里的 \n 两个字符转成真正的换行
            std::wstring text;
            for (size_t i = 0; i < arg.size(); ++i)
            {
                if (arg[i] == L'\\' && i + 1 < arg.size() && arg[i + 1] == L'n')
                {
                    text += L'\n';
                    ++i;
                }
                else
                {
                    text += arg[i];
                }
            }
            MainInternal::sidebarText = text;
        }

        SaveSidebarText(MainInternal::sidebarText);

        // 文字栏出现/消失会改变正文区域，整窗重画一次
        HWND hMain = MainInternal::hMainWnd;
        if (hMain != nullptr && IsWindow(hMain))
        {
            InvalidateRect(hMain, nullptr, FALSE);
        }

        WriteLine(MainInternal::sidebarText.empty()
            ? L"文字栏已清空" : L"文字栏已更新（已存进配置文件）");
    }

    // lines：窗口正文改用外部 txt，改寄语不用重新编译
    void ExecuteLines(const std::wstring& arg)
    {
        if (arg.empty())
        {
            WriteLine(L"寄语来源: " + MainInternal::linesSource);
            WriteLine(L"当前共 " + std::to_wstring(MainInternal::textView.LineCount()) + L" 句");
            WriteLine(L"用法:");
            WriteLine(L"  lines <路径>  指定外部 txt（相对路径按 exe 所在目录）");
            WriteLine(L"  lines reload  重新读一次外部文件（改完 txt 不用重启）");
            WriteLine(L"  lines reset   清掉路径，回退到程序内置的那份");
            WriteLine(L"文件读不到 / 内容为空会自动回退内置资源，不会白屏。");
            WriteLine(L"正文默认字号: config.ini 的 [text] textSize（当前 "
                      + std::to_wstring(LoadTextSizeConfig()) + L"），改完输 lines reload 生效；");
            WriteLine(L"句内可用 <<size=N>> 局部改字号、<<size=>> 恢复默认。");
            return;
        }

        auto reload = [&]() -> bool
        {
            if (actions.reloadLines)
            {
                actions.reloadLines();
                return true;
            }
            WriteLine(L"（寄语重载接口未注册）");
            return false;
        };

        if (arg == L"reset")
        {
            SaveLinesPath(L"");
            if (reload()) WriteLine(L"已清除外部路径，正在回退内置资源");
            return;
        }
        if (arg == L"reload")
        {
            if (reload()) WriteLine(L"已重新读取寄语");
            return;
        }

        SaveLinesPath(arg);
        if (reload())
        {
            WriteLine(L"寄语路径已保存: " + arg);
            WriteLine(L"读不到就自动用内置资源；改完 txt 输 lines reload 立即生效。");
        }
    }

    // autostart：默认关闭；启用时有「计划任务」和「注册表 Run 项」两种方式。
    void ExecuteAutoStart(const std::wstring& arg)
    {
        if (arg.empty())
        {
            WriteLine(IsAutoStartEnabled()
                ? std::wstring(L"开机自启: 已启用（") + AutoStartMethodName() + L"）"
                : std::wstring(L"开机自启: 未启用（默认关闭）"));
            WriteLine(std::wstring(L"当前方式: ") + AutoStartMethodName() +
                      L" [" + AutoStartMethodId() + L"]");
            WriteLine(L"用法: autostart on / off / task / reg");
            WriteLine(L"  task 计划任务（默认）  reg 注册表 Run 项");
            WriteLine(L"两种都只作用于当前用户、不需要管理员；off 会把两种一起清掉。");
            return;
        }
        if (arg == L"on")
        {
            WriteLine(SetAutoStart(true)
                ? std::wstring(L"已启用开机自启（") + AutoStartMethodName() +
                  L"，名称 " + AutoStartValueName() + L"）"
                : std::wstring(L"启用失败：两种方式都没写成"));
            return;
        }
        if (arg == L"off")
        {
            WriteLine(SetAutoStart(false)
                ? L"已关闭开机自启（计划任务和注册表启动项都已清理）"
                : L"清理时出错，请检查任务计划程序和注册表 Run 项");
            return;
        }
        if (arg == L"task" || arg == L"reg")
        {
            SetAutoStartMethodById(arg.c_str());
            WriteLine(std::wstring(L"自启方式已设为 ") + AutoStartMethodName() +
                      L"（" + AutoStartMethodId() + L"），已存进配置文件");
            if (IsAutoStartEnabled())
            {
                // 已经开着自启：先清干净，再按新方式重建，别留下两份
                SetAutoStart(false);
                WriteLine(SetAutoStart(true)
                    ? L"已按新方式重建自启" : L"按新方式重建失败");
            }
            return;
        }
        WriteLine(L"未知参数: " + arg + L"  （只认 on / off / task / reg）");
    }

    // key：查看密钥状态 / 恢复默认。改密钥本身也要带当前密钥（在 Execute 里拦）。
    // 注意：这里绝不回显任何明文密钥，只说「默认 / 已自定义」。
    void ExecuteKey(const std::wstring& arg)
    {
        // 走到这里的「key reset」已经通过了当前密钥校验（Execute 剥掉了末尾密钥）。
        if (arg == L"reset")
        {
            SaveAccessKey(L"");
            WriteLine(L"访问密钥已恢复为默认值");
            return;
        }

        // 带参但既不是 reset：在 Execute 里已被当作「key <新密钥> <当前密钥>」
        // 剥掉末尾密钥，arg 就是新密钥 —— 保存它。
        if (!arg.empty())
        {
            SaveAccessKey(arg);
            WriteLine(L"访问密钥已更新并保存（不回显明文）");
            return;
        }

        // 无参：只看状态
        WriteLine(std::wstring(L"访问密钥: ")
                  + (IsAccessKeyCustomized() ? L"已自定义" : L"默认值"));
        WriteLine(L"双重验证: 打开控制台输一次，敏感命令末尾再带一次");
        WriteLine(L"用法:");
        WriteLine(L"  key                       查看状态（不显示明文）");
        WriteLine(L"  key <新密钥> <当前密钥>    修改密钥（末尾必须是当前密钥）");
        WriteLine(L"  key reset <当前密钥>      恢复默认密钥");
        WriteLine(L"忘记密钥可重编译恢复默认，或看源码 AccessKey.cpp 里的默认值。");
    }

    // 颜色名 → COLORREF，给 accent 命令用（和正文标记的颜色名对齐）
    COLORREF AccentColorName(const std::wstring& name)
    {
        if (name == L"red")    return RGB(0xE0, 0x3A, 0x3A);
        if (name == L"green")  return RGB(0x2E, 0x9E, 0x5B);
        if (name == L"blue")   return RGB(0x3B, 0x82, 0xF6);
        if (name == L"yellow") return RGB(0xD9, 0xA4, 0x1B);
        if (name == L"orange") return RGB(0xE2, 0x7A, 0x22);
        if (name == L"purple" || name == L"violet") return RGB(0x8B, 0x5C, 0xC9);
        if (name == L"pink")   return RGB(0xD9, 0x5A, 0x8C);
        if (name == L"cyan")   return RGB(0x1F, 0x9E, 0xA8);
        if (name == L"gray" || name == L"grey") return RGB(0x7A, 0x84, 0x93);
        if (name == L"black")  return RGB(0x1F, 0x29, 0x37);
        if (name == L"white")  return RGB(0xF5, 0xF7, 0xFA);
        if (name == L"gold")   return RGB(0xC8, 0xA0, 0x3C);
        return 0;
    }

    // accent：主按钮强调色。改色投回 UI 线程，配置层自动存盘。
    void ExecuteAccent(const std::wstring& arg)
    {
        const std::wstring saved = LoadAccentColor();
        if (arg.empty())
        {
            WriteLine(std::wstring(L"主按钮强调色: ")
                      + (saved.empty() ? L"默认蓝" : (L"#" + saved)));
            WriteLine(L"用法: accent <颜色名|#RRGGBB|RRGGBB> / accent reset");
            WriteLine(L"颜色名: red green blue yellow orange purple pink cyan gray black white gold");
            WriteLine(L"改完立即生效并存进配置；hover/按下变体自动算明暗。");
            return;
        }
        if (arg == L"reset" || arg == L"default")
        {
            if (actions.setAccent) actions.setAccent(0);
            WriteLine(L"强调色已恢复默认");
            return;
        }

        // 先按颜色名找，再按十六进制解析
        COLORREF color = AccentColorName(arg);
        if (color == 0)
        {
            color = ParseAccentHex(arg);
        }
        if (color == 0)
        {
            WriteLine(L"无法识别的颜色: " + arg + L"（用颜色名或 6 位十六进制）");
            return;
        }
        if (actions.setAccent)
        {
            actions.setAccent(color);
            WCHAR hex[8] = {};
            wsprintfW(hex, L"#%02X%02X%02X",
                      GetRValue(color), GetGValue(color), GetBValue(color));
            WriteLine(std::wstring(L"强调色已设为 ") + hex + L"（立即生效，已存配置）");
        }
        else
        {
            WriteLine(L"（强调色接口未注册）");
        }
    }
}
