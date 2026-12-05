#include "ConsoleInternal.h"
#include "MainInternal.h"
#include "Config.h"
#include "Install.h"
#include "AccessKey.h"

#include <string>
#include <vector>

// 控制台输入层：一行文字的解析、历史记录、Tab 补全，以及按命令名分派。
// 命令动作在 ConsoleCommands.cpp，帮助文案在 ConsoleHelp.cpp。
// kCommands 是 Tab 补全候选的唯一来源 —— 加新命令记得同步这里和 Execute。

namespace ConsoleInternal
{
    // 命令清单（补全候选的唯一来源；加新命令记得同步这里和 Execute）
    const wchar_t* kCommands[] =
    {
        L"help", L"status", L"theme", L"sync", L"clear",
        L"hide", L"opacity", L"trans", L"accent", L"bsod", L"taskmgr", L"config", L"sidebar", L"center", L"intro", L"about", L"autostart", L"install", L"uninstall", L"lines",
        L"key", L"gconsole", L"graphical", L"exit", L"quit", L"forcequit", L"/?",
    };

    // 带参数的命令的子命令/参数候选（Tab 补全第二个词用）
    const wchar_t* kBsodArgs[] = { L"stop", L"lock", L"xp", L"exit", L"launch" };
    const wchar_t* kKeyArgs[]    = { L"reset" };
    const wchar_t* kAccentArgs[] = { L"reset" };
    const wchar_t* kOpacityArgs[] = { L"reset" };
    const wchar_t* kTaskmgrArgs[] = { L"open", L"reset" };
    const wchar_t* kSidebarArgs[] = { L"clear" };
    const wchar_t* kLinesArgs[]   = { L"reset", L"reload" };
    const wchar_t* kAutoStartArgs[] = { L"on", L"off", L"task", L"reg" };

    // ---- ↑↓ 历史 ----
    std::vector<std::wstring> g_history;    // 旧 → 新
    int          g_historyIndex = -1;       // -1 = 不在浏览历史
    std::wstring g_historySaved;            // 按 ↑ 之前正在输入的内容，按 ↓ 到底时还原

    // ---- Tab 补全 ----
    std::wstring g_lastPrefix;              // 本轮补全的输入前缀
    std::wstring g_lastContext;             // 本轮补全时的完整输入（含命令名和空格）
    std::wstring g_lastCompleted;           // 上一次 Tab 填进去的结果（判断是否在连续轮换）
    int          g_completionIndex = -1;

    void ResetInputState()
    {
        g_completionIndex = -1;
        g_historyIndex = -1;
        g_historySaved.clear();
    }

    // 取出命令后面的参数并去掉两端空白
    std::wstring CommandArg(const std::wstring& cmd)
    {
        std::wstring arg;
        const size_t pos = cmd.find_first_of(L" \t");
        if (pos != std::wstring::npos)
        {
            arg = cmd.substr(pos + 1);
        }
        while (!arg.empty() && (arg.front() == L' ' || arg.front() == L'\t'))
        {
            arg.erase(arg.begin());
        }
        while (!arg.empty() && (arg.back() == L' ' || arg.back() == L'\t'))
        {
            arg.pop_back();
        }
        return arg;
    }

    // 敏感命令：打开控制台已验一次，执行时还要在末尾带一次密钥（二次验证）。
    // key 带参（改密钥 / reset）同样要带旧密钥。
    bool IsSensitiveCommand(const std::wstring& head)
    {
        return head == L"exit" || head == L"quit" || head == L"forcequit"
            || head == L"install" || head == L"uninstall" || head == L"autostart";
    }

    void Execute(HWND hInput)
    {
        WCHAR buf[256] = {};
        GetWindowTextW(hInput, buf, _countof(buf));

        std::wstring cmd(buf);
        while (!cmd.empty() && (cmd.front() == L' ' || cmd.front() == L'\t'))
        {
            cmd.erase(cmd.begin());
        }
        while (!cmd.empty() && (cmd.back() == L' ' || cmd.back() == L'\t'))
        {
            cmd.pop_back();
        }
        if (cmd.empty())
        {
            return;
        }

        // 执行了命令，补全和历史的浏览状态都复位
        ResetInputState();

        // ---- 打开密码验证：未通过时，输入的一切都当作密钥，不执行命令 ----
        if (!g_authenticated)
        {
            const std::wstring typed(buf);
            SetWindowTextW(hInput, L"");
            if (IsAccessKeyValid(typed))
            {
                g_authenticated = true;
                // 取消密码模式，恢复正常显示
                SendMessageW(hInput, EM_SETPASSWORDCHAR, 0, 0);
                InvalidateRect(hInput, nullptr, TRUE);
                WriteLine(L"验证通过 · 控制台已解锁");
                WriteLine(L"输入 help 查看命令 · Tab 补全 · ↑↓ 历史");
            }
            else
            {
                WriteLine(L"密钥错误，请重新输入（不回显、不记历史）");
            }
            return;
        }

        // <命令> /?（也认 -h / --help）：查用法不算敏感操作，提前处理且不验密钥。
        const size_t helpSpace = cmd.find_first_of(L" \t");
        if (helpSpace != std::wstring::npos)
        {
            const std::wstring helpArg = CommandArg(cmd);
            if (helpArg == L"/?" || helpArg == L"-h" || helpArg == L"--help")
            {
                WriteLine(L"> " + cmd);
                SetWindowTextW(hInput, L"");
                const std::wstring head = cmd.substr(0, helpSpace);
                if (head == L"help" || head == L"?" || head == L"/?")
                {
                    PrintDetailedHelp();
                }
                else
                {
                    PrintCommandHelp(head);
                }
                return;
            }
        }

        // 命令名（第一个词）
        const size_t headEnd = cmd.find_first_of(L" \t");
        const std::wstring head = (headEnd == std::wstring::npos)
                                ? cmd : cmd.substr(0, headEnd);

        // 二次验证：敏感命令 + 改密钥，执行时末尾还要带一次密钥。
        // 打开控制台那次验证只是进门，关键操作仍要单独确认。
        const bool needKey = IsSensitiveCommand(head)
                          || (head == L"key" && headEnd != std::wstring::npos);

        std::wstring cleanCmd = cmd;
        if (needKey)
        {
            const size_t lastSpace = cmd.find_last_of(L" \t");
            const std::wstring supplied = (lastSpace != std::wstring::npos
                                          && lastSpace + 1 < cmd.size())
                                        ? cmd.substr(lastSpace + 1) : std::wstring();

            if (!IsAccessKeyValid(supplied))
            {
                WriteLine(L"访问密钥错误或缺失，命令未执行（关键操作需二次验证）");
                WriteLine(L"用法: " + head + L" ... <当前密钥>  （输 key 看说明）");
                SetWindowTextW(hInput, L"");
                return;
            }

            cleanCmd = (lastSpace == std::wstring::npos)
                     ? std::wstring() : cmd.substr(0, lastSpace);
            while (!cleanCmd.empty()
                   && (cleanCmd.back() == L' ' || cleanCmd.back() == L'\t'))
            {
                cleanCmd.pop_back();
            }
        }

        // 记历史：key 只记命令名，不把新密钥存进 ↑↓ 历史
        const std::wstring hist = needKey ? head : cmd;
        if (g_history.empty() || g_history.back() != hist)
        {
            g_history.push_back(hist);
        }

        WriteLine(needKey ? (L"> " + head + L"  [已验证]") : (L"> " + cmd));
        SetWindowTextW(hInput, L"");

        cmd = cleanCmd;

        if (cmd == L"help" || cmd == L"?")
        {
            PrintHelp();
        }
        else if (cmd == L"/?")
        {
            PrintDetailedHelp();
        }
        else if (cmd == L"status")
        {
            if (actions.status) WriteLine(actions.status());
            else WriteLine(L"（状态接口未注册）");
        }
        else if (cmd == L"theme")
        {
            if (actions.toggleTheme)
            {
                actions.toggleTheme();
                WriteLine(L"已切换主题");
            }
        }
        else if (cmd == L"sync")
        {
            if (actions.syncTime)
            {
                actions.syncTime();
                WriteLine(L"已发起网络校时");
            }
        }
        else if (cmd == L"clear")
        {
            SetWindowTextW(hLog, L"");
        }
        else if (cmd.rfind(L"key", 0) == 0)
        {
            ExecuteKey(CommandArg(cmd));
        }
        else if (cmd == L"gconsole" || _wcsicmp(cmd.c_str(), L"graphical console") == 0)
        {
            // 图形控制台：常用只读/切换功能的界面，打开需再输一次密钥。
            // 模态框投回主窗口消息循环弹，不在输入框过程里嵌套。
            if (actions.showGraphicalConsole)
            {
                actions.showGraphicalConsole();
                WriteLine(L"已打开图形控制台");
            }
            else
            {
                WriteLine(L"（图形控制台接口未注册）");
            }
        }
        else if (cmd == L"hide")
        {
            ShowWindow(hConsole, SW_HIDE);
        }
        else if (cmd == L"config")
        {
            WriteLine(ConfigDump());
        }
        else if (cmd == L"intro")
        {
            // 说明卡是模态窗口，不在输入框的窗口过程里直接弹，
            // 由主窗口的消息循环统一处理（和 exit / opacity 同一条原则）。
            if (actions.showIntro)
            {
                actions.showIntro();
                WriteLine(L"已打开使用说明");
            }
            else
            {
                WriteLine(L"（说明卡接口未注册）");
            }
        }
        else if (cmd == L"about")
        {
            // 关于框是模态窗口，同样投回主窗口消息循环，不在输入框过程里嵌套
            if (actions.showAbout)
            {
                actions.showAbout();
                WriteLine(L"已打开关于框");
            }
            else
            {
                WriteLine(L"（关于框接口未注册）");
            }
        }
        else if (cmd.rfind(L"autostart", 0) == 0)
        {
            ExecuteAutoStart(CommandArg(cmd));
        }
        else if (cmd == L"install")
        {
            // 只写当前用户目录、不弹 UAC；执行结果（含路径/失败原因）由模块返回
            WriteLine(InstallToLocal());
        }
        else if (cmd == L"uninstall")
        {
            WriteLine(UninstallLocal());
        }
        else if (cmd.rfind(L"lines", 0) == 0)
        {
            ExecuteLines(CommandArg(cmd));
        }
        else if (cmd.rfind(L"sidebar", 0) == 0)
        {
            ExecuteSidebar(CommandArg(cmd));
        }
        else if (cmd == L"center")
        {
            // 临时开关中间正文，不存配置：重启后恢复显示
            MainInternal::showCenterText = !MainInternal::showCenterText;
            HWND hMain = MainInternal::hMainWnd;
            if (hMain != nullptr && IsWindow(hMain))
            {
                InvalidateRect(hMain, nullptr, FALSE);
            }
            WriteLine(MainInternal::showCenterText
                ? L"中间正文已恢复显示" : L"中间正文已暂时隐藏（再输 center 恢复）");
        }
        else if (cmd.rfind(L"bsod", 0) == 0)
        {
            ExecuteBsod(CommandArg(cmd));
        }
        else if (cmd.rfind(L"taskmgr", 0) == 0)
        {
            ExecuteTaskmgr(CommandArg(cmd));
        }
        else if (cmd == L"exit" || cmd == L"quit" || cmd == L"forcequit")
        {
            if (actions.forceExit)
            {
                WriteLine(L"正在强制结束程序...");
                actions.forceExit();      // 正常不会返回
            }
            else
            {
                WriteLine(L"（强制退出接口未注册）");
            }
        }
        else if (cmd.rfind(L"opacity", 0) == 0 || cmd.rfind(L"trans", 0) == 0)
        {
            ExecuteOpacity(CommandArg(cmd));
        }
        else if (cmd.rfind(L"accent", 0) == 0)
        {
            ExecuteAccent(CommandArg(cmd));
        }
        else
        {
            WriteLine(L"未知命令: " + cmd + L"  （输入 help 查看可用命令）");
        }
    }

    // 补全候选来源：第一个词补命令名；第二个词按命令补子命令/参数。
    // 返回候选列表，prefix 带出本轮真正用来匹配的前缀（轮换时沿用旧的）。
    std::vector<std::wstring> CompletionMatches(const std::wstring& text, std::wstring& prefix)
    {
        std::vector<std::wstring> matches;

        const size_t space = text.find_first_of(L" \t");
        if (space == std::wstring::npos)
        {
            // 还在输命令名
            prefix = text;
            for (const wchar_t* name : kCommands)
            {
                if (std::wstring(name).rfind(prefix, 0) == 0)
                {
                    matches.push_back(name);
                }
            }
            return matches;
        }

        // 已经在输参数：只有带固定子命令的几个命令能补
        const std::wstring command = text.substr(0, space);
        std::wstring arg = text.substr(space + 1);
        while (!arg.empty() && (arg.front() == L' ' || arg.front() == L'\t'))
        {
            arg.erase(arg.begin());
        }
        // 第二个词之后（bsod stop <Tab>）没得补
        if (arg.find_first_of(L" \t") != std::wstring::npos)
        {
            return matches;
        }
        prefix = arg;

        const wchar_t* const* args = nullptr;
        size_t argCount = 0;
        if (command == L"bsod")        { args = kBsodArgs;    argCount = _countof(kBsodArgs); }
        else if (command == L"opacity" || command == L"trans")
                                       { args = kOpacityArgs; argCount = _countof(kOpacityArgs); }
        else if (command == L"taskmgr")  { args = kTaskmgrArgs; argCount = _countof(kTaskmgrArgs); }
        else if (command == L"sidebar")  { args = kSidebarArgs; argCount = _countof(kSidebarArgs); }
        else if (command == L"lines")    { args = kLinesArgs;   argCount = _countof(kLinesArgs); }
        else if (command == L"autostart"){ args = kAutoStartArgs; argCount = _countof(kAutoStartArgs); }
        else if (command == L"key")      { args = kKeyArgs;     argCount = _countof(kKeyArgs); }
        else if (command == L"accent")   { args = kAccentArgs;  argCount = _countof(kAccentArgs); }

        if (args != nullptr)
        {
            for (size_t i = 0; i < argCount; ++i)
            {
                if (std::wstring(args[i]).rfind(prefix, 0) == 0)
                {
                    matches.push_back(args[i]);
                }
            }
        }
        return matches;
    }

    // Tab 补全：命令名和参数都能补。
    // 单个候选：直接补全（命令名带个空格好接着输参数，参数补完光标停末尾）；
    // 多个候选：每次 Tab 轮换一个，第一次把候选列到日志里。
    void DoCompletion(HWND hInput)
    {
        WCHAR buf[256] = {};
        GetWindowTextW(hInput, buf, _countof(buf));
        std::wstring text(buf);

        if (text.empty())
        {
            return;
        }

        // 输入框内容 == 上次 Tab 填进去的结果，说明在连续轮换，沿用旧前缀和旧上下文
        const bool cycling = (g_completionIndex >= 0 && text == g_lastCompleted);

        std::wstring prefix;
        std::vector<std::wstring> matches = CompletionMatches(cycling ? g_lastContext : text, prefix);
        if (cycling)
        {
            prefix = g_lastPrefix;
        }

        if (matches.empty())
        {
            g_completionIndex = -1;
            return;
        }

        // 补全结果 = 上下文里前缀之前的部分 + 候选
        const std::wstring context = cycling ? g_lastContext : text;
        const size_t prefixPos = context.size() >= prefix.size() ? context.size() - prefix.size() : 0;
        const std::wstring head = context.substr(0, prefixPos);
        const bool isCommand = (head.empty());     // 第一个词才是命令名

        if (matches.size() == 1)
        {
            g_completionIndex = -1;
            const std::wstring completed = head + matches[0] + (isCommand ? L" " : L"");
            SetWindowTextW(hInput, completed.c_str());
            SendMessageW(hInput, EM_SETSEL, completed.size(), completed.size());
            return;
        }

        g_lastPrefix = prefix;
        g_lastContext = context;
        if (cycling)
        {
            g_completionIndex = (g_completionIndex + 1) % static_cast<int>(matches.size());
        }
        else
        {
            g_completionIndex = 0;
            // 第一次按 Tab 时把所有候选亮出来，用户心里有数
            std::wstring line = L"候选: ";
            for (size_t i = 0; i < matches.size(); ++i)
            {
                if (i > 0) line += L"  ";
                line += matches[i];
            }
            WriteLine(line);
        }

        const std::wstring completed = head + matches[g_completionIndex];
        g_lastCompleted = completed;
        SetWindowTextW(hInput, completed.c_str());
        SendMessageW(hInput, EM_SETSEL, completed.size(), completed.size());
    }

    // ↑↓ 翻历史命令；按 ↓ 翻到底还原成按 ↑ 之前正在打的内容
    void NavigateHistory(HWND hInput, bool up)
    {
        if (g_history.empty())
        {
            return;
        }

        if (up)
        {
            if (g_historyIndex < 0)
            {
                WCHAR buf[256] = {};
                GetWindowTextW(hInput, buf, _countof(buf));
                g_historySaved = buf;
                g_historyIndex = static_cast<int>(g_history.size()) - 1;
            }
            else if (g_historyIndex > 0)
            {
                --g_historyIndex;
            }
            const std::wstring& item = g_history[g_historyIndex];
            SetWindowTextW(hInput, item.c_str());
            SendMessageW(hInput, EM_SETSEL, item.size(), item.size());
        }
        else
        {
            if (g_historyIndex < 0)
            {
                return;                 // 本来就不在历史里
            }
            if (g_historyIndex + 1 >= static_cast<int>(g_history.size()))
            {
                g_historyIndex = -1;    // 翻到底，还原现场
                SetWindowTextW(hInput, g_historySaved.c_str());
                SendMessageW(hInput, EM_SETSEL, g_historySaved.size(), g_historySaved.size());
            }
            else
            {
                ++g_historyIndex;
                const std::wstring& item = g_history[g_historyIndex];
                SetWindowTextW(hInput, item.c_str());
                SendMessageW(hInput, EM_SETSEL, item.size(), item.size());
            }
        }
    }

    // 拦截输入行的回车/Tab/↑↓；其它按键说明用户改了输入，补全轮换状态作废
    LRESULT CALLBACK InputEditProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
    {
        static WNDPROC s_oldProc = nullptr;
        if (s_oldProc == nullptr)
        {
            // 第一次进来时从 GWLP_USERDATA 拿原过程（子类化时存进去的）
            s_oldProc = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(hWnd, GWLP_USERDATA));
        }

        if (message == WM_KEYDOWN)
        {
            if (wParam == VK_RETURN)
            {
                Execute(hWnd);
                return 0;
            }
            if (wParam == VK_TAB)
            {
                DoCompletion(hWnd);
                return 0;
            }
            if (wParam == VK_UP)
            {
                NavigateHistory(hWnd, true);
                return 0;
            }
            if (wParam == VK_DOWN)
            {
                NavigateHistory(hWnd, false);
                return 0;
            }
            if (wParam != VK_LEFT && wParam != VK_RIGHT)
            {
                g_completionIndex = -1;
            }
        }
        if (message == WM_CHAR && (wParam == VK_RETURN || wParam == L'\t'))
        {
            return 0;
        }
        return CallWindowProcW(s_oldProc, hWnd, message, wParam, lParam);
    }

    // 子类化输入框：原过程存进 GWLP_USERDATA，InputEditProc 第一次被调时取走
    void SubclassInput(HWND hInput)
    {
        WNDPROC old = reinterpret_cast<WNDPROC>(
            SetWindowLongPtrW(hInput, GWLP_WNDPROC,
                              reinterpret_cast<LONG_PTR>(InputEditProc)));
        SetWindowLongPtrW(hInput, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(old));
    }
}
