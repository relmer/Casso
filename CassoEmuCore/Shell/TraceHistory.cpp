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

    for (std::unique_ptr<Worker> & worker : m_searchWorkers)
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
//  The jams after the machine's position went with the history there.
//
////////////////////////////////////////////////////////////////////////////////

void TraceHistory::OnHistoryChanged()
{
    m_machine.GetRunner().GetJams().DropFrom (m_machine.GetRunner().GetPosition());

    if (m_search != nullptr && m_search->status.outcome == TraceSearchOutcome::Running)
    {
        for (std::unique_ptr<Worker> & worker : m_searchWorkers)
        {
            worker->runner.Cancel();
        }

        EndSearchBatch();
        m_search->status.outcome = TraceSearchOutcome::Canceled;
    }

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
//  History's stretches as one span, up to the machine's position, and the live
//  stretch, joined to them where it continues them, without the positions a
//  jammed CPU counted.
//
////////////////////////////////////////////////////////////////////////////////

void TraceHistory::GetSpans (std::vector<TraceSpan> & outSpans)
{
    uint64_t                              position  = m_machine.GetRunner().GetPosition();
    const std::deque<DebugEventBounds>  * stretches = nullptr;
    std::vector<TraceSpan>                spans;
    DebugEventBounds                      live;



    outSpans.clear();

    if (!IsReadable())
    {
        return;
    }

    stretches = &m_history.GetSynced().GetStretches();

    if (!stretches->empty() && stretches->front().startPosition < position)
    {
        spans.push_back ({ stretches->front().startPosition, std::min (stretches->back().endPosition, position) });
    }

    if (TryGetLive (live))
    {
        if (!spans.empty() && spans.back().to == live.startPosition)
        {
            spans.back().to = live.endPosition;
        }
        else
        {
            spans.push_back ({ live.startPosition, live.endPosition });
        }
    }

    for (const TraceSpan & span : spans)
    {
        GetJams().AddInstructions (span, outSpans);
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
    GetBounds (from, to, bounds, !isRebuiltNow && !IsStopped());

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
                     (uint64_t) std::ranges::count_if (entries, [] (const TraceHistoryEntry & each) { return !each.isAvailable; }) == GetJams().CountIn (bounds[i - 1].startPosition, bounds[i - 1].endPosition);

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
//  TraceHistory::StartSearch
//
//  The stretches to search, nearest to from first, each cut to the side of
//  from searched. The first batch starts at once; PollSearch starts the rest.
//
////////////////////////////////////////////////////////////////////////////////

void TraceHistory::StartSearch (uint64_t from, bool isForward, const MatchFn & matches, std::vector<TraceTail> tails)
{
    HRESULT                         hr       = S_OK;
    std::vector<DebugEventBounds>   bounds;
    std::vector<SearchTask>         tasks;



    CancelSearch();

    m_search                 = std::make_unique<SearchRun>();
    m_search->isForward      = isForward;
    m_search->from           = from;
    m_search->matches        = matches;
    m_search->status.outcome = TraceSearchOutcome::Running;

    GetBounds (isForward ? from : 0, isForward ? UINT64_MAX : from, bounds);

    for (const DebugEventBounds & each : bounds)
    {
        SearchTask  task;



        task.bounds = each;
        task.first  = isForward ? std::max (from, each.startPosition) : each.startPosition;
        task.last   = isForward ? each.endPosition : std::min (from, each.endPosition);

        if (!tails.empty())
        {
            task.last = std::min (task.last, tails.front().from);
        }

        tasks.push_back (std::move (task));
    }

    for (const TraceTail & tail : tails)
    {
        uint64_t    to   = tail.from + tail.entries.size();
        SearchTask  task;



        task.bounds   = { tail.from, to };
        task.first    = isForward ? std::max (from, tail.from) : tail.from;
        task.last     = isForward ? to : std::min (from, to);
        task.isReplay = false;

        for (const CpuTrace::Entry & each : tail.entries)
        {
            task.entries.push_back ({ each, true });
        }

        tasks.push_back (std::move (task));
    }

    if (!isForward)
    {
        std::ranges::reverse (tasks);
    }

    for (SearchTask & task : tasks)
    {
        if (task.first < task.last)
        {
            task.count               = task.last - task.first - GetJams().CountIn (task.first, task.last);
            m_search->status.total  += task.count;
            m_search->pending.push_back (std::move (task));
        }
    }

    hr = StartSearchBatch();
    CHR (hr);

Error:
    if (FAILED (hr))
    {
        m_search->status.outcome = TraceSearchOutcome::Failed;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::PollSearch
//
//  A batch whose threads are all done is searched in order, nearest first,
//  so the first match is the nearest; with none, the next batch starts.
//
////////////////////////////////////////////////////////////////////////////////

void TraceHistory::PollSearch (TraceSearchStatus & outStatus)
{
    HRESULT   hr       = S_OK;
    bool      isDone   = false;
    uint64_t  farthest = 0;



    outStatus = TraceSearchStatus();

    BAIL_OUT_IF (m_search == nullptr, S_OK);

    isDone = m_search->status.outcome == TraceSearchOutcome::Running && m_search->done->load (std::memory_order_acquire) == m_search->batch.size();
    BAIL_OUT_IF (!isDone, S_OK);

    EndSearchBatch();

    for (const SearchTask & task : m_search->batch)
    {
        if (FAILED (task.hr))
        {
            m_search->status.outcome = TraceSearchOutcome::Failed;
            break;
        }

        if (task.found.has_value())
        {
            m_search->status.outcome  = TraceSearchOutcome::Found;
            m_search->status.position = *task.found;
            m_search->status.cycle    = task.foundCycle;
            break;
        }

        m_search->status.searched += task.count;
        farthest                   = m_search->isForward ? task.last - 1 : task.first;

        if (farthest - task.bounds.startPosition < task.entries.size() && task.entries[(size_t) (farthest - task.bounds.startPosition)].isAvailable)
        {
            m_search->status.reached = task.entries[(size_t) (farthest - task.bounds.startPosition)].entry.cycles;
        }
    }

    m_search->batch.clear();

    BAIL_OUT_IF (m_search->status.outcome != TraceSearchOutcome::Running, S_OK);

    if (m_search->next >= m_search->pending.size())
    {
        m_search->status.outcome = TraceSearchOutcome::NotFound;
        BAIL_OUT_IF (true, S_OK);
    }

    hr = StartSearchBatch();
    CHRF (hr, m_search->status.outcome = TraceSearchOutcome::Failed);

Error:
    if (m_search != nullptr)
    {
        outStatus = m_search->status;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::CancelSearch
//
////////////////////////////////////////////////////////////////////////////////

void TraceHistory::CancelSearch()
{
    if (m_search == nullptr)
    {
        return;
    }

    for (std::unique_ptr<Worker> & worker : m_searchWorkers)
    {
        worker->runner.Cancel();
    }

    EndSearchBatch();
    m_search.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::StartSearchBatch
//
//  The next stretches, one for each worker, each on a thread of its own.
//  A stretch in the cache is only matched; the rest have their jobs built
//  here, on the thread that runs the machine, and are replayed there.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TraceHistory::StartSearchBatch()
{
    HRESULT       hr    = S_OK;
    SearchRun   & run   = *m_search;
    size_t        count = std::min (m_workerCount, run.pending.size() - run.next);
    size_t        i     = 0;



    while (m_searchWorkers.size() < count)
    {
        m_searchWorkers.push_back (std::make_unique<Worker>());
        m_searchWorkers.back()->runner.SetMachine (m_config, m_machineName);
    }

    run.batch.assign (std::make_move_iterator (run.pending.begin() + (ptrdiff_t) run.next),
                      std::make_move_iterator (run.pending.begin() + (ptrdiff_t) (run.next + count)));
    run.next += count;
    run.done->store (0, std::memory_order_release);

    for (SearchTask & task : run.batch)
    {
        Rebuilt  * rebuilt = task.isReplay ? Find (task.bounds) : nullptr;



        if (rebuilt != nullptr)
        {
            task.entries  = rebuilt->entries;
            task.isReplay = false;
        }
        else if (task.isReplay)
        {
            hr = m_history.BuildJob ({ task.bounds }, task.job);
            CHR (hr);
        }
    }

    for (i = 0; i < run.batch.size(); i++)
    {
        run.threads.emplace_back ([task = &run.batch[i], worker = m_searchWorkers[i].get(), matches = run.matches, isForward = run.isForward, done = run.done] () mutable
        {
            RunSearchTask (*task, worker, std::move (matches), isForward);
            done->fetch_add (1, std::memory_order_acq_rel);
        });
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::EndSearchBatch
//
////////////////////////////////////////////////////////////////////////////////

void TraceHistory::EndSearchBatch()
{
    if (m_search == nullptr)
    {
        return;
    }

    for (std::thread & thread : m_search->threads)
    {
        thread.join();
    }

    m_search->threads.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::RunSearchTask
//
//  A search thread: the stretch replayed on the worker's scratch machine
//  unless its entries came with it, then its nearest match to the search's
//  start, the first going forward and the last going back.
//
////////////////////////////////////////////////////////////////////////////////

void TraceHistory::RunSearchTask (SearchTask & task, Worker * worker, MatchFn matches, bool isForward)
{
    std::vector<DebugEventStretchResult<CpuTrace::Entry>>  results;
    uint64_t                                               pos      = 0;



    if (task.isReplay)
    {
        worker->probe->Reserve ((size_t) (task.bounds.endPosition - task.bounds.startPosition));

        task.hr = worker->runner.Rebuild (task.job, results);

        if (FAILED (task.hr) || results.empty())
        {
            task.hr = FAILED (task.hr) ? task.hr : E_FAIL;
            return;
        }

        MakeEntries (task.bounds, std::move (results.front()), task.entries);
    }

    for (pos = task.first; pos < task.last; pos++)
    {
        uint64_t                   at    = isForward ? pos : task.first + (task.last - 1 - pos);
        const TraceHistoryEntry  & entry = task.entries[(size_t) (at - task.bounds.startPosition)];



        if (entry.isAvailable && matches (entry.entry))
        {
            task.found      = at;
            task.foundCycle = entry.entry.cycles;
            return;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::MakeEntries
//
//  One entry for each position of the bounds: the result's, at their
//  positions, and an unavailable one for any position it has none for, or
//  for every one when the stretch could not be replayed.
//
////////////////////////////////////////////////////////////////////////////////

void TraceHistory::MakeEntries (
    const DebugEventBounds                       & bounds,
    DebugEventStretchResult<CpuTrace::Entry>    && result,
    std::vector<TraceHistoryEntry>               & outEntries)
{
    bool  isUnavailable = result.isUnavailable || FAILED (result.hr);



    outEntries.assign ((size_t) (bounds.endPosition - bounds.startPosition), TraceHistoryEntry { CpuTrace::Entry {}, false });

    for (const DebugEventEntry<CpuTrace::Entry> & each : result.entries)
    {
        if (!isUnavailable && each.position >= bounds.startPosition && each.position < bounds.endPosition)
        {
            outEntries[(size_t) (each.position - bounds.startPosition)] = { each.event, true };
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::GetJams
//
////////////////////////////////////////////////////////////////////////////////

const JamLog & TraceHistory::GetJams() const
{
    return m_machine.GetRunner().GetJams();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::GetBounds
//
//  The history's stretches that overlap [from, to) up to the machine's
//  position, the one it is in cut there, and the live stretch when it
//  overlaps too. The first is found by a search, so a short window costs the
//  same however long history is. A stretch the CPU was jammed for all of has
//  no instructions, so it is left out.
//
//  With isWhole, the stretch the machine is in isn't cut. A background
//  rebuild of one cut there would be out of date every frame of a replay and
//  never finish.
//
////////////////////////////////////////////////////////////////////////////////

void TraceHistory::GetBounds (
    uint64_t                         from,
    uint64_t                         to,
    std::vector<DebugEventBounds>  & outBounds,
    bool                             isWhole) const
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

        if (bounds.endPosition > position && !isWhole)
        {
            bounds.endPosition = position;
        }

        if (bounds.endPosition > from && GetJams().CountIn (bounds.startPosition, bounds.endPosition) < bounds.endPosition - bounds.startPosition)
        {
            outBounds.push_back (bounds);
        }
    }

    if (TryGetLive (live) && live.startPosition < to && live.endPosition > from && GetJams().CountIn (live.startPosition, live.endPosition) < live.endPosition - live.startPosition)
    {
        outBounds.push_back (live);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHistory::TryGetLive
//
//  After the newest keyframe, the live stretch to the machine's position,
//  unless the machine runs live, so it grows.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceHistory::TryGetLive (DebugEventBounds & outLive) const
{
    const KeyframeStore  & keyframes = m_controller->GetKeyframes();
    uint64_t               position  = m_machine.GetRunner().GetPosition();
    uint64_t               newest    = keyframes.GetArena().GetInfo (keyframes.GetArena().GetCount() - 1).position;
    bool                   isGrowing = m_controller->IsRecordingLive() && !IsStopped();
    bool                   isLive    = newest < position && !isGrowing;



    if (isLive)
    {
        outLive = { newest, position };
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
//  A stretch rebuilt from the start of these bounds to their end or later,
//  made the most recently used.
//
////////////////////////////////////////////////////////////////////////////////

TraceHistory::Rebuilt * TraceHistory::Find (const DebugEventBounds & bounds)
{
    auto  at = std::ranges::find_if (m_rebuilt, [&bounds] (const Rebuilt & each) { return each.bounds.startPosition == bounds.startPosition && each.bounds.endPosition >= bounds.endPosition; });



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
    size_t    limit   = std::max (m_windowLength, m_wanted);



    rebuilt.bounds        = bounds;
    rebuilt.isUnavailable = result.isUnavailable || FAILED (result.hr);
    MakeEntries (bounds, std::move (result), rebuilt.entries);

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
