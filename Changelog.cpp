#include "framework.h"
#include "Changelog.h"
#include "WindowsProject1.h"     // IDD_CHANGELOG / IDC_CHANGELOG_TEXT
#include "Theme.h"

#include <string>

// 内置更新日志。按阶段分配版本号，每项标明日期。
// 最新版本号与 .rc 的 FILEVERSION 保持一致（关于框从 exe 自身读取）。

namespace
{
    const wchar_t* const kText =
        L"========================================\r\n"
        L"v1.5.0  2026-12-05（最新）\r\n"
        L"========================================\r\n"
        L"主界面\r\n"
        L"  12-05  右下角按钮 + 校时按钮全部改成纯图形图标（无文字），\r\n"
        L"         鼠标悬停显示功能名 tooltip；图标换成 Lucide 开源线性素材。\r\n"
        L"  12-05  新增第三档主题「液态玻璃」：流动波浪 + 高光边缘 +\r\n"
        L"         Win11 亚克力背景（自绘波浪带缓存，不卡顿）。\r\n"
        L"扫雷\r\n"
        L"  12-05  新增难度系统：初级 9x9/10、中级 16x16/40、高级 16x30/99，\r\n"
        L"         另可自定义行/列/雷数（不设用户可见限制）。\r\n"
        L"  12-05  绘制优化：GDI 对象缓存 + 棋盘位图缓存 + 计时器局部刷新，\r\n"
        L"         大棋盘不再卡顿。\r\n"
        L"  12-05  修复 60x60 大棋盘踩雷后崩溃：空白展开改迭代、限制窗口尺寸、\r\n"
        L"         缓存位图创建失败时降级直绘。\r\n"
        L"  12-05  修复重新开始按钮在游戏结束后失效；修复高 DPI 下 UI 错位。\r\n"
        L"  12-05  踩雷后弹出与任务管理器同款的「杂鱼」嘲讽窗。\r\n"
        L"其它\r\n"
        L"  12-05  设置框的「用户协议」按钮改为直接打开恶搞协议框。\r\n"
        L"\r\n"
        L"========================================\r\n"
        L"v1.4.0  2026-12-04\r\n"
        L"========================================\r\n"
        L"启动流程\r\n"
        L"  12-04  启动时改为四连弹窗：免责声明（强看 5 秒）→ 是否同意确认\r\n"
        L"         （强看 3 秒）→ 用户协议（强看 3 秒 + 整蛊）→ 主界面。\r\n"
        L"  12-04  免责声明 / 确认窗的「同意」按钮先禁用并显示倒计时，归零后可点；\r\n"
        L"         不同意直接关闭程序。从设置里打开协议也走完整链。\r\n"
        L"任务管理器\r\n"
        L"  12-04  图形控制台新增两个入口：打开系统任务管理器、自写任务管理器。\r\n"
        L"  12-04  自写任务管理器：真列进程（名称/PID/内存），真能结束进程；\r\n"
        L"         带搜索框（实时过滤名称或 PID）、刷新、整行选中、主题配色。\r\n"
        L"  12-04  安全约束：禁止结束本程序与系统关键进程；尝试结束自己时\r\n"
        L"         弹「杂鱼~~想干什么？」整蛊窗。\r\n"
        L"  12-04  修复「打开任务管理器失败」：CreateProcess 命令行改用可写缓冲区，\r\n"
        L"         并加 ShellExecute 兜底。\r\n"
        L"扫雷\r\n"
        L"  12-04  主界面右下角新增「扫雷」按钮：9x9 / 10 雷，左键翻、右键旗，\r\n"
        L"         首次点击安全、计时、胜负判定、重新开始，纯游戏不联动整蛊。\r\n"
        L"\r\n"
        L"========================================\r\n"
        L"v1.3.0  2026-12-04\r\n"
        L"========================================\r\n"
        L"设置与外观\r\n"
        L"  12-04  主界面右下角新增「设置」窗口：可改主按钮强调色、\r\n"
        L"         正文默认字号、不透明度、日间/夜间模式，即时生效并保存。\r\n"
        L"  12-04  强调色可配置：8 种预设色块 + 自定义 #RRGGBB，\r\n"
        L"         hover/按下变体自动算明暗；只影响主按钮。\r\n"
        L"  12-04  修复设置窗口的经典外观，按钮统一为自绘圆角风格。\r\n"
        L"控制台\r\n"
        L"  12-04  F12 同时弹出文本控制台 + 图形控制台，两者均需访问密钥。\r\n"
        L"  12-04  新增图形控制台（gconsole）：状态、下一句、历史对话、\r\n"
        L"         同步时间、关于、日夜切换、透明度、任务管理器检测次数、\r\n"
        L"         配置路径、退出（二次验证）。\r\n"
        L"  12-04  敏感命令（exit/install/uninstall/autostart）二次验证：\r\n"
        L"         打开控制台验一次，执行时末尾再带一次密钥。\r\n"
        L"  12-04  新增 accent 命令改强调色；config 显示当前全部配置。\r\n"
        L"蓝屏\r\n"
        L"  12-04  新增第 5 种收场模式 launch：定格约一秒后启动指定外部程序，\r\n"
        L"         再结束本程序。用 bsod launch <路径> 设置，存 [bsod] launch。\r\n"
        L"其它\r\n"
        L"  12-04  设置里新增「更新日志」，可查看本完整历史。\r\n"
        L"\r\n"
        L"========================================\r\n"
        L"v1.2.0  2026-12-04（上午）\r\n"
        L"========================================\r\n"
        L"  12-04  正文支持行内样式标记：<<color=颜色名|#RRGGBB|default>>、\r\n"
        L"         <<size=N|default>>、<<reset>>，可局部改颜色/字号（12 个颜色名）。\r\n"
        L"  12-04  新增正文默认字号配置项 [text] textSize（6~96），\r\n"
        L"         行内 <<size=>> 可覆盖；时钟字号不受影响。\r\n"
        L"  12-04  关于框放大并显示用法说明（正文标记语法 + 控制台用法）。\r\n"
        L"  12-04  网络校时改用 time.windows.com，显示时间额外 +1.8 秒\r\n"
        L"         （只影响网络校时路径，本地时间不变）。\r\n"
        L"\r\n"
        L"========================================\r\n"
        L"v1.1.0  2026-11-08\r\n"
        L"========================================\r\n"
        L"  11-08  新增首次运行说明卡（介绍 F12/exit/按钮位置，intro 可重看）。\r\n"
        L"  11-08  单实例：重复启动只激活已有窗口，不另开一个。\r\n"
        L"  11-08  正文改为打字机逐字显示。\r\n"
        L"  11-08  支持运行时外置 txt：lines <路径>/reload/reset，\r\n"
        L"         改文案不用重启或重编译（默认仍读内置）。\r\n"
        L"  11-08  任务管理器检测改为全程持续检查，每次重新出现都重新计数；\r\n"
        L"         超次数直接进蓝屏最后阶段，蓝屏后计数归零、下轮从头攒。\r\n"
        L"  11-08  嘲讽文案扩到 46 条随机池，洗牌袋算法（同轮不重复）。\r\n"
        L"  11-08  新增独立「警告」通牒窗（第 3/3 次嘲讽后弹出）。\r\n"
        L"  11-08  加入版本资源（1.0.0.0），关于框显示版本/构建日期/配置路径。\r\n"
        L"  11-08  新增 about 命令、开机自启（autostart on/off）、\r\n"
        L"         install/uninstall（复制到 LOCALAPPDATA 并可一键撤销）；\r\n"
        L"         自启默认用计划任务，失败自动回退注册表。\r\n"
        L"  11-08  新增 /? 详细用法，<命令> /? 可看单条说明。\r\n"
        L"  11-08  新增访问密钥：默认 gift2026，key 命令可改，\r\n"
        L"         敏感命令需带密钥；配置只存 SHA-256 哈希不存明文。\r\n"
        L"\r\n"
        L"========================================\r\n"
        L"v1.0.0  2026-11-06 ~ 11-07\r\n"
        L"========================================\r\n"
        L"窗口与正文\r\n"
        L"  11-06  主窗口标题「学长给你们的礼物」；启动即弹用户协议。\r\n"
        L"  11-06  协议三条：必须同意叫杂鱼 / 仅学习交流 / QQ 247855676；\r\n"
        L"         点不同意会被改成同意（玩笑逻辑）。\r\n"
        L"  11-06  正文区显示寄语，单行轮播改为手动「下一句」按钮切换。\r\n"
        L"  11-06  界面现代化：渐变背景、圆角自绘按钮、双缓冲消除闪烁。\r\n"
        L"  11-06  正文到末句不再循环；新增「历史对话」查看已读句子。\r\n"
        L"  11-06  窗口最小尺寸 640×440，右下角可拖拽缩放把手。\r\n"
        L"  11-06  新增日间/夜间主题切换按钮。\r\n"
        L"  11-06  右侧新增自定义文字栏，可配置换行内容。\r\n"
        L"时间\r\n"
        L"  11-06  左上角时间显示：优先联网校时，断网回退本地；\r\n"
        L"         异步校时（启动先显示本地+校准中），定时每小时同步；\r\n"
        L"         时间下方「同步时间」按钮可手动校时。\r\n"
        L"控制台\r\n"
        L"  11-06  F12 弹出程序内自绘控制台：help/status/theme/sync/clear/hide；\r\n"
        L"         新增 exit 强制退出（唯一退出途径）、opacity 调透明度、\r\n"
        L"         Tab 补全与 ↑↓ 历史命令、config 查看配置。\r\n"
        L"  11-06  移除顶部菜单栏；封掉所有常规关闭方式（×/Alt+F4/系统菜单）。\r\n"
        L"蓝屏玩笑\r\n"
        L"  11-06  点不同意触发全屏蓝屏玩笑（不可关闭），进度卡 91% 后\r\n"
        L"         问「同不同意」，再点不同意换真 Win10 蓝屏排版 + 二维码。\r\n"
        L"  11-06  蓝屏到 100% 全自动走完（约 13 秒），含 Win10 风重启动画。\r\n"
        L"  11-06  bsod 模式：stop（默认）/lock/xp（经典 STOP）/exit。\r\n"
        L"其它\r\n"
        L"  11-06  任务管理器检测：打开超 3 次触发蓝屏，前几次弹嘲讽窗。\r\n"
        L"  11-06  配置持久化（主题/透明度/蓝屏模式/检测次数，改动即写）。\r\n"
        L"  11-06  Release 改用静态运行库，单文件可发布不缺 DLL；\r\n"
        L"         提供 publish.bat 一键打包与可选安装包。\r\n"
        L"\r\n"
        L"========================================\r\n"
        L"说明\r\n"
        L"========================================\r\n"
        L"所有蓝屏、进度、重启动画都是本程序自绘画面，\r\n"
        L"不会真的蓝屏、重启或关机系统，也不影响其它程序。\r\n"
        L"程序不提供常规关闭方式，唯一退出途径是控制台 exit 命令。\r\n";

    INT_PTR CALLBACK ChangelogProc(HWND hDlg, UINT message,
                                   WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER(lParam);
        switch (message)
        {
        case WM_INITDIALOG:
            ApplyWindowTheme(hDlg);
            SetDlgItemTextW(hDlg, IDC_CHANGELOG_TEXT, kText);
            return (INT_PTR)TRUE;

        case WM_DRAWITEM:
            {
                const DRAWITEMSTRUCT* item =
                    reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
                if (item != nullptr && item->CtlType == ODT_BUTTON)
                {
                    FillRect(item->hDC, &item->rcItem, GetSurfaceBrush());
                    WCHAR szText[64] = L"";
                    GetWindowTextW(item->hwndItem, szText, _countof(szText));
                    DrawRoundedButton(item->hDC, item->rcItem, szText,
                                      ButtonLook::Secondary, false,
                                      (item->itemState & ODS_SELECTED) != 0);
                    return (INT_PTR)TRUE;
                }
            }
            break;

        case WM_CTLCOLORDLG:
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT:
            SetBkColor(reinterpret_cast<HDC>(wParam), ColorSurface());
            SetTextColor(reinterpret_cast<HDC>(wParam), ColorText());
            return reinterpret_cast<INT_PTR>(GetSurfaceBrush());

        case WM_COMMAND:
            if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)
            {
                EndDialog(hDlg, IDOK);
                return (INT_PTR)TRUE;
            }
            break;
        }
        return (INT_PTR)FALSE;
    }
}

const wchar_t* GetChangelogText()
{
    return kText;
}

void ShowChangelogDialog(HINSTANCE hInstance, HWND hOwner)
{
    DialogBox(hInstance, MAKEINTRESOURCE(IDD_CHANGELOG), hOwner, ChangelogProc);
}
