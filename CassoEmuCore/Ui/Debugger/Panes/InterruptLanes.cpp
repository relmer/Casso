#include "Pch.h"

#include "Ui/Debugger/Panes/InterruptLanes.h"

#include "Core/TextEncoding.h"
#include "Debugger/DeviceEventText.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/Panes/FlameGraphView.h"
#include "Ui/Debugger/Panes/LogLanes.h"





static constexpr uint32_t  s_kWarningArgb = 0xFFF0A030;
static constexpr uint32_t  s_kEntryArgb   = 0xFF9098A0;
static constexpr uint32_t  s_kNmiArgb     = 0xFFE06C75;
static constexpr uint32_t  s_kBrkArgb     = 0xFFC678DD;





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLanes::Build
//
////////////////////////////////////////////////////////////////////////////////

void InterruptLanes::Build (
    const Rows                & rows,
    const InterruptTimeline   & timeline,
    uint64_t                    before,
    uint64_t                    first,
    uint64_t                    last,
    std::vector<CommLane>     & outLanes)
{
    Range     range  = { first, last };
    CommLane  breaks = MakeBreaks (rows, timeline, before, range);



    outLanes.clear();

    AddDevices         (timeline, range, outLanes);
    outLanes.push_back (MakeMask    (timeline, range));
    outLanes.push_back (MakeHandler (timeline, range));
    outLanes.push_back (MakeStack   (timeline, range));
    outLanes.push_back (MakeJitter  (timeline, range));
    outLanes.push_back (MakeBeam    (timeline, range));
    outLanes.push_back (MakeWarning (timeline, range));

    if (!breaks.name.empty())
    {
        outLanes.push_back (std::move (breaks));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLanes::GetEnd
//
//  Where a handler's part of its lane ends: at the end of its RTI, or `last` for
//  one that hasn't returned.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t InterruptLanes::GetEnd (const InterruptService & service, uint64_t last)
{
    return service.returned.value_or (service.abandoned.value_or (std::max (last, service.entered)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLanes::AddSegment
//
//  The segments of a lane are in order and don't overlap, so one that begins
//  before the end of the one before it starts there.
//
////////////////////////////////////////////////////////////////////////////////

void InterruptLanes::AddSegment (CommSegment segment, Range range, CommLane & lane)
{
    if (!lane.segments.empty())
    {
        segment.first = std::max (segment.first, lane.segments.back().last);
    }

    if (segment.first < segment.last && segment.last > range.first && segment.first < range.second)
    {
        lane.segments.push_back (std::move (segment));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLanes::AddMark
//
//  Marks closer together than a mark's width are one, with the note of each
//  that is different.
//
////////////////////////////////////////////////////////////////////////////////

void InterruptLanes::AddMark (uint64_t cycle, Range range, const std::wstring & note, CommLane & lane)
{
    if (!lane.segments.empty() && cycle < lane.segments.back().last)
    {
        if (!lane.segments.back().note.contains (note))
        {
            lane.segments.back().note += L"; " + note;
        }

        return;
    }

    AddSegment ({ .first = cycle, .last = cycle + GetMarkWidth (range), .level = 1, .note = note }, range, lane);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLanes::AddDevices
//
//  When two devices have the same name, the name of each lane has the slot too.
//
////////////////////////////////////////////////////////////////////////////////

void InterruptLanes::AddDevices (const InterruptTimeline & timeline, Range range, std::vector<CommLane> & lanes)
{
    std::map<InterruptTimeline::DeviceKey, CommLane>  devices;
    std::map<std::wstring, int>                       counts;
    const InterruptService                          * service = nullptr;
    uint64_t                                          end     = 0;
    uint64_t                                          entered = 0;



    for (const InterruptRequest & request : timeline.GetRequests())
    {
        CommLane  & lane = devices[InterruptTimeline::GetKey (request.event)];

        if (lane.name.empty())
        {
            lane.name      = TextEncoding::NarrowToWide (DeviceEventText::GetSource (request.event));
            lane.restLevel = 0;
            lane.restNote  = L"no request";
            counts[lane.name]++;
        }

        service = timeline.GetService (request);
        end     = request.ended.value_or (std::max (range.second, request.cycle));
        entered = std::min (end, (service != nullptr) ? service->entered : end);

        AddSegment ({ .first = request.cycle, .last = entered, .level = 1, .note = L"requested" }, range, lane);
        AddSegment ({ .first = entered,       .last = end,     .level = 1, .note = L"requested and serviced" }, range, lane);
    }

    for (auto & [key, lane] : devices)
    {
        if (counts[lane.name] > 1)
        {
            lane.name += std::format (L", slot {}", std::get<0> (key));
        }

        lanes.push_back (std::move (lane));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLanes::GetWaits
//
//  The cycles an IRQ was requested and not serviced, in order, with those that
//  overlap as one.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<InterruptLanes::Range> InterruptLanes::GetWaits (const InterruptTimeline & timeline, uint64_t last)
{
    std::vector<Range>        waits;
    const InterruptService  * service = nullptr;
    uint64_t                  end     = 0;



    for (const InterruptRequest & request : timeline.GetRequests())
    {
        service = timeline.GetService (request);
        end     = (service != nullptr) ? service->entered : request.ended.value_or (last);

        if (end <= request.cycle)
        {
            continue;
        }

        if (!waits.empty() && request.cycle <= waits.back().second)
        {
            waits.back().second = std::max (waits.back().second, end);
        }
        else
        {
            waits.push_back ({ request.cycle, end });
        }
    }

    return waits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLanes::MakeMask
//
////////////////////////////////////////////////////////////////////////////////

CommLane InterruptLanes::MakeMask (const InterruptTimeline & timeline, Range range)
{
    CommLane            lane  = { .name = L"Interrupts disabled", .restLevel = 0, .restNote = L"no" };
    std::vector<Range>  waits = GetWaits (timeline, range.second);
    size_t              next  = 0;



    for (const InterruptTimeline::Stretch & stretch : timeline.GetDisabled())
    {
        uint64_t  end = stretch.last.value_or (std::max (range.second, stretch.first));
        uint64_t  at  = stretch.first;

        while (next < waits.size() && waits[next].second <= stretch.first)
        {
            next++;
        }

        for (size_t i = next; i < waits.size() && waits[i].first < end; i++)
        {
            Range  wait = { std::max (waits[i].first, at), std::min (waits[i].second, end) };

            AddSegment ({ .first = at,         .last = wait.first,  .level = 1, .note = L"yes" }, range, lane);
            AddSegment ({ .first = wait.first, .last = wait.second, .level = 1, .note = L"yes, and an IRQ is waiting", .argb = s_kWarningArgb }, range, lane);

            at = std::max (at, wait.second);
        }

        AddSegment ({ .first = at, .last = end, .level = 1, .note = L"yes" }, range, lane);
    }

    return lane;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLanes::GetNote
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InterruptLanes::GetNote (const InterruptService & service)
{
    const wchar_t           * name = (service.kind == InterruptService::Kind::Brk) ? L"BRK" : (service.kind == InterruptService::Kind::Nmi) ? L"NMI" : L"IRQ";
    std::wstring              text = std::format (L"{} at ${:04X}", name, service.pc);
    std::optional<uint64_t>   time = InterruptTimeline::GetHandlerTime (service);



    if (service.target != 0)
    {
        text += std::format (L", handler ${:04X}", service.target);
    }

    if (time.has_value())
    {
        text += L", " + InterruptTimeline::FormatCycles (*time);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLanes::MakeHandler
//
//  A handler that is interrupted goes on after the one over it returns, so the
//  lane is at the level of the newest one that hasn't returned.
//
////////////////////////////////////////////////////////////////////////////////

CommLane InterruptLanes::MakeHandler (const InterruptTimeline & timeline, Range range)
{
    CommLane                              lane  = { .name = kHandlerLane, .restLevel = 0, .restNote = L"no" };
    std::vector<const InterruptService *> open;
    uint64_t                              at    = 0;
    auto                                  addTo = [&] (uint64_t cycle)
    {
        const InterruptService  & service = *open.back();
        uint32_t                  argb    = (service.kind == InterruptService::Kind::Nmi) ? s_kNmiArgb : (service.kind == InterruptService::Kind::Brk) ? s_kBrkArgb : 0;
        uint64_t                  handler = std::clamp (service.handler.value_or (cycle), at, std::max (at, cycle));

        AddSegment ({ .first = at,      .last = handler, .level = service.depth, .note = GetNote (service) + L", before the program's handler", .argb = s_kEntryArgb }, range, lane);
        AddSegment ({ .first = handler, .last = cycle,   .level = service.depth, .note = GetNote (service),                                     .argb = argb         }, range, lane);

        at = std::max (at, cycle);
    };
    auto                                  close = [&] (uint64_t cycle)
    {
        while (!open.empty() && GetEnd (*open.back(), range.second) <= cycle)
        {
            addTo (GetEnd (*open.back(), range.second));
            open.pop_back();
        }
    };



    for (const InterruptService & service : timeline.GetServices())
    {
        if (service.entered >= range.second)
        {
            break;
        }

        close (service.entered);

        if (!open.empty())
        {
            addTo (service.entered);
        }

        at            = std::max (at, service.entered);
        lane.maxLevel = std::max (lane.maxLevel, service.depth);
        open.push_back (&service);
    }

    close (UINT64_MAX);

    lane.label = GetHandlerLabel (timeline, range.first, range.second);

    return lane;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLanes::GetHandlerLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InterruptLanes::GetHandlerLabel (const InterruptTimeline & timeline, uint64_t first, uint64_t last)
{
    constexpr double  kPercent = 100.0;



    return std::format (L"{} {:.1f}%", kHandlerLane, kPercent * GetHandlerShare (timeline, first, last));
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLanes::GetHandlerShare
//
//  A nested handler's cycles are in those of the one it interrupted.
//
////////////////////////////////////////////////////////////////////////////////

double InterruptLanes::GetHandlerShare (const InterruptTimeline & timeline, uint64_t first, uint64_t last)
{
    uint64_t  cycles = 0;
    uint64_t  at     = first;
    uint64_t  end    = 0;



    for (const InterruptService & service : timeline.GetServices())
    {
        if (service.entered >= last)
        {
            break;
        }

        end     = std::min (GetEnd (service, last), last);
        at      = std::max (at, service.entered);
        cycles += (end > at) ? end - at : 0;
        at      = std::max (at, end);
    }

    return (last > first) ? (double) cycles / (double) (last - first) : 0.0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLanes::MakeStack
//
////////////////////////////////////////////////////////////////////////////////

CommLane InterruptLanes::MakeStack (const InterruptTimeline & timeline, Range range)
{
    CommLane  lane = { .name = L"Handler stack", .restLevel = 0, .restNote = L"no handler" };



    for (const InterruptService & service : timeline.GetServices())
    {
        if (service.stackBytes > 0)
        {
            AddSegment ({ .first = service.entered, .last = GetEnd (service, range.second), .level = service.stackBytes, .note = std::format (L"{} bytes at the most", service.stackBytes) }, range, lane);
        }
    }

    for (const CommSegment & segment : lane.segments)
    {
        lane.maxLevel = std::max (lane.maxLevel, segment.level);
    }

    return lane;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLanes::MakeJitter
//
//  The time between two handlers is off from the time between their requests by
//  the difference in their latencies.
//
////////////////////////////////////////////////////////////////////////////////

CommLane InterruptLanes::MakeJitter (const InterruptTimeline & timeline, Range range)
{
    std::map<InterruptTimeline::DeviceKey, uint64_t>  latencies;
    CommLane                                          lane    = { .name = L"Jitter", .restLevel = 0, .restNote = L"no handler of a timer's interrupt" };
    std::optional<uint64_t>                           latency;
    IrqDevice                                         device  = IrqDevice::Unknown;
    int                                               cycles  = 0;



    for (const InterruptRequest & request : timeline.GetRequests())
    {
        InterruptTimeline::DeviceKey  key     = InterruptTimeline::GetKey (request.event);
        const InterruptService      * service = timeline.GetService (request);

        device  = static_cast<IrqDevice> (request.event.chip);
        latency = timeline.GetLatency (request);

        if ((device != IrqDevice::Mockingboard && device != IrqDevice::MouseVbl) || !latency.has_value())
        {
            latencies.erase (key);
            continue;
        }

        if (latencies.contains (key) && request.since.has_value())
        {
            cycles = (int) ((int64_t) *latency - (int64_t) latencies[key]);

            AddSegment ({ .first = *service->handler,
                          .last  = std::max (GetEnd (*service, range.second), *service->handler + GetMarkWidth (range)),
                          .level = std::abs (cycles),
                          .note  = (cycles == 0) ? std::wstring (L"on time") : std::format (L"{} cycles {}", std::abs (cycles), (cycles > 0) ? L"late" : L"early") }, range, lane);
        }

        latencies[key] = *latency;
    }

    for (const CommSegment & segment : lane.segments)
    {
        lane.maxLevel = std::max (lane.maxLevel, segment.level);
    }

    return lane;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLanes::MakeBeam
//
////////////////////////////////////////////////////////////////////////////////

CommLane InterruptLanes::MakeBeam (const InterruptTimeline & timeline, Range range)
{
    constexpr int  kLastScanline = 261;
    CommLane       lane          = { .name = L"Entry scanline", .restLevel = 0, .maxLevel = kLastScanline, .restNote = L"no handler" };



    for (const InterruptService & service : timeline.GetServices())
    {
        AddSegment ({ .first = service.entered,
                      .last  = std::max (GetEnd (service, range.second), service.entered + GetMarkWidth (range)),
                      .level = service.scanline,
                      .note  = std::format (L"{}, cycle {}", service.scanline, service.cycleInLine) }, range, lane);
    }

    return lane;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLanes::GetWarning
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InterruptLanes::GetWarning (const InterruptService & service)
{
    static constexpr std::pair<uint16_t, const wchar_t *>  s_kSwitches[] = { { IoEventLog::kMapRamRd, L"RAMRD" }, { IoEventLog::kMapRamWrt, L"RAMWRT" }, { IoEventLog::kMapAltZp, L"ALTZP" } };
    std::wstring                                           text;
    std::wstring                                           switches;



    if ((service.warnings & InterruptService::kUnclaimed) != 0)
    {
        text = L"an IRQ after its request ended";
    }

    if ((service.warnings & InterruptService::kRepeated) != 0)
    {
        text = L"an IRQ right after an RTI, because the handler didn't end the request";
    }

    if ((service.warnings & InterruptService::kMemory) == 0)
    {
        return text;
    }

    for (const auto & [bit, name] : s_kSwitches)
    {
        if ((service.memory & bit) != 0)
        {
            switches += (switches.empty() ? L"" : L", ") + std::wstring (name);
        }
    }

    return text + (text.empty() ? L"" : L"; ") + L"an interrupt with auxiliary memory on (" + switches + L")";
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLanes::MakeWarning
//
////////////////////////////////////////////////////////////////////////////////

CommLane InterruptLanes::MakeWarning (const InterruptTimeline & timeline, Range range)
{
    CommLane                          lane  = { .name = L"Warnings", .restLevel = 0, .restNote = L"none" };
    std::map<uint64_t, std::wstring>  notes;
    auto                              isIn  = [&] (uint64_t cycle) { return cycle < range.second && cycle + GetMarkWidth (range) > range.first; };
    auto                              note  = [&] (uint64_t cycle, const std::wstring & text) { notes[cycle] += (notes[cycle].empty() ? L"" : L"; ") + text; };



    for (const InterruptRequest & request : timeline.GetRequests())
    {
        if (request.missedAt.has_value() && isIn (*request.missedAt))
        {
            note (*request.missedAt, (request.missed > 1) ? std::format (L"{} missed timer ticks", request.missed) : std::wstring (L"a missed timer tick"));
        }
    }

    for (const InterruptService & service : timeline.GetServices())
    {
        if (service.warnings != 0 && isIn (service.entered))
        {
            note (service.entered, GetWarning (service));
        }
    }

    for (const auto & [cycle, text] : notes)
    {
        AddMark (cycle, range, text, lane);
    }

    for (CommSegment & segment : lane.segments)
    {
        segment.argb = s_kWarningArgb;
    }

    return lane;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLanes::MakeBreaks
//
//  With no name while the log has no BRK, reset, or power cycle.
//
////////////////////////////////////////////////////////////////////////////////

CommLane InterruptLanes::MakeBreaks (const Rows & rows, const InterruptTimeline & timeline, uint64_t before, Range range)
{
    CommLane                          lane     = { .restLevel = 0, .restNote = L"none" };
    std::map<uint64_t, std::wstring>  notes;
    size_t                            end      = LogLanes::GetEnd (rows, before);
    uint64_t                          previous = 0;



    for (const InterruptService & service : timeline.GetServices())
    {
        if (service.kind == InterruptService::Kind::Brk)
        {
            notes[service.entered] = std::format (L"BRK at ${:04X}", service.pc);
        }
    }

    for (size_t i = 0; i < end; i++)
    {
        if (rows[i].kind == DebugLogRowKind::Reset || rows[i].kind == DebugLogRowKind::PowerCycle)
        {
            notes[LogLanes::GetBreakCycle (rows[i], previous)] = (rows[i].kind == DebugLogRowKind::Reset) ? L"reset" : L"power cycle";
        }

        previous = std::max (previous, rows[i].event.cycle);
    }

    if (!notes.empty())
    {
        lane.name = L"BRK and reset";
    }

    for (const auto & [cycle, text] : notes)
    {
        AddMark (cycle, range, text, lane);
    }

    return lane;
}
