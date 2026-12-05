#include "MainInternal.h"
#include "Theme.h"
#include "TimeDisplay.h"
#include "PinnedButton.h"

// 主窗口的绘制：正文区域计算、WM_PAINT 双缓冲整窗绘制、时间区局部刷新。

namespace MainInternal
{
    // 文字栏占左侧多宽（96 DPI 逻辑像素）；没配文字时宽度为 0，正文不受影响
    constexpr int kSidebarWidthPx = 200;
    constexpr int kSidebarPadPx = 12;

    static int SidebarWidth()
    {
        return sidebarText.empty() ? 0 : MulDiv(kSidebarWidthPx, uiDpi, 96);
    }

    static bool ChildRectInClient(HWND hWnd, HWND hChild, RECT& rcOut)
    {
        if (hChild == nullptr || !GetWindowRect(hChild, &rcOut))
        {
            return false;
        }
        MapWindowPoints(nullptr, hWnd, reinterpret_cast<LPPOINT>(&rcOut), 2);
        return true;
    }

    RECT TextArea(HWND hWnd)
    {
        RECT rcArea;
        GetClientRect(hWnd, &rcArea);

        // 右侧自定义文字栏占掉的地方，正文不再用
        rcArea.right -= SidebarWidth();

        RECT rcBtn;
        if (ChildRectInClient(hWnd, hBtnSyncTime, rcBtn) && rcBtn.bottom + 8 > rcArea.top)
        {
            rcArea.top = rcBtn.bottom + 8;      // 时间下方的「同步时间」也别被正文压住
        }
        if (ChildRectInClient(hWnd, hBtnNextLine, rcBtn) && rcBtn.top - 8 < rcArea.bottom)
        {
            rcArea.bottom = rcBtn.top - 8;
        }

        // 左上角的时间区也别被正文压住
        const int timeBottom = MulDiv(kTimePanelHeightPx, uiDpi, 96);
        if (rcArea.top < timeBottom)
        {
            rcArea.top = timeBottom;
        }
        return rcArea;
    }

    void InvalidateTime(HWND hWnd)
    {
        RECT rc;
        GetClientRect(hWnd, &rc);

        RECT rcTime = { 0, 0, MulDiv(kTimePanelWidthPx, uiDpi, 96),
                             MulDiv(kTimePanelHeightPx, uiDpi, 96) };
        if (rcTime.right > rc.right)   rcTime.right = rc.right;
        if (rcTime.bottom > rc.bottom) rcTime.bottom = rc.bottom;

        InvalidateRect(hWnd, &rcTime, FALSE);   // FALSE：背景在 WM_PAINT 里画，不用先擦
    }

    void DrawSidebar(HWND hWnd, HDC hdc, const RECT& rcClient)
    {
        if (sidebarText.empty())
        {
            return;
        }

        const int width = SidebarWidth();
        const int pad = MulDiv(kSidebarPadPx, uiDpi, 96);

        // 文字栏区域：右侧整条。上避开右上角「用户协议」，下避开右下角按钮排，
        // 这样不会和左上角的时间、同步时间按钮重叠。
        RECT rc = rcClient;
        rc.left = rcClient.right - width;
        rc.top = rcClient.top;
        rc.bottom = rcClient.bottom;

        RECT rcBtn;
        if (ChildRectInClient(hWnd, hBtnNextLine, rcBtn) && rcBtn.top - pad < rc.bottom)
        {
            rc.bottom = rcBtn.top - pad;
        }
        rc.left += pad;
        rc.right -= pad;
        rc.top += pad;
        rc.bottom -= pad;
        if (rc.right - rc.left < 8 || rc.bottom - rc.top < 8)
        {
            return;
        }

        // 和正文区之间画一条竖分隔线
        const int lineX = rcClient.right - width;
        HPEN hPen = CreatePen(PS_SOLID, 1, ColorGrip());
        HGDIOBJ hOldPen = SelectObject(hdc, hPen);
        MoveToEx(hdc, lineX, rc.top, nullptr);
        LineTo(hdc, lineX, rc.bottom);
        SelectObject(hdc, hOldPen);
        DeleteObject(hPen);

        HGDIOBJ hOldFont = SelectObject(hdc, UiFont());
        const int oldBkMode = SetBkMode(hdc, TRANSPARENT);
        const COLORREF oldTextColor = SetTextColor(hdc, ColorText());

        // DT_WORDBREAK 认 \n 换行，长行自动折行；顶部对齐，超出底部就裁掉
        DrawTextW(hdc, sidebarText.c_str(), static_cast<int>(sidebarText.size()), &rc,
                  DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL);

        SetTextColor(hdc, oldTextColor);
        SetBkMode(hdc, oldBkMode);
        SelectObject(hdc, hOldFont);
    }

    void Paint(HWND hWnd)
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);

        RECT rcClient;
        GetClientRect(hWnd, &rcClient);

        if (rcClient.right > 0 && rcClient.bottom > 0)
        {
            // 双缓冲：先在内存里画好，再一次性贴到窗口上
            HDC hMemDc = CreateCompatibleDC(hdc);
            HBITMAP hBitmap = CreateCompatibleBitmap(hdc, rcClient.right, rcClient.bottom);

            if (hMemDc != nullptr && hBitmap != nullptr)
            {
                HGDIOBJ hOldBitmap = SelectObject(hMemDc, hBitmap);

                PaintBackground(hWnd, hMemDc, rcClient);

                // 液态玻璃主题：只给时间区画凸起玻璃面板。
                // 正文区不画大面板——之前那个横穿窗口的面板和中间的横线很突兀。
                if (IsGlassMode())
                {
                    const int dpi = uiDpi;
                    RECT rcTimePanel = {
                        0, 0,
                        MulDiv(kTimePanelWidthPx, dpi, 96),
                        MulDiv(kTimePanelHeightPx, dpi, 96)
                    };
                    DrawGlassPanel(hWnd, hMemDc, rcTimePanel);
                }

                DrawTime(hMemDc, rcClient);
                DrawSidebar(hWnd, hMemDc, rcClient);
                if (showCenterText)
                {
                    textView.Draw(hMemDc, TextArea(hWnd));
                }
                MainInternal::Draw(hMemDc, rcClient);   // 右下角缩放把手

                // 只把失效的那一块贴回屏幕：时钟每秒只动左上角，
                // 换句只动正文区，不必整窗搬运
                const RECT& rcDirty = ps.rcPaint;
                const int dirtyW = rcDirty.right - rcDirty.left;
                const int dirtyH = rcDirty.bottom - rcDirty.top;
                if (dirtyW > 0 && dirtyH > 0)
                {
                    BitBlt(hdc, rcDirty.left, rcDirty.top, dirtyW, dirtyH,
                           hMemDc, rcDirty.left, rcDirty.top, SRCCOPY);
                }
                SelectObject(hMemDc, hOldBitmap);
            }

            if (hBitmap != nullptr) DeleteObject(hBitmap);
            if (hMemDc != nullptr)  DeleteDC(hMemDc);
        }

        EndPaint(hWnd, &ps);
    }
}