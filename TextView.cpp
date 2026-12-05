// windows.h 会定义 min/max 宏，和 std::min/std::max 冲突（C2589）。
// 必须在包含 windows.h 之前定义 NOMINMAX；本工程无预编译头，放在这里即可。
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "framework.h"
#include "Theme.h"          // 大号字体和正文颜色
#include "ResourceText.h"   // 读取资源里的 txt（解码逻辑在那边）
#include "TextView.h"

#include <algorithm>
#include <cstdio>       // swscanf_s（解析 #RRGGBB）
#include <vector>

namespace
{
    constexpr int kPadding = 16;        // 文字四周留白（96 DPI 下的像素，按 DPI 缩放）
    constexpr int kDefaultSizePt = 0;   // 0 表示用配置注入的正文默认字号

    // 按 \r\n、单独的 \r、单独的 \n 三种换行切开。
    std::vector<std::wstring> SplitLines(const std::wstring& text)
    {
        std::vector<std::wstring> lines;
        std::wstring current;

        for (size_t i = 0; i < text.size(); ++i)
        {
            const wchar_t ch = text[i];
            if (ch == L'\r' || ch == L'\n')
            {
                lines.push_back(current);
                current.clear();
                if (ch == L'\r' && i + 1 < text.size() && text[i + 1] == L'\n')
                {
                    ++i;    // 吃掉 \r\n 里的 \n
                }
            }
            else
            {
                current.push_back(ch);
            }
        }

        if (!current.empty())
        {
            lines.push_back(current);
        }
        return lines;
    }

    std::wstring Trim(const std::wstring& s)
    {
        size_t b = 0, e = s.size();
        while (b < e && (s[b] == L' ' || s[b] == L'\t')) ++b;
        while (e > b && (s[e - 1] == L' ' || s[e - 1] == L'\t')) --e;
        return s.substr(b, e - b);
    }

    std::wstring ToLower(std::wstring s)
    {
        for (wchar_t& ch : s)
        {
            if (ch >= L'A' && ch <= L'Z') ch = ch - L'A' + L'a';
        }
        return s;
    }

    // 颜色名 → COLORREF。认英文常用色名和 #RRGGBB。认不出返回 CLR_INVALID。
    COLORREF ParseColor(const std::wstring& raw)
    {
        const std::wstring name = ToLower(Trim(raw));
        if (name.empty() || name == L"default" || name == L"reset" || name == L"auto")
        {
            return CLR_INVALID;                 // 用主题默认色
        }
        if (name.size() == 7 && name[0] == L'#')
        {
            int r = 0, g = 0, b = 0;
            if (swscanf_s(name.c_str() + 1, L"%02x%02x%02x", &r, &g, &b) == 3)
            {
                return RGB(r, g, b);
            }
            return CLR_INVALID;
        }
        if (name == L"red")    return RGB(0xE0, 0x3A, 0x3A);
        if (name == L"green")  return RGB(0x2E, 0x9E, 0x5B);
        if (name == L"blue")   return RGB(0x2F, 0x6F, 0xE0);
        if (name == L"yellow") return RGB(0xD9, 0xA4, 0x1B);
        if (name == L"orange") return RGB(0xE2, 0x7A, 0x22);
        if (name == L"purple" || name == L"violet") return RGB(0x8B, 0x5C, 0xC9);
        if (name == L"pink")   return RGB(0xD9, 0x5A, 0x8C);
        if (name == L"cyan" || name == L"aqua") return RGB(0x1F, 0x9E, 0xA8);
        if (name == L"gray" || name == L"grey") return RGB(0x7A, 0x84, 0x93);
        if (name == L"black")  return RGB(0x1F, 0x29, 0x37);
        if (name == L"white")  return RGB(0xF5, 0xF7, 0xFA);
        if (name == L"gold")   return RGB(0xC8, 0xA0, 0x3C);
        return CLR_INVALID;     // 认不出就当默认色，不让标记本身显示成乱七八糟的东西
    }

    // 解析单个标记内容（不含 << 和 >>）。成功返回 true 并更新样式。
    bool ApplyMark(const std::wstring& raw, COLORREF& color, int& sizePt)
    {
        const std::wstring mark = Trim(raw);
        const std::wstring low = ToLower(mark);

        if (low == L"reset" || low == L"default")
        {
            color = CLR_INVALID;
            sizePt = kDefaultSizePt;
            return true;
        }
        if (low.rfind(L"color=", 0) == 0)
        {
            color = ParseColor(mark.substr(6));
            return true;
        }
        if (low.rfind(L"size=", 0) == 0)
        {
            const std::wstring num = Trim(mark.substr(5));
            if (num.empty() || low.find(L"default") != std::wstring::npos
                || low.find(L"reset") != std::wstring::npos)
            {
                sizePt = kDefaultSizePt;
                return true;
            }
            const int pt = _wtoi(num.c_str());
            sizePt = (pt >= 6 && pt <= 96) ? pt : kDefaultSizePt;   // 越界就恢复默认
            return true;
        }
        return false;   // 不认识的标记：整串原样当可见文字显示
    }
}

// 解析一行：把带样式的标记剥掉，切出若干段。
void TextView::ParseLine(const std::wstring& line,
                         std::wstring& visible,
                         std::vector<StyledSegment>& segments)
{
    visible.clear();
    segments.clear();

    COLORREF color = CLR_INVALID;   // 当前样式
    int sizePt = kDefaultSizePt;
    size_t i = 0;

    auto appendChar = [&](wchar_t ch)
    {
        visible.push_back(ch);
        // 和上一段样式相同就并进去，避免逐字符一段导致绘制过碎
        if (!segments.empty()
            && segments.back().color == color
            && segments.back().sizePt == sizePt)
        {
            segments.back().text.push_back(ch);
        }
        else
        {
            StyledSegment seg;
            seg.text.push_back(ch);
            seg.color = color;
            seg.sizePt = sizePt;
            segments.push_back(seg);
        }
    };

    while (i < line.size())
    {
        if (line[i] == L'<' && i + 1 < line.size() && line[i + 1] == L'<')
        {
            // 找最近的 >>
            const size_t close = line.find(L">>", i + 2);
            if (close != std::wstring::npos)
            {
                const std::wstring content = line.substr(i + 2, close - i - 2);
                COLORREF newColor = color;
                int newSize = sizePt;
                if (ApplyMark(content, newColor, newSize))
                {
                    color = newColor;
                    sizePt = newSize;
                    i = close + 2;
                    continue;
                }
                // 不认识的标记：不吞，当作普通字符原样输出
            }
        }
        appendChar(line[i]);
        ++i;
    }
}

bool TextView::LoadFromResource(HINSTANCE hInstance, int resId)
{
    std::wstring text;
    if (!LoadResourceText(hInstance, resId, text))
    {
        LoadText(L"");      // 资源也没了，清干净，别留着上一份内容
        return false;
    }
    return LoadText(text);
}

bool TextView::LoadText(const std::wstring& text)
{
    m_lines.clear();
    m_visibleLines.clear();
    m_segments.clear();
    m_current = 0;
    m_revealed = 0;
    m_tickCount = 0;

    m_lines = SplitLines(text);
    m_visibleLines.reserve(m_lines.size());
    m_segments.reserve(m_lines.size());
    for (const std::wstring& line : m_lines)
    {
        std::wstring visible;
        std::vector<StyledSegment> segments;
        ParseLine(line, visible, segments);
        m_visibleLines.push_back(visible);
        m_segments.push_back(segments);
    }
    return !m_lines.empty();
}

void TextView::SetBaseSizePt(int pointSize)
{
    // 和 DisplayFontPt 的钳位保持一致，越界就退回 18
    m_baseSizePt = (pointSize >= 6 && pointSize <= 96) ? pointSize : 18;
}

bool TextView::ShowNextLine()
{
    if (m_lines.empty() || IsAtEnd())
    {
        return false;
    }
    ++m_current;
    // 新的一句从第一个字重新打起
    m_revealed = 0;
    m_tickCount = 0;
    return true;
}

bool TextView::TickTypewriter()
{
    if (m_visibleLines.empty())
    {
        return false;
    }
    const size_t total = m_visibleLines[m_current].size();
    if (m_revealed >= total)
    {
        return false;
    }

    ++m_tickCount;      // 光标按帧闪烁
    ++m_revealed;       // 一帧出一个字（中文按 wchar 计）
    return m_revealed < total;
}

bool TextView::IsTyping() const
{
    return !m_visibleLines.empty() && m_revealed < m_visibleLines[m_current].size();
}

bool TextView::IsAtEnd() const
{
    return m_lines.empty() || (m_current + 1 >= m_lines.size());
}

std::vector<std::wstring> TextView::GetSeenLines() const
{
    if (m_visibleLines.empty())
    {
        return {};
    }
    return std::vector<std::wstring>(m_visibleLines.begin(),
                                     m_visibleLines.begin() + m_current + 1);
}

void TextView::Draw(HDC hdc, const RECT& rcArea) const
{
    if (m_visibleLines.empty() || m_current >= m_visibleLines.size())
    {
        return;
    }

    const std::wstring& full = m_visibleLines[m_current];

    // 只画已经揭示的那一段；还在打的时候尾部挂一个会闪的光标。
    // 测高用完整的一句，这样逐字出现时垂直居中的位置不会跟着上下跳。
    const size_t shownCount = (m_revealed < full.size()) ? m_revealed : full.size();
    const bool typing = shownCount < full.size();

    const int dpi = GetDeviceCaps(hdc, LOGPIXELSY);
    if (dpi <= 0)
    {
        // 极端情况：拿不到 DPI 就按 96 算，别让 MulDiv 除零
    }
    const int effectiveDpi = dpi > 0 ? dpi : 96;
    const int padding = MulDiv(kPadding, effectiveDpi, 96);

    // 正文区域，四周留白
    RECT rcContent = rcArea;
    rcContent.left += padding;
    rcContent.right -= padding;
    rcContent.top += padding;
    rcContent.bottom -= padding;
    if (rcContent.right - rcContent.left < 8 || rcContent.bottom - rcContent.top < 8)
    {
        return;     // 窗口被拖得太小，没地方画
    }

    const std::vector<StyledSegment>& segments = m_segments[m_current];
    const bool hasStyle = std::any_of(segments.begin(), segments.end(),
        [](const StyledSegment& s)
        {
            return s.color != CLR_INVALID || s.sizePt != kDefaultSizePt;
        });

    const int oldBkMode = SetBkMode(hdc, TRANSPARENT);
    const COLORREF oldTextColor = SetTextColor(hdc, ColorText());
    HFONT hBaseFont = DisplayFontPt(m_baseSizePt);   // 正文默认字号（配置注入）
    HGDIOBJ hOldFont = SelectObject(hdc, hBaseFont);

    if (!hasStyle)
    {
        // ---- 没有样式标记：走原来的 DrawTextW 路径，外观零变化 ----
        std::wstring shown = full.substr(0, shownCount);
        if (typing && (m_tickCount % 8) < 5)
        {
            shown += L"|";
        }

        RECT rcMeasure = rcContent;
        DrawTextW(hdc, full.c_str(), static_cast<int>(full.size()), &rcMeasure,
                  DT_CALCRECT | DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);

        const int textHeight = rcMeasure.bottom - rcMeasure.top;
        const int areaHeight = rcContent.bottom - rcContent.top;

        RECT rcDraw = rcContent;
        if (textHeight < areaHeight)
        {
            rcDraw.top += (areaHeight - textHeight) / 2;
        }
        DrawTextW(hdc, shown.c_str(), static_cast<int>(shown.size()), &rcDraw,
                  DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
    }
    else
    {
        // ---- 有样式标记：逐段测量、折行、居中绘制 ----
        // 先把「已揭示」的部分按段切开，再逐段按各自字体测量折行。
        struct Cell
        {
            std::wstring text;      // 这一段落在当前行的文字
            COLORREF color;
            int sizePt;
            int width;
            int height;
            int row;                // 第几行
        };
        std::vector<Cell> cells;

        size_t consumed = 0;        // 本段已经吃了几个可见字符
        int x = 0;                  // 当前行的累计像素宽
        int row = 0;

        const int maxWidth = rcContent.right - rcContent.left;

        for (const StyledSegment& seg : segments)
        {
            const size_t segVisible = seg.text.size();
            const size_t take = (consumed < shownCount)
                              ? std::min(segVisible, shownCount - consumed) : 0;
            consumed += segVisible;

            if (take == 0)
            {
                continue;
            }

            HFONT font = (seg.sizePt == kDefaultSizePt)
                       ? hBaseFont : DisplayFontPt(seg.sizePt);
            HGDIOBJ old = SelectObject(hdc, font);
            TEXTMETRICW tm = {};
            GetTextMetricsW(hdc, &tm);

            for (size_t k = 0; k < take; ++k)
            {
                const wchar_t ch = seg.text[k];
                SIZE sz = {};
                GetTextExtentPoint32W(hdc, &ch, 1, &sz);
                const int cw = std::max(static_cast<int>(sz.cx), 1);
                const int ch_h = std::max(static_cast<int>(tm.tmHeight), 1);

                // 中文/英文都按字符折行；当前行已有内容且放不下就换行
                if (x > 0 && x + cw > maxWidth)
                {
                    x = 0;
                    ++row;
                }

                Cell cell;
                cell.text.assign(1, ch);
                cell.color = (seg.color == CLR_INVALID) ? ColorText() : seg.color;
                cell.sizePt = seg.sizePt;
                cell.width = cw;
                cell.height = ch_h;
                cell.row = row;
                cells.push_back(cell);
                x += cw;
            }
            SelectObject(hdc, old);
        }

        // 光标：打字中且闪烁相位显示时，在最后一格后面挂一个竖线
        if (typing && (m_tickCount % 8) < 5)
        {
            HFONT font = hBaseFont;
            HGDIOBJ old = SelectObject(hdc, font);
            TEXTMETRICW tm = {};
            GetTextMetricsW(hdc, &tm);
            SIZE sz = {};
            GetTextExtentPoint32W(hdc, L"|", 1, &sz);
            Cell cell;
            cell.text = L"|";
            cell.color = ColorText();
            cell.sizePt = kDefaultSizePt;
            cell.width = std::max(static_cast<int>(sz.cx), 1);
            cell.height = std::max(static_cast<int>(tm.tmHeight), 1);
            cell.row = cells.empty() ? 0 : cells.back().row;
            cells.push_back(cell);
            SelectObject(hdc, old);
        }

        if (!cells.empty())
        {
            const int rowCount = cells.back().row + 1;

            // 每行高 = 该行里最高的一格
            std::vector<int> rowHeight(rowCount, 0);
            for (const Cell& cell : cells)
            {
                rowHeight[cell.row] = std::max(rowHeight[cell.row], cell.height);
            }
            int totalHeight = 0;
            for (int h : rowHeight) totalHeight += h;

            const int areaHeight = rcContent.bottom - rcContent.top;
            int y = rcContent.top;
            if (totalHeight < areaHeight)
            {
                y += (areaHeight - totalHeight) / 2;
            }

            // 每行宽，用于水平居中
            std::vector<int> rowWidth(rowCount, 0);
            for (const Cell& cell : cells)
            {
                rowWidth[cell.row] += cell.width;
            }
            std::vector<int> rowX(rowCount, 0);
            for (int r = 0; r < rowCount; ++r)
            {
                rowX[r] = rcContent.left
                        + std::max(0, (maxWidth - rowWidth[r]) / 2);
            }

            // 逐格绘制：同一行内按各自基线对齐底边
            std::vector<int> penX = rowX;
            for (const Cell& cell : cells)
            {
                HFONT font = (cell.sizePt == kDefaultSizePt)
                           ? hBaseFont : DisplayFontPt(cell.sizePt);
                HGDIOBJ old = SelectObject(hdc, font);
                SetTextColor(hdc, cell.color);

                // 行首 y：前面各行高度之和，格在行内垂直居中
                int rowTop = y;
                for (int r = 0; r < cell.row; ++r) rowTop += rowHeight[r];
                const int cellY = rowTop + (rowHeight[cell.row] - cell.height) / 2;

                TextOutW(hdc, penX[cell.row], cellY,
                         cell.text.c_str(), static_cast<int>(cell.text.size()));
                penX[cell.row] += cell.width;
                SelectObject(hdc, old);
            }
        }
    }

    SelectObject(hdc, hOldFont);
    SetTextColor(hdc, oldTextColor);
    SetBkMode(hdc, oldBkMode);
}
