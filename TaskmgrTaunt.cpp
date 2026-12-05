#include "framework.h"
#include "TaskmgrInternal.h"
#include "Resource.h"
#include "Theme.h"

#include <vector>    // 洗牌袋
#include <random>    // std::mt19937 / uniform_int_distribution
#include <utility>   // std::swap

// 任务管理器的两个小窗：每次检测到“新打开”弹出的嘲讽窗，
// 以及本轮最后一次之后补的「最后通牒」窗。
// 都用 CreateDialog 非阻塞挂在主窗口上，500ms 检测定时器不会因此停摆。
// 检测、计数和定时器在 TaskmgrWatch.cpp，这里只管界面。

namespace
{
    // 嘲讽小窗：一句正文 + 一个「知道了」，超时没人理自动消失。
    // 不用 MessageBox —— 那个是系统灰底，和程序自己的日间/夜间主题不搭。
    const UINT_PTR kTauntTimer = 0xB5D7;
    const UINT     kTauntTimeoutMs = 10000;
    HWND    g_hTaunt = nullptr;
    wchar_t g_szTaunt[128] = L"";

    // 嘲讽文案池：每条都带「杂鱼」，用洗牌袋轮流抽，每条出现次数均等。
    // 句尾不写次数，由 ShowOpenTaunt 统一附上「（x/y）」，方便看出还差几次进蓝屏。
    // 文案都控制在两行以内 —— IDD_TAUNT 的 CTEXT 只有 220x24，太长会被裁掉。
    // 池子尽量大（40+），一轮洗牌才发完，短时间很难看出重复。
    const wchar_t* const kTaunts[] =
    {
        L"杂鱼☆又想关我？任务管理器是摆设哦~",
        L"杂鱼~ 手速不错，可惜点的是空气（笑）",
        L"杂鱼，Ctrl+Shift+Esc 也救不了你 o~~~",
        L"杂鱼★ 别挣扎了，窗口它不听你的~",
        L"杂鱼，第几次了？要不我帮你数着♪",
        L"杂鱼orz 任务管理器又被我按回去了",
        L"杂鱼…… 这玩意儿是给人类用的哦？",
        L"杂鱼，再开一次我就当你是在撒娇啦~",
        L"杂鱼☆ 关不掉的啦，乖乖看我表演~",
        L"杂鱼，你这个「结束任务」按得真可爱♪",
        L"杂鱼☆ 你按的是「结束任务」还是「开始撒娇」？",
        L"杂鱼，Alt+F4 在我这儿是装饰键哦~",
        L"杂鱼orz 又双叒叕来了，累不累呀？",
        L"杂鱼★ 进程列表里怎么找不到我呀~",
        L"杂鱼，别找了，我不在那一栏里♪",
        L"杂鱼，你的右键菜单在发抖呢（笑）",
        L"杂鱼~ 要不要我给你递张纸巾？",
        L"杂鱼☆ 这波操作我给满分，勇气可嘉~",
        L"杂鱼，任务管理器都替你尴尬了……",
        L"杂鱼★ 再点一次，我就当你在鼓掌♪",
        L"杂鱼，你和小窗口的缘分到此为止~",
        L"杂鱼orz 关我？先问问蓝屏同不同意~",
        L"杂鱼，鼠标都磨热了吧，歇会儿？",
        L"杂鱼☆ 你的「结束任务」是复读机吗？",
        L"杂鱼，这么喜欢我，直说嘛 o~~~",
        L"杂鱼★ 别费劲了，我焊死在这儿了~",
        L"杂鱼，进度条都比你有耐心♪",
        L"杂鱼…… 又来了？要不要办张会员卡？",
        L"杂鱼，你按得越急，我笑得越开心~",
        L"杂鱼☆ 系统都看不下去了，真的~",
        L"杂鱼，快捷键背得挺熟，可惜没用♪",
        L"杂鱼orz 又是你，今天第几回了？",
        L"杂鱼★ 要不要我教你正确的关机姿势~",
        L"杂鱼，别瞪了，屏幕不会害羞的（笑）",
        L"杂鱼，你这执念，我记小本本上了♪",
        L"杂鱼☆ 关不掉是常态，习惯就好~",
        L"杂鱼，任务管理器它自己也救不了自己~",
        L"杂鱼★ 再试一次？我给你倒计时 o~~~",
        L"杂鱼，你的毅力和你的运气成反比呢♪",
        L"杂鱼…… 好了好了，别闹，去看蓝屏~",
        L"杂鱼，Task Manager? Never heard of it~♪",
        L"杂鱼★ Press any key... 也没用哦 o~~~",
        L"杂鱼，Error 404：你的胜率未找到~",
        L"杂鱼☆ Game Over? 那是给杂鱼看的~",
        L"杂鱼♪ まだまだだね~ 再练练？",
        L"杂鱼★ ざこちゃん、おつかれ～ o~~~",
    };
    const size_t kTauntCount = _countof(kTaunts);

    // 洗牌袋：把 0..N-1 打乱，依次发完再重洗。
    // 每轮 N 次触发里每条恰好出现一次，概率绝对均等；
    // 独立随机虽然「理论均匀」，但十来次里某条一直抽不到很常见，
    // 观感上就是「有些文本概率不高」，而且还得靠顺延去躲重复。
    std::vector<size_t> g_tauntBag;
    size_t g_bagPos = 0;                // 袋子一开始是空的，首次调用会洗牌
    int    g_lastTauntIndex = -1;

    void ReshuffleTauntBag()
    {
        g_tauntBag.resize(kTauntCount);
        for (size_t i = 0; i < kTauntCount; ++i)
        {
            g_tauntBag[i] = i;
        }

        // 引擎只播种一次，之后每次重洗接着往下走，序列不重复
        static std::mt19937 rng(static_cast<unsigned>(GetTickCount64()));
        for (size_t i = kTauntCount; i > 1; --i)
        {
            std::uniform_int_distribution<size_t> dist(0, i - 1);
            const size_t j = dist(rng);
            std::swap(g_tauntBag[i - 1], g_tauntBag[j]);
        }

        // 跨轮也别撞车：上一轮最后一条正好被洗到新一轮第一位就换掉
        if (kTauntCount > 1 &&
            static_cast<int>(g_tauntBag[0]) == g_lastTauntIndex)
        {
            std::swap(g_tauntBag[0], g_tauntBag[1]);
        }
        g_bagPos = 0;
    }

    const wchar_t* PickTaunt()
    {
        if (kTauntCount == 0)
        {
            return L"杂鱼~";
        }
        if (g_bagPos >= g_tauntBag.size())
        {
            ReshuffleTauntBag();
        }

        const size_t index = g_tauntBag[g_bagPos++];
        g_lastTauntIndex = static_cast<int>(index);
        return kTaunts[index];
    }

    INT_PTR CALLBACK TauntDlgProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER(lParam);

        switch (message)
        {
        case WM_INITDIALOG:
            ApplyWindowTheme(hDlg);
            SetDlgItemTextW(hDlg, IDC_TAUNT_TEXT, g_szTaunt);
            SetTimer(hDlg, kTauntTimer, kTauntTimeoutMs, nullptr);
            return (INT_PTR)TRUE;

        case WM_TIMER:
            if (wParam == kTauntTimer)
            {
                KillTimer(hDlg, kTauntTimer);
                EndDialog(hDlg, IDOK);
                return (INT_PTR)TRUE;
            }
            return (INT_PTR)FALSE;

        case WM_CTLCOLORDLG:
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
        {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetBkColor(hdc, ColorSurface());
            SetTextColor(hdc, ColorText());
        }
        return reinterpret_cast<INT_PTR>(GetSurfaceBrush());

        case WM_DRAWITEM:
        {
            const DRAWITEMSTRUCT* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (item != nullptr && item->CtlType == ODT_BUTTON)
            {
                FillRect(item->hDC, &item->rcItem, GetSurfaceBrush());

                WCHAR szText[64] = L"";
                GetWindowTextW(item->hwndItem, szText, _countof(szText));

                DrawRoundedButton(item->hDC, item->rcItem, szText, ButtonLook::Primary, false,
                    (item->itemState & ODS_SELECTED) != 0);
                return (INT_PTR)TRUE;
            }
        }
        break;

        case WM_COMMAND:
            if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)
            {
                KillTimer(hDlg, kTauntTimer);
                EndDialog(hDlg, IDOK);
                return (INT_PTR)TRUE;
            }
            break;

        case WM_CLOSE:
            KillTimer(hDlg, kTauntTimer);
            EndDialog(hDlg, IDOK);
            return (INT_PTR)TRUE;

        case WM_DESTROY:
            g_hTaunt = nullptr;     // 超时/关闭后清掉句柄，免得留着野指针
            return (INT_PTR)TRUE;
        }

        return (INT_PTR)FALSE;
    }

    // 同一时间最多一个小窗：上一个还没消失就换句话、重新计时，不叠第二个。
    void ShowTaunt(const wchar_t* text)
    {
        if (g_hTaunt != nullptr && IsWindow(g_hTaunt))
        {
            lstrcpynW(g_szTaunt, text, _countof(g_szTaunt));
            SetDlgItemTextW(g_hTaunt, IDC_TAUNT_TEXT, g_szTaunt);
            SetTimer(g_hTaunt, kTauntTimer, kTauntTimeoutMs, nullptr);
            SetWindowPos(g_hTaunt, HWND_TOPMOST, 0, 0, 0, 0,
                SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
            return;
        }

        lstrcpynW(g_szTaunt, text, _countof(g_szTaunt));
        g_hTaunt = CreateDialogW(TaskmgrInternal::hInst, MAKEINTRESOURCEW(IDD_TAUNT),
                                 TaskmgrInternal::hMain, TauntDlgProc);
        if (g_hTaunt != nullptr)
        {
            SetWindowPos(g_hTaunt, HWND_TOPMOST, 0, 0, 0, 0,
                SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        }
    }

    // 「最后通牒」：最后一次嘲讽弹窗之后再补一个，只有一个「确定」按钮。
    // 和嘲讽窗一样用 CreateDialog 非阻塞，不启动嵌套模态消息循环，
    // 500ms 检测定时器照常跑。嘲讽窗是 TOPMOST，所以这个也得置顶才盖得住。
    HWND g_hWarn = nullptr;

    INT_PTR CALLBACK WarnDlgProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER(lParam);

        switch (message)
        {
        case WM_INITDIALOG:
            ApplyWindowTheme(hDlg);
            SetWindowPos(hDlg, HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
            return (INT_PTR)TRUE;

        case WM_CTLCOLORDLG:
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
        {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetBkColor(hdc, ColorSurface());
            SetTextColor(hdc, ColorText());
        }
        return reinterpret_cast<INT_PTR>(GetSurfaceBrush());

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
                                  ButtonLook::Primary, false,
                                  (item->itemState & ODS_SELECTED) != 0);
                return (INT_PTR)TRUE;
            }
        }
        break;

        case WM_COMMAND:
            if (LOWORD(wParam) == IDOK)
            {
                DestroyWindow(hDlg);
                return (INT_PTR)TRUE;
            }
            break;

        case WM_CLOSE:
            DestroyWindow(hDlg);      // 标题栏 × 也当作「确定」
            return (INT_PTR)TRUE;

        case WM_DESTROY:
            g_hWarn = nullptr;
            return (INT_PTR)TRUE;
        }

        return (INT_PTR)FALSE;
    }
}

namespace TaskmgrInternal
{
    void ShowOpenTaunt(int count, int maxOpens)
    {
        WCHAR szText[128] = L"";
        wsprintfW(szText, L"%s（%d/%d）", PickTaunt(), count, maxOpens);
        ShowTaunt(szText);
    }

    void ShowCustomTaunt(const wchar_t* text)
    {
        ShowTaunt(text);
    }

    void ShowWarnDialog()
    {
        if (g_hWarn != nullptr && IsWindow(g_hWarn))
        {
            SetWindowPos(g_hWarn, HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
            return;                 // 已经开着就顶到前面，不叠第二个
        }
        g_hWarn = CreateDialogW(hInst, MAKEINTRESOURCEW(IDD_TAUNT_WARN),
                                hMain, WarnDlgProc);
    }

    void CloseTauntDialogs()
    {
        if (g_hTaunt != nullptr && IsWindow(g_hTaunt))
        {
            DestroyWindow(g_hTaunt);
        }
        g_hTaunt = nullptr;

        if (g_hWarn != nullptr && IsWindow(g_hWarn))
        {
            DestroyWindow(g_hWarn);
        }
        g_hWarn = nullptr;
    }
}
