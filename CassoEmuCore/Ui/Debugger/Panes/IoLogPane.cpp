#include "Pch.h"

#include "Ui/Debugger/Panes/IoLogPane.h"

#include "Core/TextEncoding.h"
#include "Debugger/Events/Apple3IoLabels.h"
#include "Ui/Debugger/Panes/LogInstructionText.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/Panes/VideoLogText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::SetLaneShown
//
////////////////////////////////////////////////////////////////////////////////

void IoLogPane::SetLaneShown (Lane lane, bool isShown)
{
    if (lane < kLaneCount && m_lanes[lane] != isShown)
    {
        m_lanes[lane] = isShown;
        MarkDirty();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::IsVideoEvent
//
////////////////////////////////////////////////////////////////////////////////

bool IoLogPane::IsVideoEvent (const IoEvent & event)
{
    return IoEventLog::GetLog (event.kind) == IoLogKind::Video;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::SetRepeatsShown
//
////////////////////////////////////////////////////////////////////////////////

void IoLogPane::SetRepeatsShown (bool isShown)
{
    if (m_isRepeatsShown != isShown)
    {
        m_isRepeatsShown = isShown;
        m_opened.clear();
        MarkDirty();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::SetReadsShown
//
////////////////////////////////////////////////////////////////////////////////

void IoLogPane::SetReadsShown (bool isShown)
{
    if (m_isReadsShown != isShown)
    {
        m_isReadsShown = isShown;
        MarkDirty();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::OpenRepeats
//
////////////////////////////////////////////////////////////////////////////////

void IoLogPane::OpenRepeats (int viewRow, bool isOpen)
{
    const std::vector<int>  & view = GetView();
    const std::vector<Row>  & rows = GetRows().GetRows();
    uint64_t                  key  = 0;



    if (viewRow < 0 || (size_t) viewRow >= view.size() || view[(size_t) viewRow] < 0)
    {
        return;
    }

    key = rows[m_runs.GetFirst ((size_t) view[(size_t) viewRow])].position;

    if (isOpen)
    {
        m_opened.insert (key);
    }
    else
    {
        m_opened.erase (key);
    }

    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::GetFilterKind
//
////////////////////////////////////////////////////////////////////////////////

IEventLogFilter::Kind IoLogPane::GetFilterKind (size_t column) const
{
    switch (column)
    {
    case kSlot:
    case kSource:
    case kBeam:
    case kMode:
        return IEventLogFilter::Kind::Values;

    case kFrame:
    case kLine:
    case kHorizontal:
    case kSince:
    case kAddress:
        return IEventLogFilter::Kind::Compare;

    default:
        return EventLogPane::GetFilterKind (column);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::GetOptionsText
//
////////////////////////////////////////////////////////////////////////////////

std::string IoLogPane::GetOptionsText() const
{
    std::string  lanes;



    for (bool isShown : m_lanes)
    {
        lanes += isShown ? '1' : '0';
    }

    return std::format ("lanes={};headings={};repeats={};reads={};columnLayout={}", lanes, kHeadingsVersion, m_isRepeatsShown ? 1 : 0, m_isReadsShown ? 1 : 0, GetColumnsText());
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::SetOptionsText
//
////////////////////////////////////////////////////////////////////////////////

void IoLogPane::SetOptionsText (const std::string & text)
{
    size_t       start    = 0;
    size_t       end      = 0;
    size_t       equal    = 0;
    size_t       i        = 0;
    std::string  field;
    std::string  key;
    std::string  value;
    std::string  layout;



    while (start < text.size())
    {
        end   = text.find (';', start);
        end   = (end == std::string::npos) ? text.size() : end;
        field = text.substr (start, end - start);
        equal = field.find ('=');
        key   = field.substr (0, equal);
        value = (equal == std::string::npos) ? std::string() : field.substr (equal + 1);

        if (key == "lanes")
        {
            for (i = 0; i < value.size() && i < kLaneCount; i++)
            {
                m_lanes[i] = value[i] == '1';
            }
        }
        else if (key == "repeats")
        {
            m_isRepeatsShown = value == "1";
        }
        else if (key == "reads")
        {
            m_isReadsShown = value == "1";
        }
        else if (key == "columnLayout")
        {
            layout = value;
        }

        start = end + 1;
    }

    //  A layout saved before the Slot column is for other columns.
    if (!layout.empty() && EventLogText::GetHeadings (text, 0) >= kSlotHeadingsVersion)
    {
        SetColumnsText ((EventLogText::GetHeadings (text, 0) < kPcHeadingsVersion) ? EventLogText::AddColumnToLayout (layout, kPc) : layout);

        //  One saved while the sound log had no Instruction column has it
        //  hidden.
        if (!m_isVideo && EventLogText::GetHeadings (text, 0) < kSoundHeadingsVersion)
        {
            SetColumnShown (kInstruction, true);
        }
    }

    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::SetFilterText
//
//  Text without a headings field has the current columns. A filter saved with
//  the older sources would hide every Mockingboard row, so it is cleared.
//
////////////////////////////////////////////////////////////////////////////////

void IoLogPane::SetFilterText (const std::string & options)
{
    int  headings = EventLogText::GetHeadings (options, kHeadingsVersion);



    EventLogPane::SetFilterText (options);

    if (headings < kSlotHeadingsVersion)
    {
        MoveFiltersForNewColumn (kFirstSlotColumn);
    }

    if (headings < kVideoHeadingsVersion)
    {
        for (size_t column : { (size_t) kBeam, (size_t) kPc, (size_t) kInstruction, (size_t) kRepeats, (size_t) kMode })
        {
            MoveFiltersForNewColumn (column);
        }
    }
    else if (headings < kPcHeadingsVersion)
    {
        MoveFiltersForNewColumn (kPc);
    }

    if (headings < kChipHeadingsVersion)
    {
        ClearFilter (kSource);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::GetLaneLabel
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * IoLogPane::GetLaneLabel (Lane lane)
{
    static constexpr const wchar_t * kLabels[kLaneCount] = { L"Speaker", L"Mockingboard 6522", L"Mockingboard AY-3-8910", L"Mockingboard SSI-263" };



    return (lane < kLaneCount) ? kLabels[lane] : L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::GetLane
//
////////////////////////////////////////////////////////////////////////////////

IoLogPane::Lane IoLogPane::GetLane (const IoEvent & event)
{
    switch (event.kind)
    {
    case IoEventKind::ViaWrite:    return kVia;
    case IoEventKind::AyWrite:     return kAy;
    case IoEventKind::SpeechWrite: return kSpeech;
    default:                       return kSpeaker;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::GetSince
//
////////////////////////////////////////////////////////////////////////////////

std::optional<uint64_t> IoLogPane::GetSince (size_t index) const
{
    return (index < m_since.size()) ? m_since[index] : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::GetColumnSpecs
//
//  The beam's columns for the video log, the gap between writes for the
//  sound log; the rest in both.
//
////////////////////////////////////////////////////////////////////////////////

IoLogPane::ColumnSpecs IoLogPane::GetColumnSpecs() const
{
    return { { L"Time",       DxuiTextHAlign::Left,  kFit, true,       L"The host's clock at the entry" },
             { L"Cycle",      DxuiTextHAlign::Right, kFit, true,       L"The CPU's cycle count since the last power cycle" },
             { L"Frame",      DxuiTextHAlign::Right, kFit, false,      L"The cycle the video frame began at" },
             { L"Scanline",   DxuiTextHAlign::Right, kFit, m_isVideo,  L"The scanline the beam was on, 0 at the top of the frame" },
             { L"Line cycle", DxuiTextHAlign::Right, kFit, m_isVideo,  L"The CPU cycle within the scanline, 0 to 64: the count Understanding the Apple II calls the horizontal counter" },
             { L"Beam",       DxuiTextHAlign::Left,  kFit, m_isVideo,  L"Where the beam was: in the picture, in the horizontal blanking at the start of each scanline, or in the vertical blanking from scanline 192 on" },
             { L"Interval",   DxuiTextHAlign::Right, kFit, !m_isVideo, L"The cycles between this entry and the one before it from the same sound source: the speaker, or the Mockingboards" },
             { L"Address",    DxuiTextHAlign::Left,  kFit, true,       L"The address the CPU read or wrote" },
             { L"Slot",       DxuiTextHAlign::Right, kFit, !m_isVideo, L"The slot of the Mockingboard written to" },
             { L"Source",     DxuiTextHAlign::Left,  kFit, !m_isVideo, L"The speaker, or the Mockingboard's chip: each 6522 and the AY-3-8910 wired to it have the same number" },
             { L"PC",         DxuiTextHAlign::Left,  kFit, true,       L"The address of the instruction, and the symbol there" },
             { L"Instruction", DxuiTextHAlign::Left,  kFit, true,       L"The instruction at the PC" },
             { L"Repeats",    DxuiTextHAlign::Left,  kFit, m_isVideo,  L"The number of frames in a row with this change at the same place. Click the arrow to show each one." },
             { L"Mode",       DxuiTextHAlign::Left,  kFit, m_isVideo,  L"The display mode after the change" },
             { L"Event",      DxuiTextHAlign::Left,  0,    true,       L"What the access did" } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::PrepareView
//
//  The cycles since the last entry of the same, as SOUNDLOG has them: the
//  speaker's since the speaker's last toggle, a board's since the last
//  write to any board. A stretch that cannot be rebuilt starts
//  both again. Rows before `from` are as they were, so the walk starts from
//  the last of each before it.
//
////////////////////////////////////////////////////////////////////////////////

void IoLogPane::PrepareView (
    const std::vector<Row>  & rows,
    size_t                    from)
{
    std::optional<uint64_t>  lastSpeaker;
    std::optional<uint64_t>  lastBoard;
    size_t                   i        = 0;
    bool                     isFound  = false;



    if (m_isVideo)
    {
        m_isCountChanged = m_runs.Build (rows, GetShownBefore(), from == 0) || m_isCountChanged;
        return;
    }

    from = std::min (from, rows.size());
    m_since.resize (rows.size());

    //  Back from `from` for the last of each, to a power cycle or a stretch that
    //  can't be rebuilt at most.
    for (i = from; i > 0 && !isFound; i--)
    {
        const Row  & row = rows[i - 1];

        if (row.kind == DebugLogRowKind::Unavailable || row.kind == DebugLogRowKind::PowerCycle)
        {
            break;
        }

        if (row.kind != DebugLogRowKind::Event || row.event.kind == IoEventKind::VideoMode)
        {
            continue;
        }

        if (row.event.kind == IoEventKind::Speaker && !lastSpeaker.has_value())
        {
            lastSpeaker = row.event.cycle;
        }
        else if (row.event.kind != IoEventKind::Speaker && !lastBoard.has_value())
        {
            lastBoard = row.event.cycle;
        }

        isFound = lastSpeaker.has_value() && lastBoard.has_value();
    }

    for (i = from; i < rows.size(); i++)
    {
        const Row                & row     = rows[i];
        bool                       isSpeak = row.event.kind == IoEventKind::Speaker;
        std::optional<uint64_t>  & last    = isSpeak ? lastSpeaker : lastBoard;

        m_since[i].reset();

        if (row.kind == DebugLogRowKind::Unavailable || row.kind == DebugLogRowKind::PowerCycle)
        {
            lastSpeaker.reset();
            lastBoard.reset();
            continue;
        }

        if (row.kind != DebugLogRowKind::Event || row.event.kind == IoEventKind::VideoMode)
        {
            continue;
        }

        if (last.has_value() && row.event.cycle >= *last)
        {
            m_since[i] = row.event.cycle - *last;
        }

        last = row.event.cycle;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::Matches
//
//  The video log has no filter; the sound log's is by source.
//
////////////////////////////////////////////////////////////////////////////////

bool IoLogPane::Matches (
    const Row  & row,
    size_t       index) const
{
    if (!m_isVideo)
    {
        return m_lanes[GetLane (row.event)];
    }

    return row.event.kind == IoEventKind::VideoMode || m_isReadsShown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::GetGroupFirst
//
//  A video change's repeats are its group, unless every repeat is in the list.
//
////////////////////////////////////////////////////////////////////////////////

size_t IoLogPane::GetGroupFirst (size_t index) const
{
    if (!m_isVideo)
    {
        return EventLogPane::GetGroupFirst (index);
    }

    return m_isRepeatsShown ? index : m_runs.GetFirst (index);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::GetLastEntry
//
////////////////////////////////////////////////////////////////////////////////

size_t IoLogPane::GetLastEntry (size_t index) const
{
    if (!m_isVideo)
    {
        return EventLogPane::GetLastEntry (index);
    }

    return (m_isRepeatsShown || IsGroupOpen (index)) ? index : m_runs.GetLast (index);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::GetGroupLast
//
////////////////////////////////////////////////////////////////////////////////

size_t IoLogPane::GetGroupLast (size_t first) const
{
    if (!m_isVideo)
    {
        return EventLogPane::GetGroupLast (first);
    }

    return m_isRepeatsShown ? first : m_runs.GetLast (first);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::ClearGroupCells
//
//  A run's count of frames is only in its row.
//
////////////////////////////////////////////////////////////////////////////////

void IoLogPane::ClearGroupCells (Cells & out) const
{
    out[kRepeats].text.clear();
    out[kRepeats].twisty    = DxuiListView::Cell::Twisty::None;
    out[kRepeats].treeDepth = 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::IsGroupOpen
//
////////////////////////////////////////////////////////////////////////////////

bool IoLogPane::IsGroupOpen (size_t first) const
{
    return m_isVideo ? m_opened.contains (GetRows().GetRows()[first].position) : EventLogPane::IsGroupOpen (first);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::MakeCells
//
//  The base made the rows' time and cycle cells; the row's index in the
//  rows, for its gap since the last, is where it lies in them.
//
////////////////////////////////////////////////////////////////////////////////

void IoLogPane::MakeCells (
    const Row  & row,
    Cells      & out) const
{
    const IoEvent                  & event  = row.event;
    const std::vector<Row>         & rows   = GetRows().GetRows();
    std::optional<uint64_t>          since;
    size_t                           index  = 0;



    if (!rows.empty() && &row >= rows.data() && &row < rows.data() + rows.size())
    {
        index = (size_t) (&row - rows.data());
        since = GetSince (index);
    }

    if (IsVideoEvent (event))
    {
        MakeVideoCells (row, index, out);
    }
    else
    {
        out[kSource].text = TextEncoding::NarrowToWide (IoEventLog::GetSoundSource    (event));
        out[kEvent].text  = TextEncoding::NarrowToWide (IoEventLog::FormatSoundAction (event));

        LogInstructionText::SetCells ((Word) event.block, event.code, m_symbol, out[kPc], out[kInstruction]);
    }

    if (event.slot > 0)
    {
        out[kSlot].text = std::format (L"{}", event.slot);
    }

    if (event.kind != IoEventKind::AyWrite)
    {
        out[kAddress].text = std::format (L"${:04X}", event.address);
    }

    if (since.has_value())
    {
        out[kSince].text = DebuggerStatusText::FormatCount (*since);
    }

    if (m_isApple3 && !event.isApple2Mode)
    {
        std::string  label = Apple3IoLabels::GetLabel (event.address);



        if (!label.empty())
        {
            out[kEvent].text += L"  (" + TextEncoding::NarrowToWide (label) + L")";
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::MakeVideoCells
//
////////////////////////////////////////////////////////////////////////////////

void IoLogPane::MakeVideoCells (
    const Row  & row,
    size_t       index,
    Cells      & out) const
{
    const IoEvent  & event = row.event;



    out[kFrame].text       = DebuggerStatusText::FormatCount (row.cycle - event.cycleInFrame);
    out[kLine].text        = std::format (L"{}", event.scanline);
    out[kHorizontal].text  = std::format (L"{}", event.cycleInLine);
    out[kBeam].text        = VideoLogText::GetBeam (event.scanline, event.cycleInLine);
    out[kSource].text      = L"Display";
    out[kMode].text        = VideoLogText::GetMode (event.length);
    out[kEvent].text       = TextEncoding::NarrowToWide (IoEventLog::FormatEvent (event));

    LogInstructionText::SetCells ((Word) event.block, event.code, m_symbol, out[kPc], out[kInstruction]);
    MakeRepeatsCell              (index, out);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::MakeRepeatsCell
//
//  The count of frames at a run's first row, with the arrow that opens it
//  unless every repeat is in the list already.
//
////////////////////////////////////////////////////////////////////////////////

void IoLogPane::MakeRepeatsCell (size_t index, Cells & out) const
{
    using Twisty = DxuiListView::Cell::Twisty;

    const std::vector<Row>  & rows     = GetRows().GetRows();
    size_t                    count    = m_runs.GetCount (index);
    DxuiListView::Cell      & cell     = out[kRepeats];
    bool                      isOpened = false;



    if (count <= 1 || index >= rows.size())
    {
        return;
    }

    if (!m_runs.IsFirst (index))
    {
        cell.treeDepth = m_isRepeatsShown ? -1 : 1;
        return;
    }

    cell.text = std::format (L"{} frames", DebuggerStatusText::FormatCount (count));

    if (!m_isRepeatsShown)
    {
        isOpened       = m_opened.contains (rows[index].position);
        cell.treeDepth = 0;
        cell.twisty    = isOpened ? Twisty::Expanded : Twisty::Collapsed;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::GetSortNumber
//
//  The frame, the beam's line and cycle, and the gap since the last of the
//  same sort by number.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<uint64_t> IoLogPane::GetSortNumber (const Row & row, size_t index, size_t column) const
{
    bool  isVideo = row.kind == DebugLogRowKind::Event && IsVideoEvent (row.event);



    switch (column)
    {
    case kFrame:      return isVideo ? std::optional<uint64_t> (row.cycle - row.event.cycleInFrame) : std::nullopt;
    case kLine:       return isVideo ? std::optional<uint64_t> (row.event.scanline)                       : std::nullopt;
    case kHorizontal: return isVideo ? std::optional<uint64_t> (row.event.cycleInLine)                    : std::nullopt;
    case kRepeats:    return isVideo ? std::optional<uint64_t> (m_runs.GetCount (index))                  : std::nullopt;
    case kSince:      return (row.kind == DebugLogRowKind::Event) ? GetSince (index) : std::nullopt;
    default:          return std::nullopt;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane::GetFilterKey
//
////////////////////////////////////////////////////////////////////////////////

std::optional<uint64_t> IoLogPane::GetFilterKey (const Row & row, size_t column) const
{
    constexpr int  kKindShift = 32;



    switch (column)
    {
    case kSource: return ((uint64_t) row.event.kind << kKindShift) | row.event.chip;
    case kMode:   return IsVideoEvent (row.event) ? std::optional<uint64_t> (row.event.length) : std::nullopt;
    default:      return std::nullopt;
    }
}
