#include "Pch.h"

#include "Ui/Debugger/Panes/VideoLogRuns.h"

#include "Machines/Apple2/Common/VideoTiming.h"





////////////////////////////////////////////////////////////////////////////////
//
//  VideoLogRuns::MakeKey
//
////////////////////////////////////////////////////////////////////////////////

VideoLogRuns::Key VideoLogRuns::MakeKey (const IoEvent & event, uint32_t scanline)
{
    uint32_t  change = ((uint32_t) event.turnedOn << 16) | event.turnedOff;



    //  Reads of the VBL switch that turned its bit on and off are different
    //  changes.
    if (event.kind == IoEventKind::VblRead)
    {
        change = event.value & IoEventLog::kVblBit;
    }

    return { event.kind, event.address, event.block, change, scanline };
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoLogRuns::IsNext
//
////////////////////////////////////////////////////////////////////////////////

bool VideoLogRuns::IsNext (const IoEvent & event, uint64_t lastCycle)
{
    constexpr uint64_t  kFrame  = VideoTiming::kCyclesPerFrame;
    constexpr uint64_t  kSlack  = VideoTiming::kCyclesPerScanline;
    uint64_t            frames  = (event.kind == IoEventKind::VblRead) ? 2 : 1;
    uint64_t            elapsed = (event.cycle > lastCycle) ? event.cycle - lastCycle : 0;
    bool                isNext  = false;



    for (uint64_t i = 1; i <= frames; i++)
    {
        isNext = isNext || (elapsed + kSlack >= i * kFrame && elapsed <= i * kFrame + kSlack);
    }

    return isNext;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoLogRuns::TryExtend
//
//  Puts the row in the run it is the next of, and returns whether there is
//  one. The run can have been last on the scanline above or below, or at the
//  other end of the frame.
//
////////////////////////////////////////////////////////////////////////////////

bool VideoLogRuns::TryExtend (const IoEvent & event, size_t index)
{
    constexpr uint32_t                         kLines = VideoTiming::kScanlinesPerFrame;
    constexpr uint64_t                         kFrame = VideoTiming::kCyclesPerFrame;
    std::map<Key, std::vector<Run>>::iterator  found;
    std::vector<Run>::iterator                 next;
    Run                                        run;



    for (uint32_t line : { event.scanline, (event.scanline + 1) % kLines, (event.scanline + kLines - 1) % kLines })
    {
        found = m_runs.find (MakeKey (event, line));

        if (found == m_runs.end())
        {
            continue;
        }

        next = std::ranges::find_if (found->second, [&event] (const Run & last) { return IsNext (event, last.lastCycle); });

        if (next == found->second.end())
        {
            continue;
        }

        run = *next;

        found->second.erase (next);
        AddRun (event, run.first, run.firstCycle);

        m_first.push_back  (run.first);
        m_counts.push_back (1);
        m_last.push_back   (index);
        m_last[run.first]   = index;
        m_hasRepeats        = true;
        m_counts[run.first] = 1 + (size_t) ((event.cycle - run.firstCycle + kFrame / 2) / kFrame);
        return true;
    }

    m_first.push_back  (index);
    m_counts.push_back (1);
    m_last.push_back   (index);
    AddRun (event, index, event.cycle);
    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoLogRuns::AddRun
//
//  Adds the run the row is the last of, without the runs there that ended.
//
////////////////////////////////////////////////////////////////////////////////

void VideoLogRuns::AddRun (const IoEvent & event, size_t first, uint64_t firstCycle)
{
    constexpr uint64_t   kEnded = 3 * VideoTiming::kCyclesPerFrame;
    std::vector<Run>   & runs   = m_runs[MakeKey (event, event.scanline)];



    std::erase_if (runs, [&event] (const Run & run) { return event.cycle > run.lastCycle + kEnded; });
    runs.push_back ({ first, firstCycle, event.cycle });
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoLogRuns::Build
//
////////////////////////////////////////////////////////////////////////////////

bool VideoLogRuns::Build (const Rows & rows, uint64_t before, bool isRestart)
{
    size_t  earlier   = 0;
    bool    isChanged = false;



    if (isRestart || rows.size() < m_first.size())
    {
        m_runs.clear();
        m_first.clear();
        m_counts.clear();
        m_last.clear();
        m_hasRepeats = false;
    }

    earlier = m_first.size();

    for (size_t i = earlier; i < rows.size() && rows[i].position < before; i++)
    {
        if (rows[i].kind == DebugLogRowKind::Event)
        {
            isChanged = (TryExtend (rows[i].event, i) && m_first[i] < earlier) || isChanged;
            continue;
        }

        //  A stretch that can't be rebuilt, a reset or a power cycle ends
        //  every run.
        m_runs.clear();
        m_first.push_back  (i);
        m_counts.push_back (1);
        m_last.push_back   (i);
    }

    return isChanged;
}
