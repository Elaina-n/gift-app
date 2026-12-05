#pragma once

#include <windows.h>
#include <string>
#include <vector>

// 文本显示模块。
// 负责三件事：从资源里把 txt 读出来、按行切开、每次只显示其中一行。
// 什么时候换行由界面层决定（现在绑在底部的“下一句”按钮上），
// 模块本身不管时间，也不会自己切换。
//
// 逐字揭示（打字机）也放在这里，但由界面层的定时器驱动 TickTypewriter()，
// 模块自己不开定时器 —— 换句、重绘范围都由 MainWindow 决定。
//
// 行内样式标记（只作用于当前这一行里的某一段，不是全局换色）：
//   <<color=red>>红字<<color=>>后面的字恢复默认
//   <<color=#FF0000>>   十六进制颜色
//   <<size=28>>大字<<size=>> 恢复默认字号
//   <<reset>>           颜色和字号都恢复默认
// 标记本身不显示；没标记的行走原样绘制，外观完全不变。
class TextView
{
public:
    // 从 RCDATA 资源加载文本，resId 是 Resource.h 里的 IDR_TEXT_FILE。
    // 会自己识别 UTF-16 LE / UTF-8（带不带 BOM 都行）/ 本机 ANSI 三种编码。
    bool LoadFromResource(HINSTANCE hInstance, int resId);

    // 从一段已经解码好的文本装载（运行时的外部 txt 走这条）。
    // 两种来源共用同一套切行和打字机重置逻辑。
    bool LoadText(const std::wstring& text);

    // 设置正文默认字号（点数）。句子里的 <<size=N>> 会局部覆盖它，
    // <<size=>> 恢复为这个值。由界面层从配置注入，模块本身不读配置。
    void SetBaseSizePt(int pointSize);

    // 切到下一句；已经是最后一句就不再前进（返回 false）。
    // 换句后打字机自动从第一个字重新打。
    bool ShowNextLine();

    // 是否已经停到最后一句
    bool IsAtEnd() const;

    // ---- 逐字显示（打字机）----
    // 推进一个字；返回 false 表示这一句已经全部显示完，界面层可以停掉定时器。
    bool TickTypewriter();
    // 当前这句是否还在打（打完后光标消失、定时器可以撤掉）
    bool IsTyping() const;

    // 只返回“已经显示过”的句子（第 0 句到当前句），没看过的不会出现在历史里。
    // 返回的是剥离了样式标记的纯文本，历史窗口里不会看到 <<color=...>>。
    std::vector<std::wstring> GetSeenLines() const;

    // 只画当前这一行，在 rcArea 里居中显示（太长会自动折行）。
    void Draw(HDC hdc, const RECT& rcArea) const;

    bool IsEmpty() const { return m_lines.empty(); }
    size_t LineCount() const { return m_lines.size(); }

private:
    // 一段连续相同样式的可见文本
    struct StyledSegment
    {
        std::wstring text;
        COLORREF color = CLR_INVALID;   // CLR_INVALID = 用主题默认色 ColorText()
        int sizePt = 0;                 // 0 = 用默认字号 DisplayFont()
    };

    // 把一行原文解析成「可见文本」和「带样式的段」。标记本身不进 visible。
    static void ParseLine(const std::wstring& line,
                          std::wstring& visible,
                          std::vector<StyledSegment>& segments);

    std::vector<std::wstring> m_lines;                      // 原始行（含标记）
    std::vector<std::wstring> m_visibleLines;               // 剥离标记后的可见文本
    std::vector<std::vector<StyledSegment>> m_segments;     // 每行的样式段
    int m_baseSizePt = 18;                                  // 正文默认字号，由配置注入
    size_t m_current = 0;       // 当前显示第几行
    size_t m_revealed = 0;      // 当前行已经揭示了几个字（按可见字符计）
    unsigned m_tickCount = 0;   // 打字机帧数，用来让光标闪烁
};
