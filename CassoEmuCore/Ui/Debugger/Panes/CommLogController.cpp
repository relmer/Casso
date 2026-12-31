#include "Pch.h"

#include "Ui/Debugger/Panes/CommLogController.h"

#include "Core/UnicodeSymbols.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/Panes/CommDataSplit.h"
#include "Ui/Debugger/Panes/CommGraph.h"
#include "Ui/Debugger/Panes/CommGraphSplit.h"
#include "Ui/Debugger/Panes/CommHexContent.h"
#include "Ui/Debugger/Panes/CommLogPane.h"
#include "Ui/Debugger/Panes/CommSignalGraph.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/Panes/LogLanes.h"
#include "Ui/Debugger/Panes/LogOverview.h"





static constexpr int  s_kCommZoomIn  = 20;
static constexpr int  s_kCommZoomOut = 21;
static constexpr int  s_kCommHex     = 22;
static constexpr int  s_kCommWhole   = 23;
static constexpr int  s_kCommModem   = 24;
static constexpr int  s_kCommLane    = 30;     // plus the lane





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::CommLogController
//
////////////////////////////////////////////////////////////////////////////////

CommLogController::CommLogController (const DebuggerPaneParts & parts, DebugLogKind kind) :
    EventLogController (parts,
                        (kind == DebugLogKind::Network) ? DebuggerLayout::kNetworkLog : DebuggerLayout::kSerialLog,
                        (kind == DebugLogKind::Network) ? L"Network log" : L"Serial log",
                        kind),
    m_paneWindow (parts.window),
    m_paneLayout (parts.layout),
    m_paneBars (parts.bars),
    m_paneRouting (parts.routing),
    m_paneFocus (parts.focus),
    m_paneTips (parts.tips),
    m_panePlaces (parts.places),
    m_navigator ([this] { OnNavigated(); }, [this] { OnRegionChanged(); })
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::~CommLogController
//
////////////////////////////////////////////////////////////////////////////////

CommLogController::~CommLogController() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::CreateControls
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::CreateControls()
{
    CreateListAndBar();

    m_overview = m_paneWindow.CreateChild<LogOverview>();
    m_graph    = m_paneWindow.CreateChild<CommSignalGraph>();
    m_graph->SetTipFn ([this] (POINT clientPx, DxuiTip & tip) { return TryGetTipAt (clientPx, tip); });

    if (IsNetwork())
    {
        m_graph->SetLabels (CommSignalGraph::kSocketLabelDip, L"");
    }

    m_overview->SetLabelDip (IsNetwork() ? CommSignalGraph::kSocketLabelDip : CommSignalGraph::kLabelDip);

    m_model = std::make_unique<CommLogPane> (m_list, [this] (const DebugLogRequest & request)
    {
        if (GetWindowHost() != nullptr)
        {
            GetWindowHost()->SendDebuggerEventLogRequest (m_kind, request);
        }
    }, IsNetwork());

    if (IsNetwork())
    {
        ConfigureGroups (*m_model);
    }

    m_graphSplitter = m_paneWindow.CreateChild<DxuiSplitter>();
    m_splitter   = m_paneWindow.CreateChild<DxuiSplitter>();
    m_hex        = m_paneWindow.CreateChild<DxuiHexView>();
    m_split      = std::make_unique<CommDataSplit> (m_list, m_splitter, m_hex, kMinListDip);
    m_graphSplit = std::make_unique<CommGraphSplit> (m_overview, m_graph, m_graphSplitter, m_split.get(), [this] { return m_split->GetMinimumDip(); });
    m_hexContent = std::make_unique<CommHexContent> (*m_hex, *m_model, m_look);

    m_model->SetModemColorFn ([this] { return m_hexContent->GetModemColor(); });

    m_hex->SetTipFn ([this] (POINT clientPx, DxuiTip & tip) { return TryGetByteTipAt (clientPx, tip); });

    m_navigator.SetGraph          (m_graph);
    m_navigator.SetOverview       (m_overview);
    m_graphSplitter->SetOnMoved   ([this] (int positionDip) { OnGraphSplitterMoved (positionDip); });
    m_splitter->SetOnMoved        ([this] (int positionDip) { OnSplitterMoved (positionDip); });
    m_hexContent->SetOnByteChosen ([this] (size_t row)      { OnByteChosen (row); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::Configure
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::Configure()
{
    m_model->Configure();

    //  The graph and the hex view follow the selected row, so it stays drawn
    //  while either of them has the keyboard.
    m_list->SetAlwaysShowSelection (true);

    m_hexContent->Configure (m_paneRouting.GetOwnerHwnd());
    ConfigureColumnFilters();
    (void) LoadOptions();

    ConfigureBar();
    SetBarEntries();
    UpdateGraph();
    UpdateHex (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::AddToDock
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::AddToDock (DxuiDockSite & dock)
{
    m_frame = std::make_unique<DebuggerPaneFrame> (m_title);
    UpdateMinimum();
    m_frame->AddPart (m_bar.GetSlot(), PaneBarSlot::GetHeightPx);
    m_frame->AddPart (m_graphSplit.get());

    dock.AddPane (m_id, m_title, m_frame.get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::GetControls
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> CommLogController::GetControls() const
{
    return { m_bar.GetSlot(), m_overview, m_graph, m_graphSplitter, m_list, m_splitter, m_hex, m_bar.GetBar() };
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::SetBarEntries
//
//  A toggle for each lane, Zoom in and Zoom out as glyphs, and the hex
//  view's toggles.
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::SetBarEntries()
{
    std::vector<DxuiToolbar::Entry>  entries;
    std::shared_ptr<DxuiCommand>     command;
    size_t                           count   = IsNetwork() ? CommGraph::kSocketCount : CommGraph::kSerialLaneCount;
    std::wstring                     label;



    m_commands.clear();

    for (size_t lane = 0; lane < count; lane++)
    {
        label = IsNetwork() ? std::format (L"Socket {}", lane) : std::wstring (CommGraph::GetSerialLaneName (lane));

        command            = AddEntry (entries, s_kCommLane + (int) lane, label.c_str(), (L"Show " + label + L" in the graph").c_str(), DxuiToolbar::Kind::Toggle, 0);
        command->isChecked = [this, lane] { return m_model->IsLaneShown (lane); };
        command->dispatch  = [this, lane] { ShowLane (lane, !m_model->IsLaneShown (lane)); };
    }

    command           = AddEntry (entries, s_kCommZoomIn, L"Zoom in", L"Show half as much time", DxuiToolbar::Kind::Command, 1);
    command->glyph    = s_kpszMdl2ZoomIn;
    command->dispatch = [this] { Zoom (true); };
    entries.back().iconOnly = true;

    command           = AddEntry (entries, s_kCommZoomOut, L"Zoom out", L"Show twice as much time", DxuiToolbar::Kind::Command, 1);
    command->glyph    = s_kpszMdl2ZoomOut;
    command->dispatch = [this] { Zoom (false); };
    entries.back().iconOnly = true;

    AddRegionEntries (entries, kZoomToRegion, m_navigator);
    AddLaneEntry     (entries, L"Add the other logs' lanes to the graph");
    AddHexEntries    (entries);

    if (IsNetwork())
    {
        AddGroupEntry (entries);
    }

    entries.push_back (m_paneBars.GetFindEntry (m_id));

    m_bar.GetBar()->SetEntries (std::move (entries));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::GetSpan
//
////////////////////////////////////////////////////////////////////////////////

uint64_t CommLogController::GetSpan() const
{
    return m_graph->GetLast() - m_graph->GetFirst();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::Zoom
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::Zoom (bool isIn)
{
    m_navigator.ZoomStep (isIn);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::OnNavigated
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::OnNavigated()
{
    m_isGraphDue = true;

    UpdateGraph();
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::ShowRegion
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::ShowRegion()
{
    m_graph->SetRegion    (m_navigator.GetRegion());
    m_overview->SetRegion (m_navigator.GetRegion());

    if (m_look.GetTheme() != nullptr)
    {
        m_model->SetMarkedCycles (m_navigator.GetRegion(), CommSignalGraph::GetRowMarkArgb (*m_look.GetTheme()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::OnRegionChanged
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::OnRegionChanged()
{
    ShowRegion();

    if (m_navigator.GetRegion().has_value())
    {
        m_model->ShowCycles (*m_navigator.GetRegion());
    }

    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::ZoomContent
//
//  Ctrl+wheel over the pane outside its graph, or Ctrl+Plus and Ctrl+Minus while it
//  has the focus, zooms the graph as Zoom in and Zoom out do, a step for
//  each event whatever its notches.
//
////////////////////////////////////////////////////////////////////////////////

bool CommLogController::ZoomContent (float notches, std::optional<POINT> clientPx)
{
    (void) clientPx;

    if (m_graph == nullptr || !m_paneRouting.IsRoutable (m_graph) || !m_graph->IsVisible())
    {
        return false;
    }

    Zoom (notches > 0.0f);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::ResetContentZoom
//
////////////////////////////////////////////////////////////////////////////////

bool CommLogController::ResetContentZoom()
{
    if (m_graph == nullptr || !m_paneRouting.IsRoutable (m_graph) || !m_graph->IsVisible())
    {
        return false;
    }

    m_navigator.Reset();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::ShowLane
//
//  The graph's height follows the lanes shown, so the pane is laid out again.
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::ShowLane (size_t lane, bool isShown)
{
    m_model->SetLaneShown (lane, isShown);
    OnLanesChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::OnLanesChanged
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::OnLanesChanged()
{
    m_isGraphDue = true;

    UpdateGraph();
    UpdateMinimum();
    SaveOptions();
    m_paneLayout.RelayoutDock();
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::ShowMenuLane
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::ShowMenuLane (const std::wstring & name, bool isShown)
{
    if (isShown)
    {
        m_hiddenAdded.erase (name);
    }
    else
    {
        m_hiddenAdded.insert (name);
    }

    OnLanesChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::HasHiddenLanes
//
////////////////////////////////////////////////////////////////////////////////

bool CommLogController::HasHiddenLanes() const
{
    size_t  count = IsNetwork() ? CommGraph::kSocketCount : CommGraph::kSerialLaneCount;
    bool    isAny = !m_hiddenAdded.empty();



    for (size_t lane = 0; lane < count; lane++)
    {
        isAny = isAny || !m_model->IsLaneShown (lane);
    }

    return isAny;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::ShowAllLanes
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::ShowAllLanes()
{
    size_t  count = IsNetwork() ? CommGraph::kSocketCount : CommGraph::kSerialLaneCount;



    m_hiddenAdded.clear();

    for (size_t lane = 0; lane < count; lane++)
    {
        m_model->SetLaneShown (lane, true);
    }

    OnLanesChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::AddLog
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::AddLog (const ILogLaneSource & source, bool isAdded)
{
    m_shared->Add (source, isAdded);
    OnLanesChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::AddSharedLanes
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::AddSharedLanes (const CommGraphZoom::Range & range, std::vector<CommLane> & lanes, std::vector<bool> & shown)
{
    shown.resize (lanes.size(), true);
    m_addedNames.clear();
    m_shared->AddLanes (range.first, range.second, lanes);

    for (size_t lane = shown.size(); lane < lanes.size(); lane++)
    {
        m_addedNames.push_back (lanes[lane].name);
        shown.push_back        (IsMenuLaneShown (lanes[lane].name));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::BuildLanes
//
//  The serial log's are of the newest row's port, as its graph is while it
//  follows new rows.
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::BuildLanes (uint64_t first, uint64_t last, std::vector<CommLane> & outLanes)
{
    const std::vector<IoLogRow>  & all   = m_model->GetRows().GetRows();
    size_t                         shown = all.size();
    Byte                           port  = 0;
    std::vector<IoLogRow>          before;



    while (shown > 0 && all[shown - 1].position >= m_model->GetShownBefore())
    {
        shown--;
    }

    for (size_t i = shown; i > 0; i--)
    {
        if (all[i - 1].kind == DebugLogRowKind::Event)
        {
            port = all[i - 1].event.chip;
            break;
        }
    }

    if (shown < all.size())
    {
        before.assign (all.begin(), all.begin() + (ptrdiff_t) shown);
    }

    if (IsNetwork())
    {
        CommGraph::BuildNetwork ((shown < all.size()) ? before : all, first, last, outLanes);
    }
    else
    {
        CommGraph::BuildSerial ((shown < all.size()) ? before : all, port, first, last, outLanes);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::ApplyLogDeltas
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::ApplyLogDeltas (const DebugLogDeltas & deltas, bool isWindowVisible)
{
    for (const IoLogDelta & delta : deltas.GetIo (m_kind))
    {
        m_model->Apply (delta);
    }

    m_model->SetShown       (UpdateUse (isWindowVisible, m_panePlaces.IsPaneOpen (m_id)));
    m_model->SetShownBefore (m_shownBefore);
    m_model->Refresh();
    m_model->FollowScroll();

    UpdateGraph();
    SetLaneMenu();
    UpdateHex (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::GetSelectedIndex
//
//  The keyboard's row in the list, as an index of the log's rows.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> CommLogController::GetSelectedIndex() const
{
    const std::vector<int>  & view     = m_model->GetView();
    int                       selected = m_list->GetSelectedRow();



    if (selected < 0 || (size_t) selected >= view.size() || view[(size_t) selected] < 0)
    {
        return std::nullopt;
    }

    return (size_t) view[(size_t) selected];
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::GetSelectedRows
//
////////////////////////////////////////////////////////////////////////////////

std::vector<size_t> CommLogController::GetSelectedRows() const
{
    const std::vector<int>  & view = m_model->GetView();
    std::vector<size_t>       rows;



    for (int row : m_list->GetSelectedRows())
    {
        bool  isListed = row >= 0 && (size_t) row < view.size() && view[(size_t) row] >= 0;

        //  An open group and its first entry are the same row of the log.
        if (isListed && (rows.empty() || rows.back() != (size_t) view[(size_t) row]))
        {
            rows.push_back ((size_t) view[(size_t) row]);
        }
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::GetRowKey
//
////////////////////////////////////////////////////////////////////////////////

std::optional<CommLogController::RowKey> CommLogController::GetRowKey (std::optional<size_t> row) const
{
    const std::vector<IoLogRow>  & rows = m_model->GetRows().GetRows();



    if (!row.has_value() || *row >= rows.size())
    {
        return std::nullopt;
    }

    return RowKey { rows[*row].position, rows[*row].event.cycle };
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::FollowRows
//
//  A row selected in the list has the graph, unless the row is on a zoomed graph
//  already. New rows take the graph back while the list is at its newest row,
//  unless there is a region or a zoom has the graph at cycles from before the
//  newest row.
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::FollowRows (const std::optional<RowKey> & selected, const std::optional<RowKey> & newest)
{
    CommGraphZoom::State  state     = m_navigator.GetZoom().GetState();
    bool                  isPast    = state.first.has_value() && m_graphedNewest.has_value() &&
                                      (m_graphedNewest->cycle < *state.first || m_graphedNewest->cycle >= *state.first + state.span);
    bool                  isNewRows = newest != m_graphedNewest;



    if (selected != m_graphedSelected)
    {
        m_isAtNewest = !selected.has_value();
        m_markedCycle.reset();
        m_navigator.FollowRow (selected.has_value() ? std::optional<uint64_t> (selected->cycle) : std::nullopt);
    }
    else if (isNewRows && m_list->IsAtBottom() && !isPast && m_navigator.IsFollowingRows())
    {
        m_isAtNewest = true;
        m_markedCycle.reset();
        m_navigator.FollowRow (std::nullopt);
    }

    if (!newest.has_value())
    {
        m_navigator.DropRegion();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::UpdateGraph
//
//  Built again only when the rows, the keyboard's row or the rows before the
//  position the machine was taken back to changed, or the span or the lanes
//  did, since the build reads every row. Behind live it reads only the rows before the
//  position, the ones the list has.
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::UpdateGraph()
{
    const std::vector<IoLogRow>  & all      = m_model->GetRows().GetRows();
    std::optional<size_t>          selected = GetSelectedIndex();
    std::optional<size_t>          newest;
    std::optional<size_t>          anchor;
    std::optional<uint64_t>        marked   = m_markedCycle;
    std::vector<IoLogRow>          earlier;
    uint64_t                       before   = m_model->GetShownBefore();
    std::vector<CommLane>          lanes;
    CommGraphZoom::Extent          extent;
    CommGraphZoom::Range           range;
    IoLogKind                      log      = IsNetwork() ? IoLogKind::Network : IoLogKind::Serial;
    size_t                         oldest   = 0;
    uint64_t                       cycle    = 0;
    Byte                           port     = 0;
    size_t                         shown    = all.size();
    std::vector<bool>              areShown = m_model->GetLanesShown();
    size_t                         added    = m_addedNames.size();



    while (shown > 0 && all[shown - 1].position >= before)
    {
        shown--;
    }

    for (size_t i = shown; !newest.has_value() && i > 0; i--)
    {
        newest = (all[i - 1].kind == DebugLogRowKind::Event) ? std::optional<size_t> (i - 1) : std::nullopt;
    }

    if (!m_isGraphDue && GetRowKey (selected) == m_graphedSelected && GetRowKey (newest) == m_graphedNewest &&
        all.size() == m_graphedCount && before == m_graphedBefore && !m_shared->IsChanged())
    {
        return;
    }

    if (!m_isGraphDue && GetRowKey (selected) == m_graphedSelected && before >= m_graphedBefore && !m_pace.IsDue (all.size()))
    {
        return;
    }

    m_pace.Begin();

    FollowRows (GetRowKey (selected), GetRowKey (newest));

    m_isGraphDue      = false;
    m_graphedSelected = GetRowKey (selected);
    m_graphedNewest   = GetRowKey (newest);
    m_graphedCount    = all.size();
    m_graphedBefore   = before;

    if (shown < all.size())
    {
        earlier.assign (all.begin(), all.begin() + (ptrdiff_t) shown);
    }

    const std::vector<IoLogRow>  & rows = (shown < all.size()) ? earlier : all;

    anchor = (m_isAtNewest || !selected.has_value()) ? newest : selected;
    oldest = LogLanes::FindNextEntry (rows, log, 0, rows.size());

    if (anchor.has_value())
    {
        port  = all[*anchor].event.chip;
        cycle = m_isAtNewest ? all[*anchor].event.cycle : m_markedCycle.value_or (all[*anchor].event.cycle);
    }

    if (newest.has_value() && oldest < rows.size())
    {
        extent = CommGraphZoom::GetExtent (rows[oldest].event.cycle, rows[*newest].event.cycle);
    }

    range = CommGraphZoom::GetRange (m_navigator.GetZoom().GetState(), extent, cycle, m_isAtNewest);
    m_navigator.SetExtent (extent);

    //  The selected row can be anywhere on a zoomed graph.
    if (!marked.has_value() && !m_isAtNewest && selected.has_value())
    {
        marked = all[*selected].event.cycle;
    }

    if (IsNetwork())
    {
        CommGraph::BuildNetwork (rows, range.first, range.second, lanes);
    }
    else
    {
        CommGraph::BuildSerial (rows, port, range.first, range.second, lanes);
    }

    AddSharedLanes (range, lanes, areShown);

    m_graph->SetLanes       (std::move (lanes), std::move (areShown), range.first, range.second, IsNetwork());
    m_graph->SetTimeScale   (CommGraph::FindTimeScale (rows, IsNetwork(), port, range.first, range.second));
    m_graph->SetMarker      (marked);
    m_overview->SetTimeline ({ extent.first, extent.last }, range, LogLanes::CountParts (rows, log, UINT64_MAX, extent.first, extent.last, LogOverview::kParts));
    m_pace.End              ();

    ShowRegion();

    if (added != m_addedNames.size())
    {
        UpdateMinimum();
        m_paneLayout.RelayoutDock();
    }

    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::UpdateHex
//
//  The selected rows' bytes, or with no selection those of the newest row the
//  filters let through.
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::UpdateHex (bool isByteChoice)
{
    const std::vector<IoLogRow>  & rows        = m_model->GetRows().GetRows();
    std::vector<size_t>            chosen;
    bool                           isSelection = false;



    if (!m_split->IsHexShown())
    {
        return;
    }

    chosen      = GetSelectedRows();
    isSelection = !chosen.empty();

    for (size_t i = rows.size(); chosen.empty() && i > 0; i--)
    {
        if (rows[i - 1].position < m_model->GetShownBefore() && CommHexSource::HasBytes (rows[i - 1]) && m_model->IsLetThrough (m_model->GetListedRow (i - 1)))
        {
            chosen.push_back (m_model->GetListedRow (i - 1));
        }
    }

    //  This is called while a frame is drawn, so the view would have the rows of
    //  the frame before until something else is drawn.
    if (m_hexContent->Update (chosen, isSelection, isByteChoice))
    {
        m_paneLayout.Repaint();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::OnByteChosen
//
//  The byte's row is selected in the list and its cycle marked on the graph.
//  With several rows selected the list's selection stays, since the hex view
//  has those rows' bytes.
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::OnByteChosen (size_t row)
{
    const std::vector<IoLogRow>  & rows  = m_model->GetRows().GetRows();
    int                            found = m_model->FindViewRow (m_model->GetListedRow (row));



    if (row >= rows.size())
    {
        return;
    }

    if (found >= 0 && (m_hexContent->IsWhole() || m_list->GetSelectedRows().size() <= 1))
    {
        m_list->SetSelectedRow (found);
    }

    //  The mark's cycle is on the graph, at its middle when the graph has to
    //  move for it.
    m_graphedSelected = GetRowKey (GetSelectedIndex());
    m_markedCycle     = rows[row].event.cycle;
    m_isAtNewest      = !m_graphedSelected.has_value();
    m_isGraphDue      = true;

    m_navigator.ShowCycle (*m_markedCycle);

    UpdateGraph();
    UpdateHex (true);
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::TryGetTipAt
//
//  The graph's lanes at the pointer, a line each, following the pointer.
//
////////////////////////////////////////////////////////////////////////////////

bool CommLogController::TryGetTipAt (POINT clientPx, DxuiTip & tip)
{
    if (m_graph == nullptr || !m_paneRouting.IsRoutable (m_graph) || !m_graph->TryGetTipAt (clientPx, tip.text))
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
//  CommLogController::TryGetByteTipAt
//
//  The time and cycle of a byte of the hex view.
//
////////////////////////////////////////////////////////////////////////////////

bool CommLogController::TryGetByteTipAt (POINT clientPx, DxuiTip & tip)
{
    if (!m_hex->IsVisible() || !m_paneRouting.IsRoutable (m_hex) || !m_hex->TryGetByteTipAt (clientPx, tip.anchor, tip.text))
    {
        return false;
    }

    tip.placement   = DxuiTip::Placement::FollowPointer;
    tip.isDelayed   = true;
    tip.isMonospace = true;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::RouteEarlyMouse
//
////////////////////////////////////////////////////////////////////////////////

bool CommLogController::RouteEarlyMouse (const DxuiMouseEvent & ev)
{
    bool  isBackOrForward = ev.kind == DxuiMouseEventKind::Up && (ev.button == DxuiMouseButton::Back || ev.button == DxuiMouseButton::Forward);
    bool  isRoutable      = m_graph != nullptr && m_paneRouting.IsRoutable (m_graph);



    if (isRoutable && ev.kind == DxuiMouseEventKind::Wheel && m_navigator.IsOverAny (ev.positionDip))
    {
        m_navigator.RouteWheel (ev);
        return true;
    }

    if (!isRoutable || !isBackOrForward || m_frame == nullptr || !m_frame->IsVisible() || !DxuiDockSite::Contains (m_frame->GetBounds(), ev.positionDip))
    {
        return false;
    }

    (void) ((ev.button == DxuiMouseButton::Back) ? m_navigator.GoBack() : m_navigator.GoForward());
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::RouteContentMouse
//
//  This is called for every mouse event in the window, so the line at the
//  pointer is cleared once the pointer is off the lanes. A move is not
//  consumed, so the tip is drawn too.
//
////////////////////////////////////////////////////////////////////////////////

bool CommLogController::RouteContentMouse (const DxuiMouseEvent & ev)
{
    bool  isOver = ev.kind != DxuiMouseEventKind::Leave && m_navigator.IsOver (ev.positionDip);



    if (m_graph == nullptr || !m_paneRouting.IsRoutable (m_graph))
    {
        return false;
    }

    if (m_graph->SetPointer (isOver ? std::optional<int> (ev.positionDip.x) : std::nullopt))
    {
        m_paneLayout.Repaint();
    }

    if (m_graphSplitter->IsVisible() && m_graphSplitter->OnMouse (ev))
    {
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left && m_overview->IsOver (ev.positionDip))
    {
        m_paneFocus.FocusControl (m_overview);
    }

    if (m_overview->OnMouse (ev))
    {
        return true;
    }

    if (isOver && ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left)
    {
        m_paneFocus.FocusControl (m_graph);
    }

    return m_navigator.RouteDrag (ev) || m_split->RouteMouse (ev, m_paneLayout, m_paneFocus, m_paneTips);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::RouteMiddleMouse
//
////////////////////////////////////////////////////////////////////////////////

bool CommLogController::RouteMiddleMouse (const DxuiMouseEvent & ev)
{
    return m_graph != nullptr && m_paneRouting.IsRoutable (m_graph) && m_navigator.RoutePan (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::RouteEditKey
//
////////////////////////////////////////////////////////////////////////////////

bool CommLogController::RouteEditKey (const DxuiKeyEvent & ev, IDxuiControl * focused)
{
    std::vector<IDxuiControl *>  controls = GetControls();
    bool                         isInPane = focused != nullptr && std::ranges::find (controls, focused) != controls.end();



    if (isInPane && m_graph != nullptr && m_paneRouting.IsRoutable (m_graph) && m_navigator.RouteKey (ev, focused == m_graph, focused == m_list))
    {
        return true;
    }

    return EventLogController::RouteEditKey (ev, focused);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::AddContentMenuItems
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::AddContentMenuItems (POINT clientPx, PaneMenuItems & items)
{
    if (m_paneRouting.IsRoutable (m_hex))
    {
        m_split->AddMenuItems (clientPx, m_paneLayout, items);
    }

    if (m_paneRouting.IsRoutable (m_graph))
    {
        AddLaneMenuItems (m_graph->GetLaneAt (clientPx), items);
        AddProfileItem   (m_navigator, items);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::AddLaneMenuItems
//
//  Hide, and Show all lanes with one hidden.
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::AddLaneMenuItems (std::optional<size_t> lane, PaneMenuItems & items)
{
    size_t        count = IsNetwork() ? CommGraph::kSocketCount : CommGraph::kSerialLaneCount;
    std::wstring  name;



    if (!lane.has_value())
    {
        return;
    }

    name = m_graph->GetLaneName (*lane);

    items.emplace_back (L"Hide " + name, [this, lane = *lane, name, count]
    {
        if (lane < count)
        {
            ShowLane (lane, false);
        }
        else
        {
            ShowMenuLane (name, false);
        }
    });

    if (HasHiddenLanes())
    {
        items.emplace_back (L"Show all lanes", [this] { ShowAllLanes(); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::Tick
//
////////////////////////////////////////////////////////////////////////////////

bool CommLogController::Tick (int64_t nowMs)
{
    return m_hex != nullptr && m_hex->TickScrollbars (nowMs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::SetTextZoom
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::SetTextZoom (float zoom)
{
    if (m_hex != nullptr)
    {
        m_hex->SetZoom (zoom);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::OnSplitterMoved
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::OnSplitterMoved (int positionDip)
{
    m_split->OnSplitterMoved (positionDip);

    SaveOptions();
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::OnGraphSplitterMoved
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::OnGraphSplitterMoved (int positionDip)
{
    m_graphSplit->OnSplitterMoved (positionDip);

    UpdateMinimum();
    SaveOptions();
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::UpdateMinimum
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::UpdateMinimum()
{
    if (m_frame != nullptr)
    {
        m_frame->SetMinFillDip (m_graphSplit->GetMinimumDip());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::ShowModemLines
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::ShowModemLines (bool isShown)
{
    m_model->SetModemLinesShown (isShown);
    m_model->Refresh();

    SaveOptions();
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::AddHexEntries
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::AddHexEntries (std::vector<DxuiToolbar::Entry> & entries)
{
    const wchar_t                 * wholeTip = IsNetwork() ? L"Show everything the socket sent and received in the hex view, with the selected rows' bytes highlighted"
                                                           : L"Show everything the port sent and received in the hex view, with the selected rows' bytes highlighted";
    std::shared_ptr<DxuiCommand>    command;



    command            = AddEntry (entries, s_kCommHex, L"Hex view", L"Show the selected rows' bytes in a hex view under the list", DxuiToolbar::Kind::Toggle, 2);
    command->isChecked = [this] { return m_split->IsHexShown(); };
    command->dispatch  = [this] { ShowHex (!m_split->IsHexShown()); };

    command            = AddEntry (entries, s_kCommWhole, L"All bytes", wholeTip, DxuiToolbar::Kind::Toggle, 2);
    command->isChecked = [this] { return m_hexContent->IsWhole(); };
    command->isEnabled = [this] { return m_split->IsHexShown(); };
    command->dispatch  = [this] { ShowWhole (!m_hexContent->IsWhole()); };

    if (!IsNetwork())
    {
        command            = AddEntry (entries, s_kCommModem, L"Modem commands", L"Show modem AT commands and replies in the list", DxuiToolbar::Kind::Toggle, 2);
        command->isChecked = [this] { return m_model->IsModemLinesShown(); };
        command->dispatch  = [this] { ShowModemLines (!m_model->IsModemLinesShown()); };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::ShowHex
//
//  The pane's least height has the hex view's in it, so the dock is laid out
//  again.
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::ShowHex (bool isShown)
{
    m_split->SetHexShown (isShown);

    UpdateMinimum();
    UpdateHex (false);
    SaveOptions();
    m_paneLayout.RelayoutDock();
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::ShowWhole
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::ShowWhole (bool isWhole)
{
    m_hexContent->SetWhole (isWhole);

    UpdateHex (false);
    SaveOptions();
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::GetOptionsText
//
////////////////////////////////////////////////////////////////////////////////

std::string CommLogController::GetOptionsText() const
{
    std::set<std::string>  hidden;



    for (const std::wstring & name : m_hiddenAdded)
    {
        hidden.insert (TextEncoding::WideToNarrow (name));
    }

    return std::format ("{};hex={};allBytes={};hexHeight={};laneHeight={:.2f}{}{}", m_model->GetOptionsText(), m_split->IsHexShown() ? 1 : 0, m_hexContent->IsWhole() ? 1 : 0, m_split->GetHexDip(),
                        m_graph->GetLaneDip(), SharedLogLanes::FormatNames (SharedLogLanes::kHiddenKey, hidden), m_shared->GetOptionsText());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::SetOptionsText
//
//  A text saved before the hex view was added doesn't have its fields. The
//  hex view is then on, at its first height, as the graph's lanes are.
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::SetOptionsText (const std::string & text)
{
    size_t  height = text.find (";hexHeight=");
    size_t  lane   = text.find (";laneHeight=");



    m_model->SetOptionsText  (text);
    m_shared->SetOptionsText (text);
    m_hiddenAdded.clear();

    for (const std::string & name : SharedLogLanes::ParseNames (SharedLogLanes::kHiddenKey, text))
    {
        m_hiddenAdded.insert (TextEncoding::NarrowToWide (name));
    }

    m_split->SetHexShown   (text.find (";hex=0") == std::string::npos);
    m_split->SetHexDip     ((height != std::string::npos) ? std::atoi (text.c_str() + height + std::size (";hexHeight=") - 1) : CommDataSplit::kDefaultHexDip);
    m_graph->SetLaneDip    ((lane != std::string::npos) ? (float) std::atof (text.c_str() + lane + std::size (";laneHeight=") - 1) : (float) CommSignalGraph::kLaneDip);
    m_hexContent->SetWhole (text.find (";allBytes=1") != std::string::npos);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController model access
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CommLogController::GetModelText (bool isSelectedOnly) const  { return m_model->GetText (isSelectedOnly); }
void         CommLogController::SetModelShown (bool isShown)              { m_model->SetShown (isShown); }
size_t       CommLogController::GetTextColumn() const                     { return CommLogPane::kText; }
IEventLogFilter * CommLogController::GetColumnFilters() const { return m_model.get(); }
ILogCycles      * CommLogController::GetCycles() const        { return m_model.get(); }
