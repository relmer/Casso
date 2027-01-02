#include "Pch.h"
#include "Core/UnicodeSymbols.h"

#include "Ui/Debugger/Panes/BasicPanes.h"

#include "Core/TextEncoding.h"
#include "Debugger/Basic/BasicReferenceText.h"
#include "Debugger/Basic/BusinessBasicProgram.h"
#include "Ui/Debugger/HeatStrip.h"





static constexpr const wchar_t * s_kpszNoApplesoft = L"Applesoft BASIC is not in memory.";
static constexpr const wchar_t * s_kpszNoProgram   = L"No BASIC program is in memory.";





////////////////////////////////////////////////////////////////////////////////
//
//  MakeNote
//
//  One muted cell across the row.
//
////////////////////////////////////////////////////////////////////////////////

static std::vector<DxuiListView::Cell> MakeNote (const std::wstring & text)
{
    std::vector<DxuiListView::Cell>  cells (1, DxuiListView::Cell { text, true });



    cells[0].spansRow = true;
    return cells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::BasicProgramPane
//
////////////////////////////////////////////////////////////////////////////////

BasicProgramPane::BasicProgramPane (DxuiListView * list, ToggleFn toggle) :
    m_list   (list),
    m_toggle (std::move (toggle))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::GetGutterRowAt
//
//  The row under a point in the gutter column, -1 off it or on a line's
//  wrapped row, where a breakpoint has no place.
//
////////////////////////////////////////////////////////////////////////////////

int BasicProgramPane::GetGutterRowAt (POINT clientPx) const
{
    RECT  bounds = (m_list != nullptr) ? m_list->GetBounds() : RECT {};
    int   x      = clientPx.x - bounds.left;
    int   row    = -1;



    if (m_list == nullptr || clientPx.x < bounds.left || clientPx.x >= bounds.right || clientPx.y < bounds.top || clientPx.y >= bounds.bottom ||
        x + m_list->GetLeftPx() >= m_list->GetPaneLeadPx() + m_list->GetColumnEffectiveWidthPx (kGutterColumn))
    {
        return -1;
    }

    row = m_list->HitTestRow (x, clientPx.y - bounds.top);

    return (row >= 0 && (size_t) row < m_rows.size() && m_rows[(size_t) row].isFirst) ? row : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::OnGutterMouse
//
////////////////////////////////////////////////////////////////////////////////

bool BasicProgramPane::OnGutterMouse (const DxuiMouseEvent & ev)
{
    int  row = GetGutterRowAt (ev.positionDip);



    if (ev.kind == DxuiMouseEventKind::Move)
    {
        SetHoverRow (row);
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Leave)
    {
        SetHoverRow (-1);
        return false;
    }

    if (ev.kind != DxuiMouseEventKind::Down || ev.button != DxuiMouseButton::Left || row < 0 || (size_t) row >= m_rowLines.size())
    {
        return false;
    }

    m_toggle (m_rowLines[(size_t) row]);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::Configure
//
////////////////////////////////////////////////////////////////////////////////

void BasicProgramPane::Configure (int gutterDip)
{
    std::vector<DxuiListView::Column>  columns = { { L"",        gutterDip, false, DxuiTextHAlign::Left },
                                                   { L"Heat",    0,         false, DxuiTextHAlign::Left },
                                                   { L"Listing", 0,         false, DxuiTextHAlign::Left },
                                                   { L"Values",  0,         true,  DxuiTextHAlign::Left } };



    columns[kValuesColumn].tip         = L"The values of the variables each line uses, at this stop. On the line the machine stopped at before, a value it changed reads old " + std::wstring (s_kpszRightArrow) + L" new.";
    columns[kHeatColumn].tip           = HeatStrip::GetHeadingTip (true).text;
    columns[kHeatColumn].tipLineScales = HeatStrip::GetHeadingTip (true).lineScales;
    columns[kHeatColumn].isText        = false;
    columns[kHeatColumn].isBlended     = true;

    m_list->SetColumns (std::move (columns));

    m_list->SetColumnVisible (kHeatColumn, false);

    //  The listing reads as text: a drag selects characters and Ctrl+C
    //  copies them.
    m_list->SetTextSelection (true);

}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::Apply
//
////////////////////////////////////////////////////////////////////////////////

void BasicProgramPane::Apply (
    const std::optional<DebuggerViewSnapshot::BasicState>    & basic,
    const std::vector<DebuggerViewSnapshot::BreakpointLine>  & breakpoints)
{
    m_basic       = basic;
    m_breakpoints = breakpoints;

    Build();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::Build
//
//  The rows from the program and breakpoints Apply took, and each fading
//  line's reveal.
//
////////////////////////////////////////////////////////////////////////////////

void BasicProgramPane::Build()
{
    const std::optional<DebuggerViewSnapshot::BasicState>  & basic = m_basic;
    std::vector<std::vector<DxuiListView::Cell>>             cells;
    std::wstring                                             note  = GetNote (basic);



    m_rowLines.clear();

    if (!note.empty() || !basic.has_value())
    {
        m_rows.clear();
        m_wrappedLines.clear();

        cells.push_back (MakeNote (note));
        m_list->SetRows (std::move (cells));
        return;
    }

    //  A stop in another program is not this one's stop before.
    if (!IsSameListing (m_wrappedLines, basic->lines))
    {
        m_stop.reset();
        m_stopBefore.reset();
    }

    //  At a new stop, the one on screen becomes the stop before.
    if (basic->hasValues && (!m_stop.has_value() || m_stop->line != basic->line || m_stop->textPointer != basic->textPointer))
    {
        m_stopBefore = std::move (m_stop);
        m_stop       = basic;
    }

    //  The listing is wrapped again only for a changed program or width:
    //  wrapping measures each part of every line.
    if (m_isWrapStale || !IsSameListing (m_wrappedLines, basic->lines))
    {
        m_rows         = (m_wrapPx > 0.0f && m_measure) ? GetRows (basic->lines, m_wrapPx, m_measure, basic->numberColumn) : GetRows (basic->lines, basic->numberColumn);
        m_wrappedLines = basic->lines;
        m_isWrapStale  = false;
    }

    cells  = GetCells (*basic, m_rows, m_breakpoints, m_style, m_heatPalette.has_value() ? m_heat.get() : nullptr,
                       m_heatPalette.has_value() ? &*m_heatPalette : nullptr, &m_reveals);

    for (size_t r = 0; r < m_rows.size(); r++)
    {
        const BasicLine  & line   = basic->lines[m_rows[r].lineIndex];
        bool               isPrev = m_stopBefore.has_value() && m_stopBefore->line == line.number;

        m_rowLines.push_back (line.number);

        if (!basic->hasValues)
        {
            continue;
        }

        cells[r][kListingColumn].tip = GetValuesTip (line, *basic);

        if (m_rows[r].isFirst)
        {
            cells[r][kValuesColumn].text = GetValuesText (line, *basic, isPrev ? &*m_stopBefore : nullptr);
        }
    }

    m_list->SetRows (std::move (cells));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::Tick
//
//  The line under the pointer fades from its tint to its syntax colors over
//  kRevealMs, and a line the pointer left fades back; with animations off in
//  Windows, each change is at once.
//
////////////////////////////////////////////////////////////////////////////////

bool BasicProgramPane::Tick (int64_t nowMs)
{
    int                     hovered = (m_list != nullptr) ? m_list->GetHoveredRow() : -1;
    std::optional<size_t>   shown;
    int64_t                 elapsed = (m_lastTickMs != 0) ? nowMs - m_lastTickMs : 0;
    float                   step    = DxuiSystemSettings::Instance().AreAnimationsEnabled() ? (float) elapsed / (float) kRevealMs : 1.0f;
    bool                    isHeat  = m_heatPalette.has_value() && m_heat != nullptr;
    bool                    changed = false;



    m_lastTickMs = nowMs;

    if (hovered >= 0 && (size_t) hovered < m_rows.size())
    {
        shown = m_rows[(size_t) hovered].lineIndex;
    }

    if (!isHeat)
    {
        m_reveals.clear();
        return false;
    }

    if (shown.has_value() && !m_reveals.contains (*shown))
    {
        m_reveals[*shown] = 0.0f;
    }

    for (auto it = m_reveals.begin(); it != m_reveals.end(); )
    {
        float  target = (shown.has_value() && it->first == *shown) ? 1.0f : 0.0f;
        float  next   = (target > it->second) ? (std::min) (target, it->second + step) : (std::max) (target, it->second - step);



        changed    = changed || next != it->second;
        it->second = next;
        it         = (next == 0.0f && target == 0.0f) ? m_reveals.erase (it) : std::next (it);
    }

    if (changed && m_basic.has_value())
    {
        Build();
    }

    return changed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::SetHeat
//
////////////////////////////////////////////////////////////////////////////////

void BasicProgramPane::SetHeat (std::shared_ptr<const DebuggerViewSnapshot::HeatColumnLevels> levels, const std::optional<HeatMapView::Palette> & palette)
{
    m_heat        = std::move (levels);
    m_heatPalette = palette;

    m_list->SetColumnVisible (kHeatColumn, palette.has_value());
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::ShowLine
//
////////////////////////////////////////////////////////////////////////////////

void BasicProgramPane::ShowLine (Word line)
{
    auto  found = std::ranges::find (m_rowLines, line);



    if (found != m_rowLines.end())
    {
        m_list->SetSelectedRow ((int) (found - m_rowLines.begin()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::GetNote
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BasicProgramPane::GetNote (const std::optional<DebuggerViewSnapshot::BasicState> & basic)
{
    if (!basic.has_value())
    {
        return std::wstring();
    }

    if (!basic->isApplesoft)
    {
        return basic->reason.empty() ? std::wstring (s_kpszNoApplesoft) : TextEncoding::NarrowToWide (basic->reason);
    }

    if (basic->hasProgram && !basic->lines.empty())
    {
        return std::wstring();
    }

    return (basic->dialect.empty() || basic->dialect == "Applesoft") ? std::wstring (s_kpszNoProgram) : std::format (L"No {} program is in memory.", TextEncoding::NarrowToWide (basic->dialect));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::FormatNumber
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BasicProgramPane::FormatNumber (Word number, int numberColumn)
{
    std::wstring  text = std::format (L" {}", number);



    text.append ((size_t) std::max (1, numberColumn - (int) text.size()), L' ');
    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::IsSameListing
//
//  True when two listings wrap into the same rows.
//
////////////////////////////////////////////////////////////////////////////////

bool BasicProgramPane::IsSameListing (const std::vector<BasicLine> & a, const std::vector<BasicLine> & b)
{
    return std::ranges::equal (a, b, [] (const BasicLine & x, const BasicLine & y)
    {
        return x.number == y.number && x.address == y.address && x.text == y.text && x.pieces == y.pieces;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::GetRows
//
//  LIST's layout, as ApplesoftProgram::GetListRows has it: a space, the
//  number and a space, then the pieces, a new row five columns in once a
//  row is 33 columns long, tested before each piece.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<BasicProgramPane::Row> BasicProgramPane::GetRows (const std::vector<BasicLine> & lines, int numberColumn)
{
    std::vector<Row>  rows;



    for (size_t index = 0; index < lines.size(); index++)
    {
        const BasicLine  & line = lines[index];
        Row                row;



        row.lineIndex = index;
        row.text      = FormatNumber (line.number, numberColumn);

        for (size_t piece = 0; piece < line.pieces.size(); piece++)
        {
            if ((int) row.text.size() >= ApplesoftProgram::kListWrap)
            {
                rows.push_back (row);
                row         = Row();
                row.lineIndex = index;
                row.isFirst = false;
                row.text    = std::wstring (ApplesoftProgram::kListIndent, L' ');
            }

            row.pieces.push_back ({ (int) piece, (int) row.text.size() });
            row.text += TextEncoding::NarrowToWide (line.pieces[piece]);
        }

        rows.push_back (row);
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::GetRows
//
//  At least one piece goes on each row, so a piece wider than the width is a
//  row by itself rather than an endless wrap.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<BasicProgramPane::Row> BasicProgramPane::GetRows (const std::vector<BasicLine> & lines, float widthPx, const MeasureFn & measure, int numberColumn)
{
    std::vector<Row>  rows;
    std::wstring      indent (ApplesoftProgram::kListIndent, L' ');



    for (size_t index = 0; index < lines.size(); index++)
    {
        const BasicLine  & line   = lines[index];
        Row                row;
        bool               isBare = true;



        row.lineIndex = index;
        row.text      = FormatNumber (line.number, numberColumn);

        for (size_t piece = 0; piece < line.pieces.size(); piece++)
        {
            std::wstring  text = TextEncoding::NarrowToWide (line.pieces[piece]);



            if (!isBare && measure (row.text + text) > widthPx)
            {
                rows.push_back (row);
                row           = Row();
                row.lineIndex = index;
                row.isFirst   = false;
                row.text      = indent;
            }

            row.pieces.push_back ({ (int) piece, (int) row.text.size() });
            row.text += text;
            isBare    = false;
        }

        rows.push_back (row);
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::GetValuesText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BasicProgramPane::GetValuesText (const BasicLine & line, const DebuggerViewSnapshot::BasicState & basic,
                                              const DebuggerViewSnapshot::BasicState * before)
{
    std::wstring  text;



    for (const std::string & name : BasicWatches::GetNames (line, 0, (int) line.pieces.size()))
    {
        std::string  now  = BasicWatches::TryGetValue (basic, name).value_or ("");
        std::string  then = (before != nullptr) ? BasicWatches::TryGetValue (*before, name).value_or ("") : now;



        text += text.empty() ? L"" : L"  ";
        text += (then != now) ? std::format (L"{}={} {} {}", TextEncoding::NarrowToWide (name), TextEncoding::NarrowToWide (then), s_kpszRightArrow, TextEncoding::NarrowToWide (now))
                              : std::format (L"{}={}", TextEncoding::NarrowToWide (name), TextEncoding::NarrowToWide (now));
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::GetValuesTip
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BasicProgramPane::GetValuesTip (const BasicLine & line, const DebuggerViewSnapshot::BasicState & basic)
{
    std::wstring  tip;



    for (const std::string & name : BasicWatches::GetNames (line, 0, (int) line.pieces.size()))
    {
        tip += std::format (L"{}{}\t{}", tip.empty() ? L"" : L"\n", TextEncoding::NarrowToWide (name),
                            TextEncoding::NarrowToWide (BasicWatches::TryGetValue (basic, name).value_or ("")));
    }

    return tip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::GetStatement
//
//  A colon ends a statement unless it is inside quotes or after a REM; the
//  colon is part of the statement it ends.
//
////////////////////////////////////////////////////////////////////////////////

std::pair<int, int> BasicProgramPane::GetStatement (const BasicLine & line, int piece)
{
    int   first     = 0;
    int   count     = (int) line.pieces.size();
    bool  isQuoted  = false;
    bool  isRemark  = false;



    for (int at = 0; at < count; at++)
    {
        const std::string  & text  = line.pieces[(size_t) at];
        bool                 isEnd = text == ":" && !isQuoted && !isRemark;



        isQuoted = (text == "\"") ? !isQuoted : isQuoted;
        isRemark = isRemark || (!isQuoted && text == " REM ");

        if (isEnd && at >= piece)
        {
            return { first, at + 1 };
        }

        first = isEnd ? at + 1 : first;
    }

    return { first, count };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::GetCells
//
//  The line being run has the PC's row color on every row; its statement is
//  drawn as the rest of the program is and the line's other statements are
//  muted, and the PC's arrow is on the row the statement starts on. With
//  TXTPTR past the line's last piece, as after its last statement, the
//  whole line is in full color.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::vector<DxuiListView::Cell>> BasicProgramPane::GetCells (
    const DebuggerViewSnapshot::BasicState                  & basic,
    const std::vector<Row>                                  & rows,
    const std::vector<DebuggerViewSnapshot::BreakpointLine> & breakpoints,
    const Style                                             & style,
    const DebuggerViewSnapshot::HeatColumnLevels            * heat,
    const HeatMapView::Palette                              * palette,
    const std::map<size_t, float>                           * reveals)
{
    std::vector<std::vector<DxuiListView::Cell>>  cells;



    for (const Row & row : rows)
    {
        const BasicLine                  & line       = basic.lines[row.lineIndex];
        std::vector<DxuiListView::Cell>    rowCells (4);
        bool                               isCurrent  = basic.line == line.number;
        int                                piece      = (int) basic.textPointer - (int) (line.address + 4);
        bool                               isInLine   = isCurrent && piece >= 0 && piece < (int) line.pieces.size();
        std::pair<int, int>                statement  = isInLine ? GetStatement (line, piece) : std::pair<int, int> (0, (int) line.pieces.size());
        auto                               breakpoint = std::ranges::find_if (breakpoints, [&] (const DebuggerViewSnapshot::BreakpointLine & bp)
        {
            return bp.info.kind == BreakpointKind::BasicLine && bp.info.address == line.number;
        });
        bool                               hasDot     = row.isFirst && breakpoint != breakpoints.end();
        bool                               isEnabled  = hasDot && breakpoint->enabled;
        bool                               hasArrow   = isCurrent && std::ranges::any_of (row.pieces, [&] (const std::pair<int, int> & p) { return p.first == statement.first; });



        hasArrow = hasArrow || (isCurrent && row.isFirst && line.pieces.empty());

        rowCells[kListingColumn].text = row.text;
        rowCells[kGutterColumn].icon = hasArrow ? (!hasDot ? style.pcIcon : isEnabled ? style.pcOnEnabledIcon : style.pcOnDisabledIcon)
                         : hasDot   ? (isEnabled ? style.enabledIcon : style.disabledIcon)
                         : (row.isFirst && (int) (&row - rows.data()) == style.hoverRow) ? style.hoverIcon
                         :            nullptr;

        std::vector<int>  starts = GetStatementStarts (line);
        bool              isHeat = heat != nullptr && palette != nullptr && heat->statement.size() == 0x10000;

        //  The Heat cell, on the line's first row, from each statement's first
        //  token, past the line's link and its number.
        if (isHeat && row.isFirst)
        {
            std::vector<Word>  tokens;



            for (int start : starts)
            {
                tokens.push_back ((Word) (line.address + 4 + start));
            }

            rowCells[kHeatColumn] = HeatStrip::GetLineCell (*heat, tokens.empty() ? std::vector<Word> { (Word) (line.address + 4) } : tokens, *palette);
        }

        //  A compound line is tinted statement by statement only where the
        //  statements' heats differ; of one heat, the tints would be one
        //  color from end to end.
        if (isHeat && starts.size() > 1 && std::ranges::any_of (starts, [&] (int start)
            {
                return heat->statement[(Word) (line.address + 4 + start)] != heat->statement[(Word) (line.address + 4 + starts.front())];
            }))
        {
            auto   found  = (reveals != nullptr) ? reveals->find (row.lineIndex) : std::map<size_t, float>::const_iterator();
            float  reveal = (reveals != nullptr && found != reveals->end()) ? found->second : 0.0f;



            AddStatementHeat (line, row, *heat, *palette, style, reveal, rowCells[kListingColumn]);
        }
        else
        {
            AddSyntaxColors (line, row, style.syntax, rowCells[kListingColumn]);
        }

        if (isCurrent)
        {
            //  The heat cell's color is drawn over the row's.
            for (DxuiListView::Cell & cell : rowCells)
            {
                cell.background = (cell.background != 0) ? cell.background : style.pcRowArgb;
            }

            for (size_t at = 0; at < row.pieces.size() && isInLine; at++)
            {
                int  index = row.pieces[at].first;
                int  start = row.pieces[at].second;
                int  end   = (at + 1 < row.pieces.size()) ? row.pieces[at + 1].second : (int) row.text.size();



                if (index < statement.first || index >= statement.second)
                {
                    rowCells[kListingColumn].dimRanges.push_back ({ start, end });
                }
            }
        }

        cells.push_back (std::move (rowCells));
    }

    return cells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::AddStatementHeat
//
//  Each statement in a fill of the run scale's color for how often BASIC began
//  it, from the count at its first token, with its text in the ink that reads
//  on the fill in place of its syntax colors. `reveal` fades the fill out and
//  the syntax colors back in. A statement that hasn't run is drawn in its
//  syntax colors. Each statement has a tip with its count.
//
////////////////////////////////////////////////////////////////////////////////

void BasicProgramPane::AddStatementHeat (
    const BasicLine                               & line,
    const Row                                     & row,
    const DebuggerViewSnapshot::HeatColumnLevels  & heat,
    const HeatMapView::Palette                    & palette,
    const Style                                   & style,
    float                                           reveal,
    DxuiListView::Cell                            & cell)
{
    DxuiListView::Cell     syntax;
    std::vector<uint32_t>  inks;
    int                    at     = 0;



    syntax.text = cell.text;
    AddSyntaxColors (line, row, style.syntax, syntax);

    inks.assign (cell.text.size(), style.textArgb);

    for (const auto & [first, last, argb] : syntax.colorRanges)
    {
        for (int k = (std::max) (0, first); k < last && k < (int) inks.size(); k++)
        {
            inks[(size_t) k] = argb;
        }
    }

    for (int statementStart : GetStatementStarts (line))
    {
        std::pair<int, int>  statement = GetStatement (line, statementStart);
        Word                 token     = (Word) (line.address + 4 + statement.first);
        Byte                 level     = heat.statement[token];
        uint32_t             count     = (heat.statementCount.size() == 0x10000) ? heat.statementCount[token] : 0;
        int                  start     = -1;
        int                  end       = -1;



        for (size_t i = 0; i < row.pieces.size(); i++)
        {
            int  index = row.pieces[i].first;



            if (index >= statement.first && index < statement.second)
            {
                start = (start < 0) ? row.pieces[i].second : start;
                end   = (i + 1 < row.pieces.size()) ? row.pieces[i + 1].second : (int) cell.text.size();
            }
        }

        if (start >= 0 && end > start)
        {
            cell.rangeTips.push_back ({ start, end, GetStatementTip (count, level) });
        }

        if (start >= 0 && end > start && level > 0)
        {
            uint32_t  tint  = HeatStrip::GetScaleColor (HeatStrip::Kind::Run, level, palette);
            uint32_t  ink   = DxuiColor::ChooseInkFor (tint, 0xFF101010u, 0xFFF8F8F8u);
            uint32_t  alpha = (uint32_t) std::lround (255.0f * (1.0f - std::clamp (reveal, 0.0f, 1.0f)));



            if (alpha > 0)
            {
                cell.backgroundRanges.push_back ({ start, end, (tint & 0x00FFFFFFu) | (alpha << 24) });
            }

            for (int k = start; k < end && k < (int) inks.size(); k++)
            {
                inks[(size_t) k] = (reveal <= 0.0f || inks[(size_t) k] == 0) ? ink : (reveal >= 1.0f) ? inks[(size_t) k] : DxuiColor::Lerp (ink, inks[(size_t) k], reveal);
            }
        }

    }

    //  The inks as runs of one color each.
    while (at < (int) inks.size())
    {
        int  next = at + 1;



        while (next < (int) inks.size() && inks[(size_t) next] == inks[(size_t) at])
        {
            next++;
        }

        if (inks[(size_t) at] != 0)
        {
            cell.colorRanges.push_back ({ at, next, inks[(size_t) at] });
        }

        at = next;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::GetStatementTip
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BasicProgramPane::GetStatementTip (uint32_t count, Byte level)
{
    std::wstring  runs = TextEncoding::NarrowToWide (HeatAccessJump::GroupDigits (count));



    if (count == 0)
    {
        return L"This statement hasn't run since counting began.";
    }

    return std::format (L"This statement ran {} {} since counting began{}.", runs, (count == 1) ? L"time" : L"times", (level == 0) ? L", none of them lately" : L"");
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::GetStatementStarts
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> BasicProgramPane::GetStatementStarts (const BasicLine & line)
{
    std::vector<int>  starts;
    int               piece  = 0;



    while (piece < (int) line.pieces.size())
    {
        std::pair<int, int>  statement = GetStatement (line, piece);



        starts.push_back (statement.first);
        piece = (std::max) (statement.second, piece + 1);
    }

    return starts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramPane::AddSyntaxColors
//
//  The line number in the address color, keywords in the mnemonic color, a
//  string from quote to quote in the string color, and a remark after REM in
//  the comment color.
//
////////////////////////////////////////////////////////////////////////////////

void BasicProgramPane::AddSyntaxColors (const BasicLine & line, const Row & row, const SourceSyntax::Colors & syntax, DxuiListView::Cell & cell)
{
    bool  isQuoted = false;
    bool  isRemark = false;



    if (syntax.mnemonic == 0)
    {
        return;
    }

    if (row.isFirst)
    {
        cell.colorRanges.push_back ({ 1, 1 + (int) std::to_wstring (line.number).size(), syntax.address });
    }

    for (int piece = 0; piece < (int) line.pieces.size(); piece++)
    {
        const std::string  & text      = line.pieces[(size_t) piece];
        bool                 isKeyword = text.size() > 1 && text.front() == ' ';
        bool                 isQuote   = text == "\"";
        auto                 found     = std::ranges::find_if (row.pieces, [piece] (const std::pair<int, int> & p) { return p.first == piece; });
        uint32_t             argb      = 0;



        argb = isRemark                          ? syntax.comment
             : (isQuoted || isQuote)             ? syntax.string
             : isKeyword                         ? syntax.mnemonic
             :                                     0;

        if (found != row.pieces.end() && argb != 0)
        {
            int  start = found->second;
            int  end   = start + (int) text.size();



            //  A run of one color is one range, as ranges may not overlap.
            if (!cell.colorRanges.empty() && std::get<1> (cell.colorRanges.back()) == start && std::get<2> (cell.colorRanges.back()) == argb)
            {
                std::get<1> (cell.colorRanges.back()) = end;
            }
            else
            {
                cell.colorRanges.push_back ({ start, end, argb });
            }
        }

        isQuoted = isQuote ? !isQuoted : isQuoted;
        isRemark = isRemark || (!isQuoted && text == " REM ");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicWatches::IsStoppedInProgram
//
////////////////////////////////////////////////////////////////////////////////

bool BasicWatches::IsStoppedInProgram (const std::optional<DebuggerViewSnapshot::BasicState> & basic)
{
    return basic.has_value() && basic->isApplesoft && basic->hasValues && basic->line.has_value();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicWatches::TryGetValue
//
////////////////////////////////////////////////////////////////////////////////

std::optional<std::string> BasicWatches::TryGetValue (const DebuggerViewSnapshot::BasicState & basic, const std::string & text)
{
    BasicReference              reference;
    std::optional<std::string>  value;
    auto                        read      = [&basic] (const BasicReference & each) { return TryFindValue (basic, each); };



    if (!BasicReferenceText::TryResolve (text, read, reference, basic.hasLongNames))
    {
        return std::nullopt;
    }

    value = read (reference);
    return value.has_value() ? std::optional<std::string> (Quote (reference.type, *value)) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicWatches::TryFindValue
//
//  The value with no quotes around a string's.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<std::string> BasicWatches::TryFindValue (const DebuggerViewSnapshot::BasicState & basic, const BasicReference & reference)
{
    size_t       index  = 0;
    size_t       stride = 1;
    std::string  name   = reference.name + (basic.hasLongNames ? BusinessBasicProgram::GetSuffix (reference.type) : "");



    if (reference.subscripts.empty())
    {
        for (const BasicVariable & variable : basic.variables)
        {
            if (variable.name == name)
            {
                return variable.value;
            }
        }

        return reference.type == BasicType::String ? std::string() : std::string ("0");
    }

    for (const BasicArray & array : basic.arrays)
    {
        if (array.name != name || array.sizes.size() != reference.subscripts.size())
        {
            continue;
        }

        for (size_t at = 0; at < array.sizes.size(); at++)
        {
            if (reference.subscripts[at] >= array.sizes[at])
            {
                return std::nullopt;
            }

            index  += (size_t) reference.subscripts[at] * stride;
            stride *= (size_t) std::max (array.sizes[at], 1);
        }

        return (index < array.values.size()) ? std::optional<std::string> (array.values[index]) : std::nullopt;
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicWatches::GetNames
//
//  An array is left out, since its subscripts are expressions.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> BasicWatches::GetNames (const BasicLine & line, int first, int last)
{
    std::vector<std::string>  names = GetReferences (line, first, last);



    std::erase_if (names, [] (const std::string & name) { return name.contains ('('); });

    return names;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicWatches::GetReferences
//
//  A variable is a run of single letters and digits starting with a letter,
//  with a $ or % after it; a keyword is a single piece. An element goes
//  on to the parenthesis that closes its subscripts, with no spaces. Text in
//  quotes, a REM and a DATA's items are not variables.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> BasicWatches::GetReferences (const BasicLine & line, int first, int last)
{
    std::vector<std::string>  names;
    bool                      isQuoted    = false;
    bool                      isSkipped   = false;
    bool                      isFunction  = false;
    std::string               name;
    auto                      isNamePiece = [] (const std::string & text, bool isFirst)
    {
        return text.size() == 1 && (std::isupper ((unsigned char) text[0]) || (!isFirst && std::isdigit ((unsigned char) text[0])));
    };



    last = std::min (last, (int) line.pieces.size());

    for (int at = std::max (first, 0); at < last; at++)
    {
        const std::string  & text = line.pieces[(size_t) at];



        isQuoted  = (text == "\"") ? !isQuoted : isQuoted;
        isSkipped = isSkipped || (!isQuoted && (text == " REM " || text == " DATA "));

        if (isQuoted || isSkipped || !isNamePiece (text, true))
        {
            continue;
        }

        isFunction = at > 0 && line.pieces[(size_t) at - 1] == " FN ";
        name       = text;

        while (at + 1 < last && isNamePiece (line.pieces[(size_t) at + 1], false))
        {
            name += line.pieces[(size_t) ++at];
        }

        if (at + 1 < last && (line.pieces[(size_t) at + 1] == "$" || line.pieces[(size_t) at + 1] == "%"))
        {
            name += line.pieces[(size_t) ++at];
        }

        if (at + 1 < last && line.pieces[(size_t) at + 1] == "(")
        {
            name = isFunction ? std::string() : name + GetSubscripts (line, at + 1, last);
        }

        if (!name.empty() && std::ranges::find (names, name) == names.end())
        {
            names.push_back (name);
        }
    }

    return names;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicWatches::GetSubscripts
//
//  The text from an opening parenthesis to the one that closes it, with no
//  spaces.
//
////////////////////////////////////////////////////////////////////////////////

std::string BasicWatches::GetSubscripts (const BasicLine & line, int first, int last)
{
    std::string  text;
    int          depth = 0;



    for (int at = first; at < last; at++)
    {
        const std::string  & piece = line.pieces[(size_t) at];



        text  += piece;
        depth += (piece == "(") ? 1 : (piece == ")") ? -1 : piece.ends_with ("( ") ? 1 : 0;

        if (depth == 0)
        {
            break;
        }
    }

    std::erase (text, ' ');
    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicWatches::GetStatementItems
//
////////////////////////////////////////////////////////////////////////////////

std::vector<BasicWatches::Item> BasicWatches::GetStatementItems (const DebuggerViewSnapshot::BasicState & basic)
{
    std::vector<Item>            items;
    const BasicLine            * line      = nullptr;
    int                          piece     = 0;
    std::pair<int, int>          statement;
    std::optional<std::string>   value;



    if (!basic.line.has_value())
    {
        return items;
    }

    for (const BasicLine & each : basic.lines)
    {
        line = (each.number == *basic.line) ? &each : line;
    }

    if (line == nullptr)
    {
        return items;
    }

    piece     = std::clamp ((int) basic.textPointer - (int) (line->address + 4), 0, std::max ((int) line->pieces.size() - 1, 0));
    statement = BasicProgramPane::GetStatement (*line, piece);

    for (const std::string & name : GetReferences (*line, statement.first, statement.second))
    {
        value = TryGetValue (basic, name);

        if (value.has_value())
        {
            items.push_back ({ name, *value });
        }
    }

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicWatches::GetAllItems
//
////////////////////////////////////////////////////////////////////////////////

std::vector<BasicWatches::Item> BasicWatches::GetAllItems (const DebuggerViewSnapshot::BasicState & basic)
{
    std::vector<Item>  items;



    for (const BasicVariable & variable : basic.variables)
    {
        items.push_back ({ variable.name, Quote (variable.type, variable.value) });
    }

    for (const BasicArray & array : basic.arrays)
    {
        for (size_t index = 0; index < array.values.size(); index++)
        {
            items.push_back ({ GetElementName (array, index), Quote (array.type, array.values[index]) });
        }
    }

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicWatches::GetElementName
//
////////////////////////////////////////////////////////////////////////////////

std::string BasicWatches::GetElementName (const BasicArray & array, size_t index)
{
    std::string  subscripts;
    size_t       rest       = index;



    for (int size : array.sizes)
    {
        size_t  count = (size_t) std::max (size, 1);



        subscripts += std::format ("{}{}", subscripts.empty() ? "" : ",", rest % count);
        rest       /= count;
    }

    return array.name + "(" + subscripts + ")";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicWatches::MakeNameCell
//
////////////////////////////////////////////////////////////////////////////////

DxuiListView::Cell BasicWatches::MakeNameCell (const std::string & name, const std::set<std::string> & otherLabels)
{
    static constexpr int  kReadLength = 2;
    DxuiListView::Cell    cell        = { TextEncoding::NarrowToWide (name) };
    size_t                letters     = name.find_first_of ("$%(");



    letters = (letters == std::string::npos) ? name.size() : letters;

    if ((int) letters > kReadLength)
    {
        cell.dimRanges.push_back ({ kReadLength, (int) letters });
    }

    if (otherLabels.contains (name))
    {
        cell.text += L" (BASIC)";
    }

    return cell;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicWatches::Quote
//
////////////////////////////////////////////////////////////////////////////////

std::string BasicWatches::Quote (BasicType type, const std::string & value)
{
    return (type == BasicType::String) ? "\"" + value + "\"" : value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicAutoWatches::Update
//
////////////////////////////////////////////////////////////////////////////////

std::vector<BasicAutoWatches::Row> BasicAutoWatches::Update (
    const DebuggerViewSnapshot::BasicState  & basic,
    uint64_t                                  cycles)
{
    std::vector<Row>                  rows;
    std::vector<BasicWatches::Item>   items = BasicWatches::GetStatementItems (basic);
    std::optional<std::string>        value;
    auto                              add   = [&] (const BasicWatches::Item & item, bool isPrevious)
    {
        auto  last = m_lastValues.find (item.name);



        rows.push_back ({ item, isPrevious, last != m_lastValues.end() && last->second != item.value });
    };



    if (cycles != m_cycles)
    {
        m_previous   = std::move (m_names);
        m_lastValues = std::move (m_values);
        m_cycles     = cycles;
        m_names.clear();
        m_values.clear();

        for (const BasicWatches::Item & item : items)
        {
            m_names.push_back (item.name);
        }
    }

    for (const BasicWatches::Item & item : items)
    {
        add (item, false);
    }

    for (const std::string & name : m_previous)
    {
        value = BasicWatches::TryGetValue (basic, name);

        if (value.has_value() && std::ranges::find (m_names, name) == m_names.end())
        {
            add ({ name, *value }, true);
        }
    }

    for (const Row & row : rows)
    {
        m_values[row.item.name] = row.item.value;
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicVariableChanges::Update
//
//  A new stop has a cycle count different from the last one's.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<BasicAutoWatches::Row> BasicVariableChanges::Update (const DebuggerViewSnapshot::BasicState & basic, uint64_t cycles)
{
    std::vector<BasicAutoWatches::Row>  rows;



    if (cycles != m_cycles)
    {
        m_lastValues = std::move (m_values);
        m_cycles     = cycles;
        m_values.clear();
    }

    for (BasicWatches::Item & item : BasicWatches::GetAllItems (basic))
    {
        auto  last = m_lastValues.find (item.name);



        m_values[item.name] = item.value;
        rows.push_back ({ item, false, last != m_lastValues.end() && last->second != item.value });
    }

    return rows;
}
