#include "MainInternal.h"
#include "Theme.h"

// 右下角那块“可以拖着改大小”的把手：命中判断 + 画三条斜纹。
// 拖拽本身走系统原生（WM_NCHITTEST 返回 HTBOTTOMRIGHT），这里不管。

namespace MainInternal
{
    bool HitTest(HWND hWnd, int screenX, int screenY)
    {
        POINT pt = { screenX, screenY };
        ScreenToClient(hWnd, &pt);

        RECT rc;
        GetClientRect(hWnd, &rc);

        // 命中范围比画出来的斜纹稍大一点，更好点中
        const int size = MulDiv(kResizeGripPx, uiDpi, 96) + MulDiv(8, uiDpi, 96);
        return (pt.x >= rc.right - size && pt.y >= rc.bottom - size
                && pt.x <= rc.right && pt.y <= rc.bottom);
    }

    void Draw(HDC hdc, const RECT& rc)
    {
        const int pad  = MulDiv(4, uiDpi, 96);
        const int step = MulDiv(5, uiDpi, 96);

        HPEN hPen = CreatePen(PS_SOLID, 1, ColorGrip());
        HGDIOBJ hOldPen = SelectObject(hdc, hPen);

        // 三条由短到长的斜线，就是系统状态栏上那种经典缩放把手
        for (int i = 1; i <= 3; ++i)
        {
            const int d = i * step;
            MoveToEx(hdc, rc.right - pad - d, rc.bottom - pad, nullptr);
            LineTo(hdc, rc.right - pad, rc.bottom - pad - d);
        }

        SelectObject(hdc, hOldPen);
        DeleteObject(hPen);
    }
}