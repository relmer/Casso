#pragma once

#include "Pch.h"

#include "Core/MachineConfig.h"
#include "Debugger/Events/DebugEventHistory.h"
#include "Debugger/Events/DebugEventJob.h"
#include "Debugger/ITraceHistory.h"

class MachineHost;
class ReverseController;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory
//
//  The instruction trace's depth, from history (FR-198, FR-210 to FR-212):
//  each stretch between keyframes is replayed on a scratch machine with
//  TraceEventProbe, and the most recently rebuilt stretches are cached, so
//  scrolling back and forth replays nothing twice. The cache has at most the
//  window length's entries, or more while a single request covers more.
//
//  The stretches of a request are split among workers, one scratch machine
//  each and at most one per host core, and replayed in parallel.
//
//  The spans end at the machine's position. While the machine runs live,
//  the stretch since the newest keyframe grows with every instruction, so
//  it is left out until the machine stops; the live trace ring covers it
//  while HISTORY is on. A rebuild runs at once while the machine is
//  stopped, and in the background while it runs, so the machine's thread
//  never waits on a replay then.
//
//  Used on the thread that runs the machine.
//
////////////////////////////////////////////////////////////////////////////////

class TraceHistory : public ITraceHistory
{
public:
    static constexpr size_t  kDefaultWindowLength = 1'000'000;

    using IsStoppedFn = std::function<bool()>;

    TraceHistory (MachineHost & machine, DebugEventHistory & history);
    ~TraceHistory() override;

    TraceHistory             (const TraceHistory &) = delete;
    TraceHistory & operator= (const TraceHistory &) = delete;

    //  History begins again; null while recording is off.
    void  Start (ReverseController * controller);
    void  Stop  ();

    //  The stretches rebuilt so far no longer match history: the future
    //  after the machine's position was discarded, or keyframes went.
    void  OnHistoryChanged ();

    //  Takes the stretches a background rebuild finished. True when any
    //  came in.
    bool  Pump ();

    //  Whether the machine is stopped, so a rebuild may run at once.
    void    SetIsStopped    (IsStoppedFn isStopped) { m_isStopped = std::move (isStopped); }

    //  The most entries the cache has between requests.
    void    SetWindowLength (size_t length)         { m_windowLength = std::max<size_t> (length, 1); }
    size_t  GetWindowLength () const                { return m_windowLength; }
    size_t  GetCachedCount  () const                { return m_cachedCount; }

    //  The most workers a rebuild is split among; the host's core count
    //  unless a test sets another.
    void    SetWorkerCount  (size_t count)          { m_workerCount = std::max<size_t> (count, 1); }
    size_t  GetWorkersUsed  () const                { return m_workers.size(); }

    // ITraceHistory
    void      GetSpans         (std::vector<TraceSpan> & outSpans) override;
    bool      TryGetEntries    (uint64_t from, uint64_t to, std::vector<TraceHistoryEntry> & outEntries) override;
    bool      TryGetEntriesNow (uint64_t from, uint64_t to, std::vector<TraceHistoryEntry> & outEntries) override { return TryGetEntries (from, to, outEntries, true); }
    uint64_t  FindCycle        (uint64_t cycle) override;

    TraceSearchOutcome  Search (uint64_t from, const MatchFn & matches, const ProgressFn & progress, uint64_t & outPosition) override;

    void  StartSearch  (uint64_t from, bool isForward, const MatchFn & matches, std::vector<TraceTail> tails) override;
    void  PollSearch   (TraceSearchStatus & outStatus) override;
    void  CancelSearch () override;

private:
    //  One stretch of a background search, replayed and matched on a thread
    //  of its own; the tail's arrives with its entries.
    struct SearchTask
    {
        DebugEventBounds                 bounds;
        uint64_t                         first      = 0;       // the positions searched, [first, last)
        uint64_t                         last       = 0;
        uint64_t                         count      = 0;       // the instructions at them
        bool                             isReplay   = true;
        DebugEventJob                    job;
        std::vector<TraceHistoryEntry>   entries;
        HRESULT                          hr         = S_OK;
        std::optional<uint64_t>          found;
        uint64_t                         foundCycle = 0;
    };

    struct SearchRun
    {
        bool                                       isForward = true;
        uint64_t                                   from      = 0;
        MatchFn                                    matches;
        std::vector<SearchTask>                    pending;            // nearest first
        size_t                                     next      = 0;
        std::vector<SearchTask>                    batch;
        std::vector<std::thread>                   threads;
        std::shared_ptr<std::atomic<size_t>>       done      = std::make_shared<std::atomic<size_t>> (0);
        TraceSearchStatus                          status;
    };
    struct Rebuilt
    {
        DebugEventBounds                 bounds;
        bool                             isUnavailable = false;
        std::vector<TraceHistoryEntry>   entries;      // one for each position of the bounds
    };

    struct Worker;

    using Groups = std::vector<std::vector<DebugEventBounds>>;

    const JamLog  & GetJams () const;

    void       GetBounds     (uint64_t from, uint64_t to, std::vector<DebugEventBounds> & outBounds, bool isWhole = false) const;
    bool       TryGetLive    (DebugEventBounds & outLive) const;
    bool       IsReadable    () const;
    Rebuilt  * Find          (const DebugEventBounds & bounds);
    HRESULT    Rebuild       (const std::vector<DebugEventBounds> & stretches);
    HRESULT    RequestAhead  (const std::vector<DebugEventBounds> & stretches);
    void       Split         (const std::vector<DebugEventBounds> & stretches, Groups & outGroups);
    void       UseWorkers    (size_t count);
    void       CancelWorkers ();
    void       Store         (const DebugEventBounds & bounds, DebugEventStretchResult<CpuTrace::Entry> && result);
    bool       IsStopped     () const;
    bool       TryGetEntries (uint64_t from, uint64_t to, std::vector<TraceHistoryEntry> & outEntries, bool isRebuiltNow);

    TraceSearchOutcome  SearchBatch (uint64_t from, const std::vector<DebugEventBounds> & batch, const MatchFn & matches, uint64_t & outPosition);

    HRESULT      StartSearchBatch ();
    void         EndSearchBatch   ();
    static void  RunSearchTask    (SearchTask & task, Worker * worker, MatchFn matches, bool isForward);
    static void  MakeEntries      (const DebugEventBounds & bounds, DebugEventStretchResult<CpuTrace::Entry> && result, std::vector<TraceHistoryEntry> & outEntries);

    MachineHost                                  & m_machine;
    DebugEventHistory                            & m_history;
    ReverseController                            * m_controller   = nullptr;
    MachineConfig                                  m_config;
    std::wstring                                   m_machineName;
    std::vector<std::unique_ptr<Worker>>           m_workers;
    size_t                                         m_workerCount  = std::max<size_t> (std::thread::hardware_concurrency(), 1);
    std::list<Rebuilt>                             m_rebuilt;                  // most recently used first
    size_t                                         m_cachedCount  = 0;         // entries m_rebuilt has
    size_t                                         m_windowLength = kDefaultWindowLength;
    size_t                                         m_wanted       = 0;         // entries the last request overlapped; the cache is not cut below it
    std::vector<DebugEventBounds>                  m_pending;                  // the background jobs' stretches
    std::vector<uint64_t>                          m_generations;              // the background jobs'
    IsStoppedFn                                    m_isStopped;
    std::vector<std::unique_ptr<Worker>>           m_searchWorkers;            // a background search's, apart from the rebuilds'
    std::unique_ptr<SearchRun>                     m_search;
};
