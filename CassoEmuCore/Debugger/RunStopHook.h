#pragma once

#include "Debugger/DebugAddress.h"
#include "Debugger/DebugHook.h"
#include "Debugger/LineTable.h"
#include "Debugger/Reply.h"
#include "Debugger/Z80StepTracker.h"

class DebugMemoryView;
class MachineHost;





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHook
//
//  The hook MachineHost consults while the debugger has a run in progress or
//  stop conditions set. It ends a run where the RunRequest says -- the run-to
//  address, the step count, the return from a stepped-over call, the return
//  that steps out -- and asks the session's conditions hook about
//  breakpoints and watchpoints.
//
//  CALLS ARE FOLLOWED BY THE STACK POINTER, NOT THE RETURN ADDRESS (R-033). A
//  call is over once the stack pointer is back at its level before the JSR
//  and a return or a jump has just executed, so a routine that returns past
//  inline parameters, a recursive routine and one that discards its return
//  address and jumps away all end the step. Stepping out ends when the call or
//  interrupt the step began in has ended, as the call-stack record tells it;
//  with no recorded frame, once the stack pointer is above its level when the
//  step began and a return or a jump has just executed.
//
//  A stack pointer level is compared only on the stack page it was taken on.
//  The Apple ///'s zero page register and alternate stack bit move the stack,
//  and a level on one stack page is unrelated to a level on another.
//
//  A request with a line table steps by source line: into stops at the first
//  instruction of another line, the innermost one when macros nest; over
//  runs whole calls and stops when the outermost line changes; out is the
//  instruction step out. An instruction with no line never ends a source
//  step, so code without source runs through.
//
//  A C line ends a source step only where the line table marks a statement,
//  and C steps go by inline depth as well as by line: into stops in an
//  inlined call it enters at any line; over runs inlined calls through as it
//  runs calls; and out, from inside an inlined call, stops at the first
//  statement outside it, with no JSR or RTS to go by.
//
//  An interrupt taken during a step over or a step out, by instruction or by
//  source line, runs to the end of its handler without ending the step, as a
//  call does, and the step then goes on from the instruction the interrupt
//  was taken in place of. Only a breakpoint or a watchpoint stops it in the
//  handler. A step into stops on the handler's first instruction.
//
//  A step into, by instruction or by source line, whose JSR reaches a routine
//  in the request's step filter runs that call as a step over would.
//
//  The first instruction of a run executes without asking the breakpoints, so
//  resuming from a breakpoint does not stop on the same breakpoint again. A
//  before-mode watchpoint can still stop it, once.
//
//  An interrupt breakpoint stops before the first instruction of the handler
//  of an interrupt the CPU took in place of the last instruction asked about.
//
//  A run is for one processor, and only a breakpoint or a watchpoint stops it
//  at an instruction of the other one, with two exceptions. On a card whose
//  Z80 runs while the 6502 is stopped, a step into counts the instructions of
//  both, so it ends after the instruction that passes control. On a Premium
//  SoftCard IIe, a step of a Z80 that has stopped ends at the 6502's next
//  instruction. Z80StepTracker finds where a run for the Z80 ends.
//
//  The Z80 instruction that a run begins on isn't tested against the
//  breakpoints, unless a watchpoint hit ended the last run before it.
//
//  A run in progress uses a filter that marks every instruction. A Go with
//  no range to skip can end only at a breakpoint or a watchpoint, so after
//  its first instruction, and between runs, the filter is the conditions
//  hook's. Without a conditions hook the filter is empty.
//
////////////////////////////////////////////////////////////////////////////////

class RunStopHook : public DebugHook
{
public:
    RunStopHook (MachineHost & host, const DebugMemoryView & view);

    void        SetConditions    (DebugHook * conditions);
    void        Begin            (const RunRequest & request);
    void        End              ();
    bool        IsActive         () const { return m_active; }
    bool        HasStopped       () const;
    StopReason  GetReason        () const;

    //  The reason the run would stop with before the instruction at the PC,
    //  if it is already complete there. Asked when a budget runs out, so a
    //  step that finished on the budget's last cycle is reported as a step.
    StopReason  GetBudgetReason  ();

    bool  ShouldStopBefore    (Word pc) override;
    bool  ShouldStopBeforeZ80 (Word pc) override;
    bool  HasPendingStop      () const override;

    //  The processor whose instruction the last stop was before. A stop after a
    //  watchpoint hit doesn't set it.
    DebugProcessor  GetProcessor () const { return m_stopProcessor; }

    //  Whether a step out at the PC leaves an inlined call by inline depth
    //  rather than a call by its return.
    static bool  IsInlineStepOut (const RunRequest & request, Word pc);

private:
    static constexpr Byte             kJsr             = 0x20;
    static constexpr Byte             kBrk             = 0x00;
    //  Recorded for an interrupt taken in place of an instruction: neither a
    //  call nor a return.
    static constexpr Byte             kNoOpcode        = 0x00;
    static constexpr DebugHookFilter  s_kNoInstruction = [] { DebugHookFilter none; none.everyInstruction = false; none.pages = {}; return none; }();
    static constexpr DebugHookFilter  s_kBothProcessors = [] { DebugHookFilter both; both.z80Pages = DebugHookFilter::s_kAllMarked; return both; }();

    void        UseIdleFilter    ();
    bool        IsOpenRun        () const { return m_request.kind == RunKind::Go && !m_request.hasSkip; }

    bool         IsRunComplete          (Word pc, Byte sp) const;
    bool         IsZ80RunComplete       (Word pc, Word sp) const;
    bool         HasZ80StepEnded        () const;
    bool         IsStepInto             () const { return m_request.kind == RunKind::StepInto || m_request.kind == RunKind::Trace; }
    StopReason   GetCompleteReason      () const { return (m_request.kind == RunKind::RunTo || m_request.kind == RunKind::Go) ? StopReason::RunTo : StopReason::Step; }
    bool         IsSourceStepComplete   (Word pc, Byte sp) const;
    void         TrackCall              (Word pc, Byte sp);
    static bool  IsTransfer             (Byte opcode);
    static bool  IsReturn               (Byte opcode);
    bool         IsBackInCaller         (Word pc) const;
    Byte         PeekOpcode             (Word pc) const;
    bool         IsInlineCall           (Word pc) const;
    bool         IsInterruptDue         () const;
    bool         IsRunThroughInterrupts () const;
    bool         HasLeftInterrupt       (Byte sp) const;
    bool         IsBreakpointHit        (Word pc, bool isInterrupted);

    //  The line at an address that a source step compares: the innermost for
    //  a step into, the outermost otherwise. Absent where no line produced
    //  the address.
    std::optional<std::pair<int, int>>     GetStepLine     (Word pc) const;
    const SourcePosition                 * GetStepPosition (Word pc) const;
    static const SourcePosition          * GetStepPosition (const RunRequest & request, Word pc);

    //  The memory mapped at the stack page now.
    DebugAddress  GetStack () const;

    MachineHost            & m_host;
    const DebugMemoryView  & m_view;
    DebugHook              * m_conditions   = nullptr;

    RunRequest               m_request;
    bool                     m_active       = false;
    bool                     m_stopped      = false;
    StopReason               m_reason       = StopReason::Pause;
    uint64_t                 m_instructions = 0;
    Byte                     m_startSp      = 0;
    DebugAddress             m_startStack;
    Byte                     m_lastOpcode   = 0;
    bool                     m_overCall     = false;

    //  An interrupt was due when the last instruction was asked about, so the
    //  CPU took it instead, and the next instruction asked about begins its
    //  handler.
    bool                     m_isInterruptTaken = false;

    //  The stack pointer before the outermost call the step is inside, while
    //  it is inside one, and the line the step began on.
    std::optional<Byte>                  m_callSp;
    DebugAddress                         m_callStack;

    //  The address of the inline call a step over began on, as the Apple
    //  ///'s SOS calls are, until its BRK has run.
    std::optional<Word>                  m_inlineCallPc;

    //  Inside that call: the calls made and not yet returned from, where the
    //  call returns to, the routine it called, and the address of the last
    //  instruction run.
    int                                  m_nestedCalls  = 0;
    Word                                 m_callReturn   = 0;
    Word                                 m_callTarget   = 0;
    Word                                 m_lastPc       = 0;

    //  The stack pointer before, and the PC of the instruction in place of,
    //  the interrupt a step over or out is running through, while it is.
    std::optional<Byte>                  m_interruptSp;
    DebugAddress                         m_interruptStack;
    Word                                 m_interruptPc  = 0;

    //  Where the last stop left the PC. The instruction there runs on the
    //  next resume without being asked about again.
    std::optional<Word>                  m_resumePc;
    uint64_t                             m_resumeCycles = 0;     // the CPU's cycles when m_resumePc was set
    std::optional<std::pair<int, int>>   m_startLine;

    //  The inlined calls containing the address the step began at, and
    //  whether the step is a step out of the innermost of them.
    int                                  m_startDepth   = 0;
    bool                                 m_isInlineOut  = false;
    bool                                 m_isFromC      = false;   // the source step began on a C line

    //  Where a watchpoint hit left the PC. The run ended before the
    //  instruction there was asked about, so the next run asks.
    std::optional<Word>                  m_unaskedPc;

    //  The same for a stop with a Z80 instruction next, by the runner's
    //  position, since the 6502's cycles don't advance with every Z80
    //  instruction.
    std::optional<uint64_t>  m_z80Resume;
    std::optional<uint64_t>  m_z80Unasked;
    bool                     m_isZ80First    = false;   // the run began with a Z80 instruction next
    bool                     m_isExclusive   = false;   // the Z80 runs while the 6502 is stopped
    Z80StepTracker           m_z80Steps;
    DebugProcessor           m_stopProcessor = DebugProcessor::M6502;
};
