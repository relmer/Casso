#include "Pch.h"

#include "Debugger/TraceRowMap.h"

#include "Debugger/IDebugTarget.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowMap::SetSkip
//
////////////////////////////////////////////////////////////////////////////////

void TraceRowMap::SetSkip (const TraceSkip & skip)
{
    if (skip == m_skip)
    {
        return;
    }

    m_skip  = skip;
    m_total = 0;

    Restart (0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowMap::Restart
//
////////////////////////////////////////////////////////////////////////////////

void TraceRowMap::Restart (size_t first)
{
    m_filter     = std::make_unique<TraceEntryFilter> (m_skip);
    m_next       = first;
    m_isComplete = false;
    m_revision++;

    m_rows.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowMap::Update
//
//  The map is for the trace's size and its newest entry's cycle. When the
//  entry that was the newest is where it was, the entries after it are added.
//  Any other change, such as a step back, starts the map again. Entries
//  history is rebuilding are waited for.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceRowMap::Update (const IDebugTarget & target, bool isPaused)
{
    size_t                    total     = target.GetTraceSize();
    size_t                    window    = target.GetTraceWindowLength();
    size_t                    count     = 0;
    bool                      isSame    = false;
    bool                      isGrown   = false;
    bool                      isWaiting = false;
    std::vector<TraceRecord>  entries;



    if (!IsOn() || !isPaused)
    {
        return false;
    }

    if (total != 0)
    {
        target.GetTraceWindow (total - 1, 1, entries);

        if (entries.empty() || entries.front().isRebuilding)
        {
            return false;
        }
    }

    isSame = m_filter != nullptr && total == m_total && (total == 0 || entries.front().cycles == m_newestCycle);

    if (isSame && m_isComplete)
    {
        return false;
    }

    if (!isSame)
    {
        uint64_t  newest = (total != 0) ? entries.front().cycles : 0;



        if (m_isComplete && m_total != 0 && total > m_total && total - m_total <= window)
        {
            target.GetTraceWindow (m_total - 1, 1, entries);
            isGrown = !entries.empty() && !entries.front().isRebuilding && entries.front().cycles == m_newestCycle;
        }

        if (!isGrown)
        {
            Restart ((total > window) ? total - window : 0);
        }

        m_total       = total;
        m_newestCycle = newest;
        m_isComplete  = false;
    }

    count = std::min (kBuildChunk, m_total - m_next);

    if (count != 0)
    {
        target.GetTraceWindow (m_next, count, entries);

        isWaiting = entries.size() != count || std::ranges::any_of (entries, [] (const TraceRecord & record) { return record.isRebuilding; });

        if (isWaiting)
        {
            return false;
        }

        for (const TraceRecord & record : entries)
        {
            if (m_filter->IsPassed (record))
            {
                m_rows.push_back (m_next);
            }

            m_next++;
        }
    }

    m_isComplete = m_next == m_total;
    return m_isComplete;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowMap::Read
//
////////////////////////////////////////////////////////////////////////////////

TraceRowMap::Window TraceRowMap::Read (const IDebugTarget & target, bool isPaused, std::optional<uint64_t> top, size_t count)
{
    Window  window;
    size_t  last  = 0;
    size_t  total = target.GetTraceSize();
    size_t  tail  = std::min (total, kTailEntries);



    (void) Update (target, isPaused);

    if (isPaused && m_isComplete)
    {
        window.total = m_rows.size();
        last         = (window.total > count) ? window.total - count : 0;
        window.first = top.has_value() ? (size_t) std::min<uint64_t> (*top, last) : last;

        GetRows (target, window.first, count, window.entries);
        return window;
    }

    target.GetTraceWindow (total - tail, tail, window.entries);
    TraceEntryFilter (m_skip).Filter (window.entries);

    window.total = window.entries.size();
    window.first = (window.total > count) ? window.total - count : 0;
    window.entries.erase (window.entries.begin(), window.entries.begin() + (ptrdiff_t) window.first);

    return window;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowMap::GetRows
//
////////////////////////////////////////////////////////////////////////////////

void TraceRowMap::GetRows (const IDebugTarget & target, size_t first, size_t count, std::vector<TraceRecord> & entries) const
{
    size_t                    end  = (first < m_rows.size()) ? first + std::min (count, m_rows.size() - first) : first;
    size_t                    at   = first;
    size_t                    next = 0;
    std::vector<TraceRecord>  read;



    entries.clear();

    while (at < end)
    {
        size_t  from = m_rows[at];



        for (next = at + 1; next < end && m_rows[next] - m_rows[next - 1] <= s_kMostGap; next++)
        {
        }

        target.GetTraceWindow (from, m_rows[next - 1] - from + 1, read);

        for (; at < next; at++)
        {
            if (m_rows[at] - from < read.size())
            {
                entries.push_back (std::move (read[m_rows[at] - from]));
            }
        }
    }
}
