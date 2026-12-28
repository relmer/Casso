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
    m_look (parts.look),
    m_navigator ([this] { OnNavigated(); })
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

    m_graph = m_paneWindow.CreateChild<CommSignalGraph>();
    m_graph->SetTipFn ([this] (POINT clientPx, DxuiTip & tip) { return TryGetTipAt (clientPx, tip); });
    m_model = std::make_unique<CommLogPane> (m_list, [this] (const DebugLogRequest & request)
    {
        if (GetWindowHost() != nullptr)
        {
            GetWindowHost()->SendDebuggerEventLogRequest (m_kind, request);
        }
    }, IsNetwork());

    m_graphSplitter = m_paneWindow.CreateChild<DxuiSplitter>();
    m_splitter   = m_paneWindow.CreateChild<DxuiSplitter>();
    m_hex        = m_paneWindow.CreateChild<DxuiHexView>();
    m_split      = std::make_unique<CommDataSplit> (m_list, m_splitter, m_hex, kMinListDip);
    m_graphSplit = std::make_unique<CommGraphSplit> (m_graph, m_graphSplitter, m_split.get());
    m_hexContent = std::make_unique<CommHexContent> (*m_hex, *m_model, m_look);

    m_hex->SetTipFn ([this] (POINT clientPx, DxuiTip & tip) { return TryGetByteTipAt (clientPx, tip); });

    m_navigator.SetGraph          (m_graph);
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
    return { m_bar.GetSlot(), m_graph, m_graphSplitter, m_list, m_splitter, m_hex, m_bar.GetBar() };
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

    command           = AddEntry (entries, s_kCommZoomIn, L"Zoom in", L"Zoom in to half as much time across the graph", DxuiToolbar::Kind::Command, 1);
    command->glyph    = s_kpszMdl2ZoomIn;
    command->dispatch = [this] { Zoom (true); };
    entries.back().iconOnly = true;

    command           = AddEntry (entries, s_kCommZoomOut, L"Zoom out", L"Zoom out to twice as much time across the graph", DxuiToolbar::Kind::Command, 1);
    command->glyph    = s_kpszMdl2ZoomOut;
    command->dispatch = [this] { Zoom (false); };
    entries.back().iconOnly = true;

    AddHexEntries     (entries);
    entries.push_back (m_paneBars.GetFindEntry (m_id));

    m_bar.GetBar()->SetEntries (std::move (entries));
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
    m_isGraphDue = true;

    UpdateGraph();
    UpdateMinimum();
    SaveOptions();
    m_paneLayout.RelayoutDock();
    m_paneLayout.Repaint();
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

    m_model->SetShown       (isWindowVisible && m_panePlaces.IsPaneOpen (m_id));
    m_model->SetShownBefore (m_shownBefore);
    m_model->Refresh();
    m_model->FollowScroll();

    UpdateGraph();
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
        if (row >= 0 && (size_t) row < view.size() && view[(size_t) row] >= 0)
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

    return RowKey { rows[*row].position, rows[*row].cycle };
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::FollowRows
//
//  A row selected in the list has the graph, and ends a zoom at fixed cycles.
//  New rows take the graph back while the list is at its newest row, unless a
//  zoom has it at cycles from before the newest row.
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
        state.first.reset();
    }
    else if (isNewRows && m_list->IsAtBottom() && !isPast)
    {
        m_isAtNewest = true;
        m_markedCycle.reset();
        state.first.reset();
    }

    m_navigator.GetZoom().Replace (state);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::UpdateGraph
//
//  Built again only when the rows, the keyboard's row or the position the
//  machine was taken back to changed, or the span or the lanes did, since
//  the build reads every row. Behind live it reads only the rows before the
//  position, the ones the list has.
//
////////////////////////////////////////////////////////////////////////////////

void CommLogController::UpdateGraph()
{
    const std::vector<IoLogRow>  & all      = m_model->GetRows().GetRows();
    std::optional<size_t>          selected = GetSelectedIndex();
    std::optional<size_t>          newest;
    std::optional<size_t>          anchor;
    std::vector<IoLogRow>          before;
    std::vector<CommLane>          lanes;
    CommGraphZoom::State           state;
    uint64_t                       first    = 0;
    uint64_t                       last     = 0;
    uint64_t                       cycle    = 0;
    Byte                           port     = 0;
    size_t                         shown    = all.size();



    while (shown > 0 && all[shown - 1].position >= m_shownBefore)
    {
        shown--;
    }

    for (size_t i = shown; !newest.has_value() && i > 0; i--)
    {
        newest = (all[i - 1].kind == DebugLogRowKind::Event) ? std::optional<size_t> (i - 1) : std::nullopt;
    }

    if (!m_isGraphDue && GetRowKey (selected) == m_graphedSelected && GetRowKey (newest) == m_graphedNewest &&
        all.size() == m_graphedCount && m_shownBefore == m_graphedBefore)
    {
        return;
    }

    FollowRows (GetRowKey (selected), GetRowKey (newest));

    m_isGraphDue      = false;
    m_graphedSelected = GetRowKey (selected);
    m_graphedNewest   = GetRowKey (newest);
    m_graphedCount    = all.size();
    m_graphedBefore   = m_shownBefore;

    if (shown < all.size())
    {
        before.assign (all.begin(), all.begin() + (ptrdiff_t) shown);
    }

    const std::vector<IoLogRow>  & rows = (shown < all.size()) ? before : all;

    state  = m_navigator.GetZoom().GetState();
    anchor = (m_isAtNewest || !selected.has_value()) ? newest : selected;
    last   = state.span;

    if (anchor.has_value())
    {
        port  = all[*anchor].event.chip;
        cycle = m_isAtNewest ? all[*anchor].event.cycle : m_markedCycle.value_or (all[*anchor].event.cycle);
        last  = cycle + (m_isAtNewest ? state.span / 20 : state.span / 2);
        first = (last > state.span) ? last - state.span : 0;
    }

    if (state.first.has_value())
    {
        first = *state.first;
        last  = first + state.span;
    }

    if (IsNetwork())
    {
        CommGraph::BuildNetwork (rows, first, last, lanes);
    }
    else
    {
        CommGraph::BuildSerial (rows, port, first, last, lanes);
    }

    m_graph->SetLanes     (std::move (lanes), m_model->GetLanesShown(), first, last, IsNetwork());
    m_graph->SetTimeScale (CommGraph::FindTimeScale (rows, IsNetwork(), port, first, last));
    m_graph->SetMarker    (m_markedCycle);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::UpdateHex
//
//  The selected rows' bytes, or with no selection the newest row's.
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
        if (rows[i - 1].position < m_shownBefore && CommHexSource::HasBytes (rows[i - 1]))
        {
            chosen.push_back (m_model->GetListedRow (i - 1));
        }
    }

    m_hexContent->Update (chosen, isSelection, isByteChoice);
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
    const std::vector<int>            & view  = m_model->GetView();
    const std::vector<IoLogRow>       & rows  = m_model->GetRows().GetRows();
    std::vector<int>::const_iterator    found = std::ranges::find (view, (int) m_model->GetListedRow (row));
    CommGraphZoom::State                state = m_navigator.GetZoom().GetState();



    if (row >= rows.size())
    {
        return;
    }

    if (found != view.end() && (m_hexContent->IsWhole() || m_list->GetSelectedRows().size() <= 1))
    {
        m_list->SetSelectedRow ((int) std::distance (view.begin(), found));
    }

    //  The mark's cycle is on the graph, at its middle when the graph has to
    //  move for it.
    m_graphedSelected = GetRowKey (GetSelectedIndex());
    m_markedCycle     = rows[row].event.cycle;
    m_isAtNewest      = !m_graphedSelected.has_value();
    m_isGraphDue      = true;

    if (*m_markedCycle >= m_graph->GetFirst() && *m_markedCycle < m_graph->GetLast())
    {
        state.first = m_graph->GetFirst();
    }
    else
    {
        state.first = CommGraphZoom::ZoomAround ({ state.span, *m_markedCycle - std::min (*m_markedCycle, state.span / 2) }, *m_markedCycle, 1.0).first;
    }

    m_navigator.GetZoom().Replace (state);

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



    if (isRoutable && ev.kind == DxuiMouseEventKind::Wheel && m_navigator.IsOver (ev.positionDip))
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

    return (m_graphSplitter->IsVisible() && m_graphSplitter->OnMouse (ev)) || m_navigator.RouteDrag (ev) || RouteHexMouse (ev);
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
//  CommLogController::RouteHexMouse
//
//  The splitter's drag, then the hex view's: a drag in it has its events until
//  it ends, and a press or the wheel goes to it when over it.
//
////////////////////////////////////////////////////////////////////////////////

bool CommLogController::RouteHexMouse (const DxuiMouseEvent & ev)
{
    bool  isInside = m_hex->IsVisible() && DxuiDockSite::Contains (m_hex->GetBounds(), ev.positionDip);



    if (m_splitter->IsVisible() && m_splitter->OnMouse (ev))
    {
        return true;
    }

    if (m_hex->IsDragging() && ev.kind != DxuiMouseEventKind::Down)
    {
        (void) m_hex->OnMouse (ev);
        m_paneLayout.Repaint();
        return true;
    }

    if (!isInside || (ev.kind != DxuiMouseEventKind::Down && ev.kind != DxuiMouseEventKind::Wheel))
    {
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Down)
    {
        m_paneTips.HideTooltip();
        m_paneFocus.FocusControl (m_hex);
    }

    (void) m_hex->OnMouse (ev);
    m_paneLayout.Repaint();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogController::RouteEditKey
//
////////////////////////////////////////////////////////////////////////////////

bool CommLogController::RouteEditKey (const DxuiKeyEvent & ev, IDxuiControl * focused)
{
    std::vector<IDxuiControl *>  controls = GetControls();
    bool                         isAlt    = ev.kind == DxuiKeyEventKind::Down && ev.alt && !ev.ctrl && !ev.shift;
    bool                         isInPane = focused != nullptr && std::ranges::find (controls, focused) != controls.end();



    if (isAlt && isInPane && ev.vk == VK_LEFT)
    {
        return m_navigator.GoBack();
    }

    if (isAlt && isInPane && ev.vk == VK_RIGHT)
    {
        return m_navigator.GoForward();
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
    if (!m_hex->IsVisible() || !m_paneRouting.IsRoutable (m_hex) || !DxuiDockSite::Contains (m_hex->GetBounds(), clientPx))
    {
        return;
    }

    items.push_back ({ L"Copy",       m_hex->HasSelection()       ? std::function<void()> ([this] { m_hex->CopySelection(); }) : std::function<void()>() });
    items.push_back ({ L"Select all", m_hex->GetRowCount() > 0 ? std::function<void()> ([this] { m_hex->SelectAll(); m_paneLayout.Repaint(); }) : std::function<void()>() });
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
        command            = AddEntry (entries, s_kCommModem, L"Modem commands", L"Show the AT commands sent to a modem and its replies in the list", DxuiToolbar::Kind::Toggle, 2);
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
    return std::format ("{};hex={};allBytes={};hexHeight={};laneHeight={:.2f}", m_model->GetOptionsText(), m_split->IsHexShown() ? 1 : 0, m_hexContent->IsWhole() ? 1 : 0, m_split->GetHexDip(), m_graph->GetLaneDip());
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



    m_model->SetOptionsText (text);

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
