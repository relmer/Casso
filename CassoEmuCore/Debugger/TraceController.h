#pragma once

#include "Core/IWatchSink.h"
#include "Debugger/DebugAddress.h"
#include "Debugger/ITraceHistory.h"

class MachineHost;
struct TraceRecord;
struct Reply;
enum class TraceInterrupt;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceController
//
//  The debugger's instruction trace over a machine. On sizes the CPU's trace
//  ring to the window length's entries and publishes every page of the bus to the
//  watched path, with this object as the trace sink, so each instruction's
//  last data access is recorded onto its entry. Off stops recording and puts
//  the bus back on the watch mask; the retained entries stay readable until
//  the trace is turned on again or cleared.
//
//  WITH HISTORY, THE TRACE IS HISTORY'S (FR-198, FR-210): its entries are
//  every instruction history covers, in position order, and an entry's
//  index counts the instructions history covers before it. The ring is only
//  a cache of the newest of them, used while it has an entry for every
//  instruction since it started, so for none once the machine has moved
//  through history; the rest are rebuilt from history. With no history, as
//  in a batch run or with recording off, the trace is the ring's alone.
//
//  While off, neither the CPU nor the bus does any work for the trace: the
//  CPU's gate is false and the bus's watched path holds the watchpoints'
//  pages alone.
//
//  The machine is reached through the host on each call, because a machine
//  switch replaces the CPU and the bus.
//
////////////////////////////////////////////////////////////////////////////////

class TraceController : public IWatchSink
{
public:
    static constexpr size_t  kDefaultWindowLength = 1'000'000;

    explicit TraceController (MachineHost & host) : m_host (host) {}
    ~TraceController() override;

    void    On        ();
    void    Off       ();

    //  A new ring from the machine's position, while the trace is on. A replay's
    //  instructions are added to the ring too, so after a rewind it no longer
    //  matches the machine.
    void    Restart   ();

    //  After a move through history: the ring starts again from the machine's
    //  position when it no longer matches the machine, so a run from there
    //  has its newest instructions in it.
    void    OnHistoryMoved ();

    //  Off, and the retained entries discarded, for a machine switch.
    void    Clear     ();

    bool    IsOn      () const { return m_isOn; }
    size_t  GetSize   () const;

    //  Whether history has instructions, with the trace on or off.
    bool    HasHistory () const;

    //  The instructions that ran ahead of the first entry.
    uint64_t  GetOrigin () const;

    //  The ring's size the next time the trace goes on.
    void    SetWindowLength (size_t length) { m_windowLength = std::max<size_t> (length, 1); }
    size_t  GetWindowLength () const        { return m_windowLength; }

    //  Where older instructions come from; null for none.
    void    SetHistory (ITraceHistory * history) { m_history = history; }

    //  The index of the first entry at or after cycle; false when the trace
    //  cannot find it any faster than a search through its entries would.
    bool    TryFindCycle (uint64_t cycle, size_t & outIndex) const;

    //  The place of the first entry at or after first that matches; entries
    //  from history are rebuilt in order during the search.
    TraceSearchOutcome  Search (size_t first, const ITraceHistory::MatchFn & matches, const ITraceHistory::ProgressFn & progress, size_t & outIndex) const;

    //  A search in the background of the entries from first on, or with
    //  isForward false of those before it, nearest first. PollSearch returns
    //  where it is, and the match's place once found; CancelSearch stops it.
    void    StartSearch  (size_t first, bool isForward, const ITraceHistory::MatchFn & matches);
    void    PollSearch   (TraceSearchStatus & outStatus, size_t & outIndex);
    void    CancelSearch ();

    //  While set, bus accesses are the debugger's own (IN and OUT between
    //  instructions) and are not recorded onto the newest entry.
    void    SetHostAccess (bool isHostAccess) { m_isHostAccess = isHostAccess; }

    //  Up to count entries from first, oldest first, with the raw fields
    //  only: no disassembly and no symbols. With isRebuiltNow, history's
    //  entries are rebuilt before it returns, even while the machine runs.
    void    GetWindow (size_t first, size_t count, std::vector<TraceRecord> & entries, bool isRebuiltNow = false) const;

    //  An entry's raw fields as a record, with no disassembly and no symbols.
    static TraceRecord  MakeRecord (const CpuTrace::Entry & entry);

    // IWatchSink
    void    OnWatchedAccess (Word                  address,
                             Byte                  value,
                             BusAccess             access,
                             std::optional<Byte>   previous) override;

private:
    //  The positions the ring has entries for, oldest first and ending at the
    //  machine's position or at a jam, while it has an entry for every
    //  instruction since it started; false otherwise.
    bool    TryGetRingSpans (std::vector<TraceSpan> & outSpans) const;

    //  The ring's entries newer than history's.
    void    GetTails       (std::vector<TraceTail> & outTails) const;

    //  History's spans and the ring's, joined, oldest first.
    void    GetSpans       (std::vector<TraceSpan> & outSpans) const;

    //  A position's place in the trace, and the reverse.
    size_t    GetIndex    (uint64_t position) const;
    uint64_t  GetPosition (size_t index) const;

    static uint64_t  GetPositionIn (const std::vector<TraceSpan> & spans, size_t index);

    //  The entries of [from, to): the ring's where it has them, history's
    //  before.
    void    AddEntries     (uint64_t from, uint64_t to, std::vector<TraceRecord> & entries, bool isRebuiltNow) const;

    static DebugAddress  MakeSpace (Byte space, Byte bank, Word address, Word resolved);

    //  The interrupt a kIntr* tag is for.
    static TraceInterrupt  GetInterrupt (Byte kind);

    //  The ring's alone, with no history, at once.
    void    SearchRing     (size_t first, bool isForward, const ITraceHistory::MatchFn & matches);

    MachineHost        & m_host;
    ITraceHistory      * m_history      = nullptr;
    size_t               m_windowLength = kDefaultWindowLength;
    uint64_t             m_ringFrom     = 0;        // the machine's position when the ring started
    bool                 m_isOn         = false;
    bool                 m_hasEntries   = false;
    const void         * m_tracedCpu    = nullptr;   // the CPU whose ring On turned on
    bool                 m_isHostAccess = false;
    TraceSearchStatus    m_ringSearch;              // a search with no history, done when started; position is the match's place
};
