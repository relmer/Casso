#include "Pch.h"

#include "Ui/Debugger/Panes/InterruptTimeline.h"

#include "Debugger/DeviceEventText.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/Panes/ToggleRuns.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimeline::Clear
//
////////////////////////////////////////////////////////////////////////////////

void InterruptTimeline::Clear()
{
    m_services.clear();
    m_requests.clear();
    m_serviceRows.clear();
    m_requestRows.clear();
    m_requestsOf.clear();
    m_disabled.clear();

    Break();
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimeline::Break
//
////////////////////////////////////////////////////////////////////////////////

void InterruptTimeline::Break()
{
    m_open.clear();
    m_lastCycles.clear();
    m_active.clear();
    m_lastReturn.reset();

    m_isAnyEnded  = false;
    m_isMaskKnown = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimeline::Add
//
////////////////////////////////////////////////////////////////////////////////

InterruptTimeline::Added InterruptTimeline::Add (const Rows & rows, size_t index)
{
    const IoEvent                          & event = rows[index].event;
    Added                                    added { .first = index };
    std::map<DeviceKey, size_t>::iterator    open;



    LearnMask (rows, index);

    switch (event.kind)
    {
    case IoEventKind::InterruptOn:
        AddRequest (event, index);
        break;

    case IoEventKind::InterruptMissed:
        open = m_open.find (GetKey (event));

        if (open != m_open.end())
        {
            m_requests[open->second].missedAt = event.cycle;
            added.first                       = m_requests[open->second].row;
        }

        break;

    case IoEventKind::InterruptOff:
        EndRequest (event, added);
        break;

    case IoEventKind::InterruptTaken:
    case IoEventKind::InterruptBreak:
        AddService (event, index, added);
        break;

    case IoEventKind::InterruptHandler:
        AddHandler (event, added);
        break;

    case IoEventKind::InterruptReturn:
        AddReturn   (event, added);
        SetDisabled (event.lines != 0, event.cycle + kReturnCycles);
        break;

    case IoEventKind::InterruptMask:
        SetDisabled (event.lines != 0, event.cycle);
        break;

    default:
        break;
    }

    return added;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimeline::LearnMask
//
//  The first entry after a reset or a gap that has the I flag before it is also
//  what the flag was since then.
//
////////////////////////////////////////////////////////////////////////////////

void InterruptTimeline::LearnMask (const Rows & rows, size_t index)
{
    const IoEvent  & event = rows[index].event;
    uint64_t         since = event.cycle;



    if (m_isMaskKnown)
    {
        return;
    }

    switch (event.kind)
    {
    case IoEventKind::InterruptTaken:
    case IoEventKind::InterruptBreak:
    case IoEventKind::InterruptReturn:
    case IoEventKind::InterruptMask:
        break;

    default:
        return;
    }

    for (size_t i = index; i > 0; i--)
    {
        if (rows[i - 1].kind != DebugLogRowKind::Event)
        {
            since = std::min (since, (rows[i - 1].event.cycle > 0) ? rows[i - 1].event.cycle : rows[i].event.cycle);
            break;
        }

        since = std::min (since, rows[i - 1].event.cycle);
    }

    if (!m_disabled.empty() && !m_disabled.back().last.has_value())
    {
        SetDisabled (false, since);
    }

    m_isMaskKnown = true;
    SetDisabled (event.control != 0, since);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimeline::SetDisabled
//
////////////////////////////////////////////////////////////////////////////////

void InterruptTimeline::SetDisabled (bool isDisabled, uint64_t cycle)
{
    bool      isNow  = !m_disabled.empty() && !m_disabled.back().last.has_value();
    uint64_t  before = 0;



    if (isDisabled == isNow)
    {
        return;
    }

    if (!isDisabled)
    {
        m_disabled.back().last = std::max (cycle, m_disabled.back().first);
        return;
    }

    if (!m_disabled.empty())
    {
        before = m_disabled.back().before + *m_disabled.back().last - m_disabled.back().first;
    }

    m_disabled.push_back ({ .first = cycle, .before = before });
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimeline::GetDisabledCycles
//
////////////////////////////////////////////////////////////////////////////////

uint64_t InterruptTimeline::GetDisabledCycles (uint64_t first, uint64_t last) const
{
    auto  countBefore = [this] (uint64_t cycle) -> uint64_t
    {
        std::vector<Stretch>::const_iterator  next = std::ranges::upper_bound (m_disabled, cycle, {}, &Stretch::first);



        if (next == m_disabled.begin())
        {
            return 0;
        }

        --next;
        return next->before + std::min (cycle, next->last.value_or (cycle)) - next->first;
    };



    return (last > first) ? countBefore (last) - countBefore (first) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimeline::AddRequest
//
////////////////////////////////////////////////////////////////////////////////

void InterruptTimeline::AddRequest (const IoEvent & event, size_t index)
{
    std::map<DeviceKey, uint64_t>::const_iterator  last    = m_lastCycles.find (GetKey (event));
    InterruptRequest                               request { .row = index, .cycle = event.cycle, .event = event };



    if (last != m_lastCycles.end())
    {
        request.since = event.cycle - std::min (event.cycle, last->second);
    }

    m_lastCycles[GetKey (event)] = event.cycle;
    m_open[GetKey (event)]       = m_requests.size();
    m_requestRows[index]         = m_requests.size();

    m_requests.push_back (request);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimeline::EndRequest
//
////////////////////////////////////////////////////////////////////////////////

void InterruptTimeline::EndRequest (const IoEvent & event, Added & added)
{
    std::map<DeviceKey, size_t>::iterator  open = m_open.find (GetKey (event));



    m_isAnyEnded = true;

    if (open == m_open.end())
    {
        return;
    }

    m_requests[open->second].ended  = event.cycle;
    m_requests[open->second].missed = event.length;
    added.first                     = m_requests[open->second].row;

    m_open.erase (open);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimeline::GetWarnings
//
//  The ROM's interrupt handler on a //e or //c switches main memory in itself,
//  so what was mapped is a risk only to a handler the CPU goes straight to.
//
////////////////////////////////////////////////////////////////////////////////

Byte InterruptTimeline::GetWarnings (const IoEvent & event) const
{
    constexpr uint16_t  kAuxiliary = IoEventLog::kMapRamRd | IoEventLog::kMapRamWrt | IoEventLog::kMapAltZp;
    constexpr Word      kRomFirst  = 0xC100;
    bool                isRom      = event.turnedOn >= kRomFirst && (event.length & IoEventLog::kMapLcRead) == 0;
    bool                isIrq      = event.kind == IoEventKind::InterruptTaken && event.value == 0;
    bool                isAfterRti = m_lastReturn.has_value() && event.cycle <= *m_lastReturn + kRepeatCycles;
    Byte                warnings   = 0;



    warnings |= (isIrq && event.turnedOn != 0 && event.chip == 0)              ? InterruptService::kUnclaimed : kNone;
    warnings |= (isIrq && event.chip != 0 && isAfterRti && !m_isAnyEnded)      ? InterruptService::kRepeated  : kNone;
    warnings |= (!isRom && (event.length & kAuxiliary) != 0)                   ? InterruptService::kMemory    : kNone;

    return warnings;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimeline::AddService
//
//  An earlier handler whose return address is no longer on the stack can't
//  return.
//
////////////////////////////////////////////////////////////////////////////////

void InterruptTimeline::AddService (const IoEvent & event, size_t index, Added & added)
{
    InterruptService  service;
    bool              isNmi   = event.kind == IoEventKind::InterruptTaken && event.value != 0;
    size_t            number  = m_services.size();



    while (!m_active.empty() && event.reg + kPushedBytes > m_services[m_active.back()].sp)
    {
        m_services[m_active.back()].abandoned = event.cycle;
        m_active.pop_back();
    }

    service.row         = index;
    service.kind        = (event.kind == IoEventKind::InterruptBreak) ? InterruptService::Kind::Brk : isNmi ? InterruptService::Kind::Nmi : InterruptService::Kind::Irq;
    service.entered     = event.cycle;
    service.pc          = event.address;
    service.code        = event.code;
    service.vector      = event.turnedOn;
    service.target      = DeviceEventText::GetHandler (event);
    service.memory      = event.length;
    service.scanline    = event.scanline;
    service.cycleInLine = event.cycleInLine;
    service.sp          = event.reg;
    service.warnings    = GetWarnings (event);
    service.depth       = (int) m_active.size() + 1;

    if (event.turnedOff == 0)
    {
        service.handler = event.cycle + kEntryCycles;
    }
    else if (isNmi)
    {
        service.handler = event.cycle + kEntryCycles + kNmiJumpCycles;
    }

    if (service.kind == InterruptService::Kind::Irq)
    {
        for (const auto & [key, request] : m_open)
        {
            if (!m_requests[request].service.has_value())
            {
                m_requests[request].service = number;
                m_requestsOf[number].push_back (request);
            }
        }
    }

    m_serviceRows[index] = number;
    m_isAnyEnded         = false;
    m_active.push_back   (number);
    m_services.push_back (service);

    AddRequestRow (number, index, added);
    SetDisabled   (true, event.cycle + kEntryCycles);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimeline::AddRequestRow
//
//  The row an IRQ is under is the oldest request's.
//
////////////////////////////////////////////////////////////////////////////////

void InterruptTimeline::AddRequestRow (size_t service, size_t row, Added & added) const
{
    std::unordered_map<size_t, std::vector<size_t>>::const_iterator  found = m_requestsOf.find (service);



    added.first = row;

    if (found == m_requestsOf.end())
    {
        return;
    }

    for (size_t request : found->second)
    {
        added.others.push_back (m_requests[request].row);
        added.first = std::min (added.first, m_requests[request].row);
    }

    std::erase (added.others, added.first);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimeline::AddHandler
//
////////////////////////////////////////////////////////////////////////////////

void InterruptTimeline::AddHandler (const IoEvent & event, Added & added)
{
    if (m_active.empty() || m_services[m_active.back()].handler.has_value())
    {
        return;
    }

    m_services[m_active.back()].handler   = event.cycle + event.length;
    m_services[m_active.back()].handlerSp = event.reg;
    m_services[m_active.back()].target    = event.address;

    AddRequestRow (m_active.back(), m_services[m_active.back()].row, added);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimeline::AddReturn
//
//  When the stack pointer after an RTI is higher than it was before an
//  interrupt, that interrupt's handler ended some other way. When the ROM
//  finished an interrupt with no jump to the program, the ROM's handler is the
//  only one.
//
//  The first RTI that has the stack where the ROM's jump had it, with an RTI's
//  bytes off it, is the end of the program's handler.
//
////////////////////////////////////////////////////////////////////////////////

void InterruptTimeline::AddReturn (const IoEvent & event, Added & added)
{
    while (!m_active.empty() && event.reg > m_services[m_active.back()].sp)
    {
        m_services[m_active.back()].abandoned = event.cycle;
        m_active.pop_back();
    }

    if (m_active.empty())
    {
        return;
    }

    InterruptService  & service = m_services[m_active.back()];

    if (!service.finished.has_value() && service.handlerSp.has_value() && event.reg == (Byte) (*service.handlerSp + kPushedBytes))
    {
        service.finished = event.cycle + kReturnCycles;
    }

    if (event.reg != service.sp)
    {
        if (service.finished == event.cycle + kReturnCycles)
        {
            AddRequestRow (m_active.back(), service.row, added);
        }

        return;
    }

    service.returned   = event.cycle + kReturnCycles;
    service.finished   = service.finished.value_or (*service.returned);
    service.stackBytes = event.length;

    if (!service.handler.has_value())
    {
        service.handler = service.entered + kEntryCycles;
        service.target  = service.vector;
    }

    m_lastReturn = service.returned;

    AddRequestRow (m_active.back(), service.row, added);
    m_active.pop_back();
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimeline::FormatCycles
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InterruptTimeline::FormatCycles (uint64_t cycles)
{
    constexpr double  kPerSecond = 1000000.0;
    constexpr double  kPerMs     = 1000.0;
    double            time       = kPerSecond * (double) cycles / ToggleRuns::kClockHz;
    std::wstring      text       = std::format (L"{} {}, ", DebuggerStatusText::FormatCount (cycles), (cycles == 1) ? L"cycle" : L"cycles");



    return text + ((time >= kPerMs) ? std::format (L"{:.1f} ms", time / kPerMs) : std::format (L"{:.1f} microseconds", time));
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimeline::FindService
//
////////////////////////////////////////////////////////////////////////////////

const InterruptService * InterruptTimeline::FindService (size_t row) const
{
    std::unordered_map<size_t, size_t>::const_iterator  found = m_serviceRows.find (row);



    return (found != m_serviceRows.end()) ? &m_services[found->second] : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimeline::FindRequest
//
////////////////////////////////////////////////////////////////////////////////

const InterruptRequest * InterruptTimeline::FindRequest (size_t row) const
{
    std::unordered_map<size_t, size_t>::const_iterator  found = m_requestRows.find (row);



    return (found != m_requestRows.end()) ? &m_requests[found->second] : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimeline::GetLatency
//
////////////////////////////////////////////////////////////////////////////////

std::optional<uint64_t> InterruptTimeline::GetLatency (const InterruptRequest & request) const
{
    const InterruptService  * service = GetService (request);



    if (service == nullptr || !service->handler.has_value())
    {
        return std::nullopt;
    }

    return *service->handler - std::min (*service->handler, request.cycle);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimeline::GetAcknowledged
//
////////////////////////////////////////////////////////////////////////////////

std::optional<uint64_t> InterruptTimeline::GetAcknowledged (const InterruptRequest & request) const
{
    const InterruptService  * service = GetService (request);



    if (service == nullptr || !service->handler.has_value() || !request.ended.has_value() || *request.ended < *service->handler)
    {
        return std::nullopt;
    }

    return *request.ended - *service->handler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimeline::GetHandlerTime
//
////////////////////////////////////////////////////////////////////////////////

std::optional<uint64_t> InterruptTimeline::GetHandlerTime (const InterruptService & service)
{
    if (!service.handler.has_value() || !service.finished.has_value())
    {
        return std::nullopt;
    }

    return *service.finished - std::min (*service.finished, *service.handler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimeline::GetExitCycles
//
////////////////////////////////////////////////////////////////////////////////

uint64_t InterruptTimeline::GetExitCycles (const InterruptService & service)
{
    if (!service.finished.has_value() || !service.returned.has_value())
    {
        return 0;
    }

    return *service.returned - std::min (*service.returned, *service.finished);
}
