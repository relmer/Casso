#include "Pch.h"

#include "Ui/Debugger/Panes/LogLanes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LogLanes::IsEntry
//
////////////////////////////////////////////////////////////////////////////////

bool LogLanes::IsEntry (const IoLogRow & row, IoLogKind log)
{
    return row.kind == DebugLogRowKind::Event && IoEventLog::GetLog (row.event.kind) == log;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogLanes::FindEntries
//
////////////////////////////////////////////////////////////////////////////////

std::pair<size_t, size_t> LogLanes::FindEntries (const Rows & rows, IoLogKind log, uint64_t before, uint64_t first, uint64_t last)
{
    size_t  end  = GetEnd   (rows, before);
    size_t  from = FindFrom (rows, log, end, first);
    size_t  to   = FindFrom (rows, log, end, last);
    size_t  back = from;



    while (back > 0 && (from == end || rows[from].event.cycle > first))
    {
        back--;

        if (IsEntry (rows[back], log))
        {
            from = back;
            break;
        }
    }

    if (from == end)
    {
        return { rows.size(), rows.size() };
    }

    return { from, std::max (from, to) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogLanes::GetEnd
//
////////////////////////////////////////////////////////////////////////////////

size_t LogLanes::GetEnd (const Rows & rows, uint64_t before)
{
    return (size_t) std::distance (rows.begin(), std::ranges::partition_point (rows, [before] (const IoLogRow & row) { return row.position < before; }));
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogLanes::FindFrom
//
//  The first entry before row `end` at or after a cycle, or `end`. The entries
//  are in the order of their cycles. A row that isn't one can have no cycle, so
//  the search looks at the entry before it.
//
////////////////////////////////////////////////////////////////////////////////

size_t LogLanes::FindFrom (const Rows & rows, IoLogKind log, size_t end, uint64_t cycle)
{
    size_t  low    = 0;
    size_t  high   = end;
    size_t  middle = 0;
    size_t  entry  = 0;



    while (low < high)
    {
        middle = low + (high - low) / 2;
        entry  = middle;

        while (entry > low && !IsEntry (rows[entry], log))
        {
            entry--;
        }

        if (IsEntry (rows[entry], log) && rows[entry].event.cycle >= cycle)
        {
            high = entry;
        }
        else
        {
            low = middle + 1;
        }
    }

    return FindNextEntry (rows, log, low, end);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogLanes::FindNextEntry
//
////////////////////////////////////////////////////////////////////////////////

size_t LogLanes::FindNextEntry (const Rows & rows, IoLogKind log, size_t from, size_t end)
{
    while (from < end && !IsEntry (rows[from], log))
    {
        from++;
    }

    return from;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogLanes::GetTimes
//
//  A few hundred of the entries, and each that is the first after a power
//  cycle.
//
////////////////////////////////////////////////////////////////////////////////

CommTimeScale LogLanes::GetTimes (const Rows & rows, IoLogKind log, uint64_t before, uint64_t first, uint64_t last)
{
    constexpr uint64_t         kTimes  = 400;
    std::pair<size_t, size_t>  entries = FindEntries (rows, log, before, first, last);
    size_t                     end     = std::min (entries.second + 1, GetEnd (rows, before));
    uint64_t                   step    = (last - first) / kTimes;
    uint64_t                   next    = 0;
    uint64_t                   base    = 0;
    CommTimeScale              scale;



    for (size_t i = entries.first; i < end; i++)
    {
        const IoLogRow  & row = rows[i];

        if (row.kind == DebugLogRowKind::PowerCycle && row.event.cycle >= first && row.event.cycle < last)
        {
            scale.powerCycles.push_back (row.event.cycle);
        }

        if (!IsEntry (row, log))
        {
            continue;
        }

        base = row.event.cycle - std::min (row.event.cycle, row.cycle);

        if (scale.times.empty() || row.event.cycle >= next || base != scale.times.back().base)
        {
            scale.times.push_back ({ row.event.cycle, row.wallTime, base });
            next = row.event.cycle + step;
        }
    }

    return scale;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogLanes::CountParts
//
////////////////////////////////////////////////////////////////////////////////

std::vector<size_t> LogLanes::CountParts (const Rows & rows, IoLogKind log, uint64_t before, uint64_t first, uint64_t last, size_t count)
{
    size_t               end  = GetEnd   (rows, before);
    size_t               from = FindFrom (rows, log, end, first);
    size_t               to   = from;
    double               part = (double) (last - first) / (double) count;
    std::vector<size_t>  parts (count);



    for (size_t i = 0; i < count; i++)
    {
        to       = FindFrom (rows, log, end, first + (uint64_t) std::llround (part * (double) (i + 1)));
        parts[i] = to - from;
        from     = to;
    }

    return parts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogLanes::BuildSwitches
//
//  A reset, a power cycle, or a stretch that can't be rebuilt changes a switch
//  to what the next entry has it at.
//
////////////////////////////////////////////////////////////////////////////////

void LogLanes::BuildSwitches (
    const Rows               & rows,
    IoLogKind                  log,
    std::span<const Switch>    switches,
    uint64_t                   before,
    uint64_t                   first,
    uint64_t                   last,
    std::vector<CommLane>    & outLanes)
{
    std::pair<size_t, size_t>  entries  = FindEntries (rows, log, before, first, last);
    size_t                     end      = GetEnd (rows, before);
    size_t                     next     = 0;
    uint64_t                   start    = (first > 0) ? first - 1 : 0;
    uint64_t                   since    = 0;
    uint64_t                   previous = 0;
    uint64_t                   cycle    = 0;
    bool                       isOn     = false;
    bool                       isNowOn  = false;



    outLanes.assign (switches.size(), CommLane());

    for (size_t lane = 0; lane < outLanes.size(); lane++)
    {
        uint16_t  bit = switches[lane].bit;

        outLanes[lane].name      = switches[lane].name;
        outLanes[lane].restLevel = 0;
        outLanes[lane].restNote  = L"off";

        if (entries.first >= rows.size())
        {
            continue;
        }

        isOn     = (GetBefore (rows[entries.first].event) & bit) != 0;
        since    = start;
        previous = 0;

        for (size_t i = entries.first; i < entries.second; i++)
        {
            if (IsEntry (rows[i], log))
            {
                cycle    = rows[i].event.cycle;
                isNowOn  = (rows[i].event.length & bit) != 0;
                previous = cycle;
            }
            else
            {
                next    = FindNextEntry (rows, log, i, end);
                cycle   = GetBreakCycle (rows[i], previous);
                isNowOn = next < end && (GetBefore (rows[next].event) & bit) != 0;
            }

            if (isNowOn == isOn)
            {
                continue;
            }

            if (isOn && cycle > since)
            {
                outLanes[lane].segments.push_back ({ since, std::min (cycle, last), 1, L"on" });
            }

            isOn  = isNowOn;
            since = std::max (cycle, start);
        }

        if (isOn && last > since)
        {
            outLanes[lane].segments.push_back ({ since, last, 1, L"on" });
        }
    }
}
