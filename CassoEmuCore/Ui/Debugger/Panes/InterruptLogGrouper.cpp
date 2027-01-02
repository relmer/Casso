#include "Pch.h"

#include "Ui/Debugger/Panes/InterruptLogGrouper.h"

#include "Core/TextEncoding.h"
#include "Debugger/DeviceEventText.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/Panes/DeviceLogPane.h"
#include "Ui/Debugger/Panes/LogInstructionText.h"
#include "Ui/Debugger/Panes/ToggleRuns.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLogGrouper::FindGroup
//
////////////////////////////////////////////////////////////////////////////////

size_t InterruptLogGrouper::FindGroup (const Rows & rows, size_t index)
{
    InterruptTimeline::Added  added = m_timeline.Add (rows, index);



    for (size_t other : added.others)
    {
        NoteChanged (other);
    }

    return added.first;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLogGrouper::SetCycles
//
//  A count of cycles, with its microseconds in the tip.
//
////////////////////////////////////////////////////////////////////////////////

void InterruptLogGrouper::SetCycles (std::optional<uint64_t> cycles, DxuiListView::Cell & out) const
{
    if (cycles.has_value())
    {
        out.text = DebuggerStatusText::FormatCount (*cycles);
        out.tip  = InterruptTimeline::FormatCycles (*cycles);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLogGrouper::GetLatencyTip
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InterruptLogGrouper::GetLatencyTip (const InterruptRequest & request, const InterruptService & service) const
{
    uint64_t      waited   = service.entered - std::min (service.entered, request.cycle);
    uint64_t      disabled = std::min (waited, m_timeline.GetDisabledCycles (request.cycle, service.entered));
    uint64_t      entry    = service.handler.value_or (service.entered) - service.entered;
    uint64_t      rom      = entry - std::min (entry, InterruptTimeline::kEntryCycles);
    std::wstring  text     = InterruptTimeline::FormatCycles (waited + entry);



    if (disabled > 0)
    {
        text += std::format (L"\n{} with interrupts disabled", DebuggerStatusText::FormatCount (disabled));
    }

    text += std::format (L"\n{} to finish the instruction", DebuggerStatusText::FormatCount (waited - disabled));
    text += std::format (L"\n{} for the CPU to start the interrupt", InterruptTimeline::kEntryCycles);

    if (rom > 0)
    {
        text += std::format (L"\n{} in the ROM", DebuggerStatusText::FormatCount (rom));
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLogGrouper::SetServiceCells
//
////////////////////////////////////////////////////////////////////////////////

void InterruptLogGrouper::SetServiceCells (const InterruptService & service, Cells & out) const
{
    LogInstructionText::SetCells (service.pc, service.code, m_symbol, out[DeviceLogPane::kPc], out[DeviceLogPane::kInstruction]);

    if (service.vector != 0)
    {
        out[DeviceLogPane::kVector].text = std::format (L"${:04X}", service.vector);
    }

    if (service.target != 0)
    {
        out[DeviceLogPane::kHandler].text = LogInstructionText::FormatAddress (service.target, m_symbol);
    }

    SetCycles (InterruptTimeline::GetHandlerTime (service), out[DeviceLogPane::kHandlerTime]);

    if (InterruptTimeline::GetExitCycles (service) > 0)
    {
        out[DeviceLogPane::kHandlerTime].tip += std::format (L"\n{} more in the ROM after it", DebuggerStatusText::FormatCount (InterruptTimeline::GetExitCycles (service)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLogGrouper::SetRequestCells
//
////////////////////////////////////////////////////////////////////////////////

void InterruptLogGrouper::SetRequestCells (const InterruptRequest & request, Cells & out) const
{
    const InterruptService  * service  = m_timeline.GetService (request);
    std::string               movement = DeviceEventText::GetMovement (request.event);
    std::wstring            & text     = out[DeviceLogPane::kEvent].text;



    text = (service != nullptr) ? L"Serviced" : request.ended.has_value() ? L"Not serviced" : L"Pending";

    if (!movement.empty())
    {
        text += L", " + TextEncoding::NarrowToWide (movement);
    }

    SetCycles (m_timeline.GetLatency      (request), out[DeviceLogPane::kLatency]);
    SetCycles (m_timeline.GetAcknowledged (request), out[DeviceLogPane::kAcknowledged]);

    if (service != nullptr && !out[DeviceLogPane::kLatency].text.empty())
    {
        out[DeviceLogPane::kLatency].tip = GetLatencyTip (request, *service);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLogGrouper::AddRowCells
//
////////////////////////////////////////////////////////////////////////////////

void InterruptLogGrouper::AddRowCells (const Rows & rows, size_t index, Cells & out) const
{
    const InterruptService  * service = m_timeline.FindService (index);
    const InterruptRequest  * request = m_timeline.FindRequest (index);



    if (service != nullptr)
    {
        out[DeviceLogPane::kEvent].text = TextEncoding::NarrowToWide (DeviceEventText::GetInterruptName (rows[index].event));
        SetServiceCells (*service, out);
    }

    if (request == nullptr)
    {
        return;
    }

    if (request->since.value_or (0) > 0)
    {
        out[DeviceLogPane::kRate].text = std::format (L"{:.1f} Hz", ToggleRuns::kClockHz / (double) *request->since);
        out[DeviceLogPane::kRate].tip  = std::format (L"{} since the request before it", InterruptTimeline::FormatCycles (*request->since));
    }

    if (GetCount (index) == 1)
    {
        SetRequestCells (*request, out);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLogGrouper::AddGroupCells
//
////////////////////////////////////////////////////////////////////////////////

void InterruptLogGrouper::AddGroupCells (const Rows & rows, size_t first, Cells & out) const
{
    const InterruptRequest  * request = m_timeline.FindRequest (first);
    const InterruptService  * service = (request != nullptr) ? m_timeline.GetService (*request) : nullptr;



    (void) rows;

    if (service != nullptr)
    {
        SetServiceCells (*service, out);
    }

    if (request != nullptr)
    {
        SetRequestCells (*request, out);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLogGrouper::GetSortNumber
//
////////////////////////////////////////////////////////////////////////////////

std::optional<uint64_t> InterruptLogGrouper::GetSortNumber (size_t index, size_t column) const
{
    constexpr double          kMillihertz = 1000.0;
    const InterruptRequest  * request     = m_timeline.FindRequest (index);
    const InterruptService  * service     = (request != nullptr) ? m_timeline.GetService (*request) : m_timeline.FindService (index);



    if (column == DeviceLogPane::kHandlerTime)
    {
        return (service != nullptr) ? InterruptTimeline::GetHandlerTime (*service) : std::nullopt;
    }

    if (request == nullptr)
    {
        return std::nullopt;
    }

    switch (column)
    {
    case DeviceLogPane::kLatency:      return m_timeline.GetLatency      (*request);
    case DeviceLogPane::kAcknowledged: return m_timeline.GetAcknowledged (*request);
    case DeviceLogPane::kRate:         return (request->since.value_or (0) > 0) ? std::optional<uint64_t> (std::llround (kMillihertz * ToggleRuns::kClockHz / (double) *request->since)) : std::nullopt;
    default:                           return std::nullopt;
    }
}
