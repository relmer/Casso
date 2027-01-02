#pragma once

#include "Core/IWatchSink.h"
#include "Debugger/DebugAddress.h"
#include "Debugger/DebugExpressionEvaluator.h"
#include "Debugger/EffectiveAddress.h"
#include "Debugger/IDebugTarget.h"
#include "Debugger/ProcessorAddress.h"

class BreakpointTable;
class IDebugExpressionContext;





////////////////////////////////////////////////////////////////////////////////
//
//  Watchpoint
//
//  processor is the one whose addresses first and last are, and whose registers
//  the condition reads. An access to that memory by either processor is a hit.
//
////////////////////////////////////////////////////////////////////////////////

struct Watchpoint
{
    int                          id              = 0;
    WatchAccess                  access          = WatchAccess::ReadWrite;
    DebugProcessor               processor       = DebugProcessor::M6502;
    Word                         first           = 0;
    Word                         last            = 0;
    WatchMode                    mode            = WatchMode::After;
    Expression                   condition;                              // IF: evaluated only on a hit
    bool                         enabled         = true;
    bool                         temporary       = false;                // cleared once it fires
    bool                         stops           = true;                 // false: counts hits only
    uint32_t                     hits            = 0;
    std::string                  name;                                   // BPNAME's; empty for the default
    std::string                  log;                                    // BPLOG's message; empty for none
    std::string                  group;                                  // BPGROUP's group; empty for none
    std::optional<ProjectLevel>  level;                                  // as a Breakpoint's
    DebugAddress                 space;                                  // the space first and last are in; the current view matches every bank
    bool                         isFailureLogged = false;                // the message that IF can't be evaluated was written
};





////////////////////////////////////////////////////////////////////////////////
//
//  WatchpointTable
//
//  Memory watchpoints (BPM, BPMR, BPMW). The table is the bus's watch sink:
//  the target publishes the pages of enabled after-mode watchpoints to the
//  bus, the bus reports every access to those pages, and a report inside an
//  enabled range with a matching access records the hit and raises a pending
//  stop, which takes effect at the next instruction boundary.
//
//  One instruction can touch the same byte more than once: a read-modify-write
//  reads its target before writing it. Within one instruction a write replaces
//  a pending read of the same address, and a later write replaces an earlier
//  one, so the stop reports the write and its value. The CPU's fetches of the
//  instruction's own bytes, and an indexed store's read of its target, are
//  not the program reading memory, and no watchpoint sees them.
//
//  Before-mode watchpoints put no page in the mask; the session predicts them
//  from the instruction about to execute.
//
//  A watchpoint's IF expression is evaluated only on an access that would
//  otherwise hit, with ACCESS and VALUE giving the address and the byte (no
//  VALUE before the access). A false one leaves the hit count alone. The
//  breakpoint table's value breakpoints are matched here too, on writes, so
//  their pages are watched along with the watchpoints' own.
//
////////////////////////////////////////////////////////////////////////////////

//  A write to the stack page: its address, the byte written and the byte it
//  replaced, when there was one.
using StackWriteSink = std::function<void (Word, Byte, std::optional<Byte>)>;

//  Any access to one of the I/O log's pages: its address, the byte, and
//  whether it was a read or a write.
using IoLogSink = std::function<void (Word, Byte, BusAccess)>;

//  A CPU write to one of the disk call vectors' bytes.
using VectorWriteSink = std::function<void()>;





class WatchpointTable : public IWatchSink
{
public:
    explicit WatchpointTable (int & nextId);

    void  SetTarget           (IDebugTarget * target);
    void  SetAccessPc         (Word pc, DebugProcessor processor = DebugProcessor::M6502);
    void  SetContext          (const IDebugExpressionContext * context) { m_context = context; }
    void  SetZ80Context       (const IDebugExpressionContext * context) { m_z80Context = context; }
    void  SetValueBreakpoints (BreakpointTable * breakpoints);

    //  Publishes the watched pages again, after the value breakpoints change.
    void   RefreshWatchedPages () { Publish(); }

    //  While set, the stack page is watched and every write to it is offered
    //  here first, whether or not a watchpoint covers it. Empty to stop.
    void   SetStackWriteSink (StackWriteSink sink);

    //  While set, the pages given are watched and every access to them is
    //  offered here first, a read or a write, whether or not a watchpoint
    //  covers it. Empty to stop.
    void   SetIoLogSink     (IoLogSink sink, const WatchedPages & pages);

    //  The sink is offered every write to the bytes given, and their pages
    //  are watched while there are any. A watch of these bytes is not a
    //  watchpoint: it has no id and no hit count.
    void  SetVectorWriteSink (VectorWriteSink sink) { m_vectorWriteSink = std::move (sink); }
    void  SetVectorBytes     (const std::vector<Word> & bytes);

    int    Add              (WatchAccess access, const DebugAddress & first, Word last, WatchMode mode = WatchMode::After, const Expression & condition = {}, DebugProcessor processor = DebugProcessor::M6502);
    bool   TryClear         (int id);
    void   ClearAll         ();
    bool   TrySetEnabled    (int id, bool enabled);
    bool   TrySetFlags      (int id, bool temporary, bool stops);
    bool   TrySetName       (int id, const std::string & name);
    bool   TrySetLog        (int id, const std::string & log);
    bool   TrySetLevel      (int id, ProjectLevel level);
    bool   TrySetGroup      (int id, const std::string & group);
    bool   TryAdopt         (const Watchpoint & entry);
    bool   TryChangeId      (int from, int to);
    bool   TryFind          (int id, Watchpoint & entry) const;

    //  Adds a copy of an entry under a new id, its hit count started afresh,
    //  for an undo that brings back a deleted watchpoint as it was.
    int    AddCopy          (const Watchpoint & entry);

    const std::vector<Watchpoint> &  GetAll () const { return m_entries; }

    //  The messages logging watchpoints wrote at their hits since the last
    //  call, oldest first.
    std::vector<std::string>          TakeLogs () { return std::exchange (m_logs, {}); }
    const std::vector<std::string> &  GetLogs  () const { return m_logs; }

    bool                             HasEnabled       () const;
    bool                             HasEnabledBefore () const;
    bool                             HasPendingStop   () const { return m_pendingHit.has_value(); }
    const std::optional<WatchHit>  & GetPendingHit    () const { return m_pendingHit; }
    void                             ClearPending     () { m_pendingHit.reset(); }

    WatchedPages  GetWatchedPages () const;

    //  Before-mode: the first enabled entry a predicted touch falls in, with
    //  a matching access, records a hit for the processor's instruction at pc.
    bool   TryMatchBefore   (Word pc, const AccessPrediction & prediction, WatchHit & hit, DebugProcessor processor = DebugProcessor::M6502);

    //  The same tests as TryMatchBefore and OnWatchedAccess, for a replay of
    //  history: true when an enabled watchpoint that stops, or a value
    //  breakpoint on a write, matches, with the hit it would record. A hit on
    //  an access has no instruction or processor. No hit is counted or
    //  recorded, and neither sink is offered the access.
    bool   TryFindStopBefore   (const AccessPrediction & prediction, DebugProcessor processor, WatchHit & outHit) const;
    bool   TryFindStopOnAccess (const ProcessorAddress & address, Byte value, BusAccess access, std::optional<Byte> previous, WatchHit & outHit) const;

    //  Both processors' addresses of the memory the bus accessed at an
    //  address, the Z80's only when isZ80Read is true or an entry has one.
    ProcessorAddress  GetBothAddresses (Word address, BusAccess access, bool isZ80Read) const;

    //  One instruction, one stop: after a before-stop on the instruction at
    //  pc, the accesses that instruction makes to the range are not reported
    //  when the run resumes. The suppression ends when another instruction
    //  starts. space is the processor whose addresses the range is.
    void   SuppressAfterStopFor (Word pc, Word first, Word last, DebugProcessor processor = DebugProcessor::M6502, DebugProcessor space = DebugProcessor::M6502);

    //  Whether a before-mode stop on the instruction at pc is suppressing its
    //  accesses, which is to say the stop left the PC there.
    bool   IsSuppressingAfterStopAt (Word pc, DebugProcessor processor = DebugProcessor::M6502) const { return m_suppression.has_value() && m_suppression->pc == pc && m_suppression->processor == processor; }

    //  The reads the instruction at pc makes on its own account, which no
    //  watchpoint sees: each of its length bytes, fetched once, and a read of
    //  storeTarget, the target an indexed store reads before writing.
    void   SetCpuOwnReads   (Word pc, Word length, std::optional<Word> storeTarget, DebugProcessor processor = DebugProcessor::M6502);

    void   OnWatchedAccess  (Word address, Byte value, BusAccess access, std::optional<Byte> previous) override;
    void   OnZ80Access      (Word address, Byte value, BusAccess access, std::optional<Byte> previous) override;

private:
    static constexpr int  kPageShift = 8;
    static constexpr int  kStackPage = 1;

    struct Suppression
    {
        Word            pc        = 0;
        Word            first     = 0;
        Word            last      = 0;
        DebugProcessor  processor = DebugProcessor::M6502;
        DebugProcessor  space     = DebugProcessor::M6502;
    };

    static bool                      IsAccessMatch        (WatchAccess watched, BusAccess actual);
    static bool                      IsTouchMatch         (WatchAccess watched, PredictedAccess predicted);
    bool                             IsSuppressed         (const ProcessorAddress & address) const;
    bool                             IsInSpace            (const Watchpoint & entry, const ProcessorAddress & address) const;
    bool                             TryConsumeCpuOwnRead (const ProcessorAddress & address);
    bool                             ShouldReplace        (const WatchHit & hit, BusAccess access) const;
    void                             OnAccess             (const ProcessorAddress & address, Byte value, BusAccess access, std::optional<Byte> previous);
    bool                             HasZ80Entry          () const;
    ProcessorAddress                 GetTouched           (const PredictedTouch & touch, DebugProcessor processor) const;
    const IDebugExpressionContext  * GetContext           (DebugProcessor processor) const { return (processor == DebugProcessor::Z80) ? m_z80Context : m_context; }
    static void                      MarkPages            (WatchedPages & pages, Word first, Word last);
    bool                             IsConditionMet       (const Watchpoint & entry, Word address, std::optional<Byte> value, std::optional<int32_t> & conditionValue, std::string & error) const;
    void                             RecordHit            (const WatchHit & hit, BusAccess access);
    void                             Publish              ();

    int                              & m_nextId;
    std::vector<Watchpoint>            m_entries;
    std::vector<std::string>           m_logs;

    void  NoteLog     (const Watchpoint & entry);
    void  NoteFailure (Watchpoint & entry, const std::string & error);
    IDebugTarget                     * m_target           = nullptr;
    const IDebugExpressionContext    * m_context          = nullptr;
    BreakpointTable                  * m_valueBreakpoints = nullptr;
    const IDebugExpressionContext    * m_z80Context       = nullptr;
    Word                               m_accessPc         = 0;
    DebugProcessor                     m_accessProcessor  = DebugProcessor::M6502;
    bool                               m_hasZ80Entry      = false;   // as of the last Publish
    std::optional<WatchHit>            m_pendingHit;
    std::optional<Suppression>         m_suppression;
    StackWriteSink                     m_stackWriteSink;
    IoLogSink                          m_ioLogSink;
    WatchedPages                       m_ioLogPages       = {};
    VectorWriteSink                    m_vectorWriteSink;
    std::vector<Word>                  m_vectorBytes;
    Word                               m_fetchPc          = 0;
    DebugProcessor                     m_fetchProcessor   = DebugProcessor::M6502;
    Byte                               m_fetchesLeft      = 0;       // bit n: the byte at m_fetchPc + n
    std::optional<Word>                m_storeTarget;
};
