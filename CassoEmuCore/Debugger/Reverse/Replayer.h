#pragma once

#include "Pch.h"

#include "Core/StateWriter.h"
#include "Debugger/DebugProcessor.h"
#include "Debugger/Reverse/ReplayStackLevel.h"
#include "Z80/Z80TraceRegisters.h"

class EmuCpu;
class IDisk2EventSink;
class IReverseStopTest;
class IWatchSink;
class IZ80DebugInfo;
class KeyframeStore;
class MachineHost;
struct InputRecord;





////////////////////////////////////////////////////////////////////////////////
//
//  ReplayTarget
//
//  Where a replay stops: the first instruction boundary at or past either
//  limit. A replay never runs past the end of recorded history.
//
////////////////////////////////////////////////////////////////////////////////

struct ReplayTarget
{
    uint64_t  position = UINT64_MAX;
    uint64_t  cycle    = UINT64_MAX;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ReplayReport
//
//  How a replay ended. A divergence gives the keyframe whose checksum the
//  replayed machine did not match, and where the two differ; the machine
//  is then at that keyframe's position in the diverged state. The last hit is the latest position a stop
//  test fired at, before the replay's end position.
//
////////////////////////////////////////////////////////////////////////////////

struct ReplayReport
{
    bool            isDiverged       = false;
    size_t          divergedKeyframe = 0;
    bool            hasHit           = false;
    uint64_t        lastHit          = 0;
    DebugProcessor  hitProcessor     = DebugProcessor::M6502;   // the one stopped before its instruction, or whose access it was

    //  For a divergence, where the replayed machine first differs from the
    //  keyframe, by section (StateDiff::Describe).
    std::string  divergence;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ReplayStep
//
//  The registers, cycle count and instruction bytes one replayed instruction
//  began with; a replay that collects them gives one per position, in order.
//  The step commands read the PC and stack pointer, and the trace pane the
//  rest while the machine is behind live.
//
////////////////////////////////////////////////////////////////////////////////

struct ReplayStep
{
    uint64_t  cycles = 0;
    Word      pc     = 0;
    Byte      sp     = 0;
    Byte      a      = 0;
    Byte      x      = 0;
    Byte      y      = 0;
    Byte      p      = 0;
    Byte      opcode = 0;
    Byte      op1    = 0;
    Byte      op2    = 0;
    Byte      op3    = 0;      // a Z80 instruction's fourth byte

    DebugProcessor     processor = DebugProcessor::M6502;
    Z80TraceRegisters  z80       = {};    // a Z80 instruction's registers, in place of sp to p
};





////////////////////////////////////////////////////////////////////////////////
//
//  Replayer
//
//  Puts the machine back to a keyframe and runs it forward with the
//  recorded inputs, so it reaches every later position in the state it had
//  live.
//
//  While it runs, the debug hook is detached, the input journal is off and
//  detached from the devices (so a replayed read records nothing), the bus
//  reports watched accesses to the stop test's sink alone (so the
//  debugger's own watchpoints see nothing), and the output gate is told, so
//  a host can mute audio and the printer. Inputs are applied in journal
//  order: before the instruction at a position, every record up to that
//  position; when the replay stops at a position, only the boundary records
//  there, since a device makes an observed record during the instruction at
//  its position. Each keyframe the replay reaches is checked against its
//  checksum, and the replay stops at the first that differs.
//
////////////////////////////////////////////////////////////////////////////////

class Replayer
{
public:
    Replayer (MachineHost & machine, KeyframeStore & keyframes);

    void      SetStateLoadedCallback (std::function<void()> callback)          { m_onStateLoaded = std::move (callback); }
    void      SetOutputGate          (std::function<void (bool)> gate)         { m_outputGate    = std::move (gate); }

    //  Called with true as a replay starts and false as it ends.
    void      SetReplayingCallback   (std::function<void (bool)> callback)     { m_onReplaying   = std::move (callback); }

    //  Called just after a recorded reset or power cycle is made again, true
    //  for a power cycle, as the debugger's OnReset is called for one live.
    void      SetResetCallback       (std::function<void (bool)> callback)     { m_onReset       = std::move (callback); }

    HRESULT   RestoreKeyframe   (size_t index);

    //  For a machine that is at the end of history without a keyframe load:
    //  every record is applied, and no keyframe is left to check.
    void      StartAtLive       ();

    HRESULT   RunTo             (const ReplayTarget & target, uint64_t endPosition, IReverseStopTest * stopTest, ReplayReport & report, std::vector<ReplayStep> * steps = nullptr, std::vector<ReplayStackLevel> * levels = nullptr);
    HRESULT   PrepareStepHere   (ReplayReport & report, bool includeObserved);

    //  After PrepareStepHere: the positions from the machine's up to the next
    //  recorded input, the next keyframe or end, whichever is first, are quiet.
    //  Nothing is due at a quiet position, so the machine runs through it with
    //  no PrepareStepHere. A state load or a replay ends the quiet positions.
    void      MarkQuiet         (uint64_t end);
    void      ClearQuiet        ()                        { m_quietFrom = 0; m_quietUntil = 0; }
    bool      IsQuietAt         (uint64_t position) const { return position >= m_quietFrom && position < m_quietUntil; }

    //  A state from outside the store, at position, its inputs from
    //  journalIndex on; for a second machine whose disks were mounted from
    //  files rather than kept, loaded over what is mounted.
    HRESULT   LoadFrom            (const std::vector<Byte> & state, uint64_t position, size_t journalIndex);
    void      SetOverMountedMedia (bool isOverMounted) { m_isOverMounted = isOverMounted; }

    bool      IsReplaying       () const          { return m_isReplaying; }
    uint64_t  GetReplayedCount  () const          { return m_replayedCount; }
    size_t    GetRestoreCount   () const          { return m_restoreCount; }
    size_t    GetJournalCursor  () const          { return m_journalCursor; }
    void      SetJournalCursor  (size_t cursor)   { m_journalCursor = cursor; ClearQuiet(); }

private:
    void      SetReplaying        (bool isReplaying);
    HRESULT   LoadState           (const std::vector<Byte> & state, uint64_t position, size_t journalIndex);
    HRESULT   ApplyInputs         (uint64_t position, bool includeObserved);
    HRESULT   ApplyInput          (const InputRecord & record);
    void      ReportMedia         (const InputRecord & record);
    HRESULT   LoadBoundaryIfDue   ();
    HRESULT   CheckKeyframe       (ReplayReport & report);
    HRESULT   Step                (IReverseStopTest * stopTest, uint64_t endPosition, ReplayReport & report, std::vector<ReplayStep> * steps, std::vector<ReplayStackLevel> * levels);
    void      FindNextKeyframe    (uint64_t afterPosition);
    void      SyncNextKeyframe    ();

    ReplayStep               MakeStep      (const EmuCpu & cpu) const;
    static void              SetZ80Step    (IZ80DebugInfo & z80, ReplayStep & step);
    static ReplayStackLevel  MakeZ80Level  (IZ80DebugInfo & z80);
    void                     SetWatchSinks (IWatchSink * bus, IWatchSink * card);

    MachineHost                  & m_machine;
    KeyframeStore                & m_keyframes;
    std::function<void()>          m_onStateLoaded;
    std::function<void (bool)>     m_outputGate;
    std::function<void (bool)>     m_onReplaying;
    std::function<void (bool)>     m_onReset;
    std::vector<Byte>              m_scratch;
    StateWriter                    m_checkWriter;       // saves the machine at each keyframe a replay checks; kept for its capacity
    size_t                         m_journalCursor = 0;
    size_t                         m_nextKeyframe  = 0;
    uint64_t                       m_nextAfter     = 0;                // the position m_nextKeyframe's keyframe follows, to find it again when the indices move
    uint64_t                       m_quietFrom     = 0;                // the first quiet position (MarkQuiet)
    uint64_t                       m_quietUntil    = 0;                // the first position after it that isn't quiet
    uint64_t                       m_replayedCount = 0;                // instructions every replay has run, for tests and to find whether a command replayed any
    size_t                         m_restoreCount  = 0;                // keyframes loaded, likewise
    bool                           m_isReplaying   = false;
    bool                           m_isOverMounted = false;

    std::map<int, IDisk2EventSink *>  m_diskSinks;   // the debugger's disk listeners during a replay, by bay
};