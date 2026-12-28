#include "Pch.h"

#include "Ui/Debugger/Panes/VideoGraphPart.h"

#include "Machines/Apple2/Common/VideoTiming.h"
#include "Ui/Debugger/Panes/CommGraphSplit.h"
#include "Ui/Debugger/Panes/CommSignalGraph.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/Panes/DebuggerPaneParts.h"
#include "Ui/Debugger/Panes/VideoFrameView.h"




//  The lanes, in the order the soft switches panel has them.
static constexpr std::pair<const wchar_t *, uint16_t>  s_kLanes[] =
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
    m_window    (parts.window),
    m_layout    (parts.layout),
    m_routing   (parts.routing),
    m_look      (parts.look),
    m_navigator ([this] { OnNavigated(); })
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::~VideoGraphPart
//
////////////////////////////////////////////////////////////////////////////////

VideoGraphPart::~VideoGraphPart() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::Create
//
////////////////////////////////////////////////////////////////////////////////

void VideoGraphPart::Create (DxuiListView * list, int minListDip, ChangeFn onChanged)
{
    m_list      = list;
    m_onChanged = std::move (onChanged);
    m_graph     = m_window.CreateChild<CommSignalGraph>();
    m_picture   = m_window.CreateChild<VideoFrameView>();
    m_splitter  = m_window.CreateChild<DxuiSplitter>();
    m_split     = std::make_unique<CommGraphSplit> (m_graph, m_splitter, m_list, [minListDip] { return minListDip; });

    m_graph->SetLabels (kLabelDip, L"Video graph");
    m_split->SetBeside (m_picture, &VideoFrameView::GetWidthFor);

    m_graph->SetTipFn      ([this] (POINT clientPx, DxuiTip & tip) { return TryGetTipAt    (clientPx, tip); });
    m_picture->SetTipFn    ([this] (POINT clientPx, DxuiTip & tip) { return TryGetFrameTip (clientPx, tip); });
    m_splitter->SetOnMoved ([this] (int positionDip) { OnSplitterMoved (positionDip); });
    m_navigator.SetGraph   (m_graph);

    //  The graph and the picture follow the selected row, so it stays drawn
    //  while the splitter has the keyboard.
    m_list->SetAlwaysShowSelection (true);

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart access
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * VideoGraphPart::GetContent() const { return m_split.get(); }
int            VideoGraphPart::GetMinimumDip() const { return m_split->GetMinimumDip(); }





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::GetControls
//
//  The parts over the list.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> VideoGraphPart::GetControls() const
{
    return { m_graph, m_picture, m_splitter };
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::Show
//
////////////////////////////////////////////////////////////////////////////////

void VideoGraphPart::Show (bool isShown)
{
    if (m_isShown == isShown)
    {
        return;
    }

    m_isShown = isShown;
    m_isDue   = true;

    m_split->SetGraphShown (isShown);
    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::IsUsable
//
////////////////////////////////////////////////////////////////////////////////

bool VideoGraphPart::IsUsable() const
{
    return m_graph != nullptr && m_isShown && m_graph->IsVisible() && m_routing.IsRoutable (m_graph);
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::GetKey
//
////////////////////////////////////////////////////////////////////////////////

std::optional<VideoGraphPart::RowKey> VideoGraphPart::GetKey (std::optional<size_t> row) const
{
    if (!row.has_value() || m_rows == nullptr || *row >= m_rows->size())
    {
        return std::nullopt;
    }

    return RowKey { (*m_rows)[*row].position, (*m_rows)[*row].cycle };
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::FindNewest
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> VideoGraphPart::FindNewest() const
{
    for (size_t i = (m_rows != nullptr) ? m_rows->size() : 0; i > 0; i--)
    {
        if ((*m_rows)[i - 1].position < m_before && VideoFrameModes::IsVideo ((*m_rows)[i - 1]))
        {
            return i - 1;
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::FindWholeFrame
//
//  A row of the frame before the newest row's, since that one can be part done;
//  the newest row when the frame before it has no row.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> VideoGraphPart::FindWholeFrame (std::optional<size_t> newest) const
{
    constexpr uint64_t  kFrame = VideoTiming::kCyclesPerFrame;
    uint64_t            start  = 0;
    size_t              i      = newest.value_or (0);



    if (!newest.has_value())
    {
        return newest;
    }

    start = VideoFrameModes::GetStart ((*m_rows)[i].event);

    while (i > 0 && VideoFrameModes::IsVideo ((*m_rows)[i - 1]) && VideoFrameModes::GetStart ((*m_rows)[i - 1].event) == start)
    {
        i--;
    }

    if (i > 0 && VideoFrameModes::IsVideo ((*m_rows)[i - 1]) && VideoFrameModes::GetStart ((*m_rows)[i - 1].event) + kFrame == start)
    {
        return i - 1;
    }

    return newest;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::Update
//
////////////////////////////////////////////////////////////////////////////////

void VideoGraphPart::Update (const Rows & rows, std::optional<size_t> selected, uint64_t before, bool isAtBottom)
{
    CommGraphZoom::State   state     = m_navigator.GetZoom().GetState();
    std::optional<RowKey>  selectedKey;
    std::optional<RowKey>  newestKey;
    bool                   isPast    = false;



    if (!m_isShown)
    {
        m_rows = nullptr;
        return;
    }

    m_isDue     = m_isDue || m_rows != &rows || m_rowCount != rows.size() || m_before != before;
    m_rows      = &rows;
    m_rowCount  = rows.size();
    m_before    = before;
    m_selected  = selected;
    selectedKey = GetKey (selected);
    newestKey   = GetKey (FindNewest());

    if (!m_isDue && selectedKey == m_selectedKey && newestKey == m_newestKey)
    {
        return;
    }

    isPast = state.first.has_value() && m_newestKey.has_value() && (m_newestKey->second < *state.first || m_newestKey->second >= *state.first + state.span);

    if (selectedKey != m_selectedKey)
    {
        m_isAtNewest = !selectedKey.has_value();
        state.first.reset();
    }
    else if (newestKey != m_newestKey && isAtBottom && !isPast)
    {
        m_isAtNewest = true;
        state.first.reset();
    }

    m_navigator.GetZoom().Replace (state);

    m_selectedKey = selectedKey;
    m_newestKey   = newestKey;

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::Rebuild
//
////////////////////////////////////////////////////////////////////////////////

void VideoGraphPart::Rebuild()
{
    constexpr uint64_t                  kPastNewest = 20;    // of the span, the part after the newest row
    CommGraphZoom::State                state       = m_navigator.GetZoom().GetState();
    std::optional<size_t>               newest      = FindNewest();
    std::optional<size_t>               anchor      = (m_isAtNewest || !m_selected.has_value()) ? newest : m_selected;
    std::optional<size_t>               framed      = m_selected.has_value() ? m_selected : FindWholeFrame (newest);
    uint64_t                            first       = 0;
    uint64_t                            last        = state.span;
    uint64_t                            cycle       = 0;
    CommTimeScale                       scale;
    std::vector<CommLane>               lanes;
    std::vector<VideoFrameModes::Span>  spans;
    std::optional<uint32_t>             mark;
    std::optional<uint64_t>             marked;



    if (m_graph == nullptr)
    {
        return;
    }

    m_isDue = false;

    if (anchor.has_value())
    {
        cycle = (*m_rows)[*anchor].event.cycle;
        last  = cycle + (m_isAtNewest ? state.span / kPastNewest : state.span / 2);
        first = (last > state.span) ? last - state.span : 0;
        scale = { cycle, (*m_rows)[*anchor].wallTime, 0.0 };
    }

    if (state.first.has_value())
    {
        first = *state.first;
        last  = first + state.span;
    }

    BuildLanes ((m_rows != nullptr) ? *m_rows : Rows(), anchor.value_or (0), m_before, first, last, lanes);

    if (framed.has_value())
    {
        spans = VideoFrameModes::Build (*m_rows, *framed, m_before);
    }

    if (m_selected.has_value() && VideoFrameModes::IsVideo ((*m_rows)[*m_selected]))
    {
        mark   = (*m_rows)[*m_selected].event.cycleInFrame;
        marked = (*m_rows)[*m_selected].event.cycle;
    }

    m_graph->SetLanes     (std::move (lanes), {}, first, last, false);
    m_graph->SetTimeScale (scale);
    m_graph->SetMarker    (marked);
    m_picture->SetFrame   (std::move (spans), mark);
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::BuildLanes
//
//  From the anchor row, back to the row at or before `first` and forward to
//  `last`. A stretch with no rows, a reset or a power cycle ends the search
//  either way, since the modes past it aren't known.
//
////////////////////////////////////////////////////////////////////////////////

void VideoGraphPart::BuildLanes (const Rows & rows, size_t anchor, uint64_t before, uint64_t first, uint64_t last, std::vector<CommLane> & outLanes)
{
    size_t    from  = anchor;
    size_t    to    = anchor;
    uint64_t  since = 0;
    bool      isOn  = false;



    outLanes.assign (std::size (s_kLanes), CommLane());

    for (size_t lane = 0; lane < outLanes.size(); lane++)
    {
        outLanes[lane].name      = s_kLanes[lane].first;
        outLanes[lane].restLevel = 0;
        outLanes[lane].restNote  = L"off";
    }

    if (anchor >= rows.size() || !VideoFrameModes::IsVideo (rows[anchor]))
    {
        return;
    }

    while (from > 0 && VideoFrameModes::IsVideo (rows[from - 1]) && rows[from].event.cycle > first)
    {
        from--;
    }

    while (to < rows.size() && VideoFrameModes::IsVideo (rows[to]) && rows[to].position < before && rows[to].event.cycle < last)
    {
        to++;
    }

    for (size_t lane = 0; lane < outLanes.size(); lane++)
    {
        uint16_t  bit = s_kLanes[lane].second;

        isOn  = (VideoFrameModes::GetBefore (rows[from].event) & bit) != 0;
        since = (first > 0) ? first - 1 : 0;

        for (size_t i = from; i < to; i++)
        {
            bool  isNowOn = (rows[i].event.length & bit) != 0;

            if (isNowOn == isOn)
            {
                continue;
            }

            if (isOn && rows[i].event.cycle > since)
            {
                outLanes[lane].segments.push_back ({ since, rows[i].event.cycle, 1, L"on" });
            }

            isOn  = isNowOn;
            since = std::max (rows[i].event.cycle, (first > 0) ? first - 1 : 0);
        }

        if (isOn && last > since)
        {
            outLanes[lane].segments.push_back ({ since, last, 1, L"on" });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::OnNavigated
//
////////////////////////////////////////////////////////////////////////////////

void VideoGraphPart::OnNavigated()
{
    Rebuild();
    m_layout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::OnSplitterMoved
//
////////////////////////////////////////////////////////////////////////////////

void VideoGraphPart::OnSplitterMoved (int positionDip)
{
    m_split->OnSplitterMoved (positionDip);
    m_onChanged();
    m_layout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::Zoom
//
////////////////////////////////////////////////////////////////////////////////

bool VideoGraphPart::Zoom (bool isIn)
{
    if (!IsUsable())
    {
        return false;
    }

    m_navigator.ZoomStep (isIn);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::ResetZoom
//
////////////////////////////////////////////////////////////////////////////////

bool VideoGraphPart::ResetZoom()
{
    if (!IsUsable())
    {
        return false;
    }

    m_navigator.Reset();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::TryGetTipAt
//
////////////////////////////////////////////////////////////////////////////////

bool VideoGraphPart::TryGetTipAt (POINT clientPx, DxuiTip & tip) const
{
    if (!IsUsable() || !m_graph->TryGetTipAt (clientPx, tip.text))
    {
        return false;
    }

    if (m_look.GetTheme() != nullptr)
    {
        tip.lineColors = m_graph->GetTipColors (clientPx, *m_look.GetTheme());
    }

    tip.placement = DxuiTip::Placement::FollowPointer;
    tip.isDelayed = true;
    return true;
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





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::RouteEarlyMouse
//
//  The wheel over the graph, and the mouse's back and forward buttons over the
//  pane.
//
////////////////////////////////////////////////////////////////////////////////

bool VideoGraphPart::RouteEarlyMouse (const DxuiMouseEvent & ev, const DebuggerPaneFrame * frame)
{
    bool  isBackOrForward = ev.kind == DxuiMouseEventKind::Up && (ev.button == DxuiMouseButton::Back || ev.button == DxuiMouseButton::Forward);



    if (!IsUsable())
    {
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Wheel && m_navigator.IsOver (ev.positionDip))
    {
        m_navigator.RouteWheel (ev);
        return true;
    }

    if (!isBackOrForward || frame == nullptr || !frame->IsVisible() || !DxuiDockSite::Contains (frame->GetBounds(), ev.positionDip))
    {
        return false;
    }

    (void) ((ev.button == DxuiMouseButton::Back) ? m_navigator.GoBack() : m_navigator.GoForward());
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::RouteMouse
//
////////////////////////////////////////////////////////////////////////////////

bool VideoGraphPart::RouteMouse (const DxuiMouseEvent & ev)
{
    bool  isOver = ev.kind != DxuiMouseEventKind::Leave && m_navigator.IsOver (ev.positionDip);



    if (!IsUsable())
    {
        return false;
    }

    if (m_graph->SetPointer (isOver ? std::optional<int> (ev.positionDip.x) : std::nullopt))
    {
        m_layout.Repaint();
    }

    return m_splitter->OnMouse (ev) || m_navigator.RouteDrag (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::RouteMiddleMouse
//
////////////////////////////////////////////////////////////////////////////////

bool VideoGraphPart::RouteMiddleMouse (const DxuiMouseEvent & ev)
{
    return IsUsable() && m_navigator.RoutePan (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::RouteKey
//
//  Alt+Left and Alt+Right, back and forward through the zooms.
//
////////////////////////////////////////////////////////////////////////////////

bool VideoGraphPart::RouteKey (const DxuiKeyEvent & ev)
{
    if (!IsUsable() || ev.kind != DxuiKeyEventKind::Down || !ev.alt || ev.ctrl || ev.shift)
    {
        return false;
    }

    switch (ev.vk)
    {
    case VK_LEFT:  return m_navigator.GoBack();
    case VK_RIGHT: return m_navigator.GoForward();
    default:       return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::GetOptionsText
//
////////////////////////////////////////////////////////////////////////////////

std::string VideoGraphPart::GetOptionsText() const
{
    return std::format (";graph={};laneHeight={:.2f}", m_isShown ? 1 : 0, m_graph->GetLaneDip());
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart::SetOptionsText
//
////////////////////////////////////////////////////////////////////////////////

void VideoGraphPart::SetOptionsText (const std::string & text)
{
    size_t  lane = text.find (";laneHeight=");



    m_graph->SetLaneDip ((lane != std::string::npos) ? (float) std::atof (text.c_str() + lane + std::size (";laneHeight=") - 1) : (float) CommSignalGraph::kLaneDip);
    Show                (text.find (";graph=0") == std::string::npos);
}
