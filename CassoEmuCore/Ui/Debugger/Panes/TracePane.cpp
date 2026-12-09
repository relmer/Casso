#include "Pch.h"

#include "Ui/Debugger/Panes/TracePane.h"
#include "Ui/Debugger/BankColumnText.h"
#include "Ui/Debugger/DebuggerStatusText.h"

#include "Debugger/AppleWinFormatter.h"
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
    m_list->SetColumns ({ { L"Cycles",      0, false, DxuiTextHAlign::Left  },
                          { L"PC",          0, false, DxuiTextHAlign::Left  },
                          { L"Bytes",       0, false, DxuiTextHAlign::Left  },
                          { L"Label",       0, false, DxuiTextHAlign::Left  },
                          { L"Instruction", 0, false, DxuiTextHAlign::Left  },
                          { L"Registers",   0, false, DxuiTextHAlign::Left  },
                          { L"Access",      0, false, DxuiTextHAlign::Left  },
                          { L"Bank",        0, false, DxuiTextHAlign::Left, false } });

    m_list->SetRowProvider   (0, [this] (int row, std::vector<DxuiListView::Cell> & out) { ProvideRow (row, out); });
    m_list->EnableStickyTail (true);

    //  Home, End, the arrows and the page keys move through the entries; Home
    //  goes to the oldest.
    m_list->SetKeyboardColumnNav (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::Apply
//
////////////////////////////////////////////////////////////////////////////////

void TracePane::Apply (const DebuggerViewSnapshot::TraceState & trace)
{
    static constexpr uint64_t  kMaxRows = INT_MAX - 64;
    uint64_t                   total    = std::min (trace.total, kMaxRows);
    bool                       resized  = total != m_total || trace.next.size() != m_next.size();



    m_first   = trace.first;
    m_total   = total;
    m_entries = trace.entries;
    m_next    = trace.next;

    if (resized)
    {
        m_list->SetVirtualRowCount ((int) (m_total + m_next.size()));
    }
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
//  TracePane::ProvideRow
//
//  A row outside the window read last is blank until its read arrives.
//
////////////////////////////////////////////////////////////////////////////////

void TracePane::ProvideRow (int row, std::vector<DxuiListView::Cell> & out) const
{
    static constexpr size_t  kColumns = 8;
    uint64_t                 index    = (uint64_t) row;
    const TraceRecord      * record   = nullptr;
    std::string              access;
    std::string              bytes;



    out.assign (kColumns, DxuiListView::Cell());

    //  The instructions to run next have only their address, bytes, label and
    //  instruction; the PC's, the first, has the PC's marker and row color.
    if (index >= m_total && index - m_total < m_next.size())
    {
        record = &m_next[(size_t) (index - m_total)];
        bytes  = AppleWinFormatter::FormatTraceBytes (*record);

        out[0].text = L"next";
        out[1].text = std::format (L"{:04X}", record->pc);
        out[2].text = TextEncoding::NarrowToWide (bytes);
        out[3].text = TextEncoding::NarrowToWide (record->symbol);
        out[4].text = TextEncoding::NarrowToWide (record->instruction);
        out[7].text = TextEncoding::NarrowToWide (BankColumnText::Format (record->pcSpace, record->pc, record->pc));
        AddColors (out, m_colors);

        out[0].icon = m_blankMarker;

        if (index == m_total)
        {
            out[0].icon = m_pcMarker;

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

    //  An instruction history could not replay, or is replaying now.
    out[0].icon = m_blankMarker;

    if (!record->isAvailable)
    {
        out[4].text = record->isRebuilding ? L"Rebuilding from history" : L"Not available: history could not be replayed here";
        out[4].dim  = true;
        return;
    }

    if (record->hasAccess)
    {
        access = std::format ("{} {}={:02X} {}", record->accessIsWrite ? 'W' : 'R',
                              DebugAddress::MakeInSpace (record->accessSpace, record->accessAddress).Format (DebugAddress::kColon), record->accessData, record->accessSymbol);
    }

    bytes = AppleWinFormatter::FormatTraceBytes (*record);

    out[0].icon = m_blankMarker;
    out[0].text = DebuggerStatusText::FormatCount (record->cycles);
    out[1].text = std::format (L"{:04X}", record->pc);
    out[2].text = TextEncoding::NarrowToWide (bytes);
    out[3].text = TextEncoding::NarrowToWide (record->symbol);
    out[4].text = TextEncoding::NarrowToWide (record->instruction);
    out[5].text = std::format (L"A={:02X} X={:02X} Y={:02X} SP={:02X} ", record->a, record->x, record->y, record->sp);
    out[6].text = TextEncoding::NarrowToWide (access);
    out[7].text = TextEncoding::NarrowToWide (BankColumnText::Format (record->pcSpace, record->pc, record->pc));

    for (char ch : AppleWinFormatter::FormatFlags (record->p))
    {
        out[5].text += (wchar_t) ch;
    }

    AddColors (out, m_colors);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::AddColors
//
////////////////////////////////////////////////////////////////////////////////

void TracePane::AddColors (std::vector<DxuiListView::Cell> & row, const DebuggerTextColors::Set & colors)
{
    if (colors.syntax.address == 0 || row.size() < 5)
    {
        return;
    }

    row[0].argb        = colors.muted;
    row[1].argb        = colors.syntax.address;
    row[2].argb        = colors.syntax.bytes;
    row[3].argb        = colors.syntax.symbol;
    row[4].colorRanges = DebuggerTextColors::GetInstructionRanges (row[4].text, colors);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane::GetKeyAction
//
//  Single keys, so the pane steps and runs with no chord: Space, O and R step
//  into, over and out, Enter runs, T turns tracing off and on, B shows and
//  hides the bytes, and S saves the trace. A key with Ctrl or Alt is left to
//  the window.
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

std::vector<KeyHintLine::Pair> TracePane::GetKeyPairs()
{
    return { { L"Space",  L"step into",    (int) KeyAction::StepInto    },
             { L"O",      L"step over",    (int) KeyAction::StepOver    },
             { L"R",      L"step out",     (int) KeyAction::StepOut     },
             { L"Enter",  L"run",          (int) KeyAction::Run         },
             { L"T",      L"trace on/off", (int) KeyAction::ToggleTrace },
             { L"B",      L"bytes",        (int) KeyAction::ToggleBytes },
             { L"S",      L"save",         (int) KeyAction::Save        } };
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
////////////////////////////////////////////////////////////////////////////////

void TracePane::ToggleBytes()
{
    static constexpr size_t  kBytesColumn = 2;



    m_showBytes = !m_showBytes;
    m_list->SetColumnVisible (kBytesColumn, m_showBytes);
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
    static constexpr size_t  kBankColumn = 7;



    if (m_list->IsColumnVisible (kBankColumn) != hasBanks)
    {
        m_list->SetColumnVisible (kBankColumn, hasBanks);
    }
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
