#include "Pch.h"

#include "Ui/Debugger/Panes/TracePane.h"
#include "Ui/Debugger/BankColumnText.h"
#include "Ui/Debugger/DebuggerStatusText.h"

#include "Debugger/AppleWinFormatter.h"
#include "Debugger/TraceInterruptMarks.h"
#include "Debugger/TraceRowText.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::Configure
//
//  The list follows the newest entry while it sits at the end, as the
//  console does.
//
//  The cycle count is left-aligned, so it and its heading start where the
//  pane's title does, as every pane's first text does.
//
////////////////////////////////////////////////////////////////////////////////

void TracePane::Configure()
{
    SetColumns();

    m_list->SetRowProvider   (0, [this] (int row, std::vector<DxuiListView::Cell> & out) { ProvideRow (row, out); });
    m_list->EnableStickyTail (true);

    //  The trace can have millions of rows, and only the ones read last have
    //  text for the list's find.
    m_list->SetFindRowSource ([this]
    {
        return std::vector<std::pair<int, int>> { { (int) m_first, (int) std::min (m_first + m_entries.size(), m_total) },
                                                  { (int) m_total, (int) (m_total + m_next.size()) } };
    });

    //  Home, End, the arrows and the page keys move through the entries; Home
    //  goes to the oldest.
    m_list->SetKeyboardColumnNav (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::SetColumns
//
//  GSSquared's headings are its trace window's, with its Op and Operand as
//  one column and its Eff, > and M as another. Only Casso's columns have a
//  Bank column.
//
////////////////////////////////////////////////////////////////////////////////

void TracePane::SetColumns()
{
    std::vector<DxuiListView::Column>  columns;



    if (m_layout == TraceLayout::GSSquared)
    {
        m_list->SetColumns ({ { L"Cycle",       0, false, DxuiTextHAlign::Left },
                              { L"A",           0, false, DxuiTextHAlign::Left },
                              { L"X",           0, false, DxuiTextHAlign::Left },
                              { L"Y",           0, false, DxuiTextHAlign::Left },
                              { L"SP",          0, false, DxuiTextHAlign::Left },
                              { L"P",           0, false, DxuiTextHAlign::Left },
                              { L"PC",          0, false, DxuiTextHAlign::Left },
                              { L"Bytes",       0, false, DxuiTextHAlign::Left },
                              { L"Instruction", 0, false, DxuiTextHAlign::Left },
                              { L"Eff > M",     0, false, DxuiTextHAlign::Left },
                              { L"Label",       0, false, DxuiTextHAlign::Left },
                              { L"CPU",         0, false, DxuiTextHAlign::Left } });
    }
    else
    {
        for (size_t c = 0; c < TraceColumns::kCount; c++)
        {
            columns.push_back ({ TraceColumns::GetTitle ((TraceColumn) c), 0, false, DxuiTextHAlign::Left });
        }

        columns.push_back ({ L"Bank", 0, false, DxuiTextHAlign::Left, m_hasBanks });
        m_list->SetColumns (std::move (columns));
    }

    ApplyColumns();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::ApplyColumns
//
//  All of GSSquared's columns are visible but the bytes, hidden at first.
//  Casso's Bank column is last, after the ones TraceColumns has.
//
////////////////////////////////////////////////////////////////////////////////

void TracePane::ApplyColumns()
{
    std::vector<bool>    visible;
    std::vector<size_t>  order = m_columns.GetOrder();



    m_markColumn = TraceRowText::GetMarkColumn (m_layout);

    if (m_layout == TraceLayout::GSSquared)
    {
        m_list->SetColumnVisible (TraceRowText::kGsBytesColumn, m_showGsBytes);
        m_list->SetColumnVisible (TraceRowText::kGsCpuColumn,   m_hasZ80);
        return;
    }

    for (const TraceColumns::Place & place : m_columns.GetPlaces())
    {
        m_list->SetColumnVisible ((size_t) place.column, place.isShown);
    }

    order.push_back (TraceRowText::kCassoBankColumn);
    m_list->SetColumnOrder (order);

    for (size_t c = 0; c < TraceColumns::kCount; c++)
    {
        visible.push_back (m_columns.IsShown ((TraceColumn) c));
    }

    m_markColumn = TraceRowText::GetMarkColumn (m_layout, visible);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::SetTraceColumns
//
//  The rows are set again, since the marker and the marks' words are in the
//  first visible column.
//
////////////////////////////////////////////////////////////////////////////////

void TracePane::SetTraceColumns (const TraceColumns & columns)
{
    TraceColumns  saved = columns;



    if (!m_hasZ80)
    {
        saved.TakeZ80Places (m_savedColumns);
    }

    m_savedColumns = saved;
    m_columns      = saved.GetForMachine (m_hasZ80);

    ApplyColumns();
    m_list->SetVirtualRowCount ((int) (m_total + m_next.size()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::SetHasZ80
//
////////////////////////////////////////////////////////////////////////////////

void TracePane::SetHasZ80 (bool hasZ80)
{
    if (hasZ80 == m_hasZ80)
    {
        return;
    }

    m_hasZ80  = hasZ80;
    m_columns = m_savedColumns.GetForMachine (hasZ80);

    ApplyColumns();
    m_list->SetVirtualRowCount ((int) (m_total + m_next.size()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::GetFirstColumn
//
//  The column the PC's marker and the marks' words are in.
//
////////////////////////////////////////////////////////////////////////////////

size_t TracePane::GetFirstColumn() const
{
    return m_layout == TraceLayout::GSSquared ? 0 : (size_t) m_columns.GetShown().front();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::SetLayout
//
//  The column count changes, so the widths fitted to the old columns' text
//  are dropped.
//
////////////////////////////////////////////////////////////////////////////////

void TracePane::SetLayout (TraceLayout layout)
{
    if (layout == m_layout)
    {
        return;
    }

    m_layout = layout;

    m_list->ResetAutoFit();
    SetColumns();

    //  A column sized by the user was sized in the other layout.
    for (size_t c = 0; c < m_list->GetColumnCount(); c++)
    {
        m_list->SetColumnOverrideWidthPx (c, -1);
    }

    m_list->SetVirtualRowCount ((int) (m_total + m_next.size()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::Apply
//
//  While the machine runs, a read of entries history is rebuilding is
//  skipped if the rows on screen all have text. Drawing it would replace
//  every row with the rebuilding text for a frame or two and then draw them
//  again, many times a second.
//
////////////////////////////////////////////////////////////////////////////////

void TracePane::Apply (const DebuggerViewSnapshot::TraceState & trace)
{
    static constexpr uint64_t  kMaxRows     = INT_MAX - 64;
    uint64_t                   total        = std::min (trace.total, kMaxRows);
    bool                       isRebuilding = trace.next.empty() && total >= m_total && HasRebuildingEntry (trace.entries);



    if (isRebuilding && AreVisibleRowsReady())
    {
        return;
    }

    m_first     = trace.first;
    m_total     = total;
    m_entries   = trace.entries;
    m_next      = trace.next;
    m_markStart = trace.markStart;
    m_markEnd   = trace.markEnd;

    //  Set on every update, not only when the count changes: a full buffer
    //  has a fixed count while its entries move, and the list redraws its
    //  rows only when the count is set.
    m_list->SetVirtualRowCount ((int) (m_total + m_next.size()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::HasRebuildingEntry
//
////////////////////////////////////////////////////////////////////////////////

bool TracePane::HasRebuildingEntry (const std::vector<TraceRecord> & entries)
{
    return std::ranges::any_of (entries, [] (const TraceRecord & record) { return record.isRebuilding; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::AreVisibleRowsReady
//
//  True when the last read has every row on screen and none of its entries is
//  being rebuilt.
//
////////////////////////////////////////////////////////////////////////////////

bool TracePane::AreVisibleRowsReady() const
{
    uint64_t  top     = (uint64_t) std::max (m_list->GetTopRow(), 0);
    uint64_t  visible = (uint64_t) std::max (m_list->GetVisibleRowCapacity(), 1);
    uint64_t  end     = std::min (top + visible, m_total);



    return !m_entries.empty() && m_next.empty() && top >= m_first && end <= m_first + m_entries.size() && !HasRebuildingEntry (m_entries);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::GetRowRecord
//
////////////////////////////////////////////////////////////////////////////////

const TraceRecord * TracePane::GetRowRecord (int row) const
{
    uint64_t  index = (uint64_t) row;



    return (row >= 0 && index < m_total && index >= m_first && index - m_first < m_entries.size()) ? &m_entries[(size_t) (index - m_first)] : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::GoToNewest
//
////////////////////////////////////////////////////////////////////////////////

void TracePane::GoToNewest()
{
    m_list->SetSelectedRow (-1);
    m_list->SetTopRow      (INT_MAX);

    m_requested = kFollowEnd;
    m_move (std::nullopt);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::FollowScroll
//
//  A read already asked for is not asked for again while it is on its way.
//
////////////////////////////////////////////////////////////////////////////////

void TracePane::FollowScroll()
{
    std::optional<uint64_t>  start;



    if (!m_list->IsVisible())
    {
        return;
    }

    start = GetReadStartFor (m_first, m_entries.size(), (uint64_t) m_list->GetTopRow(),
                             m_list->GetVisibleRowCapacity(), m_list->IsAtBottom());

    if (start.has_value() && start != m_requested)
    {
        m_requested = start;
        m_move ((*start == kFollowEnd) ? std::nullopt : start);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::GetReadStartFor
//
////////////////////////////////////////////////////////////////////////////////

std::optional<uint64_t> TracePane::GetReadStartFor (uint64_t first, uint64_t held, uint64_t top, int visible, bool isAtEnd)
{
    uint64_t  shown = (visible > 0) ? (uint64_t) visible : 0;



    if (isAtEnd)
    {
        return kFollowEnd;
    }

    if (top >= first && top + shown <= first + held)
    {
        return std::nullopt;
    }

    //  More rows than fit in one read are left with the read they have,
    //  which is not requested again.
    if (((top > kLeadRows) ? top - kLeadRows : 0) == first)
    {
        return std::nullopt;
    }

    return (top > kLeadRows) ? top - kLeadRows : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::SetPcStyle
//
//  The PC's row has the marker in its first cell, and every other row a
//  clear image of the marker's size there, so the cycle counts of every row
//  start at the same column and the marker is in a margin of its own.
//
////////////////////////////////////////////////////////////////////////////////

void TracePane::SetPcStyle (std::shared_ptr<const DxuiIconImage> marker, uint32_t rowArgb)
{
    auto  blank = std::make_shared<DxuiIconImage>();



    if (marker != nullptr)
    {
        blank->width  = marker->width;
        blank->height = marker->height;
        blank->bgraPremul.assign (marker->bgraPremul.size(), 0);
    }

    m_pcMarker    = std::move (marker);
    m_blankMarker = (m_pcMarker != nullptr) ? std::move (blank) : nullptr;
    m_pcRowArgb   = rowArgb;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::SetStopIcon
//
//  The dot is centered in an image of the marker's size, so the cycle counts
//  of its row line up with every other row's.
//
////////////////////////////////////////////////////////////////////////////////

void TracePane::SetStopIcon (const std::shared_ptr<const DxuiIconImage> & icon)
{
    auto  fitted = std::make_shared<DxuiIconImage>();
    int   dx     = 0;
    int   dy     = 0;
    int   x      = 0;
    int   y      = 0;



    if (icon == nullptr || m_blankMarker == nullptr)
    {
        m_stopIcon = icon;
        return;
    }

    fitted->width  = m_blankMarker->width;
    fitted->height = m_blankMarker->height;
    fitted->bgraPremul.assign ((size_t) fitted->width * fitted->height, 0);

    dx = (fitted->width  - icon->width)  / 2;
    dy = (fitted->height - icon->height) / 2;

    for (y = 0; y < icon->height; y++)
    {
        for (x = 0; x < icon->width; x++)
        {
            if (x + dx >= 0 && x + dx < fitted->width && y + dy >= 0 && y + dy < fitted->height)
            {
                fitted->bgraPremul[(size_t) (y + dy) * fitted->width + x + dx] = icon->bgraPremul[(size_t) y * icon->width + x];
            }
        }
    }

    m_stopIcon = std::move (fitted);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::ProvideRow
//
//  A row outside the window read last is blank until its read arrives.
//
////////////////////////////////////////////////////////////////////////////////

void TracePane::ProvideRow (int row, std::vector<DxuiListView::Cell> & out) const
{
    size_t                   columns  = TraceRowText::GetColumnCount (m_layout);
    size_t                   code     = TraceRowText::GetInstructionColumn (m_layout);
    size_t                   pcColumn = TraceRowText::GetPcColumn (m_layout);
    uint64_t                 index    = (uint64_t) row;
    const TraceRecord      * record   = nullptr;
    std::string              bytes;
    TraceRowText::Cells      cells;
    size_t                   first    = GetFirstColumn();
    size_t                   c        = 0;
    bool                     isFirst  = false;
    bool                     isStart  = false;
    bool                     isEnd    = false;
    std::wstring             word;



    out.assign (columns, DxuiListView::Cell());

    //  The instructions to run next have only their address, bytes, label and
    //  instruction; the PC's, the first, has the PC's marker and row color,
    //  or the breakpoint's dot when a breakpoint stopped there.
    if (index >= m_total && index - m_total < m_next.size())
    {
        record = &m_next[(size_t) (index - m_total)];
        bytes  = AppleWinFormatter::FormatTraceBytes (*record);

        out[0].text                                       = L"next";
        out[pcColumn].text                                = std::format (L"{:04X}", record->pc);
        out[TraceRowText::GetBytesColumn (m_layout)].text = TextEncoding::NarrowToWide (bytes);

        if (m_layout == TraceLayout::GSSquared)
        {
            out[code].text                         = TextEncoding::NarrowToWide (record->plainInstruction.empty() ? record->instruction : record->plainInstruction);
            out[TraceRowText::kGsLabelColumn].text = TextEncoding::NarrowToWide (record->symbol.empty() ? record->operandSymbol : record->symbol);
            out[TraceRowText::kGsCpuColumn].text   = TextEncoding::NarrowToWide (std::string (record->processorName));
        }
        else
        {
            out[3].text                              = TextEncoding::NarrowToWide (record->symbol);
            out[code].text                           = TextEncoding::NarrowToWide (record->instruction);
            out[(size_t) TraceColumn::Cpu].text      = TextEncoding::NarrowToWide (std::string (record->processorName));
            out[TraceRowText::kCassoBankColumn].text = TextEncoding::NarrowToWide (BankColumnText::Format (record->pcSpace, record->pc, record->pc));
        }

        AddColors (out, m_layout, m_colors);

        out[first].icon = m_blankMarker;

        if (index == m_total)
        {
            out[first].icon = (m_isAtBreakpoint && m_stopIcon != nullptr) ? m_stopIcon : m_pcMarker;

            for (DxuiListView::Cell & cell : out)
            {
                cell.background = m_pcRowArgb;
            }
        }

        return;
    }

    if (index < m_first || index - m_first >= m_entries.size())
    {
        return;
    }

    record = &m_entries[(size_t) (index - m_first)];

    out[first].icon = m_blankMarker;

    //  An instruction history could not replay, or is replaying now. The
    //  text is in the first column when the instruction's is hidden.
    if (!record->isAvailable)
    {
        code           = m_list->IsColumnVisible (code) ? code : first;
        out[code].text = record->isRebuilding ? L"Rebuilding from history" : L"Not available: history could not be replayed here";
        out[code].dim  = true;
        return;
    }

    //  The same text a search of all of history matches.
    TraceRowText::GetCells (*record, m_layout, cells, m_markColumn);

    for (c = 0; c < columns; c++)
    {
        out[c].text = std::move (cells[c]);
    }

    AddColors    (out, m_layout, m_colors);
    AddMarkColor (*record, out[m_markColumn]);

    //  The rows HISTORY SAVE ... MARKS saves from and to. With a Premium
    //  SoftCard IIe, rows can have the same cycle, and the mark is at the first.
    isFirst = index == m_first || m_entries[(size_t) (index - m_first - 1)].cycles != record->cycles;
    isStart = isFirst && m_markStart.has_value() && *m_markStart == record->cycles;
    isEnd   = isFirst && m_markEnd.has_value()   && *m_markEnd   == record->cycles;

    //  The word follows the cell's text, so the text of the mark rows lines
    //  up with every other row's.
    if (isStart || isEnd)
    {
        word             = isStart ? L"Start" : L"End";
        out[first].text += L"  ";
        out[first].colorRanges.push_back ({ (int) out[first].text.size(), (int) (out[first].text.size() + word.size()), m_markWord });
        out[first].text += word;

        for (DxuiListView::Cell & cell : out)
        {
            cell.background = m_markRowArgb;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::AddColors
//
////////////////////////////////////////////////////////////////////////////////

void TracePane::AddColors (std::vector<DxuiListView::Cell> & row, TraceLayout layout, const DebuggerTextColors::Set & colors)
{
    size_t  last = (layout == TraceLayout::GSSquared) ? TraceRowText::kGsLabelColumn : TraceRowText::kCassoInstructionColumn;



    if (colors.syntax.address == 0 || row.size() <= last)
    {
        return;
    }

    row[0].argb = colors.muted;

    if (layout == TraceLayout::GSSquared)
    {
        row[TraceRowText::kGsPcColumn].argb                 = colors.syntax.address;
        row[TraceRowText::kGsBytesColumn].argb              = colors.syntax.bytes;
        row[TraceRowText::kGsInstructionColumn].colorRanges = DebuggerTextColors::GetInstructionRanges (row[TraceRowText::kGsInstructionColumn].text, colors);
        row[TraceRowText::kGsLabelColumn].argb              = colors.syntax.symbol;
    }
    else
    {
        row[1].argb        = colors.syntax.address;
        row[2].argb        = colors.syntax.bytes;
        row[3].argb        = colors.syntax.symbol;
        row[4].colorRanges = DebuggerTextColors::GetInstructionRanges (row[4].text, colors);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::AddMarkColor
//
//  The interrupt marks are the last text in the cell.
//
////////////////////////////////////////////////////////////////////////////////

void TracePane::AddMarkColor (const TraceRecord & record, DxuiListView::Cell & cell) const
{
    size_t  length = TraceInterruptMarks::GetText (record).size();



    if (length != 0 && m_colors.annotation != 0)
    {
        cell.colorRanges.push_back ({ (int) (cell.text.size() - length), (int) cell.text.size(), m_colors.annotation });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::GetKeyAction
//
//  Single keys, so the pane steps and runs with no chord: Space, O and R step
//  into, over and out, Enter runs, T turns tracing off and on, B shows and
//  hides the bytes, C chooses the columns, K skips the calls or stops
//  skipping, and S saves the trace. A key with Ctrl or Alt is left to the
//  window.
//
////////////////////////////////////////////////////////////////////////////////

TracePane::KeyAction TracePane::GetKeyAction (WPARAM vk, bool ctrl, bool alt, bool shift)
{
    if (ctrl || alt || shift)
    {
        return KeyAction::None;
    }

    switch (vk)
    {
    case VK_SPACE:  return KeyAction::StepInto;
    case 'O':       return KeyAction::StepOver;
    case 'R':       return KeyAction::StepOut;
    case VK_RETURN: return KeyAction::Run;
    case 'T':       return KeyAction::ToggleTrace;
    case 'B':       return KeyAction::ToggleBytes;
    case 'C':       return KeyAction::ChooseColumns;
    case 'K':       return KeyAction::ToggleSkip;
    case 'S':       return KeyAction::Save;
    default:        return KeyAction::None;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::GetKeyPairs
//
//  The line above the rows listing the keys GetKeyAction takes, each with
//  its action as its id, so a click on it does what the key does.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<KeyHintLine::Pair> TracePane::GetKeyPairs (bool isSkipping)
{
    const wchar_t  * skip = isSkipping ? L"show calls" : L"skip calls";



    return { { L"Space",  L"step into",    (int) KeyAction::StepInto      },
             { L"O",      L"step over",    (int) KeyAction::StepOver      },
             { L"R",      L"step out",     (int) KeyAction::StepOut       },
             { L"Enter",  L"run",          (int) KeyAction::Run           },
             { L"T",      L"trace on/off", (int) KeyAction::ToggleTrace   },
             { L"B",      L"bytes",        (int) KeyAction::ToggleBytes   },
             { L"C",      L"columns",      (int) KeyAction::ChooseColumns },
             { L"K",      skip,            (int) KeyAction::ToggleSkip    },
             { L"S",      L"save",         (int) KeyAction::Save          } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::GetKeyHint
//
//  The same keys as one line of text.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TracePane::GetKeyHint()
{
    return KeyHintLine::JoinPairs (GetKeyPairs());
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::ToggleBytes
//
//  The bytes can't be hidden while they are the only column.
//
////////////////////////////////////////////////////////////////////////////////

void TracePane::ToggleBytes()
{
    if (m_layout == TraceLayout::GSSquared)
    {
        m_showGsBytes = !m_showGsBytes;
        ApplyColumns();
        return;
    }

    if (m_columns.SetShown (TraceColumn::Bytes, !IsShowingBytes()))
    {
        SetTraceColumns (m_columns);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::SetHasBanks
//
//  The Bank column shows only on a machine with banks.
//
////////////////////////////////////////////////////////////////////////////////

void TracePane::SetHasBanks (bool hasBanks)
{
    m_hasBanks = hasBanks;

    if (m_layout == TraceLayout::Casso && m_list->IsColumnVisible (TraceRowText::kCassoBankColumn) != hasBanks)
    {
        m_list->SetColumnVisible (TraceRowText::kCassoBankColumn, hasBanks);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::GetRowProcessor
//
////////////////////////////////////////////////////////////////////////////////

DebugProcessor TracePane::GetRowProcessor (int row) const
{
    const TraceRecord  * record = GetRowRecord (row);
    uint64_t             index  = (uint64_t) row;



    if (row >= 0 && index >= m_total && index - m_total < m_next.size())
    {
        record = &m_next[(size_t) (index - m_total)];
    }

    return record != nullptr ? record->processor : DebugProcessor::M6502;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::GetRowPc
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> TracePane::GetRowPc (int row) const
{
    uint64_t  index = (uint64_t) row;



    if (row < 0)
    {
        return std::nullopt;
    }

    if (index >= m_total && index - m_total < m_next.size())
    {
        return m_next[(size_t) (index - m_total)].pc;
    }

    if (index < m_first || index - m_first >= m_entries.size())
    {
        return std::nullopt;
    }

    return m_entries[(size_t) (index - m_first)].pc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::GetRowCycle
//
////////////////////////////////////////////////////////////////////////////////

std::optional<uint64_t> TracePane::GetRowCycle (int row) const
{
    uint64_t  index = (uint64_t) row;



    if (row < 0 || index < m_first || index - m_first >= m_entries.size())
    {
        return std::nullopt;
    }

    return m_entries[(size_t) (index - m_first)].cycles;
}
