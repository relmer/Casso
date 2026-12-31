#pragma once

#include "Cpu.h"
#include "Debugger/CallStack.h"
#include "Debugger/Reply.h"
#include "Debugger/Z80CallStackRecorder.h"

class IDebugTarget;
class SymbolTable;
class WatchpointTable;
struct DebugSessionView;





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordKeeper
//
//  A debug session's call-stack record (FR-068): started at PC, fed the
//  opcodes that can change it by the CPU and the stack writes by the
//  watchpoint table, and settled between instructions before it is read.
//  A step out's frame is set from it, and turning recording off while that
//  step runs takes effect when the step stops.
//
////////////////////////////////////////////////////////////////////////////////

class CallRecordKeeper : public IOpcodeWatcher
{
public:
    CallRecordKeeper (IDebugTarget & target, WatchpointTable & watchpoints);

    void                           SetRecording       (bool isOn);
    bool                           IsRecording        () const { return m_recorder.IsActive(); }
    void                           Restart            ();
    void                           MarkUnrebuilt      ();
    uint64_t                       GetGeneration      () const { return m_generation; }
    std::optional<CallStackBreak>  GetBottom          () const { return m_recorder.GetBottom(); }
    CallRecord                     GetRecord          ();
    void                           Adopt              (const CallRecord & record);
    void                           SetRebuildProgress (std::optional<float> progress) { m_rebuildProgress = progress; }
    CallStackMechanism             GetMechanism       () const                        { return m_mechanism; }
    void                           SetMechanism       (CallStackMechanism mechanism)  { m_mechanism = mechanism; }

    //  RC0's address while llvm-mos debug info is loaded, for the RS0 and
    //  registers each recorded call stores.
    void                           SetSoftStackLocator (std::function<std::optional<Word> ()> locate) { m_recorder.SetSoftStackLocator (std::move (locate)); }

    //  Each processor's symbols, and the 6502's routine entries or null.
    struct Names
    {
        const SymbolTable     & symbols;
        const SymbolTable     & symbolsZ80;
        const std::set<Word>  * entries = nullptr;
    };

    //  The processor's chain to its PC, with each frame's target looked up in
    //  the symbol tables. With entries, a walk drops calls to other addresses.
    CallStackData                  GetCallStack       (DebugProcessor processor, const Names & names);
    bool                           HasNoCallSince     (uint64_t cycle);
    void                           GetCallerLinks     (std::vector<CallerLink> & outLinks);
    void                           Settle             ();

    //  A step out's frame on the record, or a notice when the record has no
    //  frame for it.
    void                           SetStepOutFrame    (RunRequest & request, std::string & outNotice);

    //  The PC at the last stop: a PC that differs at a step out was moved.
    void                           NoteStopPc         (Word pc) { m_stopPc = pc; }

    void                           OnMachineChanged   ();
    void                           OnReset            (bool isPowerCycle);
    void                           OnStopped          ();

    void                           TakeView           (DebugSessionView & out) const;
    void                           InstallView        (const DebugSessionView & view);

    //  A key for the memory mapped at an address now, and whether a frame's
    //  call is in memory now (CallSiteState).
    static uint16_t                GetSourceKey       (const IDebugTarget & target, Word address);
    static CallSiteState           GetSiteState       (const IDebugTarget & target, const CallStackFrame & frame);
    static CallSiteState           GetZ80SiteState    (const IDebugTarget & target, const CallStackFrame & frame);

    // IOpcodeWatcher: the record's instructions, from the CPU.
    void                           OnWatchedFetch     (Word pc, Byte sp, Byte opcode) override;

private:
    static constexpr Word  kExpansionRomFirst = 0xC800;
    static constexpr Word  kSiteSymbolReach   = 0x100;   // how far below a call site its symbol may be

    Byte                           PeekByte            (Word address) const;
    Byte                           PeekZ80             (Word address) const;
    Word                           FindStoreInProgress () const;
    CallStackData                  BuildZ80            () const;
    void                           AddZ80Turn          (CallStackData & data) const;
    void                           AddZ80Start         (CallStackData & data) const;
    void                           Complete            (CallStackFrame & frame, const Names & names) const;
    void                           BeginZ80            (CallBreakKind bottom);

    IDebugTarget             & m_target;
    WatchpointTable          & m_watchpoints;
    CallStackRecorder          m_recorder;
    Z80CallStackRecorder       m_z80Recorder;
    std::array<bool, 0x100>    m_opcodes   = {};
    CallStackMechanism         m_mechanism = CallStackMechanism::Hybrid;

    //  Counts the record's starts, ends and resets; and how far along a
    //  rebuild of it from history is, while one runs.
    uint64_t                   m_generation = 0;
    std::optional<float>       m_rebuildProgress;

    bool                       m_isStepOutOnRecord      = false;
    bool                       m_isRecordingEndDeferred = false;
    std::optional<Word>        m_stopPc;
};
