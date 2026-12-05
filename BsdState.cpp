#include "BsdInternal.h"

// 结局态的现场管理：藏光标 / 藏主窗口，以及右下角那个隐藏出口。
// 全是本程序自己的窗口和光标计数，不碰系统和其它程序。

namespace Bsd
{
    void HideCursor()
    {
        if (cursorHidden)
        {
            return;
        }
        cursorHidden = true;
        for (int i = 0; i < 32 && ShowCursor(FALSE) >= 0; ++i)
        {
        }
    }

    void RestoreCursor()
    {
        if (!cursorHidden)
        {
            return;
        }
        cursorHidden = false;
        for (int i = 0; i < 32 && ShowCursor(TRUE) < 0; ++i)
        {
        }
    }

    void HideMainWindow()
    {
        if (hHiddenMain == nullptr || !IsWindow(hHiddenMain)
            || !IsWindowVisible(hHiddenMain))
        {
            return;
        }
        ShowWindow(hHiddenMain, SW_HIDE);
        mainHidden = true;
    }

    void RestoreMainWindow()
    {
        if (!mainHidden)
        {
            return;
        }
        mainHidden = false;
        if (hHiddenMain != nullptr && IsWindow(hHiddenMain))
        {
            ShowWindow(hHiddenMain, SW_SHOW);
        }
    }

    // 右下角连点够次数 = 隐藏出口
    bool SecretClick(HWND hWnd, LPARAM lParam)
    {
        RECT rc;
        GetClientRect(hWnd, &rc);

        const int edge = MulDiv(kSecretCornerPx, Dpi(hWnd), 96);
        const short px = static_cast<short>(LOWORD(lParam));
        const short py = static_cast<short>(HIWORD(lParam));

        if (px < rc.right - edge || py < rc.bottom - edge)
        {
            secretClicks = 0;
            return false;
        }

        const DWORD now = GetTickCount();
        if (secretClicks > 0 && now - lastSecretTick > kSecretGapMs)
        {
            secretClicks = 0;     // 隔太久就当重新数
        }
        lastSecretTick = now;

        if (++secretClicks < kSecretNeeded)
        {
            return false;
        }

        secretClicks = 0;
        return true;
    }
}