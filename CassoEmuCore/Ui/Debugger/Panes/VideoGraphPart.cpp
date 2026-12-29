#include "Pch.h"

#include "Ui/Debugger/Panes/VideoGraphPart.h"

#include "Machines/Apple2/Common/VideoTiming.h"
#include "Ui/Debugger/Panes/CommGraphSplit.h"
#include "Ui/Debugger/Panes/LogLanes.h"
#include "Ui/Debugger/Panes/VideoFrameView.h"





//  The lanes, in the order the soft switches panel has them.
static constexpr LogLanes::Switch  s_kVideoLanes[] =
{
    { L"TEXT",       IoEventLog::kText       },
    { L"MIXED",      IoEventLog::kMixed      },
    { L"PAGE2",      IoEventLog::kPage2      },
    { L"HIRES",      IoEventLog::kHires      },
    { L"80COL",      IoEventLog::k80Col      },
    { L"DHIRES",     IoEventLog::kDhires     },
    { L"ALTCHARSET", IoEventLog::kAltCharset },
    { L"80STORE",    IoEventLog::k80Store    },
};





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::VideoGraphPart
//
////////////////////////////////////////////////////////////////////////////////

VideoGraphPart::VideoGraphPart (const DebuggerPaneParts & parts) :
    LogGraphPart (parts, L"Video graph")
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::CreateBeside
//
////////////////////////////////////////////////////////////////////////////////

void VideoGraphPart::CreateBeside (DxuiWindow & window, CommGraphSplit & split)
{
    m_picture = window.CreateChild<VideoFrameView>();

    split.SetBeside     (m_picture, &VideoFrameView::GetWidthFor);
    m_picture->SetTipFn ([this] (POINT clientPx, DxuiTip & tip) { return TryGetFrameTip (clientPx, tip); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart access
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * VideoGraphPart::GetBeside() const { return m_picture; }
bool           VideoGraphPart::IsGraphRow (const IoLogRow & row) const { return VideoFrameModes::IsVideo (row); }





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::FindWholeFrame
//
//  A row of the frame before the newest row's, since that one can be part done;
//  the newest row when the frame before it has no row.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> VideoGraphPart::FindWholeFrame (const Rows & rows, std::optional<size_t> newest)
{
    constexpr uint64_t  kFrame = VideoTiming::kCyclesPerFrame;
    uint64_t            start  = 0;
    size_t              i      = newest.value_or (0);



    if (!newest.has_value())
    {
        return newest;
    }

    start = VideoFrameModes::GetStart (rows[i].event);

    while (i > 0 && VideoFrameModes::IsVideo (rows[i - 1]) && VideoFrameModes::GetStart (rows[i - 1].event) == start)
    {
        i--;
    }

    if (i > 0 && VideoFrameModes::IsVideo (rows[i - 1]) && VideoFrameModes::GetStart (rows[i - 1].event) + kFrame == start)
    {
        return i - 1;
    }

    return newest;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::UpdateBeside
//
////////////////////////////////////////////////////////////////////////////////

void VideoGraphPart::UpdateBeside (const Rows * rows, std::optional<size_t> selected, std::optional<size_t> newest, uint64_t before)
{
    std::vector<VideoFrameModes::Span>  spans;
    std::optional<uint32_t>             mark;
    std::optional<size_t>               framed;
    std::wstring                        time;



    if (rows != nullptr)
    {
        framed = selected.has_value() ? selected : FindWholeFrame (*rows, newest);
    }

    if (rows != nullptr && framed.has_value())
    {
        spans = VideoFrameModes::Build (*rows, *framed, before);
        time  = spans.empty() ? L"" : FormatStart (*rows, *framed, VideoFrameModes::GetStart ((*rows)[*framed].event));
    }

    if (rows != nullptr && selected.has_value() && IsGraphRow ((*rows)[*selected]))
    {
        mark = (*rows)[*selected].event.cycleInFrame;
    }

    m_picture->SetFrame (std::move (spans), mark, std::move (time));
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::PointBeside
//
////////////////////////////////////////////////////////////////////////////////

void VideoGraphPart::PointBeside (const Rows & rows, uint64_t cycle, uint64_t before)
{
    uint64_t                            start = 0;
    std::vector<VideoFrameModes::Span>  spans = VideoFrameModes::BuildAt (rows, cycle, before, start);
    std::wstring                        time;



    if (!spans.empty())
    {
        time = FormatStart (rows, rows.size() - 1, start);
    }

    m_picture->SetFrame (std::move (spans), std::nullopt, std::move (time));
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::FormatStart
//
//  The frame's time of day, from the row nearest it at or before `row` that has
//  one.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring VideoGraphPart::FormatStart (const Rows & rows, size_t row, uint64_t start)
{
    CommTimeScale  scale;



    for (size_t i = row + 1; i > 0 && (scale.wallTime == 0 || rows[i - 1].event.cycle >= start); i--)
    {
        if (rows[i - 1].wallTime != 0 && rows[i - 1].kind == DebugLogRowKind::Event)
        {
            scale = { rows[i - 1].event.cycle, rows[i - 1].wallTime, 0.0 };
        }
    }

    return CommGraph::FormatTime (start, scale);
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::ShowReads
//
////////////////////////////////////////////////////////////////////////////////

void VideoGraphPart::ShowReads (bool isShown)
{
    if (m_isReadsShown != isShown)
    {
        m_isReadsShown = isShown;
        Refresh();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::BuildReads
//
////////////////////////////////////////////////////////////////////////////////

CommLane VideoGraphPart::BuildReads (const Rows & rows, uint64_t before, uint64_t first, uint64_t last)
{
    std::pair<size_t, size_t>  entries = LogLanes::FindEntries (rows, IoLogKind::Video, before, first, last);
    CommLane                   lane;



    lane.name      = L"Timing reads";
    lane.restLevel = 0;
    lane.restNote  = L"none";

    for (size_t i = entries.first; i < entries.second; i++)
    {
        const IoLogRow  & row    = rows[i];
        bool              isRead = VideoFrameModes::IsVideo (row) && row.event.kind != IoEventKind::VideoMode;

        if (isRead && row.event.cycle >= first && row.event.cycle < last)
        {
            lane.segments.push_back ({ row.event.cycle, row.event.cycle + 1, 1, (row.event.kind == IoEventKind::VblRead) ? L"VBL read" : L"floating bus read" });
        }
    }

    return lane;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::BuildLanes
//
////////////////////////////////////////////////////////////////////////////////

void VideoGraphPart::BuildLanes (const Rows & rows, uint64_t before, uint64_t first, uint64_t last, std::vector<CommLane> & outLanes)
{
    LogLanes::BuildSwitches (rows, IoLogKind::Video, s_kVideoLanes, before, first, last, outLanes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::AddLanes
//
////////////////////////////////////////////////////////////////////////////////

void VideoGraphPart::AddLanes (
    const Rows             & rows,
    uint64_t                 before,
    uint64_t                 first,
    uint64_t                 last,
    std::vector<CommLane>  & outLanes,
    std::vector<bool>      & outShown)
{
    (void) outShown;

    BuildLanes (rows, before, first, last, outLanes);

    if (m_isReadsShown)
    {
        outLanes.push_back (BuildReads (rows, before, first, last));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::TryGetFrameTip
//
////////////////////////////////////////////////////////////////////////////////

bool VideoGraphPart::TryGetFrameTip (POINT clientPx, DxuiTip & tip) const
{
    if (!IsUsable() || !m_picture->TryGetTipAt (clientPx, tip.text))
    {
        return false;
    }

    tip.placement = DxuiTip::Placement::FollowPointer;
    tip.isDelayed = true;
    return true;
}
