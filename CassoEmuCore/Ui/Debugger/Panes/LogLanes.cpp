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

std::pair<size_t, size_t> LogLanes::FindEntries (const Rows & rows, IoLogKind log, size_t anchor, uint64_t before, uint64_t first, uint64_t last)
{
    size_t  from = anchor;
    size_t  to   = anchor;



    if (anchor >= rows.size() || !IsEntry (rows[anchor], log))
    {
        return { 0, 0 };
    }

    while (from > 0 && IsEntry (rows[from - 1], log) && rows[from].event.cycle > first)
    {
        from--;
    }

    while (to < rows.size() && IsEntry (rows[to], log) && rows[to].position < before && rows[to].event.cycle < last)
    {
        to++;
    }

    return { from, std::max (from, to) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogLanes::BuildSwitches
//
////////////////////////////////////////////////////////////////////////////////

void LogLanes::BuildSwitches (
    const Rows               & rows,
    IoLogKind                  log,
    std::span<const Switch>    switches,
    size_t                     anchor,
    uint64_t                   before,
    uint64_t                   first,
    uint64_t                   last,
    std::vector<CommLane>    & outLanes)
{
    std::pair<size_t, size_t>  entries = FindEntries (rows, log, anchor, before, first, last);
    uint64_t                   start   = (first > 0) ? first - 1 : 0;
    uint64_t                   since   = 0;
    bool                       isOn    = false;



    outLanes.assign (switches.size(), CommLane());

    for (size_t lane = 0; lane < outLanes.size(); lane++)
    {
        uint16_t  bit = switches[lane].bit;

        outLanes[lane].name      = switches[lane].name;
        outLanes[lane].restLevel = 0;
        outLanes[lane].restNote  = L"off";

        if (anchor >= rows.size() || !IsEntry (rows[anchor], log))
        {
            continue;
        }

        isOn  = (GetBefore (rows[entries.first].event) & bit) != 0;
        since = start;

        for (size_t i = entries.first; i < entries.second; i++)
        {
            bool  isNowOn = (rows[i].event.length & bit) != 0;

            if (isNowOn == isOn)
            {
                continue;
            }

            if (isOn && rows[i].event.cycle > since)
            {
                outLanes[lane].segments.push_back ({ since, rows[i].event.cycle, 1, L"on" });
            }

            isOn  = isNowOn;
            since = std::max (rows[i].event.cycle, start);
        }

        if (isOn && last > since)
        {
            outLanes[lane].segments.push_back ({ since, last, 1, L"on" });
        }
    }
}
