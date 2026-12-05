#include "framework.h"
#include "GraphicalConsole.h"
#include "WindowsProject1.h"     // IDD_GRAPHICAL_CONSOLE / IDC_GC_*
#include "Theme.h"
#include "Config.h"
#include "AccessKey.h"           // IsAccessKeyValid
#include "TaskmgrWatch.h"        // GetTaskmgrMaxOpens / SetTaskmgrMaxOpens / LaunchTaskManager
#include "OwnTaskmgr.h"          // ShowOwnTaskmgr（自写任务管理器）

#include <string>
#include <utility>

// 图形控制台：常用只读 / 切换功能的图形界面。
// 打开必须先输对访问密钥，验证前功能按钮全部禁用。
// 所有主窗口操作走 ConfigureGraphicalConsole 转发的 ConsoleActions 回调。
// 非模态窗口：和文本控制台并存，可以同时显示、同时操作；
// 点关闭 / × 只隐藏不销毁，再次输 gconsole 直接显示。

namespace
{
    ConsoleActions g_actions;
    bool g_authenticated = false;   // 本次图形控制台是否已验证
    HWND g_hGc = nullptr;           // 图形控制台窗口（单例）

    void SetText(HWND hDlg, int id, const std::wstring& text)
    {
        SetDlgItemTextW(hDlg, id, text.c_str());
    }

    std::wstring GetText(HWND hDlg, int id)
    {
        const int len = GetWindowTextLengthW(GetDlgItem(hDlg, id));
        std::wstring buf(static_cast<size_t>(len) + 1, L'\0');
        GetDlgItemTextW(hDlg, id, &buf[0], static_cast<int>(buf.size()));
        buf.resize(len);
        return buf;
    }

    // 验证前禁用所有功能按钮，验证后启用
    void EnableFunctions(HWND hDlg, bool enable)
    {
        const int ids[] = {
            IDC_GC_REFRESH, IDC_GC_NEXT, IDC_GC_HISTORY, IDC_GC_SYNC,
            IDC_GC_ABOUT, IDC_GC_THEME, IDC_GC_OPACITY, IDC_GC_APPLY_OPACITY,
            IDC_GC_TASKMGR, IDC_GC_TASK_APPLY, IDC_GC_CONFIGPATH, IDC_GC_EXIT,
            IDC_GC_TASKMGR_OPEN, IDC_GC_OWN_TASKMGR
        };
        for (int id : ids)
        {
            HWND h = GetDlgItem(hDlg, id);
            if (h != nullptr) EnableWindow(h, enable ? TRUE : FALSE);
        }
    }

    void RefreshStatus(HWND hDlg)
    {
        const std::wstring text = g_actions.status
                                ? g_actions.status() : L"（状态接口未注册）";
        SetText(hDlg, IDC_GC_STATUS, text);
    }

    void ResetAuth(HWND hDlg)
    {
        g_authenticated = false;
        EnableFunctions(hDlg, false);
        SetText(hDlg, IDC_GC_STATUS, L"请输入访问密钥验证后才能使用功能。");
        SetDlgItemTextW(hDlg, IDC_GC_KEY, L"");
        SendDlgItemMessageW(hDlg, IDC_GC_KEY, EM_SETPASSWORDCHAR, (WPARAM)L'*', 0);
        EnableWindow(GetDlgItem(hDlg, IDC_GC_AUTH), TRUE);
        InvalidateRect(hDlg, nullptr, TRUE);
    }

    // 退出二次验证对话框：输对密钥返回 IDOK，取消返回 IDCANCEL
    INT_PTR CALLBACK ExitVerifyProc(HWND hDlg, UINT message,
                                    WPARAM wParam, LPARAM lParam)
    {
        switch (message)
        {
        case WM_INITDIALOG:
            ApplyWindowTheme(hDlg);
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
                    const ButtonLook look = (item->CtlID == IDOK)
                                          ? ButtonLook::Primary : ButtonLook::Secondary;
                    DrawRoundedButton(item->hDC, item->rcItem, szText, look, false,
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
            if (LOWORD(wParam) == IDOK)
            {
                const std::wstring typed = GetText(hDlg, IDC_GC_EXIT_KEY);
                if (IsAccessKeyValid(typed))
                {
                    EndDialog(hDlg, IDOK);
                }
                else
                {
                    MessageBoxW(hDlg, L"访问密钥错误", L"退出验证",
                                MB_OK | MB_ICONWARNING);
                }
                return (INT_PTR)TRUE;
            }
            if (LOWORD(wParam) == IDCANCEL)
            {
                EndDialog(hDlg, IDCANCEL);
                return (INT_PTR)TRUE;
            }
            break;
        }
        return (INT_PTR)FALSE;
    }

    INT_PTR CALLBACK GcProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
    {
        switch (message)
        {
        case WM_INITDIALOG:
            ApplyWindowTheme(hDlg);
            ResetAuth(hDlg);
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
                    const ButtonLook look = (item->CtlID == IDC_GC_AUTH)
                                          ? ButtonLook::Primary : ButtonLook::Secondary;
                    const bool disabled = (item->itemState & ODS_DISABLED) != 0;
                    DrawRoundedButton(item->hDC, item->rcItem, szText, look, false,
                                      (item->itemState & ODS_SELECTED) != 0, !disabled);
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
            switch (LOWORD(wParam))
            {
            case IDC_GC_AUTH:
                {
                    const std::wstring typed = GetText(hDlg, IDC_GC_KEY);
                    if (!IsAccessKeyValid(typed))
                    {
                        MessageBoxW(hDlg, L"访问密钥错误", L"图形控制台",
                                    MB_OK | MB_ICONWARNING);
                        return (INT_PTR)TRUE;
                    }
                    g_authenticated = true;
                    EnableFunctions(hDlg, true);
                    SetDlgItemTextW(hDlg, IDC_GC_KEY, L"");
                    SendDlgItemMessageW(hDlg, IDC_GC_KEY, EM_SETPASSWORDCHAR, 0, 0);
                    EnableWindow(GetDlgItem(hDlg, IDC_GC_AUTH), FALSE);
                    RefreshStatus(hDlg);
                    SetText(hDlg, IDC_GC_OPACITY,
                            std::to_wstring(g_actions.getOpacity
                                            ? g_actions.getOpacity() : 100));
                    SetText(hDlg, IDC_GC_TASKMGR,
                            std::to_wstring(GetTaskmgrMaxOpens()));
                    return (INT_PTR)TRUE;
                }

            case IDC_GC_REFRESH:
                if (g_authenticated) RefreshStatus(hDlg);
                return (INT_PTR)TRUE;

            case IDC_GC_NEXT:
                if (g_authenticated && g_actions.nextLine) g_actions.nextLine();
                return (INT_PTR)TRUE;

            case IDC_GC_HISTORY:
                if (g_authenticated && g_actions.showHistory) g_actions.showHistory();
                return (INT_PTR)TRUE;

            case IDC_GC_SYNC:
                if (g_authenticated && g_actions.syncTime) g_actions.syncTime();
                return (INT_PTR)TRUE;

            case IDC_GC_ABOUT:
                if (g_authenticated && g_actions.showAbout) g_actions.showAbout();
                return (INT_PTR)TRUE;

            case IDC_GC_THEME:
                if (g_authenticated && g_actions.toggleTheme)
                {
                    g_actions.toggleTheme();
                    RefreshStatus(hDlg);
                }
                return (INT_PTR)TRUE;

            case IDC_GC_APPLY_OPACITY:
                if (g_authenticated && g_actions.setOpacity)
                {
                    int v = _wtoi(GetText(hDlg, IDC_GC_OPACITY).c_str());
                    if (v < 10) v = 10;
                    if (v > 100) v = 100;
                    g_actions.setOpacity(v);
                    SetText(hDlg, IDC_GC_OPACITY, std::to_wstring(v));
                }
                return (INT_PTR)TRUE;

            case IDC_GC_TASK_APPLY:
                if (g_authenticated)
                {
                    int n = _wtoi(GetText(hDlg, IDC_GC_TASKMGR).c_str());
                    if (n < 1 || n > 99)
                    {
                        MessageBoxW(hDlg, L"检测次数应为 1~99", L"图形控制台",
                                    MB_OK | MB_ICONWARNING);
                        SetText(hDlg, IDC_GC_TASKMGR,
                                std::to_wstring(GetTaskmgrMaxOpens()));
                    }
                    else
                    {
                        SetTaskmgrMaxOpens(n);
                        SaveTaskmgrConfig();
                        MessageBoxW(hDlg,
                                    (L"已设为 " + std::to_wstring(n) + L" 次（第 "
                                     + std::to_wstring(n + 1) + L" 次打开触发）").c_str(),
                                    L"图形控制台", MB_OK | MB_ICONINFORMATION);
                    }
                }
                return (INT_PTR)TRUE;

            case IDC_GC_CONFIGPATH:
                if (g_authenticated)
                {
                    MessageBoxW(hDlg, ConfigFilePath().c_str(), L"配置文件路径",
                                MB_OK | MB_ICONINFORMATION);
                }
                return (INT_PTR)TRUE;

            case IDC_GC_TASKMGR_OPEN:
                if (g_authenticated)
                {
                    // 系统自带的任务管理器（这次启动不计入检测次数）
                    DWORD err = 0;
                    if (!LaunchTaskManagerWithError(&err))
                    {
                        MessageBoxW(hDlg,
                                    (L"启动系统任务管理器失败（错误码 "
                                     + std::to_wstring(err) + L"）").c_str(),
                                    L"图形控制台", MB_OK | MB_ICONWARNING);
                    }
                }
                return (INT_PTR)TRUE;

            case IDC_GC_OWN_TASKMGR:
                if (g_authenticated)
                {
                    // 自写任务管理器：真列进程、真能结束（安全约束见 OwnTaskmgr.cpp）
                    ShowOwnTaskmgr(GetModuleHandleW(nullptr), hDlg);
                }
                return (INT_PTR)TRUE;

            case IDC_GC_EXIT:
                if (g_authenticated)
                {
                    // 退出是敏感操作：再弹一次密钥验证对话框（二次验证）
                    if (DialogBoxW(GetModuleHandleW(nullptr),
                                   MAKEINTRESOURCE(IDD_GC_EXIT), hDlg, ExitVerifyProc)
                        == IDOK)
                    {
                        if (g_actions.forceExit) g_actions.forceExit();
                    }
                }
                return (INT_PTR)TRUE;

            case IDCANCEL:
                // 关闭只隐藏，保留实例；下次 gconsole 直接显示
                ShowWindow(hDlg, SW_HIDE);
                return (INT_PTR)TRUE;
            }
            break;

        case WM_CLOSE:
            // × 也只隐藏，不销毁（和文本控制台一致，不暴露常规退出）
            ShowWindow(hDlg, SW_HIDE);
            return (INT_PTR)TRUE;

        case WM_DESTROY:
            g_hGc = nullptr;
            return (INT_PTR)TRUE;
        }
        return (INT_PTR)FALSE;
    }

}

void ConfigureGraphicalConsole(const ConsoleActions& actions)
{
    g_actions = actions;
}

void HideGraphicalConsole()
{
    if (g_hGc != nullptr && IsWindow(g_hGc))
    {
        ShowWindow(g_hGc, SW_HIDE);
    }
}

void ShowGraphicalConsole(HINSTANCE hInstance, HWND hOwner)
{
    if (g_hGc != nullptr && IsWindow(g_hGc))
    {
        ResetAuth(g_hGc);                   // 每次重新打开都要重新验密钥
        ShowWindow(g_hGc, SW_SHOW);
        SetForegroundWindow(g_hGc);
        return;
    }

    // 用 CreateDialog 创建非模态对话框：会按 IDD 模板创建所有子控件，
    // 且窗口和文本控制台并存（不再阻塞调用方）。
    HWND h = CreateDialogW(hInstance,
                           MAKEINTRESOURCE(IDD_GRAPHICAL_CONSOLE),
                           hOwner, GcProc);
    if (h == nullptr)
    {
        return;
    }
    g_hGc = h;
    ShowWindow(h, SW_SHOW);
    UpdateWindow(h);
}
