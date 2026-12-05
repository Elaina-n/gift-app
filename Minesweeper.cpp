// windows.h 会定义 min/max 宏，和 std::min/std::max 冲突（C2589）。
// 必须在包含 windows.h 之前定义 NOMINMAX；本工程无预编译头，放在这里即可。
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "framework.h"
#include "Minesweeper.h"
#include "WindowsProject1.h"     // IDD_MINESWEEPER / IDC_MS_*
#include "Theme.h"
#include "TaskmgrInternal.h"     // ShowCustomTaunt（踩雷嘲讽，复用任务管理器嘲讽窗）

#include <algorithm>
#include <cstdlib>
#include <initializer_list>
#include <vector>

// 扫雷：整个客户区自绘（棋盘部分），顶部难度按钮/自定义输入用对话框子控件。
// 三档预设（初级 9x9/10、中级 16x16/40、高级 16x30/99）+ 自定义行列雷数。
// 左键翻、右键旗，首次点击安全。纯游戏，不触发蓝屏等整蛊。

namespace
{
    constexpr UINT_PTR kTimerId = 0x51EE;

    // 对话框模板里各区域的坐标（对话框单位，会随 DPI 缩放）。
    // 顶部子控件用这些坐标，自绘部分必须 MapDialogRect 换算成像素才不会错位。
    constexpr int kDluBoardTop = 74;     // 棋盘顶端（对话框单位）
    constexpr int kDluInfoY = 56;        // 信息栏文字 y
    constexpr int kDluLeft = 12;
    constexpr int kDluRightPad = 12;
    constexpr int kDluBottomPad = 52;

    // 把对话框单位换算成像素（x/y 原地更新）
    void DluToPx(HWND hDlg, int& x, int& y)
    {
        RECT rc = { 0, 0, x, y };
        MapDialogRect(hDlg, &rc);
        x = rc.right;
        y = rc.bottom;
    }

    enum CellState { Hidden = 0, Revealed = 1, Flagged = 2 };
    enum Difficulty { DBeginner = 0, DIntermediate = 1, DExpert = 2, DCustom = 3 };

    struct Preset { int rows, cols, mines; };
    const Preset kPresets[] = {
        { 9, 9, 10 },       // 初级
        { 16, 16, 40 },     // 中级
        { 16, 30, 99 },     // 高级
    };

    struct Game
    {
        int rows = 9;
        int cols = 9;
        int mines = 10;
        int cell = 32;
        int boardX = 12;
        int boardY = 74;
        int infoY = 56;          // 信息栏文字 y（像素）
        int left = 12;           // 左边距（像素）
        int rightPad = 12;
        int bottomPad = 52;
        Difficulty difficulty = DBeginner;

        std::vector<unsigned char> mine;   // 0/1
        std::vector<unsigned char> adj;    // -1 表示雷（用 0xFF）
        std::vector<unsigned char> state;  // CellState

        bool over = false;
        bool won = false;
        bool first = true;
        bool timing = false;
        ULONGLONG startTick = 0;
        int flags = 0;
    };

    Game g;
    HWND g_hMine = nullptr;

    // 绘制优化：棋盘画到缓存位图，状态没变时直接 BitBlt，避免每帧重画几万格。
    // 计时器只更新信息栏那一条，不碰棋盘缓存。
    HDC   g_cacheDC = nullptr;       // 内存 DC
    HBITMAP g_cacheBmp = nullptr;    // 兼容位图
    HBITMAP g_cacheOld = nullptr;    // 原选入的位图
    int   g_cacheW = 0;
    int   g_cacheH = 0;
    bool  g_cacheOk = false;         // 缓存位图是否创建成功
    bool  g_boardDirty = true;       // 棋盘是否需要重画进缓存

    // GDI 画刷缓存（避免每格 CreateSolidBrush/DeleteObject）
    struct Brushes
    {
        HBRUSH hidden = nullptr, revealed = nullptr, exploded = nullptr;
        HBRUSH lightHidden = nullptr, lightRevealed = nullptr;
        HBRUSH darkHidden = nullptr, darkRevealed = nullptr;
        HBRUSH flag = nullptr, bomb = nullptr;
        HPEN   pole = nullptr;
        COLORREF builtForSurface = CLR_INVALID;
    };
    Brushes g_br;

    void EnsureBrushes()
    {
        if (g_br.hidden != nullptr && g_br.builtForSurface == ColorSurface())
        {
            return;
        }
        // 主题变了：画刷重建，棋盘缓存也要跟着重画
        g_boardDirty = true;
        // 旧画刷随主题切换重建
        if (g_br.hidden) { DeleteObject(g_br.hidden); DeleteObject(g_br.revealed);
            DeleteObject(g_br.exploded); DeleteObject(g_br.lightHidden);
            DeleteObject(g_br.lightRevealed); DeleteObject(g_br.darkHidden);
            DeleteObject(g_br.darkRevealed); DeleteObject(g_br.flag);
            DeleteObject(g_br.bomb); DeleteObject(g_br.pole); }
        g_br.hidden = CreateSolidBrush(RGB(200, 205, 212));
        g_br.revealed = CreateSolidBrush(RGB(222, 226, 232));
        g_br.exploded = CreateSolidBrush(RGB(230, 70, 60));
        g_br.lightHidden = CreateSolidBrush(RGB(245, 248, 252));
        g_br.lightRevealed = CreateSolidBrush(RGB(170, 176, 184));
        g_br.darkHidden = CreateSolidBrush(RGB(130, 138, 148));
        g_br.darkRevealed = CreateSolidBrush(RGB(170, 176, 184));
        g_br.flag = CreateSolidBrush(RGB(220, 50, 50));
        g_br.bomb = CreateSolidBrush(RGB(30, 30, 30));
        g_br.pole = CreatePen(PS_SOLID, 2, RGB(50, 50, 50));
        g_br.builtForSurface = ColorSurface();
    }

    void ReleaseCache()
    {
        if (g_cacheDC != nullptr)
        {
            if (g_cacheOld != nullptr) SelectObject(g_cacheDC, g_cacheOld);
            if (g_cacheBmp != nullptr) DeleteObject(g_cacheBmp);
            DeleteDC(g_cacheDC);
            g_cacheDC = nullptr; g_cacheBmp = nullptr; g_cacheOld = nullptr;
        }
        g_cacheW = g_cacheH = 0;
        if (g_br.hidden)
        {
            DeleteObject(g_br.hidden); DeleteObject(g_br.revealed);
            DeleteObject(g_br.exploded); DeleteObject(g_br.lightHidden);
            DeleteObject(g_br.lightRevealed); DeleteObject(g_br.darkHidden);
            DeleteObject(g_br.darkRevealed); DeleteObject(g_br.flag);
            DeleteObject(g_br.bomb); DeleteObject(g_br.pole);
            g_br = Brushes{};
        }
    }

    // 确保缓存位图尺寸匹配客户区
    void EnsureCache(HWND hDlg, int w, int h)
    {
        if (g_cacheDC != nullptr && g_cacheW == w && g_cacheH == h)
        {
            return;
        }
        if (g_cacheDC != nullptr)
        {
            SelectObject(g_cacheDC, g_cacheOld);
            DeleteObject(g_cacheBmp);
            DeleteDC(g_cacheDC);
        }
        HDC screen = GetDC(hDlg);
        g_cacheDC = CreateCompatibleDC(screen);
        g_cacheBmp = CreateCompatibleBitmap(screen, w, h);
        ReleaseDC(hDlg, screen);
        g_cacheOk = (g_cacheDC != nullptr && g_cacheBmp != nullptr);
        if (g_cacheOk)
        {
            g_cacheOld = (HBITMAP)SelectObject(g_cacheDC, g_cacheBmp);
        }
        g_cacheW = w;
        g_cacheH = h;
        g_boardDirty = true;
    }

    int Index(int r, int c) { return r * g.cols + c; }
    bool InBoard(int r, int c) { return r >= 0 && r < g.rows && c >= 0 && c < g.cols; }

    void ResetGame()
    {
        g_boardDirty = true;
        g.over = false;
        g.won = false;
        g.first = true;
        g.timing = false;
        g.startTick = 0;
        g.flags = 0;
        const size_t n = static_cast<size_t>(g.rows) * g.cols;
        g.mine.assign(n, 0);
        g.adj.assign(n, 0);
        g.state.assign(n, Hidden);
    }

    // 把对话框单位布局换算成像素，并存进 g
    void RecalcMetrics(HWND hDlg)
    {
        g.left = kDluLeft;
        g.rightPad = kDluRightPad;
        g.bottomPad = kDluBottomPad;
        g.infoY = kDluInfoY;
        int dummy = 0;
        DluToPx(hDlg, g.left, dummy);          // x 换算
        DluToPx(hDlg, g.rightPad, dummy);
        DluToPx(hDlg, dummy, g.infoY);         // y 换算
        DluToPx(hDlg, dummy, g.bottomPad);
        int topPx = kDluBoardTop;
        DluToPx(hDlg, dummy, topPx);
        g.boardY = topPx;
    }

    // 根据行列和窗口宽度算格子尺寸，让棋盘铺满但不溢出
    void RecalcLayout(HWND hDlg)
    {
        RecalcMetrics(hDlg);
        RECT rc;
        GetClientRect(hDlg, &rc);
        const int availW = rc.right - g.left - g.rightPad;
        const int availH = rc.bottom - g.boardY - g.bottomPad;
        g.cell = std::max(12, std::min({ 32, availW / g.cols, availH / g.rows }));
        g.boardX = g.left + (availW - g.cell * g.cols) / 2;
    }

    // 切换窗口大小以适配棋盘（尺寸按 DPI 换算，避免高 DPI 下控件被截断）
    void ResizeWindow(HWND hDlg)
    {
        RecalcMetrics(hDlg);

        // 顶部控件最右到第 390 对话框单位（自定义按钮 300~390）→ 换算成像素
        int minClientW = 400;
        int dummy = 0;
        DluToPx(hDlg, minClientW, dummy);

        // 大棋盘限制窗口尺寸（最大约 1400x850），cell 随之缩小，
        // 避免 60x60 时窗口比屏幕还大、缓存位图过大创建失败。
        const int maxBoardW = 1400;
        const int maxBoardH = 850;
        const int cellW = std::max(8, std::min(32, maxBoardW / g.cols));
        const int cellH = std::max(8, std::min(32, maxBoardH / g.rows));
        const int cell = std::min(cellW, cellH);
        const int boardW = g.cols * cell;
        const int boardH = g.rows * cell;
        const int clientW = std::max(minClientW, boardW + g.left + g.rightPad);
        const int clientH = boardH + g.boardY + g.bottomPad;

        RECT rc;
        GetWindowRect(hDlg, &rc);
        RECT cr;
        GetClientRect(hDlg, &cr);
        // SetWindowPos 用窗口整体尺寸，需加上非客户区（标题栏/边框）
        const int frameW = (rc.right - rc.left) - (cr.right - cr.left);
        const int frameH = (rc.bottom - rc.top) - (cr.bottom - cr.top);
        SetWindowPos(hDlg, nullptr, rc.left, rc.top,
                     clientW + frameW, clientH + frameH,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        RecalcLayout(hDlg);
    }

    // 应用难度：rows/cols/mines/difficulty 设好后调用
    void ApplyDifficulty(HWND hDlg, int rows, int cols, int mines, Difficulty diff)
    {
        // 自定义不设用户可见的限制；这里只做防崩溃的兜底钳制：
        // 行列 1~200（再大会撑爆内存/绘制），雷 0~(总格数-1)（至少留一格可点）。
        rows = std::max(1, std::min(rows, 200));
        cols = std::max(1, std::min(cols, 200));
        const int total = rows * cols;
        mines = std::max(0, std::min(mines, total - 1));

        g.rows = rows;
        g.cols = cols;
        g.mines = mines;
        g.difficulty = diff;
        KillTimer(hDlg, kTimerId);
        ResetGame();
        ResizeWindow(hDlg);
        InvalidateRect(hDlg, nullptr, TRUE);
    }

    void ApplyPreset(HWND hDlg, Difficulty diff)
    {
        const Preset& p = kPresets[static_cast<int>(diff)];
        ApplyDifficulty(hDlg, p.rows, p.cols, p.mines, diff);
    }

    // 首次点击后才布雷，避开点击格及其八邻域
    void PlaceMines(int sr, int sc)
    {
        std::vector<int> cells;
        const int total = g.rows * g.cols;
        cells.reserve(total);
        for (int r = 0; r < g.rows; ++r)
        {
            for (int c = 0; c < g.cols; ++c)
            {
                if (r >= sr - 1 && r <= sr + 1 && c >= sc - 1 && c <= sc + 1)
                {
                    continue;
                }
                cells.push_back(r * g.cols + c);
            }
        }
        // Fisher-Yates 洗牌取前 mines 个安全位置
        for (int i = static_cast<int>(cells.size()) - 1; i > 0; --i)
        {
            const int j = rand() % (i + 1);
            std::swap(cells[i], cells[j]);
        }
        const int count = std::min(g.mines, static_cast<int>(cells.size()));
        for (int i = 0; i < count; ++i)
        {
            g.mine[cells[i]] = 1;
        }
        for (int r = 0; r < g.rows; ++r)
        {
            for (int c = 0; c < g.cols; ++c)
            {
                const int idx = Index(r, c);
                if (g.mine[idx])
                {
                    g.adj[idx] = 0xFF;
                    continue;
                }
                int n = 0;
                for (int dr = -1; dr <= 1; ++dr)
                {
                    for (int dc = -1; dc <= 1; ++dc)
                    {
                        if ((dr || dc) && InBoard(r + dr, c + dc)
                            && g.mine[Index(r + dr, c + dc)])
                        {
                            ++n;
                        }
                    }
                }
                g.adj[idx] = static_cast<unsigned char>(n);
            }
        }
    }

    // 迭代式 flood fill：大棋盘（如 60x60）空格连片时递归会爆栈（0xC0000005），
    // 改用显式栈，深度只受内存限制。
    void Reveal(int sr, int sc)
    {
        if (!InBoard(sr, sc)) return;
        const int start = Index(sr, sc);
        if (g.state[start] == Revealed || g.state[start] == Flagged) return;

        std::vector<int> stack;
        stack.push_back(start);
        while (!stack.empty())
        {
            const int idx = stack.back();
            stack.pop_back();
            if (g.state[idx] == Revealed || g.state[idx] == Flagged) continue;

            g.state[idx] = Revealed;
            if (g.adj[idx] != 0) continue;   // 只有空白格才继续扩散

            const int r = idx / g.cols;
            const int c = idx % g.cols;
            for (int dr = -1; dr <= 1; ++dr)
            {
                for (int dc = -1; dc <= 1; ++dc)
                {
                    if (!dr && !dc) continue;
                    const int nr = r + dr;
                    const int nc = c + dc;
                    if (InBoard(nr, nc))
                    {
                        const int ni = Index(nr, nc);
                        if (g.state[ni] != Revealed && g.state[ni] != Flagged)
                        {
                            stack.push_back(ni);
                        }
                    }
                }
            }
        }
    }

    void CheckWin()
    {
        int revealed = 0;
        for (size_t i = 0; i < g.state.size(); ++i)
        {
            if (g.state[i] == Revealed) ++revealed;
        }
        if (revealed == static_cast<int>(g.state.size()) - g.mines)
        {
            g.won = true;
            g.over = true;
        }
    }

    void CellRect(int r, int c, RECT& rc)
    {
        rc.left = g.boardX + c * g.cell;
        rc.top = g.boardY + r * g.cell;
        rc.right = rc.left + g.cell;
        rc.bottom = rc.top + g.cell;
    }

    COLORREF NumberColor(int n)
    {
        switch (n)
        {
        case 1: return RGB(30, 90, 220);
        case 2: return RGB(30, 140, 60);
        case 3: return RGB(210, 50, 40);
        case 4: return RGB(90, 40, 150);
        case 5: return RGB(150, 70, 30);
        case 6: return RGB(20, 140, 150);
        case 7: return RGB(40, 40, 40);
        default: return RGB(110, 110, 110);
        }
    }

    void DrawCell(HDC hdc, int r, int c)
    {
        const int idx = Index(r, c);
        RECT rc;
        CellRect(r, c, rc);

        const bool failed = g.over && !g.won;
        const bool showMine = g.mine[idx]
                              && (g.state[idx] == Revealed || failed);
        const bool exploded = failed && g.mine[idx] && g.state[idx] == Revealed;
        const bool revealed = (g.state[idx] == Revealed) || showMine;

        HBRUSH br = exploded ? g_br.exploded
                             : (revealed ? g_br.revealed : g_br.hidden);
        FillRect(hdc, &rc, br);

        HBRUSH hl = revealed ? g_br.lightRevealed : g_br.lightHidden;
        HBRUSH sh = revealed ? g_br.darkRevealed : g_br.darkHidden;
        RECT edge = { rc.left, rc.top, rc.right, rc.top + 2 };
        FillRect(hdc, &edge, hl);
        edge = { rc.left, rc.top, rc.left + 2, rc.bottom };
        FillRect(hdc, &edge, hl);
        edge = { rc.left, rc.bottom - 2, rc.right, rc.bottom };
        FillRect(hdc, &edge, sh);
        edge = { rc.right - 2, rc.top, rc.right, rc.bottom };
        FillRect(hdc, &edge, sh);

        const int cx = rc.left + g.cell / 2;
        const int cy = rc.top + g.cell / 2;

        if (g.state[idx] == Flagged && !g.over)
        {
            POINT pts[3] = { { cx - 4, cy - 8 }, { cx - 4, cy + 4 }, { cx + 8, cy - 2 } };
            HPEN oldPen = (HPEN)SelectObject(hdc, GetStockObject(NULL_PEN));
            BeginPath(hdc);
            MoveToEx(hdc, pts[0].x, pts[0].y, nullptr);
            LineTo(hdc, pts[1].x, pts[1].y);
            LineTo(hdc, pts[2].x, pts[2].y);
            CloseFigure(hdc);
            EndPath(hdc);
            HBRUSH oldFlagBrush = (HBRUSH)SelectObject(hdc, g_br.flag);
            FillPath(hdc);
            SelectObject(hdc, oldFlagBrush);
            SelectObject(hdc, oldPen);
            HPEN old = (HPEN)SelectObject(hdc, g_br.pole);
            MoveToEx(hdc, cx - 5, cy - 9, nullptr);
            LineTo(hdc, cx - 5, cy + 9);
            SelectObject(hdc, old);
        }
        else if (revealed && g.mine[idx])
        {
            HBRUSH oldBr = (HBRUSH)SelectObject(hdc, g_br.bomb);
            const int rad = std::max(5, g.cell / 4);
            Ellipse(hdc, cx - rad, cy - rad, cx + rad, cy + rad);
            SelectObject(hdc, oldBr);
        }
        else if (revealed && g.adj[idx] > 0 && g.adj[idx] < 0xFF)
        {
            SetTextColor(hdc, NumberColor(g.adj[idx]));
            SetBkMode(hdc, TRANSPARENT);
            WCHAR num[2] = { (WCHAR)('0' + g.adj[idx]), 0 };
            TEXTMETRICW tm = {};
            GetTextMetricsW(hdc, &tm);
            TextOutW(hdc, cx - tm.tmAveCharWidth / 2,
                     cy - tm.tmHeight / 2, num, 1);
        }
    }

    // 重开按钮矩形（棋盘下方居中）
    void RestartRect(RECT& rc)
    {
        const int w = 116;
        const int h = 28;
        const int x = (g.boardX * 2 + g.cols * g.cell - w) / 2;
        const int y = g.boardY + g.rows * g.cell + 10;
        rc = { x, y, x + w, y + h };
    }

    void PaintBoard(HWND hDlg)
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hDlg, &ps);

        RECT client;
        GetClientRect(hDlg, &client);
        const int w = client.right - client.left;
        const int h = client.bottom - client.top;
        EnsureCache(hDlg, w, h);
        EnsureBrushes();

        // 有缓存时：棋盘状态变了才重画进缓存，否则直接贴缓存。
        // 缓存创建失败（超大棋盘内存不足）时：退化成每次直接画到屏幕，不崩。
        if (g_cacheOk)
        {
            if (g_boardDirty)
            {
                HBRUSH bg = CreateSolidBrush(ColorSurface());
                FillRect(g_cacheDC, &client, bg);
                DeleteObject(bg);
                for (int r = 0; r < g.rows; ++r)
                {
                    for (int c = 0; c < g.cols; ++c)
                    {
                        DrawCell(g_cacheDC, r, c);
                    }
                }
                RECT rc;
                RestartRect(rc);
                DrawRoundedButton(g_cacheDC, rc, L"重新开始", ButtonLook::Primary,
                                  false, false, true);
                g_boardDirty = false;
            }
            BitBlt(hdc, 0, 0, w, h, g_cacheDC, 0, 0, SRCCOPY);
        }
        else
        {
            HBRUSH bg = CreateSolidBrush(ColorSurface());
            FillRect(hdc, &client, bg);
            DeleteObject(bg);
            for (int r = 0; r < g.rows; ++r)
            {
                for (int c = 0; c < g.cols; ++c)
                {
                    DrawCell(hdc, r, c);
                }
            }
            RECT rc;
            RestartRect(rc);
            DrawRoundedButton(hdc, rc, L"重新开始", ButtonLook::Primary,
                              false, false, true);
        }

        // 信息栏每次都画（含计时），只覆盖顶部一条，不碰棋盘
        SetTextColor(hdc, ColorText());
        SetBkMode(hdc, TRANSPARENT);
        const int remain = g.mines - g.flags;
        int elapsed = 0;
        if (g.timing)
        {
            elapsed = static_cast<int>(((g.over ? g.startTick : GetTickCount64())
                                       - g.startTick) / 1000);
            if (elapsed > 999) elapsed = 999;
        }
        WCHAR info[128] = {};
        wsprintfW(info, L"雷 %d   旗 %d   时间 %d 秒", remain, g.flags, elapsed);
        TextOutW(hdc, g.left, g.infoY, info, lstrlenW(info));

        if (g.over)
        {
            const wchar_t* msg = g.won ? L"扫雷成功！" : L"BOOM！踩雷了";
            SetTextColor(hdc, g.won ? RGB(30, 140, 60) : RGB(210, 50, 40));
            TextOutW(hdc, w - 130, g.infoY, msg, lstrlenW(msg));
        }

        EndPaint(hDlg, &ps);
    }

    bool InRect(int x, int y, const RECT& rc)
    {
        return x >= rc.left && x < rc.right && y >= rc.top && y < rc.bottom;
    }

    bool CellAt(int x, int y, int& r, int& c)
    {
        if (x < g.boardX || x >= g.boardX + g.cols * g.cell
            || y < g.boardY || y >= g.boardY + g.rows * g.cell)
        {
            return false;
        }
        c = (x - g.boardX) / g.cell;
        r = (y - g.boardY) / g.cell;
        return InBoard(r, c);
    }

    // 难度按钮选中态：选中 Primary，其余 Secondary
    void UpdateDifficultyButtons(HWND hDlg)
    {
        const int ids[] = { IDC_MS_BEGIN, IDC_MS_INTER, IDC_MS_EXPERT, IDC_MS_CUSTOM };
        for (int i = 0; i < 4; ++i)
        {
            HWND h = GetDlgItem(hDlg, ids[i]);
            if (h != nullptr)
            {
                InvalidateRect(h, nullptr, TRUE);
            }
        }
        // 自定义行只在自定义难度时显示（含三个静态标签，之前漏了导致一直露出来）
        const bool custom = (g.difficulty == DCustom);
        const int inputIds[] = { IDC_MS_LBL_ROWS, IDC_MS_ROWS,
                                 IDC_MS_LBL_COLS, IDC_MS_COLS,
                                 IDC_MS_LBL_MINES, IDC_MS_MINES,
                                 IDC_MS_APPLY };
        for (int id : inputIds)
        {
            HWND h = GetDlgItem(hDlg, id);
            if (h != nullptr) ShowWindow(h, custom ? SW_SHOW : SW_HIDE);
        }
    }

    INT_PTR CALLBACK MineProc(HWND hDlg, UINT message,
                              WPARAM wParam, LPARAM lParam)
    {
        switch (message)
        {
        case WM_INITDIALOG:
            ApplyWindowTheme(hDlg);
            ResetGame();
            RecalcLayout(hDlg);
            UpdateDifficultyButtons(hDlg);
            return (INT_PTR)TRUE;

        case WM_TIMER:
            if (wParam == kTimerId && !g.over && g.timing)
            {
                // 只刷新信息栏那一条，不重画棋盘（棋盘走缓存，省去每秒几万格）
                RECT cr;
                GetClientRect(hDlg, &cr);
                RECT band = { 0, g.infoY - 2, cr.right, g.infoY + 22 };
                InvalidateRect(hDlg, &band, FALSE);
                return (INT_PTR)TRUE;
            }
            break;

        case WM_PAINT:
            PaintBoard(hDlg);
            return (INT_PTR)TRUE;

        case WM_DRAWITEM:
            {
                const DRAWITEMSTRUCT* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
                if (item != nullptr && item->CtlType == ODT_BUTTON)
                {
                    FillRect(item->hDC, &item->rcItem, GetSurfaceBrush());
                    WCHAR szText[64] = L"";
                    GetWindowTextW(item->hwndItem, szText, _countof(szText));
                    const int ids[] = { IDC_MS_BEGIN, IDC_MS_INTER,
                                        IDC_MS_EXPERT, IDC_MS_CUSTOM };
                    ButtonLook look = ButtonLook::Secondary;
                    for (int i = 0; i < 4; ++i)
                    {
                        if (item->CtlID == ids[i]
                            && static_cast<int>(g.difficulty) == i)
                        {
                            look = ButtonLook::Primary;
                            break;
                        }
                    }
                    if (item->CtlID == IDC_MS_APPLY) look = ButtonLook::Primary;
                    DrawRoundedButton(item->hDC, item->rcItem, szText, look, false,
                                      (item->itemState & ODS_SELECTED) != 0);
                    return (INT_PTR)TRUE;
                }
            }
            break;

        case WM_COMMAND:
            switch (LOWORD(wParam))
            {
            case IDC_MS_BEGIN:
                ApplyPreset(hDlg, DBeginner);
                UpdateDifficultyButtons(hDlg);
                return (INT_PTR)TRUE;
            case IDC_MS_INTER:
                ApplyPreset(hDlg, DIntermediate);
                UpdateDifficultyButtons(hDlg);
                return (INT_PTR)TRUE;
            case IDC_MS_EXPERT:
                ApplyPreset(hDlg, DExpert);
                UpdateDifficultyButtons(hDlg);
                return (INT_PTR)TRUE;
            case IDC_MS_CUSTOM:
                g.difficulty = DCustom;
                UpdateDifficultyButtons(hDlg);
                return (INT_PTR)TRUE;
            case IDC_MS_APPLY:
                {
                    // 自定义不加限制：输入什么就用什么（仅内部防崩溃钳制，见 ApplyDifficulty）
                    WCHAR buf[16] = {};
                    GetDlgItemTextW(hDlg, IDC_MS_ROWS, buf, _countof(buf));
                    const int rows = _wtoi(buf);
                    GetDlgItemTextW(hDlg, IDC_MS_COLS, buf, _countof(buf));
                    const int cols = _wtoi(buf);
                    GetDlgItemTextW(hDlg, IDC_MS_MINES, buf, _countof(buf));
                    const int mines = _wtoi(buf);
                    ApplyDifficulty(hDlg, rows, cols, mines, DCustom);
                    UpdateDifficultyButtons(hDlg);
                }
                return (INT_PTR)TRUE;
            }
            break;

        case WM_LBUTTONDOWN:
            {
                const int x = LOWORD(lParam);
                const int y = HIWORD(lParam);
                RECT rr;
                RestartRect(rr);
                if (InRect(x, y, rr))
                {
                    KillTimer(hDlg, kTimerId);
                    ResetGame();
                    InvalidateRect(hDlg, nullptr, TRUE);
                    return (INT_PTR)TRUE;
                }
                if (g.over) return (INT_PTR)TRUE;
                int r = 0, c = 0;
                if (!CellAt(x, y, r, c)) return (INT_PTR)TRUE;

                if (g.first)
                {
                    PlaceMines(r, c);
                    g.first = false;
                    g.timing = true;
                    g.startTick = GetTickCount64();
                    SetTimer(hDlg, kTimerId, 1000, nullptr);
                }
                const int idx = Index(r, c);
                if (g.state[idx] == Flagged || g.state[idx] == Revealed)
                {
                    return (INT_PTR)TRUE;
                }
                if (g.mine[idx])
                {
                    g.state[idx] = Revealed;
                    g.over = true;
                    // 踩雷嘲讽：和任务管理器同款窗（杂鱼风，10 秒自动消失）
                    static const wchar_t* const kMineTaunts[] = {
                        L"杂鱼☆踩雷了？手气真不错~",
                        L"杂鱼~ 这雷是为你准备的吧（笑）",
                        L"杂鱼★ boom！恭喜解锁新死法",
                        L"杂鱼，扫雷都被你扫炸了♪",
                        L"杂鱼orz 连第一关都过不了呀~",
                        L"杂鱼，要不我帮你把雷全标出来？",
                        L"杂鱼☆ 这波操作我给零分，下次努力~",
                        L"杂鱼，雷：你礼貌吗？",
                    };
                    const int which = rand() % (sizeof(kMineTaunts) / sizeof(kMineTaunts[0]));
                    TaskmgrInternal::ShowCustomTaunt(kMineTaunts[which]);
                }
                else
                {
                    Reveal(r, c);
                    CheckWin();
                }
                if (g.over) KillTimer(hDlg, kTimerId);
                g_boardDirty = true;
                InvalidateRect(hDlg, nullptr, FALSE);
            }
            return (INT_PTR)TRUE;

        case WM_RBUTTONDOWN:
            {
                if (g.over) return (INT_PTR)TRUE;
                int r = 0, c = 0;
                if (!CellAt(LOWORD(lParam), HIWORD(lParam), r, c))
                {
                    return (INT_PTR)TRUE;
                }
                const int idx = Index(r, c);
                if (g.state[idx] == Revealed) return (INT_PTR)TRUE;
                if (g.state[idx] == Flagged)
                {
                    g.state[idx] = Hidden;
                    --g.flags;
                }
                else
                {
                    g.state[idx] = Flagged;
                    ++g.flags;
                }
                g_boardDirty = true;
                InvalidateRect(hDlg, nullptr, FALSE);
            }
            return (INT_PTR)TRUE;

        case WM_CTLCOLORDLG:
        case WM_CTLCOLORSTATIC:
            SetBkColor(reinterpret_cast<HDC>(wParam), ColorSurface());
            SetTextColor(reinterpret_cast<HDC>(wParam), ColorText());
            return reinterpret_cast<INT_PTR>(GetSurfaceBrush());

        case WM_CLOSE:
            ShowWindow(hDlg, SW_HIDE);
            KillTimer(hDlg, kTimerId);
            return (INT_PTR)TRUE;

        case WM_DESTROY:
            ReleaseCache();
            g_hMine = nullptr;
            return (INT_PTR)TRUE;
        }
        return (INT_PTR)FALSE;
    }
}

void ShowMinesweeper(HINSTANCE hInstance, HWND hOwner)
{
    if (g_hMine != nullptr && IsWindow(g_hMine))
    {
        ShowWindow(g_hMine, SW_SHOW);
        SetForegroundWindow(g_hMine);
        return;
    }

    HWND h = CreateDialogW(hInstance,
                           MAKEINTRESOURCE(IDD_MINESWEEPER),
                           hOwner, MineProc);
    if (h == nullptr) return;
    g_hMine = h;
    ShowWindow(h, SW_SHOW);
    UpdateWindow(h);
}
