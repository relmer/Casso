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

    m_skip = skip;
    m_end  = 0;

    m_awaited.reset();
    Restart (0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowMap::Restart
//
////////////////////////////////////////////////////////////////////////////////

void TraceRowMap::Restart (uint64_t first)
{
    m_filter     = std::make_unique<TraceEntryFilter> (m_skip);
    m_next       = first;
    m_dropped    = 0;
    m_isComplete = false;
    m_isListed   = false;
    m_revision++;

    m_rows.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowMap::DropBefore
//
////////////////////////////////////////////////////////////////////////////////

void TraceRowMap::DropBefore (uint64_t number)
{
    while (!m_rows.empty() && m_rows.front() < number)
    {
        m_rows.pop_front();
        m_dropped++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowMap::IsReadWaiting
//
////////////////////////////////////////////////////////////////////////////////

bool TraceRowMap::IsReadWaiting (const IDebugTarget & target)
{
    uint64_t                  origin = target.GetTraceOrigin();
    std::vector<TraceRecord>  entries;



    if (m_awaited.has_value() && *m_awaited >= origin)
    {
        target.GetTraceWindow ((size_t) (*m_awaited - origin), 1, entries);
    }

    if (entries.empty() || !entries.front().isRebuilding)
    {
        m_awaited.reset();
    }

    return m_awaited.has_value();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowMap::Update
//
//  The map is for the trace's end and its newest entry's cycle. When the
//  entry that was the newest has the same number, the entries after it are
//  added. Any other change, such as a step back, starts the map again. Entries
//  history is rebuilding are waited for.
//
//  While the machine runs, the rows older than the trace has in memory are
//  dropped, so the map doesn't grow. Paused, they are dropped only when the
//  trace no longer has them, so a step doesn't move the rows in the pane.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceRowMap::Update (const IDebugTarget & target, bool isPaused)
{
    uint64_t                  origin    = target.GetTraceOrigin();
    size_t                    total     = target.GetTraceSize();
    size_t                    window    = target.GetTraceWindowLength();
    uint64_t                  end       = origin + total;
    uint64_t                  oldest    = end - std::min (total, window);
    size_t                    count     = 0;
    bool                      isSame    = false;
    bool                      isGrown   = false;
    bool                      isWaiting = false;
    bool                      isNew     = false;
    std::vector<TraceRecord>  entries;



    if (!IsOn() || IsReadWaiting (target))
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

    isSame = m_filter != nullptr && end == m_end && (total == 0 || entries.front().cycles == m_newestCycle);

    if (isSame && m_isComplete)
    {
        return false;
    }

    if (!isSame)
    {
        uint64_t  newest = (total != 0) ? entries.front().cycles : 0;



        if (m_filter != nullptr && m_end > origin && end > m_end && m_next >= oldest)
        {
            target.GetTraceWindow ((size_t) (m_end - 1 - origin), 1, entries);
            isGrown = !entries.empty() && !entries.front().isRebuilding && entries.front().cycles == m_newestCycle;
        }

        if (!isGrown)
        {
            Restart (oldest);
        }

        m_end         = end;
        m_newestCycle = newest;
        m_isComplete  = false;
    }

    DropBefore (isPaused ? origin : oldest);

    count = (size_t) std::min<uint64_t> (kBuildChunk, m_end - m_next);

    if (count != 0)
    {
        target.GetTraceWindow ((size_t) (m_next - origin), count, entries);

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

    m_isComplete = m_next == m_end;
    isNew        = m_isComplete && (isPaused || !m_isListed);
    m_isListed   = m_isListed || m_isComplete;

    return isNew;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowMap::Read
//
//  While the machine runs, the rows are the map's as soon as it was complete
//  once, though it can be some entries behind.
//
////////////////////////////////////////////////////////////////////////////////

TraceRowMap::Window TraceRowMap::Read (const IDebugTarget & target, bool isPaused, std::optional<uint64_t> top, size_t count)
{
    Window    window;
    size_t    last   = 0;
    uint64_t  origin = target.GetTraceOrigin();
    size_t    total  = target.GetTraceSize();
    size_t    tail   = std::min (total, kTailEntries);
    size_t    i      = 0;



    (void) Update (target, isPaused);

    if (m_isComplete || (m_isListed && !isPaused))
    {
        window.total = m_rows.size();
        last         = (window.total > count) ? window.total - count : 0;
        window.first = top.has_value() ? (size_t) std::min<uint64_t> (*top, last) : last;

        GetRows (target, window.first, count, window.entries);

        for (i = 0; i < window.entries.size() && !m_awaited.has_value(); i++)
        {
            m_awaited = window.entries[i].isRebuilding ? std::optional<uint64_t> (m_rows[window.first + i]) : std::nullopt;
        }

        return window;
    }

    target.GetTraceWindow (total - tail, tail, window.entries);

    for (i = 0; i < window.entries.size() && !m_awaited.has_value(); i++)
    {
        m_awaited = window.entries[i].isRebuilding ? std::optional<uint64_t> (origin + total - tail + i) : std::nullopt;
    }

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
    uint64_t                  origin    = target.GetTraceOrigin();
    size_t                    end       = (first < m_rows.size()) ? first + std::min (count, m_rows.size() - first) : first;
    size_t                    at        = first;
    size_t                    next      = 0;
    bool                      isWaiting = false;
    std::vector<TraceRecord>  read;
    TraceRecord               placeholder;



    placeholder.isAvailable  = false;
    placeholder.isRebuilding = true;
    entries.clear();

    while (at < end && !isWaiting)
    {
        uint64_t  from = m_rows[at];



        for (next = at + 1; next < end && m_rows[next] - m_rows[next - 1] <= s_kMostGap; next++)
        {
        }

        if (from >= origin)
        {
            target.GetTraceWindow ((size_t) (from - origin), (size_t) (m_rows[next - 1] - from + 1), read);
        }
        else
        {
            read.clear();
        }

        for (; at < next; at++)
        {
            if (m_rows[at] - from < read.size())
            {
                isWaiting = isWaiting || read[(size_t) (m_rows[at] - from)].isRebuilding;
                entries.push_back (std::move (read[(size_t) (m_rows[at] - from)]));
            }
        }
    }

    if (isWaiting)
    {
        entries.insert (entries.end(), end - at, placeholder);
    }
}
