#include "Pch.h"

#include "Debugger/Reverse/InputJournal.h"
#include "Debugger/Reverse/KeyframeStore.h"
#include "Debugger/Reverse/ReverseController.h"
#include "Devices/ISerialChannel.h"
#include "Shell/DebugEventLogs.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebugEventLogs::DebugEventLogs
//
////////////////////////////////////////////////////////////////////////////////

DebugEventLogs::DebugEventLogs (MachineHost & machine) :
    m_machine (machine),
    m_history (machine),
    m_disk    (m_history, std::make_unique<DiskEventProbe>()),
    m_input   (m_history, std::make_unique<InputEventProbe>())
{
    for (size_t i = 0; i < kIoLogCount; i++)
    {
        IoLogKind  kind  = static_cast<IoLogKind> (i);
        bool       isFew = kind == IoLogKind::Dos || kind == IoLogKind::Device;



        m_io[i] = std::make_unique<Log<IoEvent>> (m_history, std::make_unique<IoEventProbe> (kind), isFew ? kFewCacheEvents : kCacheEvents);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugEventLogs::~DebugEventLogs
//
////////////////////////////////////////////////////////////////////////////////

DebugEventLogs::~DebugEventLogs()
{
    Stop();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Start
//
//  Every cache starts empty at the machine's position, an open pane gets
//  everything again, and the logs' clear marks go. The feed
//  goes on the History slot of the machine as built now.
//
////////////////////////////////////////////////////////////////////////////////

void DebugEventLogs::Start (ReverseController * controller)
{
    uint64_t                  position = 0;
    MachineEventFeed::Caches  caches;



    Stop();

    m_controller = controller;
    position     = m_machine.GetRunner().GetPosition();

    m_history.Attach ((controller != nullptr) ? &controller->GetKeyframes() : nullptr);

    ForEachLog ([this, position] (auto & log)
    {
        log.cache.Reset (position);

        log.isResetDue = log.isOpen;
        log.clearedAt  = 0;
        log.wasCleared = false;

        log.runner.SetMachine (m_machine.GetConfig(), m_machine.GetCurrentMachineName());
    });

    m_trace.Start (controller);
    m_profile.Start (controller);

    caches.disk  = &m_disk.cache;
    caches.input = &m_input.cache;

    for (size_t i = 0; i < kIoLogCount; i++)
    {
        caches.io[i] = &m_io[i]->cache;
    }

    m_feed.AttachToCaches (m_machine, caches, (controller != nullptr) ? controller->GetSpan().GetLoggingPtr() : nullptr);
    m_isStarted = true;

    if (controller != nullptr)
    {
        controller->GetCapturer().SetKeyframeListener (this, [this] (uint64_t at) { OnKeyframe (at); });
        controller->SetLiveListener     (this, [this] (uint64_t at) { OnLive (at); });
        controller->GetKeyframes().SetDropListener (this, [this] (KeyframeDrop drop) { OnDrop (drop); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Stop
//
//  Off the machine and history, before either goes: the feed off the
//  History slot, the listeners off the controller, and every rebuild
//  dropped. Once stopped, a second stop does nothing, so the machine may
//  be gone by then.
//
////////////////////////////////////////////////////////////////////////////////

void DebugEventLogs::Stop()
{
    if (!m_isStarted)
    {
        return;
    }

    m_isStarted = false;

    if (m_controller != nullptr)
    {
        m_controller->GetCapturer().SetKeyframeListener (this, nullptr);
        m_controller->SetLiveListener     (this, nullptr);
        m_controller->GetKeyframes().SetDropListener (this, nullptr);
    }

    m_feed.Detach (m_machine);

    ForEachLog ([] (auto & log)
    {
        log.replayer.OnHistoryCut (0);

        log.wantedBefore = 0;
    });

    m_trace.Stop();
    m_profile.Stop();

    m_controller = nullptr;
    m_history.Attach (nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Pump
//
////////////////////////////////////////////////////////////////////////////////

bool DebugEventLogs::Pump()
{
    ForEachLog ([] (auto & log) { log.replayer.Pump(); });

    return m_trace.Pump();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetOpen
//
//  A pane that opens gets everything in the log in its first delta.
//
////////////////////////////////////////////////////////////////////////////////

void DebugEventLogs::SetOpen (
    DebugLogKind  kind,
    bool          isOpen)
{
    ForLog (kind, [isOpen] (auto & log)
    {
        log.isResetDue = isOpen && !log.isOpen;
        log.isOpen     = isOpen;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ForEachLog
//
////////////////////////////////////////////////////////////////////////////////

template <typename Fn>
void DebugEventLogs::ForEachLog (Fn && fn)
{
    fn (m_disk);
    fn (m_input);

    for (std::unique_ptr<Log<IoEvent>> & log : m_io)
    {
        fn (*log);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ForLog
//
////////////////////////////////////////////////////////////////////////////////

template <typename Fn>
void DebugEventLogs::ForLog (DebugLogKind kind, Fn && fn)
{
    switch (kind)
    {
    case DebugLogKind::Disk:  fn (m_disk);                              break;
    case DebugLogKind::Input: fn (m_input);                             break;
    default:                  fn (GetIoLog (*TryGetIoLogKind (kind)));  break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RequestEarlier
//
//  The pane scrolled to its oldest row: the rows before it are rebuilt and
//  sent as they come in.
//
////////////////////////////////////////////////////////////////////////////////

void DebugEventLogs::RequestEarlier (DebugLogKind kind)
{
    ForLog (kind, [] (auto & log) { log.wantedBefore = log.heldFrom; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DropBefore
//
//  The pane dropped its rows before position: they are rebuilt when it
//  scrolls back to them, as rows before its oldest are.
//
////////////////////////////////////////////////////////////////////////////////

void DebugEventLogs::DropBefore (
    DebugLogKind  kind,
    uint64_t      position)
{
    ForLog (kind, [position] (auto & log)
    {
        if (log.wantedBefore == 0)
        {
            log.heldFrom = std::max (log.heldFrom, position);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsOpen
//
////////////////////////////////////////////////////////////////////////////////

bool DebugEventLogs::IsOpen (DebugLogKind kind) const
{
    switch (kind)
    {
    case DebugLogKind::Disk:  return m_disk.isOpen;
    case DebugLogKind::Input: return m_input.isOpen;
    default:                  return GetIoLog (*TryGetIoLogKind (kind)).isOpen;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TakeDelta
//
////////////////////////////////////////////////////////////////////////////////

bool DebugEventLogs::TakeDelta (DiskLogDelta & outDelta)
{
    return BuildDelta (m_disk, outDelta);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TakeDelta
//
////////////////////////////////////////////////////////////////////////////////

bool DebugEventLogs::TakeDelta (InputLogDelta & outDelta)
{
    return BuildDelta (m_input, outDelta);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TakeDelta
//
//  An I/O log's.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugEventLogs::TakeDelta (DebugLogKind kind, IoLogDelta & outDelta)
{
    std::optional<IoLogKind>  io = TryGetIoLogKind (kind);



    outDelta = IoLogDelta();

    FollowRewind();

    return io.has_value() && BuildDelta (GetIoLog (*io), outDelta);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TakeDeltas
//
//  Each open pane's delta that has anything in it, added to outDeltas;
//  true when any was.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugEventLogs::TakeDeltas (DebugLogDeltas & outDeltas)
{
    DiskLogDelta   disk;
    InputLogDelta  input;
    bool           isAny = false;



    if (TakeDelta (disk))
    {
        outDeltas.disk.push_back (std::move (disk));
        isAny = true;
    }

    if (TakeDelta (input))
    {
        outDeltas.input.push_back (std::move (input));
        isAny = true;
    }

    for (size_t i = 0; i < kIoLogCount; i++)
    {
        IoLogDelta  delta;



        if (TakeDelta (GetDebugLogKind (static_cast<IoLogKind> (i)), delta))
        {
            outDeltas.io[i].push_back (std::move (delta));
            isAny = true;
        }
    }

    return isAny;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyRequest
//
//  An event log pane opened or closed, or sent a request for the rows
//  before its oldest.
//
////////////////////////////////////////////////////////////////////////////////

void DebugEventLogs::ApplyRequest (DebugLogKind kind, const DebugLogRequest & request)
{
    switch (request.kind)
    {
    case DebugLogRequest::Kind::Open:
    case DebugLogRequest::Kind::Close:
        SetOpen (kind, request.kind == DebugLogRequest::Kind::Open);
        break;

    case DebugLogRequest::Kind::Earlier:
        RequestEarlier (kind);
        break;

    case DebugLogRequest::Kind::DropBefore:
        DropBefore (kind, request.from);
        break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CloseAll
//
//  Every pane closed; the logs record on.
//
////////////////////////////////////////////////////////////////////////////////

void DebugEventLogs::CloseAll()
{
    for (const auto & [kind, name] : s_kDebugLogNames)
    {
        SetOpen (kind, false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetWorkQueue
//
////////////////////////////////////////////////////////////////////////////////

void DebugEventLogs::SetWorkQueue (IWorkQueue * queue)
{
    ForEachLog ([queue] (auto & log) { log.runner.SetWorkQueue (queue); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnKeyframe
//
//  A keyframe taken live: the caches end there, and the DOS calls in progress
//  are found again, as a replay from the keyframe finds them.
//
////////////////////////////////////////////////////////////////////////////////

void DebugEventLogs::OnKeyframe (uint64_t position)
{
    EndAt (position);

    m_feed.OnKeyframe();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnLive
//
//  The machine became live at its position: what the caches have from there
//  on was a future a change made in the past discarded. Its state may have
//  been loaded rather than run to, so the I/O decode is seeded again, and a
//  clear mark after the position moves back to it.
//
////////////////////////////////////////////////////////////////////////////////

void DebugEventLogs::OnLive (uint64_t position)
{
    m_powerCycles.clear();
    m_scannedTo = 0;

    EndAt (position);
    m_trace.OnHistoryChanged();

    m_feed.Reseed();

    ForEachLog ([position] (auto & log) { log.clearedAt = std::min (log.clearedAt, position); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  EndAt
//
//  No cached event is from at or after the machine's position. Called when a
//  keyframe is taken and when the machine becomes live.
//
////////////////////////////////////////////////////////////////////////////////

void DebugEventLogs::EndAt (uint64_t position)
{
    ForEachLog ([this, position] (auto & log) { CutBack (log, position); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnDrop
//
//  The newest keyframes go when history is cut at the machine's position,
//  and every keyframe when it is cut back to its start: the stretches
//  rebuilt after the cut go with them.
//
////////////////////////////////////////////////////////////////////////////////

void DebugEventLogs::OnDrop (KeyframeDrop drop)
{
    uint64_t  position = (drop == KeyframeDrop::All) ? 0 : m_machine.GetRunner().GetPosition();



    if (drop == KeyframeDrop::Oldest)
    {
        return;
    }

    ForEachLog ([position] (auto & log) { log.replayer.OnHistoryCut (position); });
    m_trace.OnHistoryChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClearIoLog
//
////////////////////////////////////////////////////////////////////////////////

void DebugEventLogs::ClearIoLog (IoLogKind kind)
{
    Log<IoEvent>  & log = GetIoLog (kind);



    log.clearedAt  = m_machine.GetRunner().GetPosition();
    log.wasCleared = true;

    //  The pane drops its rows and starts again from here.
    log.floor      = log.clearedAt;
    log.isResetDue = log.isOpen;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FollowRewind
//
//  A rewind behind a clear of a log lowers the clear to the
//  machine's position, so what runs from there is listed, and a pane open on
//  the log starts again from it.
//
////////////////////////////////////////////////////////////////////////////////

void DebugEventLogs::FollowRewind()
{
    uint64_t  position = m_machine.GetRunner().GetPosition();



    for (std::unique_ptr<Log<IoEvent>> & log : m_io)
    {
        if (log->wasCleared && position < log->clearedAt)
        {
            log->clearedAt  = position;
            log->floor      = position;
            log->isResetDue = log->isOpen;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetIoEntries
//
//  The newest maxCount entries since the log was cleared: the cache's, and
//  before where the cache is complete, history's, rebuilt here.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DebugEventLogs::GetIoEntries (
    IoLogKind       kind,
    size_t          maxCount,
    IoLogEntries  & outEntries)
{
    HRESULT          hr      = S_OK;
    Log<IoEvent>   & log     = GetIoLog (kind);
    uint64_t         from    = log.clearedAt;
    uint64_t         covered = log.cache.GetCoveredFrom();
    size_t           excess  = 0;



    FollowRewind();

    from                  = log.clearedAt;
    outEntries            = IoLogEntries();
    outEntries.wasCleared = log.wasCleared;
    outEntries.isComplete = covered <= from;

    log.cache.CopySpan (std::max (from, covered), UINT64_MAX, outEntries.entries);

    if (!outEntries.isComplete && outEntries.entries.size() < maxCount)
    {
        hr = RebuildIoBefore (log, from, covered, maxCount - outEntries.entries.size(), outEntries);
        CHR (hr);
    }

    if (outEntries.entries.size() > maxCount)
    {
        excess = outEntries.entries.size() - maxCount;

        outEntries.entries.erase (outEntries.entries.begin(), outEntries.entries.begin() + (ptrdiff_t) excess);
        outEntries.isComplete = false;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RebuildIoBefore
//
//  The stretches of history before position before and after from are
//  rebuilt on this thread, newest first, kListingBatch at a time, until
//  targetCount entries are found, the oldest stretch rebuilt begins at or before
//  from, or kListingBudgetMs pass. The
//  entries found go ahead of those in ioEntries, oldest first. A stretch
//  that cannot be rebuilt is one Unavailable entry.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DebugEventLogs::RebuildIoBefore (
    Log<IoEvent>   & log,
    uint64_t         from,
    uint64_t         before,
    size_t           targetCount,
    IoLogEntries   & ioEntries)
{
    using Clock = std::chrono::steady_clock;

    HRESULT                                        hr         = S_OK;
    std::vector<DebugEventBounds>                  stretches;
    std::vector<DebugEventBounds>                  batch;
    std::vector<DebugEventStretchResult<IoEvent>>  results;
    std::vector<DebugEventEntry<IoEvent>>          older;
    std::vector<DebugEventEntry<IoEvent>>          chunk;
    DebugEventJob                                  job;
    Clock::time_point                              began      = Clock::now();
    size_t                                         next       = 0;
    size_t                                         found      = 0;
    size_t                                         k          = 0;
    uint64_t                                       reached    = before;
    bool                                           isLate     = false;
    bool                                           isFailed   = false;
    bool                                           hasResults = false;



    m_history.GetStretches (stretches);

    next = stretches.size();

    while (next > 0 && stretches[next - 1].startPosition >= before)
    {
        next--;
    }

    log.replayer.Cancel();
    log.runner.WaitForWork();

    while (next > 0 && found < targetCount && reached > from && !isLate && !isFailed)
    {
        batch.clear();
        chunk.clear();

        for (; next > 0 && batch.size() < kListingBatch && stretches[next - 1].endPosition > from; next--)
        {
            batch.push_back (stretches[next - 1]);
        }

        if (batch.empty())
        {
            break;
        }

        hr = m_history.BuildJob (batch, job);
        CHR (hr);

        hr = log.runner.Rebuild (job, results);

        //  A stretch that fails ends the job: the stretches rebuilt before it
        //  are listed, it is an Unavailable entry, and the listing stops there.
        isFailed   = FAILED (hr);
        hasResults = !results.empty();
        CBREx (!isFailed || hasResults, hr);
        hr = S_OK;

        //  The results are newest first; the chunk is built oldest first.
        for (k = results.size(); k > 0; k--)
        {
            const DebugEventStretchResult<IoEvent>  & result = results[k - 1];

            if (result.isUnavailable || FAILED (result.hr))
            {
                chunk.push_back ({ DebugEventEntryKind::Unavailable, std::max (result.startPosition, from), 0, IoEvent {} });
            }

            for (const DebugEventEntry<IoEvent> & entry : result.entries)
            {
                if (entry.position >= from && entry.position < before)
                {
                    chunk.push_back (entry);
                    found++;
                }
            }

            reached = std::min (reached, result.startPosition);
        }

        older.insert (older.begin(), chunk.begin(), chunk.end());

        isLate = Clock::now() - began > std::chrono::milliseconds (kListingBudgetMs);
    }

    ioEntries.entries.insert (ioEntries.entries.begin(), older.begin(), older.end());
    ioEntries.isComplete    = reached <= from;
    ioEntries.isTimeLimited = isLate && !ioEntries.isComplete && found < targetCount;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetWallTime
//
//  The host's clock at a position, from history's keyframes, with the cycle
//  in history's count for a time after the newest keyframe; with no
//  history, the clock now, since an event is sent as soon as it is cached.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DebugEventLogs::GetWallTime (
    uint64_t  position,
    uint64_t  historyCycle) const
{
    FILETIME        now  = {};
    ULARGE_INTEGER  time = {};



    if (m_controller != nullptr && m_controller->GetSpan().IsRecording())
    {
        return m_controller->GetTimeline().GetWallTimeAtPosition (position, historyCycle);
    }

    GetSystemTimeAsFileTime (&now);

    time.LowPart  = now.dwLowDateTime;
    time.HighPart = now.dwHighDateTime;

    return time.QuadPart;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCycleBase
//
//  What history's cycle count adds to the CPU's: the cycles counted before
//  the last power cycle. A machine event's cycle is the CPU's.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DebugEventLogs::GetCycleBase() const
{
    const EmuCpu  * cpu = m_machine.GetCpu();



    return (cpu != nullptr && cpu->GetCycleBasePtr() != nullptr) ? *cpu->GetCycleBasePtr() : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCycleBase
//
//  The same for a journal entry: the cycles counted before the last power
//  cycle ahead of it. With none in the journal, no power cycle has happened
//  since the journal began. With only later ones, the count before the first
//  isn't in the journal, and is taken as 0.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DebugEventLogs::GetCycleBase (size_t journalIndex) const
{
    const InputJournal  & journal = m_machine.GetHostInput().GetJournal();
    size_t                index   = 0;



    for (index = journalIndex; index > journal.GetBeginIndex(); index--)
    {
        if (journal.GetRecord (index - 1).kind == InputKind::PowerCycle)
        {
            return journal.GetRecord (index - 1).cycle;
        }
    }

    for (index = journalIndex; index < journal.GetEndIndex(); index++)
    {
        if (journal.GetRecord (index).kind == InputKind::PowerCycle)
        {
            return 0;
        }
    }

    return GetCycleBase();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetOldest
//
//  The oldest position history can rebuild from, or UINT64_MAX with no
//  history.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DebugEventLogs::GetOldest() const
{
    bool  hasHistory = m_controller != nullptr && m_controller->GetSpan().IsRecording() && m_controller->GetKeyframes().GetArena().GetCount() > 0;



    return hasHistory ? m_controller->GetKeyframes().GetArena().GetInfo (0).position : UINT64_MAX;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CutBack
//
//  The next delta drops the pane's rows from position on, when it has any, and
//  sends the journal's entries from there again: a disk that goes in or comes
//  out is at the position of the keyframe taken for it.
//
////////////////////////////////////////////////////////////////////////////////

template <typename T>
void DebugEventLogs::CutBack (
    Log<T>    & log,
    uint64_t    position)
{
    log.cache.CutBack (position);

    if (log.isOpen && !log.isResetDue)
    {
        log.cutFrom     = std::min (log.cutFrom, position);
        log.sentSerial  = std::min (log.sentSerial, log.cache.GetEndSerial());
        log.sentJournal = std::min (log.sentJournal, FindJournalIndex (position));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildDelta
//
////////////////////////////////////////////////////////////////////////////////

template <typename T>
bool DebugEventLogs::BuildDelta (
    Log<T>            & log,
    DebugLogDelta<T>  & outDelta)
{
    bool  isNeeded = false;
    bool  isWanted = false;



    outDelta = DebugLogDelta<T>();

    if (!log.isOpen)
    {
        return false;
    }

    if (log.isResetDue)
    {
        log.isResetDue   = false;
        log.cutFrom      = DebugLogDelta<T>::kNoCut;
        log.heldFrom     = std::max (log.cache.GetCoveredFrom(), log.floor);
        log.sentSerial   = log.cache.GetFirstSerial();
        log.sentJournal  = FindJournalIndex (log.heldFrom);
        log.wantedBefore = 0;

        //  A log cleared since the cache began sends only what came after.
        for (size_t index = 0; index < log.cache.GetCount() && log.cache.GetAt (index).position < log.floor; index++)
        {
            log.sentSerial++;
        }

        outDelta.isReset = true;
    }

    if (log.cutFrom != DebugLogDelta<T>::kNoCut)
    {
        outDelta.cutFrom = log.cutFrom;
        log.heldFrom     = std::min (log.heldFrom, log.cutFrom);
        log.cutFrom      = DebugLogDelta<T>::kNoCut;
    }

    isWanted = log.wantedBefore != 0;

    SendNewer (log, outDelta);
    SendOlder (log, outDelta);

    outDelta.isOlderClosed = isWanted && log.wantedBefore == 0;

    outDelta.heldFrom     = log.heldFrom;
    outDelta.isAtStart    = log.heldFrom <= GetOldestOf (log);
    outDelta.isRebuilding = log.wantedBefore != 0;

    isNeeded = !outDelta.IsEmpty() ||
               outDelta.heldFrom     != log.sentHeldFrom ||
               outDelta.isAtStart    != log.sentAtStart  ||
               outDelta.isRebuilding != log.sentRebuilding;

    log.sentHeldFrom   = outDelta.heldFrom;
    log.sentAtStart    = outDelta.isAtStart;
    log.sentRebuilding = outDelta.isRebuilding;

    return isNeeded;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SendNewer
//
//  The entries cached since the last delta, with the journal's entries made
//  since, in position order.
//
////////////////////////////////////////////////////////////////////////////////

template <typename T>
void DebugEventLogs::SendNewer (
    Log<T>            & log,
    DebugLogDelta<T>  & outDelta)
{
    InputJournal                     & journal = m_machine.GetHostInput().GetJournal();
    uint64_t                           first   = log.cache.GetFirstSerial();
    size_t                             index   = 0;
    std::vector<DebugEventEntry<T>>    entries;



    //  Entries the ring dropped before they were sent are gone.
    log.sentSerial = std::max (log.sentSerial, first);

    for (index = static_cast<size_t> (log.sentSerial - first); index < log.cache.GetCount(); index++)
    {
        entries.push_back (log.cache.GetAt (index));
    }

    AppendEntries (entries, outDelta.newer);

    log.sentJournal = std::max (log.sentJournal, journal.GetBeginIndex());

    MergeJournal (outDelta.newer, 0, UINT64_MAX, log.sentJournal, journal.GetEndIndex());

    log.sentSerial  = log.cache.GetEndSerial();
    log.sentJournal = journal.GetEndIndex();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SendOlder
//
//  While a request for rows before the pane's oldest is open, requests the
//  stretch there (the replayer fetches more before it), then sends the rows
//  of every rebuilt stretch back from the oldest row in one piece, which
//  closes the request. Nothing is older than where history begins.
//
////////////////////////////////////////////////////////////////////////////////

template <typename T>
void DebugEventLogs::SendOlder (
    Log<T>            & log,
    DebugLogDelta<T>  & outDelta)
{
    HRESULT                          hr       = S_OK;
    uint64_t                         from     = log.heldFrom;
    size_t                           i        = 0;
    bool                             isAtTop  = log.heldFrom <= GetOldestOf (log);
    std::vector<DebugEventBounds>    stretches;
    std::vector<DebugEventEntry<T>>  span;



    BAIL_OUT_IF (log.wantedBefore == 0, S_OK);

    if (isAtTop)
    {
        log.wantedBefore = 0;
        BAIL_OUT_IF (true, S_OK);
    }

    hr = log.replayer.Request (log.heldFrom - 1, log.heldFrom);
    CHR (hr);

    m_history.GetStretches (stretches);

    for (i = stretches.size(); i > 0; i--)
    {
        if (stretches[i - 1].startPosition >= from)
        {
            continue;
        }

        if (!log.replayer.GetSpan (stretches[i - 1].startPosition, from, span))
        {
            break;
        }

        from = stretches[i - 1].startPosition;
    }

    //  A stretch can begin before the log was cleared; nothing from before
    //  then is sent.
    from = std::max (from, log.floor);

    BAIL_OUT_IF (from >= log.heldFrom, S_OK);

    (void) log.replayer.GetSpan (from, log.heldFrom, span);

    AppendEntries (span, outDelta.older);
    MergeJournal  (outDelta.older, from, log.heldFrom, FindJournalIndex (from), FindJournalIndex (log.heldFrom));

    log.heldFrom     = from;
    log.wantedBefore = 0;

Error:
    if (FAILED (hr))
    {
        log.wantedBefore = 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ScanPowerCycles
//
//  The power cycles in the journal's entries made since the last call.
//
////////////////////////////////////////////////////////////////////////////////

void DebugEventLogs::ScanPowerCycles()
{
    const InputJournal  & journal = m_machine.GetHostInput().GetJournal();



    if (m_scannedTo > journal.GetEndIndex())
    {
        m_powerCycles.clear();
        m_scannedTo = 0;
    }

    for (m_scannedTo = std::max (m_scannedTo, journal.GetBeginIndex()); m_scannedTo < journal.GetEndIndex(); m_scannedTo++)
    {
        const InputRecord  & record = journal.GetRecord (m_scannedTo);

        if (record.kind == InputKind::PowerCycle)
        {
            m_powerCycles.push_back ({ record.position, record.cycle });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCycleBaseAt
//
//  The same for an event at a position. The count before the first power cycle
//  in the journal is taken as 0, as it is for a journal entry.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DebugEventLogs::GetCycleBaseAt (uint64_t position)
{
    std::vector<PowerCycle>::const_iterator  after;



    ScanPowerCycles();

    if (m_powerCycles.empty())
    {
        return GetCycleBase();
    }

    after = std::ranges::upper_bound (m_powerCycles, position, {}, &PowerCycle::position);

    return (after != m_powerCycles.begin()) ? std::prev (after)->cycle : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MergeJournal
//
//  The journal's entries in [firstIndex, endIndex) at positions in
//  [from, to) that are rows of this log, merged into rows, which are in
//  position order. An entry goes before an event at its position: it was
//  applied before the instruction there ran.
//
////////////////////////////////////////////////////////////////////////////////

template <typename T>
void DebugEventLogs::MergeJournal (
    std::vector<DebugLogRow<T>>  & rows,
    uint64_t                       from,
    uint64_t                       to,
    size_t                         firstIndex,
    size_t                         endIndex)
{
    InputJournal                 & journal = m_machine.GetHostInput().GetJournal();
    size_t                         index   = 0;
    std::optional<uint64_t>        base;
    std::vector<DebugLogRow<T>>    records;
    std::vector<DebugLogRow<T>>    merged;
    DebugLogRow<T>                 row;



    for (index = firstIndex; index < endIndex; index++)
    {
        const InputRecord  & record = journal.GetRecord (index);

        if (record.position >= from && record.position < to && TryMakeRow (record, row))
        {
            base         = base.has_value() ? base : GetCycleBase (index);
            row.wallTime = GetWallTime (row.position, row.cycle);

            if constexpr (!std::is_same_v<T, InputEvent>)
            {
                row.event.cycle = row.cycle;
            }

            row.cycle -= std::min (*base, row.cycle);

            if constexpr (std::is_same_v<T, InputEvent>)
            {
                row.event.cycle = row.cycle;
            }

            base = (record.kind == InputKind::PowerCycle) ? record.cycle : *base;
            records.push_back (row);
        }
    }

    if (records.empty())
    {
        return;
    }

    merged.reserve (rows.size() + records.size());

    std::ranges::merge (records, rows, std::back_inserter (merged), [] (const DebugLogRow<T> & a, const DebugLogRow<T> & b)
    {
        return a.position < b.position;
    });

    rows = std::move (merged);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppendEntries
//
//  An I/O or disk event's cycle becomes history's count, which a power cycle doesn't
//  start again, so a log's graph has one timeline. The row's is the CPU's.
//
////////////////////////////////////////////////////////////////////////////////

template <typename T>
void DebugEventLogs::AppendEntries (
    const std::vector<DebugEventEntry<T>>  & entries,
    std::vector<DebugLogRow<T>>            & rows)
{
    DebugLogRow<T>  row;
    uint64_t        base = 0;



    for (const DebugEventEntry<T> & entry : entries)
    {
        base = GetCycleBaseAt (entry.position);

        switch (entry.kind)
        {
            case DebugEventEntryKind::Unavailable: row.kind = DebugLogRowKind::Unavailable; break;
            default:                               row.kind = DebugLogRowKind::Event;       break;
        }

        row.position = entry.position;
        row.cycle    = entry.cycle;
        row.wallTime = GetWallTime (entry.position, entry.cycle + base);
        row.event    = entry.event;
        row.data     = entry.data;

        if constexpr (!std::is_same_v<T, InputEvent>)
        {
            row.event.cycle = entry.cycle + base;
        }

        rows.push_back (row);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryMakeRow
//
//  A journal entry as a row: resets and power cycles in every log, and the
//  host's input in the input log. A key's latch is a key down when its
//  strobe is set; a strobe the guest cleared is not host input. A key down
//  entry that clears the line is the last key coming up.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugEventLogs::TryMakeRow (
    const InputRecord  & record,
    DiskLogRow         & outRow)
{
    DiskFileChange  change;
    DiskLoad        load;



    if (DiskLoad::TryRead (record, load))
    {
        MakeRow (record, load, outRow);
        return true;
    }

    if (DiskFileChange::TryRead (record, change))
    {
        MakeRow (record, change, outRow);
        return true;
    }

    return record.kind != InputKind::DiskFileChanged && TryMakeResetRow (record, outRow);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeRow
//
//  A disk that went in or came out, as an event of its type of drive. The
//  slot of a 3.5-inch drive's events is 0, so it is here too.
//
////////////////////////////////////////////////////////////////////////////////

void DebugEventLogs::MakeRow (
    const InputRecord  & record,
    const DiskLoad     & load,
    DiskLogRow         & outRow)
{
    constexpr int8_t   kNoDrive = -1;
    Disk2Event       & event    = outRow.event;



    outRow          = DiskLogRow();
    outRow.position = record.position;
    outRow.cycle    = record.cycle;
    outRow.data     = std::make_shared<const std::vector<Byte>> (load.path.begin(), load.path.end());

    event.category = EventCategory::Controller;

    switch (load.type)
    {
        case DiskLoad::Drive::Floppy525:
            event.type          = load.isLoaded ? Disk2EventType::DiskInserted : Disk2EventType::DiskEjected;
            event.drive         = (int8_t) load.drive;
            event.slot          = (uint8_t) load.slot;
            event.payload.drive = { load.drive };
            return;

        case DiskLoad::Drive::Floppy35:
            event.type             = Disk2EventType::Floppy35;
            event.drive            = (int8_t) load.drive;
            event.payload.floppy35 = { load.isLoaded ? Floppy35Op::Insert : Floppy35Op::Eject, 0, 0, 0 };
            return;

        default:
            break;
    }

    event.type          = Disk2EventType::BlockDrive;
    event.drive         = kNoDrive;
    event.slot          = (uint8_t) load.slot;
    event.payload.block = { 0, 0, (uint8_t) load.drive, GetBlockKind (load.type), load.isLoaded ? BlockDeviceOp::Attach : BlockDeviceOp::Eject, 0 };
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeRow
//
//  A change to a disk's file. The slot and drive are those of its drive's other
//  events.
//
////////////////////////////////////////////////////////////////////////////////

void DebugEventLogs::MakeRow (
    const InputRecord     & record,
    const DiskFileChange  & change,
    DiskLogRow            & outRow)
{
    constexpr int8_t  kNoDrive  = -1;
    bool              isFloppy  = change.type == DiskLoad::Drive::Floppy525 || change.type == DiskLoad::Drive::Floppy35;
    Disk2EventType    driveType = !isFloppy                                  ? Disk2EventType::BlockDrive
                                : change.type == DiskLoad::Drive::Floppy35   ? Disk2EventType::Floppy35
                                                                             : Disk2EventType::FileChanged;



    outRow                    = DiskLogRow();
    outRow.position           = record.position;
    outRow.cycle              = record.cycle;
    outRow.event.category     = EventCategory::Controller;
    outRow.event.type         = Disk2EventType::FileChanged;
    outRow.event.drive        = isFloppy ? (int8_t) change.drive : kNoDrive;
    outRow.event.slot         = (change.type == DiskLoad::Drive::Floppy35) ? (uint8_t) 0 : (uint8_t) change.slot;
    outRow.event.payload.file = { change.modified, (uint8_t) change.action, driveType, GetBlockKind (change.type), (uint8_t) change.drive };
    outRow.data               = std::make_shared<const std::vector<Byte>> (change.path.begin(), change.path.end());
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetBlockKind
//
////////////////////////////////////////////////////////////////////////////////

BlockDeviceKind DebugEventLogs::GetBlockKind (DiskLoad::Drive type)
{
    switch (type)
    {
        case DiskLoad::Drive::ProFile: return BlockDeviceKind::ProFile;
        case DiskLoad::Drive::Sider:   return BlockDeviceKind::Sider;
        default:                       return BlockDeviceKind::Scsi;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryMakeRow
//
////////////////////////////////////////////////////////////////////////////////

bool DebugEventLogs::TryMakeRow (
    const InputRecord  & record,
    IoLogRow           & outRow)
{
    return TryMakeResetRow (record, outRow);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryMakeResetRow
//
//  A reset or a power cycle, the only journal entries the disk, video and
//  sound logs list.
//
////////////////////////////////////////////////////////////////////////////////

template <typename T>
bool DebugEventLogs::TryMakeResetRow (
    const InputRecord  & record,
    DebugLogRow<T>     & outRow)
{
    bool  isRow = record.kind == InputKind::Reset || record.kind == InputKind::PowerCycle;



    outRow          = DebugLogRow<T>();
    outRow.kind     = (record.kind == InputKind::Reset) ? DebugLogRowKind::Reset : DebugLogRowKind::PowerCycle;
    outRow.position = record.position;
    outRow.cycle    = record.cycle;

    return isRow;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryMakeRow
//
////////////////////////////////////////////////////////////////////////////////

bool DebugEventLogs::TryMakeRow (
    const InputRecord  & record,
    InputLogRow        & outRow) const
{
    constexpr Byte  kStrobe = 0x80;
    InputEvent &    event   = outRow.event;
    bool            isRow   = true;



    outRow          = InputLogRow();
    outRow.position = record.position;
    outRow.cycle    = record.cycle;

    event.category = InputEventCategory::Host;
    event.cycle    = record.cycle;

    switch (record.kind)
    {
        case InputKind::Reset:
            outRow.kind = DebugLogRowKind::Reset;
            break;

        case InputKind::PowerCycle:
            outRow.kind = DebugLogRowKind::PowerCycle;
            break;

        case InputKind::KeyLatch:
            isRow                   = (record.value & kStrobe) != 0;
            event.type              = InputEventType::HostKeyDown;
            event.payload.key.ascii = static_cast<uint8_t> (record.value & ~kStrobe);
            break;

        case InputKind::KeyDown:
            isRow      = record.value == 0;
            event.type = InputEventType::HostKeyUp;
            break;

        case InputKind::AutoRepeat:
            event.type              = InputEventType::HostAutoRepeat;
            event.payload.key.ascii = record.value;
            break;

        case InputKind::PasteChar:
            event.type              = InputEventType::HostPaste;
            event.payload.key.ascii = record.value;
            break;

        case InputKind::Paddle:
            event.type               = InputEventType::HostPaddle;
            event.payload.io.address = record.detail;
            event.payload.io.value   = record.value;
            break;

        case InputKind::Button:
            event.type               = InputEventType::HostButton;
            event.payload.io.address = record.detail;
            event.payload.io.value   = record.value;
            break;

        case InputKind::MouseMove:
            event.type              = InputEventType::HostMouseMove;
            event.payload.motion.dx = static_cast<int16_t> (static_cast<int32_t> (record.data >> 32));
            event.payload.motion.dy = static_cast<int16_t> (static_cast<int32_t> (record.data & 0xFFFFFFFF));
            break;

        case InputKind::MouseButton:
            event.type             = InputEventType::HostMouseButton;
            event.payload.io.value = record.value;
            break;

        default:
            isRow = false;
            break;
    }

    return isRow;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindJournalIndex
//
//  The index of the first journal entry at or after position, or the
//  journal's end when none is.
//
////////////////////////////////////////////////////////////////////////////////

size_t DebugEventLogs::FindJournalIndex (uint64_t position) const
{
    const InputJournal  & journal = m_machine.GetHostInput().GetJournal();
    size_t                low     = journal.GetBeginIndex();
    size_t                high    = journal.GetEndIndex();
    size_t                mid     = 0;



    while (low < high)
    {
        mid = low + (high - low) / 2;

        if (journal.GetRecord (mid).position < position)
        {
            low = mid + 1;
        }
        else
        {
            high = mid;
        }
    }

    return low;
}
