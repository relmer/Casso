#include "Pch.h"

#include "Shell/TraceHistory.h"

#include "Debugger/Events/TraceEventProbe.h"
#include "Debugger/Reverse/ReverseController.h"
#include "Shell/MachineHost.h"
#include "Shell/ScratchEventReplayer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MakeProbe
//
//  A runner's probe, and a pointer to it for sizing its ring.
//
////////////////////////////////////////////////////////////////////////////////

static std::unique_ptr<IDebugEventProbe<CpuTrace::Entry>> MakeProbe (TraceEventProbe *& outProbe)
{
    auto  probe = std::make_unique<TraceEventProbe>();



    outProbe = probe.get();
    return probe;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::Worker
//
//  One scratch machine with its trace probe.
//
////////////////////////////////////////////////////////////////////////////////

struct TraceHistory::Worker
{
    TraceEventProbe                        * probe  = nullptr;   // owned by the runner
    ScratchEventReplayer<CpuTrace::Entry>    runner { MakeProbe (probe) };
};





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::TraceHistory
//
////////////////////////////////////////////////////////////////////////////////

TraceHistory::TraceHistory (MachineHost & machine, DebugEventHistory & history) :
    m_machine (machine),
    m_history (history)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::~TraceHistory
//
////////////////////////////////////////////////////////////////////////////////

TraceHistory::~TraceHistory()
{
    Stop();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::Start
//
////////////////////////////////////////////////////////////////////////////////

void TraceHistory::Start (ReverseController * controller)
{
    Stop();

    m_controller  = controller;
    m_config      = m_machine.GetConfig();
    m_machineName = m_machine.GetCurrentMachineName();

    for (std::unique_ptr<Worker> & worker : m_workers)
    {
        worker->runner.SetMachine (m_config, m_machineName);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::Stop
//
////////////////////////////////////////////////////////////////////////////////

void TraceHistory::Stop()
{
    OnHistoryChanged();
    m_controller = nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::OnHistoryChanged
//
////////////////////////////////////////////////////////////////////////////////

void TraceHistory::OnHistoryChanged()
{
    CancelWorkers();
    m_rebuilt.clear();
    m_cachedCount = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::Pump
//
////////////////////////////////////////////////////////////////////////////////

bool TraceHistory::Pump()
{
    DebugEventStretchResult<CpuTrace::Entry>  result;
    bool                                      isAny  = false;



    for (std::unique_ptr<Worker> & worker : m_workers)
    {
        while (worker->runner.TryTakeResult (result))
        {
            auto  bounds    = std::ranges::find_if (m_pending, [&result] (const DebugEventBounds & each) { return each.startPosition == result.startPosition && each.endPosition == result.endPosition; });
            bool  isCurrent = std::ranges::find (m_generations, result.generation) != m_generations.end();



            if (!isCurrent || bounds == m_pending.end())
            {
                continue;
            }

            Store (*bounds, std::move (result));
            isAny = true;
        }
    }

    return isAny;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::GetSpans
//
//  History's runs of stretches with no gap between them, up to the machine's
//  position, and the live stretch, joined to the run it continues. The runs
//  are updated as keyframes come and go, so this costs one step per gap rather
//  than one per keyframe.
//
////////////////////////////////////////////////////////////////////////////////

void TraceHistory::GetSpans (std::vector<TraceSpan> & outSpans)
{
    uint64_t          position = m_machine.GetRunner().GetPosition();
    bool              isJoined = false;
    DebugEventBounds  live;



    outSpans.clear();

    if (!IsReadable())
    {
        return;
    }

    for (const DebugEventBounds & run : m_history.GetSynced().GetRuns())
    {
        if (run.startPosition >= position)
        {
            break;
        }

        outSpans.push_back ({ run.startPosition, std::min (run.endPosition, position) });
        isJoined = !run.hasGapAfter && run.endPosition <= position;
    }

    if (!TryGetLive (live))
    {
        return;
    }

    if (isJoined && outSpans.back().to == live.startPosition)
    {
        outSpans.back().to = live.endPosition;
    }
    else
    {
        outSpans.push_back ({ live.startPosition, live.endPosition });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::TryGetEntries
//
//  The stretches [from, to) overlaps, rebuilt at once while the machine is
//  stopped; while it runs, the ones not rebuilt yet are queued for a
//  background rebuild and this call returns nothing. No stretch the request
//  overlaps is evicted from the cache, however many there are, so a request
//  wider than the window length is met.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceHistory::TryGetEntries (uint64_t from, uint64_t to, std::vector<TraceHistoryEntry> & outEntries)
{
    return TryGetEntries (from, to, outEntries, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::TryGetEntries (rebuilt now or not)
//
//  As TryGetEntries, and with isRebuiltNow the stretches not rebuilt yet are
//  rebuilt at once even while the machine runs.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceHistory::TryGetEntries (uint64_t from, uint64_t to, std::vector<TraceHistoryEntry> & outEntries, bool isRebuiltNow)
{
    HRESULT                        hr      = S_OK;
    std::vector<DebugEventBounds>  bounds;
    std::vector<DebugEventBounds>  missing;
    bool                           isReady = false;



    outEntries.clear();
    GetBounds (from, to, bounds);

    m_wanted = 0;

    for (const DebugEventBounds & each : bounds)
    {
        m_wanted += (size_t) (each.endPosition - each.startPosition);
    }

    //  Newest first, as a job takes them.
    for (auto each = bounds.rbegin(); each != bounds.rend(); ++each)
    {
        if (Find (*each) == nullptr)
        {
            missing.push_back (*each);
        }
    }

    if (!missing.empty() && !isRebuiltNow && !IsStopped())
    {
        hr = RequestAhead (missing);
        IGNORE_RETURN_VALUE (hr, S_OK);
        BAIL_OUT_IF (true, S_OK);
    }

    if (!missing.empty())
    {
        hr = Rebuild (missing);
        CHR (hr);
    }

    for (const DebugEventBounds & each : bounds)
    {
        Rebuilt  * rebuilt = Find (each);
        uint64_t   first   = std::max (from, each.startPosition);
        uint64_t   last    = std::min (to, each.endPosition);



        if (rebuilt == nullptr)
        {
            continue;
        }

        outEntries.insert (outEntries.end(),
                           rebuilt->entries.begin() + (ptrdiff_t) (first - each.startPosition),
                           rebuilt->entries.begin() + (ptrdiff_t) (last  - each.startPosition));
    }

    isReady = outEntries.size() == to - from;

Error:
    if (!isReady)
    {
        outEntries.clear();
    }

    return isReady;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::FindCycle
//
//  The stretch whose keyframe is the last at or before cycle, by the
//  keyframes' cycles, and then the instruction within it; one stretch
//  replayed, not the whole of history.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t TraceHistory::FindCycle (uint64_t cycle)
{
    std::vector<DebugEventBounds>     bounds;
    std::vector<TraceHistoryEntry>    entries;
    const KeyframeStore             * keyframes  = (m_controller != nullptr) ? &m_controller->GetKeyframes() : nullptr;
    size_t                            index      = 0;
    size_t                            i          = 0;
    uint64_t                          found      = UINT64_MAX;
    bool                              isComplete = false;



    GetBounds (0, UINT64_MAX, bounds);

    for (i = bounds.size(); i > 0 && found == UINT64_MAX; i--)
    {
        bool  isFound = keyframes != nullptr && keyframes->GetArena().TryFindByPosition (bounds[i - 1].startPosition, index);



        if (!isFound || keyframes->GetArena().GetInfo (index).cycle > cycle)
        {
            continue;
        }

        //  Rebuilt now even while the machine runs: a search is one stretch,
        //  and taking a stretch not rebuilt yet for one past the cycle would
        //  find the next one's start.
        isComplete = TryGetEntries (bounds[i - 1].startPosition, bounds[i - 1].endPosition, entries, true) &&
                     std::ranges::all_of (entries, [] (const TraceHistoryEntry & each) { return each.isAvailable; });

        auto  at = std::ranges::find_if (entries, [cycle] (const TraceHistoryEntry & each) { return each.isAvailable && each.entry.cycles >= cycle; });

        found = (at != entries.end()) ? bounds[i - 1].startPosition + (uint64_t) (at - entries.begin()) : found;

        //  A cycle after the last instruction of a stretch rebuilt whole is
        //  at the next one's start.
        if (found == UINT64_MAX && isComplete && i < bounds.size())
        {
            found = bounds[i].startPosition;
        }

        break;
    }

    if (found == UINT64_MAX && !bounds.empty() && i == 0)
    {
        found = bounds.front().startPosition;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::Search
//
//  The stretches from the one from is in, a batch at a time, one stretch for
//  each worker, each batch rebuilt in parallel and then searched oldest
//  first, so the first match found is the first in cycle order and no later
//  batch is rebuilt. Progress is reported after each batch, which is where a
//  search can be canceled. The batch being searched stays in the cache
//  whatever the window length.
//
////////////////////////////////////////////////////////////////////////////////

TraceSearchOutcome TraceHistory::Search (uint64_t from, const MatchFn & matches, const ProgressFn & progress, uint64_t & outPosition)
{
    HRESULT                          hr       = S_OK;
    TraceSearchOutcome               outcome  = TraceSearchOutcome::NotFound;
    std::vector<DebugEventBounds>    bounds;
    std::vector<DebugEventBounds>    batch;
    std::vector<DebugEventBounds>    missing;
    uint64_t                         total    = 0;
    uint64_t                         searched = 0;
    size_t                           i        = 0;
    bool                             isGoing  = true;



    GetBounds (from, UINT64_MAX, bounds);

    for (const DebugEventBounds & each : bounds)
    {
        total += each.endPosition - std::max (from, each.startPosition);
    }

    for (i = 0; i < bounds.size() && outcome == TraceSearchOutcome::NotFound; i += batch.size())
    {
        batch.assign (bounds.begin() + (ptrdiff_t) i, bounds.begin() + (ptrdiff_t) std::min (i + m_workerCount, bounds.size()));
        missing.clear();
        m_wanted = 0;

        for (const DebugEventBounds & each : batch)
        {
            m_wanted += (size_t) (each.endPosition - each.startPosition);

            if (Find (each) == nullptr)
            {
                missing.push_back (each);
            }
        }

        if (!missing.empty())
        {
            hr = Rebuild (missing);
            CHR (hr);
        }

        outcome = SearchBatch (from, batch, matches, outPosition);

        for (const DebugEventBounds & each : batch)
        {
            searched += each.endPosition - std::max (from, each.startPosition);
        }

        isGoing = !progress || progress (searched, total);

        if (outcome == TraceSearchOutcome::NotFound && !isGoing)
        {
            outcome = TraceSearchOutcome::Canceled;
        }
    }

Error:
    m_wanted = 0;

    return FAILED (hr) ? TraceSearchOutcome::Failed : outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::SearchBatch
//
//  The batch's rebuilt stretches, oldest first, from from on.
//
////////////////////////////////////////////////////////////////////////////////

TraceSearchOutcome TraceHistory::SearchBatch (
    uint64_t                               from,
    const std::vector<DebugEventBounds>  & batch,
    const MatchFn                        & matches,
    uint64_t                             & outPosition)
{
    for (const DebugEventBounds & each : batch)
    {
        Rebuilt   * rebuilt = Find (each);
        uint64_t    first   = std::max (from, each.startPosition);



        if (rebuilt == nullptr)
        {
            continue;
        }

        for (uint64_t pos = first; pos < each.endPosition; pos++)
        {
            const TraceHistoryEntry  & entry = rebuilt->entries[(size_t) (pos - each.startPosition)];



            if (entry.isAvailable && matches (entry.entry))
            {
                outPosition = pos;
                return TraceSearchOutcome::Found;
            }
        }
    }

    return TraceSearchOutcome::NotFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::GetBounds
//
//  The history's stretches that overlap [from, to) up to the machine's
//  position, the one it is in cut there, and the live stretch when it
//  overlaps too. The first is found by a search, so a short window costs the
//  same however long history is.
//
////////////////////////////////////////////////////////////////////////////////

void TraceHistory::GetBounds (
    uint64_t                         from,
    uint64_t                         to,
    std::vector<DebugEventBounds>  & outBounds) const
{
    uint64_t                    position = m_machine.GetRunner().GetPosition();
    size_t                      i        = 0;
    const KeyframeStretches   * synced   = nullptr;
    DebugEventBounds            live;



    outBounds.clear();

    if (!IsReadable())
    {
        return;
    }

    synced = &m_history.GetSynced();

    for (i = synced->FindFirstEndingAfter (from); i < synced->GetStretches().size(); i++)
    {
        DebugEventBounds  bounds = synced->GetStretches()[i];



        if (bounds.startPosition >= position || bounds.startPosition >= to)
        {
            break;
        }

        if (bounds.endPosition > position)
        {
            bounds.endPosition = position;
            bounds.hasGapAfter = false;
        }

        if (bounds.endPosition > from)
        {
            outBounds.push_back (bounds);
        }
    }

    if (TryGetLive (live) && live.startPosition < to && live.endPosition > from)
    {
        outBounds.push_back (live);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::TryGetLive
//
//  After the newest keyframe, the live stretch to the machine's position,
//  unless the machine runs live, so it grows, or recording is paused at
//  Maximum speed, so it ends somewhere history has no record of.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceHistory::TryGetLive (DebugEventBounds & outLive) const
{
    const KeyframeStore  & keyframes = m_controller->GetKeyframes();
    uint64_t               position  = m_machine.GetRunner().GetPosition();
    uint64_t               newest    = keyframes.GetArena().GetInfo (keyframes.GetArena().GetCount() - 1).position;
    bool                   isGrowing = m_controller->IsRecordingLive() && !IsStopped();
    bool                   isLive    = newest < position && !isGrowing && !m_controller->GetSpan().IsPaused();



    if (isLive)
    {
        outLive = { newest, position, false };
    }

    return isLive;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::IsReadable
//
//  Recording, with at least one keyframe.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceHistory::IsReadable() const
{
    return m_controller != nullptr && m_controller->GetSpan().IsRecording() && m_controller->GetKeyframes().GetArena().GetCount() > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::Find
//
//  A stretch rebuilt with these bounds, made the most recently used.
//
////////////////////////////////////////////////////////////////////////////////

TraceHistory::Rebuilt * TraceHistory::Find (const DebugEventBounds & bounds)
{
    auto  at = std::ranges::find_if (m_rebuilt, [&bounds] (const Rebuilt & each) { return each.bounds.startPosition == bounds.startPosition && each.bounds.endPosition == bounds.endPosition; });



    if (at == m_rebuilt.end())
    {
        return nullptr;
    }

    m_rebuilt.splice (m_rebuilt.begin(), m_rebuilt, at);

    return &m_rebuilt.front();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::Rebuild
//
//  Now, with the stretches split among the workers: the first group on this
//  thread and each other group on a separate thread, every one on a
//  separate scratch machine. Any background job is dropped first, since a runner
//  replays one job at a time.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TraceHistory::Rebuild (const std::vector<DebugEventBounds> & stretches)
{
    using Results = std::vector<DebugEventStretchResult<CpuTrace::Entry>>;

    HRESULT                     hr      = S_OK;
    Groups                      groups;
    std::vector<DebugEventJob>  jobs;
    std::vector<Results>        results;
    std::vector<HRESULT>        hrs;
    std::vector<std::thread>    threads;
    size_t                      i       = 0;
    size_t                      j       = 0;



    CancelWorkers();
    Split (stretches, groups);

    UseWorkers (groups.size());


    jobs.resize    (groups.size());
    results.resize (groups.size());
    hrs.assign     (groups.size(), S_OK);

    for (i = 0; i < groups.size(); i++)
    {
        for (const DebugEventBounds & each : groups[i])
        {
            m_workers[i]->probe->Reserve ((size_t) (each.endPosition - each.startPosition));
        }

        hr = m_history.BuildJob (groups[i], jobs[i]);
        CHR (hr);
    }

    for (i = 1; i < groups.size(); i++)
    {
        threads.emplace_back ([this, i, &jobs, &results, &hrs] { hrs[i] = m_workers[i]->runner.Rebuild (jobs[i], results[i]); });
    }

    hrs[0] = m_workers[0]->runner.Rebuild (jobs[0], results[0]);

    for (std::thread & thread : threads)
    {
        thread.join();
    }

    for (i = 0; i < groups.size(); i++)
    {
        for (j = 0; j < results[i].size() && j < groups[i].size(); j++)
        {
            Store (groups[i][j], std::move (results[i][j]));
        }
    }

    for (HRESULT each : hrs)
    {
        CHR (each);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::RequestAhead
//
//  Background jobs for the stretches, split among the workers, unless the
//  ones running already have them.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TraceHistory::RequestAhead (const std::vector<DebugEventBounds> & stretches)
{
    HRESULT        hr  = S_OK;
    Groups         groups;
    DebugEventJob  job;
    size_t         i   = 0;



    BAIL_OUT_IF (stretches == m_pending, S_OK);

    CancelWorkers();
    Split (stretches, groups);

    UseWorkers (groups.size());


    m_pending = stretches;

    for (i = 0; i < groups.size(); i++)
    {
        for (const DebugEventBounds & each : groups[i])
        {
            m_workers[i]->probe->Reserve ((size_t) (each.endPosition - each.startPosition));
        }

        hr = m_history.BuildJob (groups[i], job);
        CHR (hr);

        m_generations.push_back (job.generation);

        hr = m_workers[i]->runner.Submit (std::make_shared<const DebugEventJob> (std::move (job)));
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::Split
//
//  The stretches in runs that follow one another, newest first, one for each
//  worker, with about as many instructions in each, and no more runs than
//  stretches.
//
////////////////////////////////////////////////////////////////////////////////

void TraceHistory::Split (const std::vector<DebugEventBounds> & stretches, Groups & outGroups)
{
    std::vector<DebugEventBounds>  ordered = stretches;
    uint64_t                       total   = 0;
    uint64_t                       each    = 0;
    uint64_t                       added   = 0;
    size_t                         count   = std::min (m_workerCount, stretches.size());



    outGroups.clear();

    //  Newest first, as a job takes them: a job's inputs start at its last
    //  stretch's keyframe.
    std::ranges::sort (ordered, [] (const DebugEventBounds & a, const DebugEventBounds & b) { return a.startPosition > b.startPosition; });

    for (const DebugEventBounds & stretch : ordered)
    {
        total += stretch.endPosition - stretch.startPosition;
    }

    each = (count > 0) ? (total + count - 1) / count : 0;

    for (const DebugEventBounds & stretch : ordered)
    {
        if (outGroups.empty() || (added >= each && outGroups.size() < count))
        {
            outGroups.emplace_back();
            added = 0;
        }

        outGroups.back().push_back (stretch);
        added += stretch.endPosition - stretch.startPosition;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::UseWorkers
//
//  Adds workers until there are count, each set to the configuration of the
//  machine being debugged.
//
////////////////////////////////////////////////////////////////////////////////

void TraceHistory::UseWorkers (size_t count)
{
    while (m_workers.size() < count)
    {
        m_workers.push_back (std::make_unique<Worker>());
        m_workers.back()->runner.SetMachine (m_config, m_machineName);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::CancelWorkers
//
//  Every background job stops, and the results not taken are dropped.
//
////////////////////////////////////////////////////////////////////////////////

void TraceHistory::CancelWorkers()
{
    for (std::unique_ptr<Worker> & worker : m_workers)
    {
        worker->runner.Cancel();
    }

    for (std::unique_ptr<Worker> & worker : m_workers)
    {
        worker->runner.WaitForWork();
    }

    m_pending.clear();
    m_generations.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::Store
//
//  One entry for each position of the bounds: the probe's, at their
//  positions, and an unavailable one for any position it has none for. The
//  least recently used stretches go while the cache has more than the window
//  length's entries, or than the last request's when that is more.
//
////////////////////////////////////////////////////////////////////////////////

void TraceHistory::Store (const DebugEventBounds & bounds, DebugEventStretchResult<CpuTrace::Entry> && result)
{
    Rebuilt   rebuilt;
    uint64_t  length  = bounds.endPosition - bounds.startPosition;
    size_t    limit   = std::max (m_windowLength, m_wanted);



    rebuilt.bounds        = bounds;
    rebuilt.isUnavailable = result.isUnavailable || FAILED (result.hr);
    rebuilt.entries.assign ((size_t) length, TraceHistoryEntry { CpuTrace::Entry {}, false });

    for (const DebugEventEntry<CpuTrace::Entry> & each : result.entries)
    {
        if (!rebuilt.isUnavailable && each.position >= bounds.startPosition && each.position < bounds.endPosition)
        {
            rebuilt.entries[(size_t) (each.position - bounds.startPosition)] = { each.event, true };
        }
    }

    m_cachedCount += rebuilt.entries.size();
    m_rebuilt.push_front (std::move (rebuilt));

    while (m_cachedCount > limit && m_rebuilt.size() > 1)
    {
        m_cachedCount -= m_rebuilt.back().entries.size();
        m_rebuilt.pop_back();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::IsStopped
//
////////////////////////////////////////////////////////////////////////////////

bool TraceHistory::IsStopped() const
{
    return !m_isStopped || m_isStopped();
}
