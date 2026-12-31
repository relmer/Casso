#include "Pch.h"

#include "Ui/Debugger/Panes/LogGraphPart.h"

#include "Core/TextEncoding.h"
#include "Ui/Debugger/Panes/CommGraphSplit.h"
#include "Ui/Debugger/Panes/CommSignalGraph.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/Panes/DebuggerPaneParts.h"
#include "Ui/Debugger/Panes/LogLanes.h"
#include "Ui/Debugger/Panes/LogOverview.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::LogGraphPart
//
////////////////////////////////////////////////////////////////////////////////

LogGraphPart::LogGraphPart (const DebuggerPaneParts & parts, IoLogKind log, std::wstring name) :
    m_window    (parts.window),
    m_layout    (parts.layout),
    m_routing   (parts.routing),
    m_focus     (parts.focus),
    m_look      (parts.look),
    m_kind      (log),
    m_name      (std::move (name)),
    m_navigator ([this] { OnNavigated(); }, [this] { OnRegionChanged(); })
{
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
    Create (list, list, [minListDip] { return minListDip; }, std::move (onChanged));
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::Create
//
////////////////////////////////////////////////////////////////////////////////

void LogGraphPart::Create (DxuiListView * list, IDxuiControl * content, std::function<int()> getMinimumDip, ChangeFn onChanged)
{
    m_list      = list;
    m_onChanged = std::move (onChanged);
    m_overview  = m_window.CreateChild<LogOverview>();
    m_graph     = m_window.CreateChild<CommSignalGraph>();
    m_splitter  = m_window.CreateChild<DxuiSplitter>();
    m_split     = std::make_unique<CommGraphSplit> (m_overview, m_graph, m_splitter, content, std::move (getMinimumDip));

    m_graph->SetLabels      (kLabelDip, m_name);
    m_overview->SetLabelDip (kLabelDip);
    CreateBeside       (m_window, *m_split);

    m_graph->SetTipFn      ([this] (POINT clientPx, DxuiTip & tip) { return TryGetTipAt (clientPx, tip); });
    m_splitter->SetOnMoved ([this] (int positionDip) { OnSplitterMoved (positionDip); });
    m_navigator.SetGraph    (m_graph);
    m_navigator.SetOverview (m_overview);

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
        return { m_overview, m_graph, GetBeside(), m_splitter };
    }

    return { m_overview, m_graph, m_splitter };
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

    return RowKey { (*m_rows)[*row].position, (*m_rows)[*row].event.cycle };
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
        if ((*m_rows)[i - 1].position < m_before && LogLanes::IsEntry ((*m_rows)[i - 1], m_kind))
        {
            return i - 1;
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::FindOldest
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> LogGraphPart::FindOldest() const
{
    size_t  end = (m_rows != nullptr) ? LogLanes::GetEnd (*m_rows, m_before) : 0;
    size_t  row = (m_rows != nullptr) ? LogLanes::FindNextEntry (*m_rows, m_kind, 0, end) : 0;



    return (row < end) ? std::optional<size_t> (row) : std::nullopt;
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
    bool                   isNewRows = false;
    bool                   isMoved   = false;
    bool                   isSameLog = false;



    if (!m_isShown)
    {
        m_rows = nullptr;
        return;
    }

    //  Rows a replay passes are like new ones, built at the graph's pace.
    m_isDue     = m_isDue || m_rows != &rows || before < m_builtBefore;
    isNewRows   = m_rowCount != rows.size() || before != m_builtBefore;
    m_rows      = &rows;
    m_before    = before;
    m_selected  = selected;
    selectedKey = GetKey (selected);
    newestKey   = GetKey (FindNewest());

    isNewRows   = isNewRows || newestKey != m_newestKey || m_shared.IsChanged();
    isMoved     = m_isDue || selectedKey != m_selectedKey;
    isSameLog   = !m_isDue && !isNewRows;

    if (!isMoved && (!isNewRows || !m_pace.IsDue (rows.size())))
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

    m_rowCount    = rows.size();
    m_builtBefore = before;
    m_selectedKey = selectedKey;
    m_newestKey   = newestKey;

    Rebuild (isSameLog);
    m_layout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::Rebuild
//
//  A step from row to row usually has the range the graph was built for, and
//  only the marker and the part beside the graph change then.
//
////////////////////////////////////////////////////////////////////////////////

void LogGraphPart::Rebuild (bool isSameLog)
{
    std::optional<size_t>    oldest = FindOldest();
    std::optional<size_t>    newest = FindNewest();
    std::optional<size_t>    anchor = (m_isAtNewest || !m_selected.has_value()) ? newest : m_selected;
    CommGraphZoom::Extent    extent;
    CommGraphZoom::Range     range;
    int                      height = 0;
    std::vector<CommLane>    lanes;
    std::vector<bool>        shown;
    std::optional<uint64_t>  marked;
    const Rows               none;
    const Rows             & rows   = (m_rows != nullptr) ? *m_rows : none;



    if (m_graph == nullptr)
    {
        return;
    }

    m_pace.Begin();

    m_isDue = false;
    height  = m_graph->GetNaturalHeightDip();

    if (oldest.has_value() && newest.has_value())
    {
        extent = CommGraphZoom::GetExtent (rows[*oldest].event.cycle, rows[*newest].event.cycle);
    }

    range = CommGraphZoom::GetRange (m_navigator.GetZoom().GetState(), extent, anchor.has_value() ? rows[*anchor].event.cycle : 0, m_isAtNewest);

    m_navigator.SetExtent (extent);

    if (!isSameLog || m_builtRange != range)
    {
        AddLanes           (rows, m_before, range.first, range.second, lanes, shown);
        shown.resize       (lanes.size(), true);
        m_shared.AddLanes  (range.first, range.second, lanes);
        HideLanes          (lanes, shown);

        m_graph->SetLanes       (std::move (lanes), std::move (shown), range.first, range.second, false);
        m_graph->SetTimeScale   (LogLanes::GetTimes (rows, m_kind, m_before, range.first, range.second));
        m_overview->SetTimeline ({ extent.first, extent.last }, range, LogLanes::CountParts (rows, m_kind, m_before, extent.first, extent.last, LogOverview::kParts));

        m_builtRange = range;
    }

    if (m_selected.has_value() && LogLanes::IsEntry (rows[*m_selected], m_kind))
    {
        marked = rows[*m_selected].event.cycle;
    }

    m_graph->SetMarker (marked);
    ShowRegion         ();
    ShowBeside         ();
    m_pace.End         ();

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
//  LogGraphPart::HideLanes
//
//  The names of the log's lanes, and the ones the user has hidden taken out of
//  the graph.
//
////////////////////////////////////////////////////////////////////////////////

void LogGraphPart::HideLanes (const std::vector<CommLane> & lanes, std::vector<bool> & shown)
{
    shown.resize (lanes.size(), true);
    m_laneNames.clear();

    for (size_t i = 0; i < lanes.size(); i++)
    {
        if (shown[i])
        {
            m_laneNames.push_back (lanes[i].name);
            shown[i] = IsLaneShown (lanes[i].name);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::ShowLane
//
////////////////////////////////////////////////////////////////////////////////

void LogGraphPart::ShowLane (const std::wstring & name, bool isShown)
{
    if (isShown)
    {
        m_hiddenLanes.erase (name);
    }
    else
    {
        m_hiddenLanes.insert (name);
    }

    OnLanesChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::ShowAllLanes
//
////////////////////////////////////////////////////////////////////////////////

void LogGraphPart::ShowAllLanes()
{
    m_hiddenLanes.clear();
    OnLanesChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::AddLog
//
////////////////////////////////////////////////////////////////////////////////

void LogGraphPart::AddLog (const ILogLaneSource & source, bool isAdded)
{
    m_shared.Add (source, isAdded);
    OnLanesChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::BuildLanes
//
//  Without the lanes that this log's graph doesn't have, such as a chip's that
//  the program never used.
//
////////////////////////////////////////////////////////////////////////////////

void LogGraphPart::BuildLanes (const Rows & rows, uint64_t before, uint64_t first, uint64_t last, std::vector<CommLane> & outLanes)
{
    std::vector<CommLane>  lanes;
    std::vector<bool>      shown;



    AddLanes     (rows, before, first, last, lanes, shown);
    shown.resize (lanes.size(), true);

    for (size_t i = 0; i < lanes.size(); i++)
    {
        if (shown[i])
        {
            outLanes.push_back (std::move (lanes[i]));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::OnLanesChanged
//
////////////////////////////////////////////////////////////////////////////////

void LogGraphPart::OnLanesChanged()
{
    Refresh();
    m_onChanged();
    m_layout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::AddMenuItems
//
////////////////////////////////////////////////////////////////////////////////

void LogGraphPart::AddMenuItems (POINT clientPx, PaneMenuItems & items)
{
    std::optional<size_t>  lane = IsUsable() ? m_graph->GetLaneAt (clientPx) : std::nullopt;
    std::wstring           name;



    if (!lane.has_value())
    {
        return;
    }

    name = m_graph->GetLaneName (*lane);
    items.emplace_back (L"Hide " + name, [this, name] { ShowLane (name, false); });

    if (HasHiddenLanes())
    {
        items.emplace_back (L"Show all lanes", [this] { ShowAllLanes(); });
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



    m_graph->SetRegion    (region);
    m_overview->SetRegion (region);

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
    if (HasRegionLanes())
    {
        Rebuild();
    }
    else
    {
        ShowRegion();
    }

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

    if (ev.kind == DxuiMouseEventKind::Wheel && m_navigator.IsOverAny (ev.positionDip))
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

    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left && m_overview->IsOver (ev.positionDip))
    {
        m_focus.FocusControl (m_overview);
    }

    if (m_overview->OnMouse (ev))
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
    std::set<std::string>  hidden;



    for (const std::wstring & name : m_hiddenLanes)
    {
        hidden.insert (TextEncoding::WideToNarrow (name));
    }

    return std::format (";graph={};laneHeight={:.2f}{}{}", m_isShown ? 1 : 0, m_graph->GetLaneDip(), SharedLogLanes::FormatNames (SharedLogLanes::kHiddenKey, hidden), m_shared.GetOptionsText());
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogGraphPart::SetOptionsText
//
////////////////////////////////////////////////////////////////////////////////

void LogGraphPart::SetOptionsText (const std::string & text)
{
    size_t  lane = text.find (";laneHeight=");



    m_hiddenLanes.clear();
    m_shared.SetOptionsText (text);

    for (const std::string & name : SharedLogLanes::ParseNames (SharedLogLanes::kHiddenKey, text))
    {
        m_hiddenLanes.insert (TextEncoding::NarrowToWide (name));
    }

    m_graph->SetLaneDip ((lane != std::string::npos) ? (float) std::atof (text.c_str() + lane + std::size (";laneHeight=") - 1) : (float) CommSignalGraph::kLaneDip);
    Show                (text.find (";graph=0") == std::string::npos);
    Refresh();
}
