#include "Pch.h"

#include "Ui/Debugger/Panes/InterruptLogGrouper.h"
#include "Ui/Debugger/Panes/LogInstructionText.h"
#include "Core/TextEncoding.h"
#include "Debugger/DeviceEventText.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/Panes/DeviceLogPane.h"
#include "Ui/Debugger/Panes/ToggleRuns.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLogGrouper::Restart
//
////////////////////////////////////////////////////////////////////////////////

void InterruptLogGrouper::Restart()
{
    m_requests.clear();
    EndGroups (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLogGrouper::EndGroups
//
////////////////////////////////////////////////////////////////////////////////

void InterruptLogGrouper::EndGroups (bool isUnknown)
{
    (void) isUnknown;

    m_open.clear();
    m_lastCycles.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLogGrouper::FindGroup
//
////////////////////////////////////////////////////////////////////////////////

size_t InterruptLogGrouper::FindGroup (const Rows & rows, size_t index)
{
    const IoEvent                          & event = rows[index].event;
    std::map<DeviceKey, size_t>::iterator    open;
    size_t                                   first = index;



    switch (event.kind)
    {
    case IoEventKind::InterruptOn:
        m_requests[index] = { .cycle = event.cycle, .movement = DeviceEventText::GetMovement (event) };

        if (m_lastCycles.contains (GetKey (event)))
        {
            m_requests[index].since = event.cycle - m_lastCycles[GetKey (event)];
        }

        m_lastCycles[GetKey (event)] = event.cycle;
        m_open[GetKey (event)]       = index;
        break;

    case IoEventKind::InterruptOff:
        open = m_open.find (GetKey (event));

        if (open != m_open.end())
        {
            first                   = open->second;
            m_requests[first].ended = event.cycle;
            m_open.erase (open);
        }

        break;

    case IoEventKind::InterruptTaken:
        if (event.value != 0)
        {
            break;
        }

        for (const auto & [key, row] : m_open)
        {
            Request  & request = m_requests[row];

            if (!request.taken.has_value())
            {
                request.taken   = event.cycle;
                request.address = event.address;
                request.code    = event.code;
                request.handler = DeviceEventText::GetHandler (event);
                first           = std::min (first, row);
            }
        }

        break;

    default:
        break;
    }

    return first;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLogGrouper::FormatAddress
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InterruptLogGrouper::FormatAddress (Word address) const
{
    return LogInstructionText::FormatAddress (address, m_symbol);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLogGrouper::Format
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InterruptLogGrouper::Format (const Request & request) const
{
    uint64_t      taken = request.taken.value_or (request.cycle);
    std::wstring  text;



    if (!request.taken.has_value())
    {
        text = request.ended.has_value() ? std::format (L"Requested for {} cycles and not taken", DebuggerStatusText::FormatCount (*request.ended - request.cycle)) : L"Requested, not taken yet";
    }
    else
    {
        text = std::format (L"Taken after {} cycles, ", DebuggerStatusText::FormatCount (taken - request.cycle));

        text += request.ended.has_value() ? std::format (L"cleared {} cycles later", DebuggerStatusText::FormatCount (*request.ended - taken)) : L"not cleared yet";
    }

    if (request.since.has_value() && *request.since > 0)
    {
        text += std::format (L", {:.1f} a second", ToggleRuns::kClockHz / (double) *request.since);
    }

    if (!request.movement.empty())
    {
        text += L", " + TextEncoding::NarrowToWide (request.movement);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLogGrouper::AddRowCells
//
////////////////////////////////////////////////////////////////////////////////

void InterruptLogGrouper::AddRowCells (const Rows & rows, size_t index, Cells & out) const
{
    const IoEvent  & event = rows[index].event;



    if (event.kind == IoEventKind::InterruptTaken)
    {
        out[DeviceLogPane::kEvent].text = (event.value != 0) ? L"Took an NMI" : L"Took an IRQ";

        LogInstructionText::SetCells (event.address, event.code, m_symbol, out[DeviceLogPane::kPc], out[DeviceLogPane::kInstruction]);

        if (event.turnedOff != 0)
        {
            out[DeviceLogPane::kEvent].text += std::format (L" through ${:04X}", event.turnedOn);
        }

        if (DeviceEventText::GetHandler (event) != 0)
        {
            out[DeviceLogPane::kHandler].text = FormatAddress (DeviceEventText::GetHandler (event));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLogGrouper::AddGroupCells
//
////////////////////////////////////////////////////////////////////////////////

void InterruptLogGrouper::AddGroupCells (const Rows & rows, size_t first, Cells & out) const
{
    std::map<size_t, Request>::const_iterator  found = m_requests.find (first);



    (void) rows;

    if (found != m_requests.end())
    {
        out[DeviceLogPane::kEvent].text = Format (found->second);
    }

    if (found != m_requests.end() && found->second.taken.has_value())
    {
        LogInstructionText::SetCells (found->second.address, found->second.code, m_symbol, out[DeviceLogPane::kPc], out[DeviceLogPane::kInstruction]);
    }

    if (found != m_requests.end() && found->second.handler != 0)
    {
        out[DeviceLogPane::kHandler].text = FormatAddress (found->second.handler);
    }
}
