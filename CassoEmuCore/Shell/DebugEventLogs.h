#pragma once

#include "Pch.h"

#include "Debugger/Events/DebugEventCache.h"
#include "Debugger/Events/DebugEventHistory.h"
#include "Debugger/Events/DebugEventReplayer.h"
#include "Debugger/Events/DebugLogDelta.h"
#include "Debugger/Events/IIoEventSource.h"
#include "Debugger/Events/MachineEventFeed.h"
#include "Debugger/Reverse/DiskFileChange.h"
#include "Debugger/Reverse/KeyframeStore.h"
#include "Shell/ScratchEventReplayer.h"
#include "Shell/ProfileHistory.h"
#include "Shell/TraceHistory.h"

class MachineHost;
class ReverseController;





////////////////////////////////////////////////////////////////////////////////
//
//  DebugEventLogs
//
//  The disk log, the input log, and the I/O logs (IoLogKind): each
//  an event cache the running machine's History slot feeds from the start of
//  the session, a rebuild of older stretches on a scratch machine, and what
//  was sent to its pane. VIDEOLOG and SOUNDLOG also list the video and sound
//  logs through IIoEventSource, with history rebuilt on the calling thread
//  for each listing. Clearing one of those hides its entries before the
//  machine's position from the command and the pane alike: the pane starts
//  again from there, and asks for nothing older.
//
//  The caches take events only while the machine is live and recording, so
//  nothing the machine does replaying history goes in. Each time the
//  machine becomes live both caches are cut back to its position, which
//  drops the future a change made in the past discarded; when keyframes go
//  with it, the rebuilt stretches after the cut go too.
//
//  A pane open on a log is sent deltas: everything in the cache when it
//  opens, then each event as it is cached, and older rows rebuilt from
//  history after a request for the rows before its oldest. The input log's
//  host input, and both logs' resets and power cycles, come from the input
//  journal's entries, in position order with the events.
//
//  Used on the thread that runs the machine.
//
////////////////////////////////////////////////////////////////////////////////

class DebugEventLogs : public IIoEventSource
{
public:
    //  The events a log's cache has room for. The logs whose devices are used
    //  seldom, or a call at a time, have less.
    static constexpr size_t  kCacheEvents    = 65536;
    static constexpr size_t  kFewCacheEvents = 16384;

    //  Stretches rebuilt at a time for a listing, and how long a listing may
    //  spend rebuilding before it stops and reports what it found.
    static constexpr size_t    kListingBatch    = 32;
    static constexpr uint64_t  kListingBudgetMs = 5000;

    explicit DebugEventLogs (MachineHost & machine);
    ~DebugEventLogs();

    DebugEventLogs             (const DebugEventLogs &) = delete;
    DebugEventLogs & operator= (const DebugEventLogs &) = delete;

    //  History begins again at the machine's position: after a machine is
    //  built, a state is loaded, or recording is turned on or off. The
    //  controller is null while recording is off; the caches then take
    //  every event.
    void  Start (ReverseController * controller);
    void  Stop  ();

    //  Takes the stretches rebuilt since the last call. True when the trace's
    //  history took any, so its pane is built again.
    bool  Pump  ();

    //  The instruction trace's depth, from the same history.
    TraceHistory &  GetTraceHistory () { return m_trace; }

    //  The profile built from the same history.
    ProfileHistory &  GetProfileHistory () { return m_profile; }

    void  SetOpen        (DebugLogKind kind, bool isOpen);
    void  RequestEarlier (DebugLogKind kind);
    void  DropBefore     (DebugLogKind kind, uint64_t position);
    bool  IsOpen         (DebugLogKind kind) const;

    //  What changed for an open pane since the last call; an empty delta
    //  while closed. True when the delta has anything for the pane: a row
    //  added or dropped, or a change to where its rows start or to whether
    //  more are being rebuilt.
    bool  TakeDelta (DiskLogDelta & outDelta);
    bool  TakeDelta (InputLogDelta & outDelta);
    bool  TakeDelta (DebugLogKind kind, IoLogDelta & outDelta);

    //  Every open pane's delta that has anything in it; true when any did.
    bool  TakeDeltas (DebugLogDeltas & outDeltas);

    //  A pane's request, as the debugger window sends it, and every pane closed.
    void  ApplyRequest (DebugLogKind kind, const DebugLogRequest & request);
    void  CloseAll     ();

    const DebugEventCache<Disk2Event>  & GetDiskCache    () const { return m_disk.cache; }
    const DebugEventCache<InputEvent>  & GetInputCache   () const { return m_input.cache; }
    const DebugEventCache<IoEvent>     & GetIoCache      (IoLogKind kind) const { return GetIoLog (kind).cache; }
    const DebugEventCache<IoEvent>     & GetVideoCache   () const { return GetIoCache (IoLogKind::Video); }
    const DebugEventCache<IoEvent>     & GetSoundCache   () const { return GetIoCache (IoLogKind::Sound); }
    const DebugEventCache<IoEvent>     & GetSerialCache  () const { return GetIoCache (IoLogKind::Serial); }
    const DebugEventCache<IoEvent>     & GetNetworkCache () const { return GetIoCache (IoLogKind::Network); }

    // IIoEventSource
    void     ClearIoLog   (IoLogKind kind) override;
    HRESULT  GetIoEntries (IoLogKind kind, size_t maxCount, IoLogEntries & outEntries) override;

    //  Test seam: rebuilds on the given queue in place of a pool thread.
    void  SetWorkQueue (IWorkQueue * queue);

private:
    template <typename T>
    struct Log
    {
        Log (IDebugEventHistory & history, std::unique_ptr<IDebugEventProbe<T>> probe, size_t cacheEvents = kCacheEvents)
            : cache    (cacheEvents),
              runner   (std::move (probe)),
              replayer (cache, history, runner)
        {
        }

        DebugEventCache<T>       cache;
        ScratchEventReplayer<T>  runner;
        DebugEventReplayer<T>    replayer;

        bool                     isOpen       = false;
        bool                     isResetDue   = false;   // the pane gets everything again
        uint64_t                 cutFrom      = DebugLogDelta<T>::kNoCut;
        uint64_t                 sentSerial   = 0;       // the cache's entries before this serial were sent
        size_t                   sentJournal  = 0;       // and the journal's entries before this index
        uint64_t                 heldFrom     = 0;       // the pane's rows start here
        uint64_t                 wantedBefore = 0;       // the pane's request for the rows before this; 0 for none

        uint64_t                 sentHeldFrom   = UINT64_MAX;   // the last delta sent to the pane
        bool                     sentAtStart    = false;
        bool                     sentRebuilding = false;
        uint64_t                 floor          = 0;            // no row before this, since the log was cleared
        uint64_t                 clearedAt      = 0;            // what a listing begins at
        bool                     wasCleared     = false;
    };

    Log<IoEvent>        & GetIoLog (IoLogKind kind)       { return *m_io[static_cast<size_t> (kind)]; }
    const Log<IoEvent>  & GetIoLog (IoLogKind kind) const { return *m_io[static_cast<size_t> (kind)]; }

    //  Calls fn with every log.
    template <typename Fn>
    void      ForEachLog   (Fn && fn);

    //  Calls fn with the log of that kind.
    template <typename Fn>
    void      ForLog       (DebugLogKind kind, Fn && fn);

    //  Where a log's rows can go back to: where history begins, or where the
    //  log was cleared when that is later.
    template <typename T>
    uint64_t  GetOldestOf  (const Log<T> & log) const { return std::max (GetOldest(), log.floor); }

    void      OnKeyframe      (uint64_t position);
    void      OnLive          (uint64_t position);
    void      EndAt           (uint64_t position);
    void      FollowRewind    ();
    void      OnDrop          (KeyframeDrop drop);
    uint64_t  GetWallTime     (uint64_t position, uint64_t historyCycle) const;
    uint64_t  GetCycleBase    () const;
    uint64_t  GetCycleBase    (size_t journalIndex) const;
    uint64_t  GetCycleBaseAt  (uint64_t position);
    void      ScanPowerCycles ();
    uint64_t  GetOldest       () const;

    template <typename T>
    void      CutBack      (Log<T> & log, uint64_t position);

    template <typename T>
    bool      BuildDelta   (Log<T> & log, DebugLogDelta<T> & outDelta);

    template <typename T>
    void      SendNewer    (Log<T> & log, DebugLogDelta<T> & outDelta);

    template <typename T>
    void      SendOlder    (Log<T> & log, DebugLogDelta<T> & outDelta);

    template <typename T>
    void      MergeJournal (std::vector<DebugLogRow<T>> & rows, uint64_t from, uint64_t to, size_t firstIndex, size_t endIndex);

    template <typename T>
    void      AppendEntries (const std::vector<DebugEventEntry<T>> & entries, std::vector<DebugLogRow<T>> & rows);

    static bool  TryMakeRow (const InputRecord & record, DiskLogRow & outRow);
    static void  MakeRow    (const InputRecord & record, const DiskLoad & load, DiskLogRow & outRow);
    static void  MakeRow    (const InputRecord & record, const DiskFileChange & change, DiskLogRow & outRow);
    bool         TryMakeRow (const InputRecord & record, InputLogRow & outRow) const;
    static bool  TryMakeRow (const InputRecord & record, IoLogRow & outRow);

    //  A hard disk's; SCSI for a floppy drive.
    static BlockDeviceKind  GetBlockKind (DiskLoad::Drive type);

    template <typename T>
    static bool  TryMakeResetRow (const InputRecord & record, DebugLogRow<T> & outRow);

    size_t    FindJournalIndex (uint64_t position) const;

    HRESULT   RebuildIoBefore  (Log<IoEvent> & log, uint64_t from, uint64_t before, size_t targetCount, IoLogEntries & ioEntries);

    //  A power cycle in the journal: its position, and the cycles in history's
    //  count before it.
    struct PowerCycle
    {
        uint64_t  position = 0;
        uint64_t  cycle    = 0;
    };

    MachineHost        & m_machine;
    ReverseController  * m_controller     = nullptr;

    //  Those in the journal's entries before m_scannedTo.
    std::vector<PowerCycle>  m_powerCycles;
    size_t                   m_scannedTo = 0;

    bool                 m_isStarted      = false;
    DebugEventHistory    m_history;
    MachineEventFeed     m_feed;
    Log<Disk2Event>      m_disk;
    Log<InputEvent>      m_input;
    TraceHistory         m_trace          { m_machine, m_history };
    ProfileHistory       m_profile        { m_machine, m_history };

    //  By IoLogKind.
    std::array<std::unique_ptr<Log<IoEvent>>, kIoLogCount>  m_io;
};
