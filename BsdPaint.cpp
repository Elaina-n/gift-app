#include "BsdInternal.h"

// 蓝屏的四套排版：玩笑版（第 1 张）、真 Win10 版（倒数第 2 张）、
// 经典 STOP 版、重启那一幕。全部纯 GDI 自绘，不碰任何系统能力。

namespace Bsd
{
    int Line(HDC hdc, int x, int y, int maxW, HFONT hFont, const std::wstring& text,
             RECT* outRect)
    {
        HFONT hOld = static_cast<HFONT>(SelectObject(hdc, hFont));

        RECT rc = { x, y, x + maxW, y + 1 };
        const int height = DrawTextW(hdc, text.c_str(), -1, &rc,
            DT_LEFT | DT_EDITCONTROL | DT_WORDBREAK | DT_CALCRECT);

        rc.bottom = y + height;
        DrawTextW(hdc, text.c_str(), -1, &rc, DT_LEFT | DT_EDITCONTROL | DT_WORDBREAK);

        SelectObject(hdc, hOld);

        if (outRect != nullptr)
        {
            *outRect = rc;
        }
        return height;
    }

    // ---- 左下角那块“二维码” ----
    // 只是照着真蓝屏画的花纹：三个角有定位方块，中间填一半伪随机点，远看像二维码，
    // 实际上扫不出任何东西（也不该扫出东西）。
    constexpr int kQrModules = 25;

    // 定位图案：返回 1 = 实心、0 = 空、-1 = 不在图案范围内
    static int QrFinderCell(int x, int y, int ox, int oy)
    {
        if (x < ox || x >= ox + 7 || y < oy || y >= oy + 7)
        {
            return -1;
        }
        const int dx = x - ox;
        const int dy = y - oy;
        const bool border = (dx == 0 || dx == 6 || dy == 0 || dy == 6);
        const bool core   = (dx >= 2 && dx <= 4 && dy >= 2 && dy <= 4);
        return (border || core) ? 1 : 0;
    }

    // 真蓝屏那块是白底 + 深色模块，所以先铺一个白方块，再把实心模块涂深色。
    // 位置由调用方给（要和右边的小字对齐），outSize 带出边长。
    static void DrawFakeQr(HDC hdc, int x, int y, int dpi, int* outSize)
    {
        const int cell = MulDiv(kQrSizePx, dpi, 96) / kQrModules;
        const int qrSize = cell > 0 ? cell * kQrModules : 0;

        if (outSize != nullptr)
        {
            *outSize = qrSize;
        }
        if (cell <= 0)
        {
            return;
        }

        const RECT rcBox = { x, y, x + qrSize, y + qrSize };
        FillRect(hdc, &rcBox, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));

        HBRUSH hModule = CreateSolidBrush(RGB(0x14, 0x14, 0x14));

        for (int my = 0; my < kQrModules; ++my)
        {
            for (int mx = 0; mx < kQrModules; ++mx)
            {
                int value = QrFinderCell(mx, my, 0, 0);
                if (value < 0) value = QrFinderCell(mx, my, kQrModules - 7, 0);
                if (value < 0) value = QrFinderCell(mx, my, 0, kQrModules - 7);

                if (value < 0)
                {
                    // 定位图案外面留一圈白边，和真二维码一样
                    const bool nearFinder = (mx <= 7 && my <= 7)
                        || (mx >= kQrModules - 8 && my <= 7)
                        || (mx <= 7 && my >= kQrModules - 8);

                    if (nearFinder)
                    {
                        value = 0;
                    }
                    else
                    {
                        const unsigned h = static_cast<unsigned>(mx * 92837111u)
                                         ^ static_cast<unsigned>(my * 689287499u)
                                         ^ static_cast<unsigned>(mx * my * 283923481u);
                        value = static_cast<int>((h >> 11) & 1u);
                    }
                }

                if (value == 1)
                {
                    RECT rcCell = { x + mx * cell, y + my * cell,
                                    x + mx * cell + cell, y + my * cell + cell };
                    FillRect(hdc, &rcCell, hModule);
                }
            }
        }

        DeleteObject(hModule);
    }

    // 进度行文字：跑动中显示当前百分比，定格后一律 100%
    static std::wstring PercentText()
    {
        if (finished)
        {
            return L"100% 完成";
        }
        WCHAR szNum[8] = L"";
        wsprintfW(szNum, L"%d", percent);
        return std::wstring(szNum) + L"% 完成";
    }

    // ---- 第 1 张：玩笑版蓝屏（进度就跑在这一张上）----
    void PaintJoke(HDC hdc, const RECT& rc, int dpi)
    {
        const int gap = MulDiv(1, dpi, 96);

        const int x = MulDiv(rc.right, 1, 10);
        const int maxW = rc.right - 2 * x;
        int y = MulDiv(rc.bottom, 1, 6);

        y += Line(hdc, x, y, maxW, hSadFont, L":(") + 30 * gap;
        y += Line(hdc, x, y, maxW, hBigFont, L"杂鱼再不同意你电脑就是我的了o~~~") + 18 * gap;

        y += Line(hdc, x, y, maxW, hBodyFont, L"你的设备遇到一个必须同意的协议。") + 6 * gap;
        y += Line(hdc, x, y, maxW, hBodyFont, L"正在替你自动同意，别挣扎了。") + 24 * gap;

        // 记下进度那一行的位置：数字变化只重画这一块，既不糊也不用整屏闪
        RECT rcPercent = {};
        y += Line(hdc, x, y, maxW, hBodyFont, PercentText(), &rcPercent) + 24 * gap;
        InflateRect(&rcPercent, 2 * gap, 2 * gap);
        Bsd::rcPercent = rcPercent;
        hasPercentRect = true;

        Line(hdc, x, y, maxW, hBodyFont,
             finished ? L"杂鱼~~~~，再不同意你的电脑就有点危险了o~~~~"
                      : L"点不点同意？！");

        int qrSize = 0;
        DrawFakeQr(hdc, x, y + 34 * gap, dpi, &qrSize);
    }

    // ---- 倒数第 2 张：照真 Win10 中文蓝屏原样画 ----
    void PaintWin10(HDC hdc, const RECT& rc, int dpi)
    {
        const int gap = MulDiv(1, dpi, 96);        // 1 逻辑像素的间距单位

        const int x = MulDiv(rc.right, 1, 10);
        const int maxW = rc.right - 2 * x;
        int y = MulDiv(rc.bottom, 1, 6);

        y += Line(hdc, x, y, maxW, hSadFont, L":(") + 36 * gap;

        // 两行说明用最大一号的字，百分比和它同号 —— 和真蓝屏一致
        y += Line(hdc, x, y, maxW, hBigFont, L"你的设备遇到问题，需要重启。") + 2 * gap;
        y += Line(hdc, x, y, maxW, hBigFont,
                  L"我们只收集某些错误信息，然后为你重新启动。") + 30 * gap;

        // 记下进度那一行的位置：数字变化只重画这一块，既不糊也不用整屏闪
        RECT rcPercent = {};
        y += Line(hdc, x, y, maxW, hBigFont, PercentText(), &rcPercent) + 30 * gap;
        InflateRect(&rcPercent, 2 * gap, 2 * gap);
        Bsd::rcPercent = rcPercent;
        hasPercentRect = true;

        // 那条分隔线
        const int ruleH = gap > 1 ? gap : 1;
        const RECT rcRule = { x, y, x + MulDiv(maxW, 7, 10), y + ruleH };
        FillRect(hdc, &rcRule, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        y += ruleH + 26 * gap;

        // 二维码 + 右边四行小字
        int qrSize = 0;
        DrawFakeQr(hdc, x, y, dpi, &qrSize);

        const int tx = x + qrSize + 22 * gap;
        const int tw = rc.right - x - tx;
        int ty = y + 2 * gap;

        ty += Line(hdc, tx, ty, tw, hInfoFont,
                   L"有关此问题的详细信息和可能的解决方法，请访问") + 2 * gap;
        ty += Line(hdc, tx, ty, tw, hInfoFont,
                   L"https://www.windows.com/stopcode") + 14 * gap;
        ty += Line(hdc, tx, ty, tw, hInfoFont,
                   L"如果致电支持人员，请向他们提供以下信息：") + 2 * gap;
        Line(hdc, tx, ty, tw, hInfoFont, L"终止代码: CRITICAL_PROCESS_DIED");
    }

    // ---- 经典 STOP 排版：等宽白字 + 一堆术语，老蓝屏那味儿 ----
    void PaintClassic(HDC hdc, const RECT& rc, int dpi)
    {
        const int gap = MulDiv(1, dpi, 96);
        const int x = MulDiv(rc.right, 1, 20);
        const int maxW = rc.right - 2 * x;
        int y = MulDiv(rc.bottom, 1, 9);

        y += Line(hdc, x, y, maxW, hMonoFont,
            L"*** 停止： 0x000000F4 (0x0000000000000003, 0xFFFFFA8009F2F060,") + gap;
        y += Line(hdc, x, y, maxW, hMonoFont,
            L"            0xFFFFF800030DAF60, 0xFFFFF88000000000)") + 16 * gap;

        y += Line(hdc, x, y, maxW, hMonoFont,
            L"如果这是您第一次看到蓝色错误屏幕，请重启电脑（重启也没用）。") + 4 * gap;
        y += Line(hdc, x, y, maxW, hMonoFont,
            L"如果重启后仍出现此屏幕，请按下列步骤检查：") + 4 * gap;
        y += Line(hdc, x, y, maxW, hMonoFont,
            L"  (1) 确认已安装并同意《用户协议》。") + 4 * gap;
        y += Line(hdc, x, y, maxW, hMonoFont,
            L"  (2) 内存管理错误通常与硬件无关 —— 与态度有关。") + 16 * gap;

        y += Line(hdc, x, y, maxW, hMonoFont,
            L"正在收集自动故障转储 ...") + 4 * gap;
        y += Line(hdc, x, y, maxW, hMonoFont,
            L"故障转储完成 100%") + 16 * gap;

        y += Line(hdc, x, y, maxW, hMonoFont,
            L"故障转储已写入: C:\\Windows\\MEMORY.DMP") + 2 * gap;
        y += Line(hdc, x, y, maxW, hMonoFont,
            L"转储 ID:        110626-40732.01") + 16 * gap;

        Line(hdc, x, y, maxW, hMonoFont,
            L"*** 这台电脑暂时由学长代管 · 协议已视为你同意 ***");
    }

    // ---- 假重启画面：还是那块蓝 + 一截转动的点弧 + 「正在重新启动」----
    // Win10 重启时屏幕不黑，蓝底一直留着，只有字和圈圈在换。
    // 只是演一遍，不调用任何系统重启 / 关机能力；演完蓝屏自己收，主窗口还回去。
    void PaintReboot(HDC hdc, const RECT& rc, int dpi)
    {
        FillRect(hdc, &rc, hBlue);

        const int unit = MulDiv(dpi, 1, 96);           // 1 逻辑像素
        const int cx = rc.right / 2;
        const int cy = rc.bottom / 2 - 40 * unit;
        const int radius = 26 * unit;
        const int dot = 4 * unit;

        // 12 个方位（每 30 度一档），5 个点连成一截弧，整弧每帧转一档
        static const int kDir[12][2] = {
            {   0, -10 }, {   5,  -9 }, {   9,  -5 }, {  10,   0 },
            {   9,   5 }, {   5,   9 }, {   0,  10 }, {  -5,   9 },
            {  -9,   5 }, { -10,   0 }, {  -9,  -5 }, {  -5,  -9 },
        };

        HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(WHITE_BRUSH));
        HPEN hPen = CreatePen(PS_NULL, 0, RGB(0, 0, 0));   // 点不要描边
        HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, hPen));

        const int head = rebootFrame % 12;
        for (int i = 0; i < 5; ++i)
        {
            const int slot = (head + i) % 12;
            const int px = cx + kDir[slot][0] * radius / 10;
            const int py = cy + kDir[slot][1] * radius / 10;
            Ellipse(hdc, px - dot, py - dot, px + dot, py + dot);
        }

        SelectObject(hdc, oldPen);
        DeleteObject(hPen);
        SelectObject(hdc, oldBrush);

        // 文字比蓝屏正文大一号，位置在圈圈下面
        RECT rcText = { 0, cy + radius + 30 * unit, rc.right, 0 };
        rcText.bottom = rcText.top + 60 * unit;

        HGDIOBJ oldFont = SelectObject(hdc, hBodyFont);
        DrawTextW(hdc, L"正在重新启动", -1, &rcText, DT_CENTER | DT_TOP | DT_SINGLELINE);
        SelectObject(hdc, oldFont);
    }
}