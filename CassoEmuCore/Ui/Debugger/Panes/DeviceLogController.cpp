#include "Pch.h"

#include "Ui/Debugger/Panes/DeviceLogController.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/Panes/DeviceLogPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController::GetPaneId
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * DeviceLogController::GetPaneId (DebugLogKind kind)
{
    switch (kind)
    {
    case DebugLogKind::Drive:     return DebuggerLayout::kDriveLog;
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
    case DebugLogKind::Drive:     return L"Drive log";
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
    }, TryGetIoLogKind (m_kind).value_or (IoLogKind::Device));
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
    ConfigureColumnFilters();
    (void) LoadOptions();
    ConfigureBar();

    m_commands.clear();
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
    m_frame->SetMinFillDip (kMinListDip);
    m_frame->AddPart (m_bar.GetSlot(), PaneBarSlot::GetHeightPx);
    m_frame->AddPart (m_list);

    dock.AddPane (m_id, m_title, m_frame.get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController::GetControls
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> DeviceLogController::GetControls() const
{
    return { m_bar.GetSlot(), m_list, m_bar.GetBar() };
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

    m_model->SetShown       (isWindowVisible && m_panePlaces.IsPaneOpen (m_id));
    m_model->SetShownBefore (m_shownBefore);
    m_model->Refresh();
    m_model->FollowScroll();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController model access
//
////////////////////////////////////////////////////////////////////////////////

std::wstring      DeviceLogController::GetModelText     (bool isSelectedOnly) const { return m_model->GetText (isSelectedOnly); }
std::string       DeviceLogController::GetOptionsText() const                    { return m_model->GetOptionsText(); }
void              DeviceLogController::SetOptionsText   (const std::string & text)  { m_model->SetOptionsText (text); }
void              DeviceLogController::SetModelShown    (bool isShown)              { m_model->SetShown (isShown); }
size_t            DeviceLogController::GetTextColumn() const                    { return DeviceLogPane::kEvent; }
IEventLogFilter * DeviceLogController::GetColumnFilters() const                    { return m_model.get(); }
