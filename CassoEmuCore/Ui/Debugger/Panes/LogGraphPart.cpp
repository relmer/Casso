#include "Pch.h"

#include "Ui/Debugger/Panes/LogGraphPart.h"

#include "Ui/Debugger/Panes/CommGraphSplit.h"
#include "Ui/Debugger/Panes/CommSignalGraph.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/Panes/DebuggerPaneParts.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::LogGraphPart
//
////////////////////////////////////////////////////////////////////////////////

LogGraphPart::LogGraphPart (const DebuggerPaneParts & parts, std::wstring name, uint64_t span) :
    m_window    (parts.window),
    m_layout    (parts.layout),
    m_routing   (parts.routing),
    m_focus     (parts.focus),
    m_look      (parts.look),
    m_name      (std::move (name)),
    m_navigator ([this] { OnNavigated(); }, [this] { OnRegionChanged(); })
{
    m_navigator.SetDefaultSpan (span);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::~LogGraphPart
//
////////////////////////////////////////////////////////////////////////////////

LogGraphPart::~LogGraphPart() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::Create
//
////////////////////////////////////////////////////////////////////////////////

void LogGraphPart::Create (DxuiListView * list, int minListDip, ChangeFn onChanged)
{
    m_list      = list;
    m_onChanged = std::move (onChanged);
    m_graph     = m_window.CreateChild<CommSignalGraph>();
    m_splitter  = m_window.CreateChild<DxuiSplitter>();
    m_split     = std::make_unique<CommGraphSplit> (m_graph, m_splitter, m_list, [minListDip] { return minListDip; });

    m_graph->SetLabels (kLabelDip, m_name);
    CreateBeside       (m_window, *m_split);

    m_graph->SetTipFn      ([this] (POINT clientPx, DxuiTip & tip) { return TryGetTipAt (clientPx, tip); });
    m_splitter->SetOnMoved ([this] (int positionDip) { OnSplitterMoved (positionDip); });
    m_navigator.SetGraph   (m_graph);

    //  The graph follows the selected row, so it stays drawn while the
    //  splitter has the keyboard.
    m_list->SetAlwaysShowSelection (true);

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart access
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * LogGraphPart::GetContent() const { return m_split.get(); }
int            LogGraphPart::GetMinimumDip() const { return m_split->GetMinimumDip(); }





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::GetControls
//
//  The parts over the list.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> LogGraphPart::GetControls() const
{
    if (GetBeside() != nullptr)
    {
        return { m_graph, GetBeside(), m_splitter };
    }

    return { m_graph, m_splitter };
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::Show
//
////////////////////////////////////////////////////////////////////////////////

void LogGraphPart::Show (bool isShown)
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
//  LogGraphPart::IsUsable
//
////////////////////////////////////////////////////////////////////////////////

bool LogGraphPart::IsUsable() const
{
    return m_graph != nullptr && m_isShown && m_graph->IsVisible() && m_routing.IsRoutable (m_graph);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::GetKey
//
////////////////////////////////////////////////////////////////////////////////

std::optional<LogGraphPart::RowKey> LogGraphPart::GetKey (std::optional<size_t> row) const
{
    if (!row.has_value() || m_rows == nullptr || *row >= m_rows->size())
    {
        return std::nullopt;
    }

    return RowKey { (*m_rows)[*row].position, (*m_rows)[*row].cycle };
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::FindNewest
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> LogGraphPart::FindNewest() const
{
    for (size_t i = (m_rows != nullptr) ? m_rows->size() : 0; i > 0; i--)
    {
        if ((*m_rows)[i - 1].position < m_before && IsGraphRow ((*m_rows)[i - 1]))
        {
            return i - 1;
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::Update
//
////////////////////////////////////////////////////////////////////////////////

void LogGraphPart::Update (const Rows & rows, std::optional<size_t> selected, uint64_t before, bool isAtBottom)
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
        m_navigator.FollowRow (selectedKey.has_value() ? std::optional<uint64_t> (selectedKey->second) : std::nullopt);
    }
    else if (newestKey != m_newestKey && isAtBottom && !isPast && m_navigator.IsFollowingRows())
    {
        m_isAtNewest = true;
        m_navigator.FollowRow (std::nullopt);
    }

    if (!newestKey.has_value())
    {
        m_navigator.DropRegion();
    }

    m_selectedKey = selectedKey;
    m_newestKey   = newestKey;

    Rebuild();
    m_layout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::Rebuild
//
////////////////////////////////////////////////////////////////////////////////

void LogGraphPart::Rebuild()
{
    constexpr uint64_t       kPastNewest = 20;    // of the span, the part after the newest row
    CommGraphZoom::State     state       = m_navigator.GetZoom().GetState();
    std::optional<size_t>    newest      = FindNewest();
    std::optional<size_t>    anchor      = (m_isAtNewest || !m_selected.has_value()) ? newest : m_selected;
    uint64_t                 first       = 0;
    uint64_t                 last        = state.span;
    uint64_t                 cycle       = 0;
    int                      height      = 0;
    CommTimeScale            scale;
    std::vector<CommLane>    lanes;
    std::vector<bool>        shown;
    std::optional<uint64_t>  marked;



    if (m_graph == nullptr)
    {
        return;
    }

    m_isDue = false;
    height  = m_graph->GetNaturalHeightDip();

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

    AddLanes ((m_rows != nullptr) ? *m_rows : Rows(), anchor.value_or (0), m_before, first, last, lanes, shown);

    if (m_selected.has_value() && IsGraphRow ((*m_rows)[*m_selected]))
    {
        marked = (*m_rows)[*m_selected].event.cycle;
    }

    m_graph->SetLanes       (std::move (lanes), std::move (shown), first, last, false);
    m_graph->SetTimeScale   (scale);
    m_graph->SetMarker      (marked);
    ShowRegion              ();
    ShowBeside              ();

    //  With no rows yet, the window is being created.
    if (m_rows != nullptr && m_graph->GetNaturalHeightDip() != height)
    {
        m_onChanged();
        m_layout.RelayoutDock();
        m_layout.Repaint();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::ShowBeside
//
////////////////////////////////////////////////////////////////////////////////

void LogGraphPart::ShowBeside()
{
    std::optional<int>       x     = m_graph->GetPointer();
    std::optional<uint64_t>  cycle = x.has_value() ? std::optional<uint64_t> (m_graph->GetCycleAtX (*x)) : m_graph->GetCursor();



    if (m_rows != nullptr && cycle.has_value())
    {
        PointBeside (*m_rows, *cycle, m_before);
        return;
    }

    UpdateBeside (m_rows, m_selected, FindNewest(), m_before);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::OnNavigated
//
////////////////////////////////////////////////////////////////////////////////

void LogGraphPart::OnNavigated()
{
    Rebuild();
    m_layout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::ShowRegion
//
//  While the graph is off, no rows are marked.
//
////////////////////////////////////////////////////////////////////////////////

void LogGraphPart::ShowRegion()
{
    std::optional<ILogCycles::Range>  region = m_isShown ? m_navigator.GetRegion() : std::nullopt;



    m_graph->SetRegion (region);

    if (m_log != nullptr && m_look.GetTheme() != nullptr)
    {
        m_log->SetMarkedCycles (region, CommSignalGraph::GetRowMarkArgb (*m_look.GetTheme()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::OnRegionChanged
//
////////////////////////////////////////////////////////////////////////////////

void LogGraphPart::OnRegionChanged()
{
    ShowRegion();

    if (m_log != nullptr && m_navigator.GetRegion().has_value())
    {
        m_log->ShowCycles (*m_navigator.GetRegion());
    }

    m_layout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::OnSplitterMoved
//
////////////////////////////////////////////////////////////////////////////////

void LogGraphPart::OnSplitterMoved (int positionDip)
{
    m_split->OnSplitterMoved (positionDip);
    m_onChanged();
    m_layout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::Zoom
//
////////////////////////////////////////////////////////////////////////////////

bool LogGraphPart::Zoom (bool isIn)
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
//  LogGraphPart::ResetZoom
//
////////////////////////////////////////////////////////////////////////////////

bool LogGraphPart::ResetZoom()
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
//  LogGraphPart::TryGetTipAt
//
////////////////////////////////////////////////////////////////////////////////

bool LogGraphPart::TryGetTipAt (POINT clientPx, DxuiTip & tip) const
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
//  LogGraphPart::RouteEarlyMouse
//
//  The wheel over the graph, and the mouse's back and forward buttons over the
//  pane.
//
////////////////////////////////////////////////////////////////////////////////

bool LogGraphPart::RouteEarlyMouse (const DxuiMouseEvent & ev, const DebuggerPaneFrame * frame)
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
//  LogGraphPart::RouteMouse
//
////////////////////////////////////////////////////////////////////////////////

bool LogGraphPart::RouteMouse (const DxuiMouseEvent & ev)
{
    bool  isOver = ev.kind != DxuiMouseEventKind::Leave && m_navigator.IsOver (ev.positionDip);



    if (!IsUsable())
    {
        return false;
    }

    if (m_graph->SetPointer (isOver ? std::optional<int> (ev.positionDip.x) : std::nullopt))
    {
        ShowBeside();
        m_layout.Repaint();
    }

    if (m_splitter->OnMouse (ev))
    {
        return true;
    }

    if (isOver && ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left)
    {
        m_focus.FocusControl (m_graph);
    }

    return m_navigator.RouteDrag (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::RouteMiddleMouse
//
////////////////////////////////////////////////////////////////////////////////

bool LogGraphPart::RouteMiddleMouse (const DxuiMouseEvent & ev)
{
    return IsUsable() && m_navigator.RoutePan (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::RouteKey
//
////////////////////////////////////////////////////////////////////////////////

bool LogGraphPart::RouteKey (const DxuiKeyEvent & ev, const IDxuiControl * focused)
{
    return IsUsable() && m_navigator.RouteKey (ev, focused == m_graph, focused == m_list);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::GetOptionsText
//
////////////////////////////////////////////////////////////////////////////////

std::string LogGraphPart::GetOptionsText() const
{
    return std::format (";graph={};laneHeight={:.2f}", m_isShown ? 1 : 0, m_graph->GetLaneDip());
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::SetOptionsText
//
////////////////////////////////////////////////////////////////////////////////

void LogGraphPart::SetOptionsText (const std::string & text)
{
    size_t  lane = text.find (";laneHeight=");



    m_graph->SetLaneDip ((lane != std::string::npos) ? (float) std::atof (text.c_str() + lane + std::size (";laneHeight=") - 1) : (float) CommSignalGraph::kLaneDip);
    Show                (text.find (";graph=0") == std::string::npos);
}
