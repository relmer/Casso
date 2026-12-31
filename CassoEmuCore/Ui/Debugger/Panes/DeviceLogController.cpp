#include "Pch.h"

#include "Ui/Debugger/Panes/DeviceLogController.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/Panes/DeviceLogPane.h"
#include "Ui/Debugger/Panes/InterruptGraphPart.h"
#include "Ui/Debugger/Panes/LogHexPart.h"
#include "Ui/Debugger/Panes/MemoryGraphPart.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController::GetPaneId
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * DeviceLogController::GetPaneId (DebugLogKind kind)
{
    switch (kind)
    {
    case DebugLogKind::Dos:       return DebuggerLayout::kDosLog;
    case DebugLogKind::Memory:    return DebuggerLayout::kMemoryLog;
    case DebugLogKind::Interrupt: return DebuggerLayout::kInterruptLog;
    default:                      return DebuggerLayout::kDeviceLog;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController::GetPaneTitle
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * DeviceLogController::GetPaneTitle (DebugLogKind kind)
{
    switch (kind)
    {
    case DebugLogKind::Dos:       return L"DOS log";
    case DebugLogKind::Memory:    return L"Memory log";
    case DebugLogKind::Interrupt: return L"Interrupt log";
    default:                      return L"Device log";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController::DeviceLogController
//
////////////////////////////////////////////////////////////////////////////////

DeviceLogController::DeviceLogController (const DebuggerPaneParts & parts, DebugLogKind kind) :
    EventLogController (parts, GetPaneId (kind), GetPaneTitle (kind), kind),
    m_paneBars         (parts.bars),
    m_panePlaces       (parts.places)
{
    if (kind == DebugLogKind::Dos || kind == DebugLogKind::Device)
    {
        m_hex = std::make_unique<LogHexPart> (parts);
    }

    if (kind == DebugLogKind::Memory)
    {
        m_laneGraph = std::make_unique<MemoryGraphPart> (parts);
    }

    if (kind == DebugLogKind::Interrupt)
    {
        m_interruptGraph = static_cast<InterruptGraphPart *> ((m_laneGraph = std::make_unique<InterruptGraphPart> (parts)).get());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController::~DeviceLogController
//
////////////////////////////////////////////////////////////////////////////////

DeviceLogController::~DeviceLogController() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController::CreateControls
//
////////////////////////////////////////////////////////////////////////////////

void DeviceLogController::CreateControls()
{
    CreateListAndBar();

    m_model = std::make_unique<DeviceLogPane> (m_list, [this] (const DebugLogRequest & request)
    {
        if (GetWindowHost() != nullptr)
        {
            GetWindowHost()->SendDebuggerEventLogRequest (m_kind, request);
        }
    }, TryGetIoLogKind (m_kind).value_or (IoLogKind::Device), [this] (Word address) { return FindSymbol (address); });

    m_model->SetTextColors ([this] { return m_look.GetTextColors(); });

    ConfigureGroups (*m_model);

    if (m_hex != nullptr)
    {
        m_hex->Create (m_list, kMinListDip, [this] { OnHexChanged(); });
    }

    if (m_interruptGraph != nullptr)
    {
        m_interruptGraph->SetTimeline (m_model->GetInterrupts());
    }

    if (m_laneGraph != nullptr)
    {
        m_laneGraph->Create (m_list, kMinListDip, [this] { OnGraphChanged(); });
        m_laneGraph->SetLog (m_model.get());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController::Configure
//
////////////////////////////////////////////////////////////////////////////////

void DeviceLogController::Configure()
{
    std::vector<DxuiToolbar::Entry>  entries;



    m_model->Configure();

    if (m_hex != nullptr)
    {
        m_hex->Configure();
    }

    ConfigureColumnFilters();
    (void) LoadOptions();
    ConfigureBar();

    m_commands.clear();

    if (m_hex != nullptr)
    {
        m_hex->ConfigureToggle (*AddHexEntry (entries));
    }

    if (m_laneGraph != nullptr)
    {
        AddGraphEntries (entries, (m_interruptGraph != nullptr) ? L"Show a graph of the interrupts" : L"Show a graph of the memory map switches");
    }

    AddGroupEntry (entries);

    entries.push_back (m_paneBars.GetFindEntry (m_id));

    m_bar.GetBar()->SetEntries (std::move (entries));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController::AddToDock
//
////////////////////////////////////////////////////////////////////////////////

void DeviceLogController::AddToDock (DxuiDockSite & dock)
{
    m_frame = std::make_unique<DebuggerPaneFrame> (m_title);
    m_frame->SetMinFillDip (GetMinimumDip());
    m_frame->AddPart (m_bar.GetSlot(), PaneBarSlot::GetHeightPx);
    m_frame->AddPart ((m_hex != nullptr) ? m_hex->GetContent() : (m_laneGraph != nullptr) ? m_laneGraph->GetContent() : m_list);

    dock.AddPane (m_id, m_title, m_frame.get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController::GetControls
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> DeviceLogController::GetControls() const
{
    std::vector<IDxuiControl *>  controls = { m_bar.GetSlot() };



    if (m_hex != nullptr)
    {
        return { m_bar.GetSlot(), m_list, m_hex->GetSplitter(), m_hex->GetView(), m_bar.GetBar() };
    }

    if (m_laneGraph != nullptr)
    {
        controls.append_range (m_laneGraph->GetControls());
    }

    controls.push_back (m_list);
    controls.push_back (m_bar.GetBar());

    return controls;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController::ApplyLogDeltas
//
////////////////////////////////////////////////////////////////////////////////

void DeviceLogController::ApplyLogDeltas (const DebugLogDeltas & deltas, bool isWindowVisible)
{
    for (const IoLogDelta & delta : deltas.GetIo (m_kind))
    {
        m_model->Apply (delta);
    }

    m_model->SetShown       (UpdateUse (isWindowVisible, m_panePlaces.IsPaneOpen (m_id)));
    m_model->SetShownBefore (m_shownBefore);
    m_model->Refresh();
    m_model->FollowScroll();

    if (m_hex != nullptr)
    {
        m_hex->Update (*m_model);
    }

    if (m_laneGraph != nullptr)
    {
        m_laneGraph->Update (m_model->GetRows().GetRows(), GetRowIndex (m_list->GetSelectedRow()), m_model->GetShownBefore(), m_list->IsAtBottom());
        SetLaneMenu();
    }

    RepaintGroups();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController::GetRowIndex
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> DeviceLogController::GetRowIndex (int row) const
{
    const std::vector<int>  & view = m_model->GetView();



    if (row < 0 || (size_t) row >= view.size() || view[(size_t) row] < 0)
    {
        return std::nullopt;
    }

    return (size_t) view[(size_t) row];
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController::GetMinimumDip
//
////////////////////////////////////////////////////////////////////////////////

int DeviceLogController::GetMinimumDip() const
{
    return (m_hex != nullptr) ? m_hex->GetMinimumDip() : EventLogController::GetMinimumDip();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController::OnHexChanged
//
////////////////////////////////////////////////////////////////////////////////

void DeviceLogController::OnHexChanged()
{
    UpdateMinimum();
    m_hex->Update (*m_model);
    SaveOptions();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController::SetTextZoom
//
////////////////////////////////////////////////////////////////////////////////

void DeviceLogController::SetTextZoom (float zoom)
{
    if (m_hex != nullptr)
    {
        m_hex->SetTextZoom (zoom);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController::Tick
//
////////////////////////////////////////////////////////////////////////////////

bool DeviceLogController::Tick (int64_t nowMs)
{
    return m_hex != nullptr && m_hex->Tick (nowMs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController::RouteContentMouse
//
////////////////////////////////////////////////////////////////////////////////

bool DeviceLogController::RouteContentMouse (const DxuiMouseEvent & ev)
{
    return (m_hex != nullptr && m_hex->RouteMouse (ev)) || EventLogController::RouteContentMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController::AddContentMenuItems
//
////////////////////////////////////////////////////////////////////////////////

void DeviceLogController::AddContentMenuItems (POINT clientPx, PaneMenuItems & items)
{
    if (m_hex != nullptr)
    {
        m_hex->AddMenuItems (clientPx, items);
    }

    EventLogController::AddContentMenuItems (clientPx, items);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController::GetOptionsText
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceLogController::GetOptionsText() const
{
    return m_model->GetOptionsText() + ((m_hex != nullptr) ? m_hex->GetOptionsText() : std::string()) + GetGraphOptions();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController::SetOptionsText
//
////////////////////////////////////////////////////////////////////////////////

void DeviceLogController::SetOptionsText (const std::string & text)
{
    m_model->SetOptionsText (text);

    if (m_hex != nullptr)
    {
        m_hex->SetOptionsText (text);
    }

    SetGraphOptions (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController model access
//
////////////////////////////////////////////////////////////////////////////////

std::wstring      DeviceLogController::GetModelText     (bool isSelectedOnly) const { return m_model->GetText (isSelectedOnly); }
void              DeviceLogController::SetModelShown    (bool isShown)              { m_model->SetShown (isShown); }
ILogCycles      * DeviceLogController::GetCycles        () const                    { return (m_laneGraph != nullptr) ? m_model.get() : nullptr; }
size_t            DeviceLogController::GetTextColumn() const                    { return DeviceLogPane::kEvent; }
IEventLogFilter * DeviceLogController::GetColumnFilters() const                    { return m_model.get(); }





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController::BuildLanes
//
////////////////////////////////////////////////////////////////////////////////

void DeviceLogController::BuildLanes (uint64_t first, uint64_t last, std::vector<CommLane> & outLanes)
{
    m_laneGraph->BuildLanes (m_model->GetRows().GetRows(), m_model->GetShownBefore(), first, last, outLanes);
}
