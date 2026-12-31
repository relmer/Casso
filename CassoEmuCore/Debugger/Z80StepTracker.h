#pragma once

#include "Debugger/Reply.h"
#include "Z80/Z80Disassembler.h"

class DebugMemoryView;





////////////////////////////////////////////////////////////////////////////////
//
//  Z80StepTracker
//
//  Where a step or a run to an address in Z80 code ends. RunStopHook calls it
//  before each Z80 instruction of a run that is for the Z80.
//
//  A call is over after a return or a jump, with the stack pointer at its level
//  before the call and the PC at the call's return address or in the inline
//  parameters after it. A routine that switches to another stack, as CP/M's BDOS
//  does, can return from its calls with the stack pointer at any address, so a
//  higher stack pointer alone doesn't end the call. A return that pops the
//  caller's return address ends it too: the routine has discarded the address
//  that the call pushed.
//
//  Addresses on the stack are compared by their signed distance, because a
//  program can load SP with 0 for a stack at the top of memory.
//
////////////////////////////////////////////////////////////////////////////////

class Z80StepTracker
{
public:
    explicit Z80StepTracker (const DebugMemoryView & view) : m_view (view) {}

    //  isOthersTurn is true when the run begins while the 6502 has control of
    //  the bus. A step over then ends when the Z80 has it again.
    void  Begin         (const RunRequest & request, bool isOthersTurn);

    //  Whether the run ends before the instruction at pc.
    bool  IsComplete    (Word pc, Word sp) const;

    //  The instruction at pc is about to run.
    void  OnInstruction (Word pc, Word sp);

private:
    static constexpr int  kMaxInlineBytes      = 0x100;
    static constexpr int  kReturnAddressBytes  = 2;

    static int   GetDistance    (Word from, Word to) { return (int16_t) (Word) (to - from); }
    bool         IsStepOverDone (Word pc, Word sp) const;
    bool         HasReturned    (Word sp) const;
    bool         IsCallOver     (Word pc, Word sp) const;
    bool         IsBackInCaller (Word pc) const;
    Z80FlowKind  ReadKind       (Word pc, Word & outLength) const;

    const DebugMemoryView  & m_view;
    RunRequest               m_request;
    Z80FlowKind              m_startKind    = Z80FlowKind::Plain;
    Z80FlowKind              m_lastKind     = Z80FlowKind::Plain;
    uint64_t                 m_instructions = 0;
    Word                     m_startPc      = 0;
    Word                     m_startSp      = 0;
    Word                     m_returnPc     = 0;                    // the address after the first instruction
    Word                     m_callTarget   = 0;
    Word                     m_lastSp       = 0;
    bool                     m_isOthersTurn = false;
};
