#include "BsdInternal.h"

// 蓝屏用的五套字体。尺寸照 Win10 中文蓝屏在 1080p 下的观感定的
// （都是 96 DPI 逻辑像素，再按当前 DPI 缩放）。

namespace Bsd
{
    int Dpi(HWND hWnd)
    {
        HDC hdc = GetDC(hWnd);
        const int dpi = GetDeviceCaps(hdc, LOGPIXELSY);
        ReleaseDC(hWnd, hdc);
        return dpi > 0 ? dpi : 96;
    }

    // pxAt96 = 96 DPI 下的像素高度，按当前 DPI 缩放
    static HFONT MakeFont(HWND hWnd, int pxAt96, int weight)
    {
        NONCLIENTMETRICSW ncm = { sizeof(NONCLIENTMETRICSW) };
        if (!SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0))
        {
            return (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        }

        LOGFONTW lf = ncm.lfMessageFont;
        lf.lfHeight = -MulDiv(pxAt96, Dpi(hWnd), 96);
        lf.lfWeight = weight;
        lf.lfQuality = CLEARTYPE_QUALITY;

        HFONT hFont = CreateFontIndirectW(&lf);
        return hFont ? hFont : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    }

    // 经典 STOP 那版要等宽排版。NSimSun 是中文 Windows 自带的等宽宋体，
    // 中英文都方方正正，跟老蓝屏那个味道最像；万一没有就退回系统消息字体。
    static HFONT MakeMonoFont(HWND hWnd, int pxAt96)
    {
        LOGFONTW lf = {};
        lf.lfHeight = -MulDiv(pxAt96, Dpi(hWnd), 96);
        lf.lfWeight = FW_NORMAL;
        lf.lfCharSet = GB2312_CHARSET;
        lf.lfPitchAndFamily = FIXED_PITCH | FF_MODERN;
        lstrcpynW(lf.lfFaceName, L"NSimSun", static_cast<int>(sizeof(lf.lfFaceName) / sizeof(WCHAR)));

        HFONT hFont = CreateFontIndirectW(&lf);
        return hFont ? hFont : MakeFont(hWnd, pxAt96, FW_NORMAL);
    }

    void EnsureFonts(HWND hWnd)
    {
        if (hSadFont == nullptr)  hSadFont = MakeFont(hWnd, 170, FW_NORMAL);
        if (hBigFont == nullptr)  hBigFont = MakeFont(hWnd, 34, FW_NORMAL);
        if (hBodyFont == nullptr) hBodyFont = MakeFont(hWnd, 30, FW_NORMAL);
        if (hInfoFont == nullptr) hInfoFont = MakeFont(hWnd, 15, FW_NORMAL);
        if (hMonoFont == nullptr) hMonoFont = MakeMonoFont(hWnd, 16);
    }
}