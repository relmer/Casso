#pragma once

#include "Pch.h"

#include "Debugger/Reply.h"
#include "Debugger/TraceEntryFilter.h"
#include "Debugger/TraceSkip.h"

class IDebugTarget;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowMap
//
//  The trace pane's rows while it skips routines: the place in
//  the trace of each entry it lists, on the thread that runs the machine.
//
//  While the machine is paused, the newest entries, as many as the trace has
//  in memory, are filtered kBuildChunk at a time, one chunk for each Update,
//  so a full trace doesn't stall the machine's thread. A step adds only its
//  new entries. Until the map is complete, and while the machine runs, the
//  rows are the filtered newest kTailEntries.
//
////////////////////////////////////////////////////////////////////////////////

class TraceRowMap
{
public:
    static constexpr size_t  kBuildChunk  = 50'000;
    static constexpr size_t  kTailEntries = 4'096;

    //  The rows a pane reads at one time: how many there are in all, and the
    //  entries from the row first on.
    struct Window
    {
        size_t                    total = 0;
        size_t                    first = 0;
        std::vector<TraceRecord>  entries;
    };

    void               SetSkip (const TraceSkip & skip);
    const TraceSkip  & GetSkip () const { return m_skip; }

    //  Whether the pane's rows are the map's, not every entry.
    bool    IsOn       () const { return !m_skip.IsEmpty(); }
    bool    IsComplete () const { return m_isComplete; }
    size_t  GetCount   () const { return m_rows.size(); }

    //  Goes up each time rows other than the newest change, so a search
    //  through them is out of date.
    uint64_t  GetRevision () const { return m_revision; }

    //  Filters the next entries. True when the map became complete.
    bool    Update     (const IDebugTarget & target, bool isPaused);

    //  Up to count rows from top, or the newest rows with no top.
    Window  Read       (const IDebugTarget & target, bool isPaused, std::optional<uint64_t> top, size_t count);

    //  The entries of count rows from first on. The map must be complete.
    void    GetRows    (const IDebugTarget & target, size_t first, size_t count, std::vector<TraceRecord> & entries) const;

private:
    //  A gap between two rows' entries up to this is read with them, since
    //  one longer read costs less than two.
    static constexpr size_t  s_kMostGap = 64;

    void  Restart (size_t first);

    TraceSkip                          m_skip;
    std::unique_ptr<TraceEntryFilter>  m_filter;
    std::vector<size_t>                m_rows;
    size_t                             m_next        = 0;       // the next entry to filter
    size_t                             m_total       = 0;       // the trace's size and newest cycle the map is for
    uint64_t                           m_newestCycle = 0;
    bool                               m_isComplete  = false;
    uint64_t                           m_revision    = 0;
};
