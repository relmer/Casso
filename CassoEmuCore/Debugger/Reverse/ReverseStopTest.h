#pragma once

#include "Core/IWatchSink.h"
#include "Debugger/Basic/BasicStopMonitor.h"
#include "Debugger/DiskBreakpointMonitor.h"
#include "Debugger/Reverse/IReverseStopTest.h"

class DebugSession;





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStopTest
//
//  A debug session's breakpoints, memory conditions and watchpoints as the
//  stop test reverse continue replays history with. It reads the session's
//  tables and changes nothing in them: no hit is counted, no stop is
//  recorded, nothing is logged, and the session's own watch sink never sees
//  a replayed access.
//
//  As in a forward run, a read watchpoint passes over the CPU's fetch of the
//  instruction's own bytes and an indexed store's read of its target.
//
//  Disk breakpoints are matched by a listener of the stop test's own, which
//  primes from the record of the snapshot a replay starts from, as the
//  debugger's does after a move through history. An RWTS or driver
//  breakpoint stops at the routine its vector had at that point in the
//  replay: the routines are taken from the vectors when a replay starts,
//  which the cycle count jumping marks, and again after a write to a
//  vector's bytes.
//
//  Applesoft's breakpoints are matched by a monitor of its own as well, its
//  variable entries' values taken from the snapshot a replay starts from. A
//  change made before that snapshot by a statement that ends after it is
//  not seen.
//
//  A stretch can be passed over when every enabled entry that stops is an
//  address breakpoint on pages where no instruction in it started, or a
//  disk breakpoint other than a call while the controller was untouched
//  with its motor stopped. Any other entry that stops, and any watchpoint that stops,
//  has the stretch replayed.
//
////////////////////////////////////////////////////////////////////////////////

class ReverseStopTest : public IReverseStopTest,
                        public IWatchSink
{
public:
    explicit ReverseStopTest (DebugSession & session);

    // IReverseStopTest
    bool              ShouldStopBefore (MachineHost & machine, Word pc) override;
    bool              TakePendingStop  () override;
    IWatchSink      * GetWatchSink     () override { return this; }
    IDisk2EventSink * GetDiskSink      (int bay) override;
    bool              CanStopIn        (const StretchSummary & summary) override;
    bool              TryTakeStop      (uint64_t cycle, StopEvent & ioStop) override;

    // IWatchSink
    void          OnWatchedAccess  (Word address, Byte value, BusAccess access, std::optional<Byte> previous) override;

private:
    bool  TryConsumeCpuOwnRead (Word address);
    void  ResolveRoutines      ();
    void  NoteStop             (StopEvent stop);

    //  The latest stops: one raised where the run began isn't landed on, so
    //  the one before it is needed too.
    static constexpr size_t  kStopsKept = 2;

    DebugSession             & m_session;
    std::optional<WatchHit>    m_pendingHit;
    std::vector<StopEvent>     m_stops;
    Word                       m_fetchPc     = 0;
    Byte                       m_fetchesLeft = 0;       // bit n: the byte at m_fetchPc + n
    std::optional<Word>        m_storeTarget;

    DiskBreakpointMonitor    m_disk;
    BasicStopMonitor         m_basic;
    std::map<int, Word>      m_routines;
    std::vector<Word>        m_vectorBytes;
    std::optional<uint64_t>  m_lastCycle;
};
