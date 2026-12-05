#include "framework.h"
#include "OwnTaskmgr.h"
#include "WindowsProject1.h"     // IDD_OWN_TASKMGR / IDC_OT_*
#include "Theme.h"

#include <tlhelp32.h>            // CreateToolhelp32Snapshot / Process32*
#include <psapi.h>               // GetProcessMemoryInfo
#include <commctrl.h>            // ListView_* / LVCOLUMNW / LVITEMW / LVS_* / NM_*
#include <string>
#include <vector>

#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "comctl32.lib")

// 自写任务管理器：CreateToolhelp32Snapshot 列真进程，TerminateProcess 真结束。
// 安全约束：
//   · 不能结束本程序自己（否则整蛊提前收场）
//   · 不能结束系统关键进程（csrss/lsass/services/wininit/smss/System...），
//     TerminateProcess 对它们大多也会失败（ACCESS_DENIED），这里直接拦截提示。
//   · 结束失败如实提示错误码，不假装成功。

namespace
{
    HWND g_hOwnTm = nullptr;                  // 单例

    struct ProcInfo
    {
        std::wstring name;
        DWORD pid = 0;
        DWORD parent = 0;
        ULONG memKb = 0;
    };

    // 这些进程不许结束：系统命脉 + 本程序自己
    bool IsProtected(const std::wstring& name, DWORD pid)
    {
        if (pid == GetCurrentProcessId()) return true;
        static const wchar_t* const kCritical[] = {
            L"system", L"system idle process", L"registry",
            L"smss.exe", L"csrss.exe", L"wininit.exe", L"services.exe",
            L"lsass.exe", L"winlogon.exe", L"fontdrvhost.exe", L"dwm.exe"
        };
        std::wstring lower = name;
        for (wchar_t& c : lower)
        {
            if (c >= L'A' && c <= L'Z') c = c - L'A' + L'a';
        }
        for (const wchar_t* p : kCritical)
        {
            if (lower == p) return true;
        }
        return false;
    }

    std::vector<ProcInfo> EnumProcesses()
    {
        std::vector<ProcInfo> out;
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) return out;

        PROCESSENTRY32W e = {};
        e.dwSize = sizeof(e);
        if (Process32FirstW(snap, &e))
        {
            do
            {
                ProcInfo p;
                p.name = e.szExeFile;
                p.pid = e.th32ProcessID;
                p.parent = e.th32ParentProcessID;
                p.memKb = 0;   // 下面用 GetProcessMemoryInfo 取真实工作集
                out.push_back(std::move(p));
            } while (Process32NextW(snap, &e));
        }
        CloseHandle(snap);

        // 取每个进程的真实工作集大小（失败就保持 0）
        for (ProcInfo& p : out)
        {
            HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ,
                                   FALSE, p.pid);
            if (h != nullptr)
            {
                PROCESS_MEMORY_COUNTERS pmc = {};
                pmc.cb = sizeof(pmc);
                if (GetProcessMemoryInfo(h, &pmc, sizeof(pmc)))
                {
                    p.memKb = static_cast<ULONG>(pmc.WorkingSetSize / 1024);
                }
                CloseHandle(h);
            }
        }
        return out;
    }

    void AddColumn(HWND hList, const wchar_t* text, int width, int index)
    {
        LVCOLUMNW col = {};
        col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
        col.pszText = const_cast<wchar_t*>(text);
        col.cx = width;
        col.iSubItem = index;
        ListView_InsertColumn(hList, index, &col);
    }

    // 不区分大小写子串匹配（进程名 或 PID）
    bool ContainsNoCase(const std::wstring& text, const std::wstring& needle)
    {
        if (needle.empty()) return true;
        std::wstring a = text, b = needle;
        for (wchar_t& c : a) { if (c >= L'A' && c <= L'Z') c = c - L'A' + L'a'; }
        for (wchar_t& c : b) { if (c >= L'A' && c <= L'Z') c = c - L'A' + L'a'; }
        return a.find(b) != std::wstring::npos;
    }

    void RefreshList(HWND hDlg)
    {
        HWND hList = GetDlgItem(hDlg, IDC_OT_LIST);
        if (hList == nullptr) return;
        // 每次刷新同步一次主题配色（主窗口切主题时这边也会跟上）
        ListView_SetBkColor(hList, ColorSurface());
        ListView_SetTextColor(hList, ColorText());
        ListView_SetTextBkColor(hList, ColorSurface());
        ListView_DeleteAllItems(hList);

        // 搜索框：输入即过滤，匹配进程名或 PID
        std::wstring filter(256, L'\0');
        const int n = GetDlgItemTextW(hDlg, IDC_OT_SEARCH, &filter[0], 256);
        filter.resize(n > 0 ? static_cast<size_t>(n) : 0);
        // 去掉首尾空白，纯空白视为无过滤
        const size_t first = filter.find_first_not_of(L" \t");
        filter = (first == std::wstring::npos) ? std::wstring()
                                               : filter.substr(first);

        const std::vector<ProcInfo> procs = EnumProcesses();
        const DWORD selfPid = GetCurrentProcessId();
        int row = 0;
        for (const ProcInfo& p : procs)
        {
            const std::wstring pid = std::to_wstring(p.pid);
            if (!filter.empty()
                && !ContainsNoCase(p.name, filter)
                && !ContainsNoCase(pid, filter))
            {
                continue;
            }

            // 本程序自己那行加标记，方便在长列表里一眼找到
            const std::wstring displayName = (p.pid == selfPid)
                ? (p.name + L"（本程序）") : p.name;

            LVITEMW item = {};
            item.mask = LVIF_TEXT;
            item.iItem = row;
            item.iSubItem = 0;
            item.pszText = const_cast<wchar_t*>(displayName.c_str());
            ListView_InsertItem(hList, &item);
            ListView_SetItemText(hList, row, 1,
                                 const_cast<wchar_t*>(pid.c_str()));
            const std::wstring mem = std::to_wstring(p.memKb);
            ListView_SetItemText(hList, row, 2,
                                 const_cast<wchar_t*>(mem.c_str()));
            ++row;
        }

        const std::wstring base = (filter.empty())
            ? (L"共 " + std::to_wstring(row) + L" 个进程")
            : (L"匹配 " + std::to_wstring(row) + L" / " + std::to_wstring(procs.size()) + L" 个进程");
        const std::wstring status = base + L"  ·  本程序 PID=" + std::to_wstring(selfPid);
        SetDlgItemTextW(hDlg, IDC_OT_STATUS, status.c_str());
    }

    // 尝试结束本程序时的调侃窗（整蛊风格，不真的结束）
    INT_PTR CALLBACK SelfTeaseProc(HWND hDlg, UINT message,
                                   WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER(lParam);
        switch (message)
        {
        case WM_INITDIALOG:
            ApplyWindowTheme(hDlg);
            return (INT_PTR)TRUE;
        case WM_CTLCOLORDLG:
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
            SetBkColor(reinterpret_cast<HDC>(wParam), ColorSurface());
            SetTextColor(reinterpret_cast<HDC>(wParam), ColorText());
            return reinterpret_cast<INT_PTR>(GetSurfaceBrush());
        case WM_DRAWITEM:
            {
                const DRAWITEMSTRUCT* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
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
            if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)
            {
                EndDialog(hDlg, IDOK);
                return (INT_PTR)TRUE;
            }
            break;
        case WM_CLOSE:
            EndDialog(hDlg, IDOK);
            return (INT_PTR)TRUE;
        }
        return (INT_PTR)FALSE;
    }

    void ShowSelfTease(HWND hParent)
    {
        HINSTANCE hInst = (HINSTANCE)GetWindowLongPtrW(hParent, GWLP_HINSTANCE);
        DialogBoxW(hInst, MAKEINTRESOURCEW(IDD_OT_SELF_TEASE), hParent, SelfTeaseProc);
    }

    INT_PTR CALLBACK OwnTmProc(HWND hDlg, UINT message,
                               WPARAM wParam, LPARAM lParam)
    {
        switch (message)
        {
        case WM_INITDIALOG:
            {
                ApplyWindowTheme(hDlg);
                HWND hList = GetDlgItem(hDlg, IDC_OT_LIST);
                // 现代观感：整行选中、双缓冲防闪烁、网格线、表头可拖动、平滚动
                ListView_SetExtendedListViewStyle(hList,
                    LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER |
                    LVS_EX_GRIDLINES | LVS_EX_HEADERDRAGDROP);
                // 列表配色跟随日间 / 夜间主题
                ListView_SetBkColor(hList, ColorSurface());
                ListView_SetTextColor(hList, ColorText());
                ListView_SetTextBkColor(hList, ColorSurface());
                AddColumn(hList, L"进程名", 220, 0);
                AddColumn(hList, L"PID", 80, 1);
                AddColumn(hList, L"内存(KB)", 110, 2);

                // 搜索框占位提示（Vista+ 支持，失败也无害）
                SendDlgItemMessageW(hDlg, IDC_OT_SEARCH, EM_SETCUEBANNER,
                                    TRUE, (LPARAM)L"输入进程名或 PID 搜索…");
                RefreshList(hDlg);
            }
            return (INT_PTR)TRUE;

        case WM_NOTIFY:
            {
                const NMHDR* hdr = reinterpret_cast<const NMHDR*>(lParam);
                if (hdr != nullptr && hdr->idFrom == IDC_OT_LIST
                    && hdr->code == NM_DBLCLK)
                {
                    // 双击 = 结束进程（和点按钮一样）
                    PostMessageW(hDlg, WM_COMMAND,
                                 MAKEWPARAM(IDC_OT_KILL, BN_CLICKED), 0);
                }
            }
            break;

        case WM_DRAWITEM:
            {
                const DRAWITEMSTRUCT* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
                if (item != nullptr && item->CtlType == ODT_BUTTON)
                {
                    FillRect(item->hDC, &item->rcItem, GetSurfaceBrush());
                    WCHAR szText[64] = L"";
                    GetWindowTextW(item->hwndItem, szText, _countof(szText));
                    const ButtonLook look = (item->CtlID == IDC_OT_KILL)
                                          ? ButtonLook::Primary : ButtonLook::Secondary;
                    DrawRoundedButton(item->hDC, item->rcItem, szText, look, false,
                                      (item->itemState & ODS_SELECTED) != 0);
                    return (INT_PTR)TRUE;
                }
            }
            break;

        case WM_CTLCOLORDLG:
        case WM_CTLCOLORSTATIC:
            SetBkColor(reinterpret_cast<HDC>(wParam), ColorSurface());
            SetTextColor(reinterpret_cast<HDC>(wParam), ColorText());
            return reinterpret_cast<INT_PTR>(GetSurfaceBrush());

        case WM_COMMAND:
            // 搜索框一有输入就实时过滤（EN_CHANGE 是通知码，在 HIWORD）
            if (LOWORD(wParam) == IDC_OT_SEARCH && HIWORD(wParam) == EN_CHANGE)
            {
                RefreshList(hDlg);
                return (INT_PTR)TRUE;
            }
            switch (LOWORD(wParam))
            {
            case IDC_OT_REFRESH:
                RefreshList(hDlg);
                return (INT_PTR)TRUE;

            case IDC_OT_KILL:
                {
                    HWND hList = GetDlgItem(hDlg, IDC_OT_LIST);
                    const int sel = ListView_GetNextItem(hList, -1, LVNI_SELECTED);
                    if (sel < 0)
                    {
                        MessageBoxW(hDlg, L"请先选中一个进程", L"自写任务管理器",
                                    MB_OK | MB_ICONINFORMATION);
                        return (INT_PTR)TRUE;
                    }
                    WCHAR nameBuf[MAX_PATH] = L"";
                    ListView_GetItemText(hList, sel, 0, nameBuf, _countof(nameBuf));
                    WCHAR pidBuf[32] = L"";
                    ListView_GetItemText(hList, sel, 1, pidBuf, _countof(pidBuf));
                    const DWORD pid = static_cast<DWORD>(_wtoi(pidBuf));

                    // 想结束本程序自己？弹整蛊窗，不真结束
                    if (pid == GetCurrentProcessId())
                    {
                        ShowSelfTease(hDlg);
                        return (INT_PTR)TRUE;
                    }
                    if (IsProtected(nameBuf, pid))
                    {
                        MessageBoxW(hDlg,
                                    (std::wstring(L"不允许结束「") + nameBuf
                                     + L"」（系统关键进程）").c_str(),
                                    L"自写任务管理器", MB_OK | MB_ICONWARNING);
                        return (INT_PTR)TRUE;
                    }

                    HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
                    if (h == nullptr)
                    {
                        MessageBoxW(hDlg,
                                    (std::wstring(L"无法打开进程（错误码 ")
                                     + std::to_wstring(GetLastError()) + L"）").c_str(),
                                    L"自写任务管理器", MB_OK | MB_ICONWARNING);
                        return (INT_PTR)TRUE;
                    }
                    const BOOL ok = TerminateProcess(h, 1);
                    const DWORD err = ok ? 0 : GetLastError();
                    CloseHandle(h);

                    if (ok)
                    {
                        MessageBoxW(hDlg,
                                    (std::wstring(L"已结束进程「") + nameBuf
                                     + L"」").c_str(),
                                    L"自写任务管理器", MB_OK | MB_ICONINFORMATION);
                    }
                    else
                    {
                        MessageBoxW(hDlg,
                                    (std::wstring(L"结束失败（错误码 ")
                                     + std::to_wstring(err) + L"）").c_str(),
                                    L"自写任务管理器", MB_OK | MB_ICONWARNING);
                    }
                    RefreshList(hDlg);
                }
                return (INT_PTR)TRUE;

            case IDCANCEL:
                ShowWindow(hDlg, SW_HIDE);
                return (INT_PTR)TRUE;
            }
            break;

        case WM_CLOSE:
            ShowWindow(hDlg, SW_HIDE);
            return (INT_PTR)TRUE;

        case WM_DESTROY:
            g_hOwnTm = nullptr;
            return (INT_PTR)TRUE;
        }
        return (INT_PTR)FALSE;
    }
}

void ShowOwnTaskmgr(HINSTANCE hInstance, HWND hOwner)
{
    if (g_hOwnTm != nullptr && IsWindow(g_hOwnTm))
    {
        RefreshList(g_hOwnTm);
        ShowWindow(g_hOwnTm, SW_SHOW);
        SetForegroundWindow(g_hOwnTm);
        return;
    }

    HWND h = CreateDialogW(hInstance,
                           MAKEINTRESOURCE(IDD_OWN_TASKMGR),
                           hOwner, OwnTmProc);
    if (h == nullptr) return;
    g_hOwnTm = h;
    ShowWindow(h, SW_SHOW);
    UpdateWindow(h);
}
