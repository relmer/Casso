#pragma once

#include "Core/IZ80InstructionWatcher.h"
#include "Debugger/CallStack.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder
//
//  The call stack of a card's Z80, made from its instructions as they run, as
//  CallStackRecorder makes the 6502's. CALL, a conditional CALL that is taken,
//  RST, and an interrupt add a frame, and a return of any kind that is taken
//  removes one. An instruction's effect is found when the next one is about to
//  run, or in Settle.
//
//  A program can have more than one stack. CP/M's BDOS loads SP with the address
//  of its stack at each call and with the program's SP before it returns. SP
//  loaded with an address above the outermost frame is a change to another
//  stack. The frames made before it stay, with a break above them, and they are
//  compared with SP again once SP is back in their stack.
//
//  A routine can remove its return address with POP, use the bytes after the
//  call as parameters, and go back with JP (HL). So a frame stays after its
//  address is removed, with a break, until a jump goes to just after the call, or
//  a return or a load of SP goes past the frame. One such frame at most stays
//  when another call is made from the same level.
//
//  Addresses on the stack are compared by their signed distance, because a
//  program can load SP with 0 for a stack at the top of memory.
//
////////////////////////////////////////////////////////////////////////////////

class Z80CallStackRecorder : public IZ80InstructionWatcher
{
public:
    //  How far after the call a routine with inline parameters can return.
    static constexpr int  kMaxInlineBytes = 0x100;

    void  SetPeek        (CallStackPeek peek)                { m_peek       = std::move (peek); }
    void  SetClock       (std::function<uint64_t ()> clock)  { m_clock      = std::move (clock); }

    //  The 6502's PC and the address of the store it just made, on a card whose
    //  Z80 runs while the 6502 is stopped.
    void  SetHostLocator (std::function<Word ()> locatePc, std::function<Word ()> locateStore)
    {
        m_locateHostPc    = std::move (locatePc);
        m_locateHostStore = std::move (locateStore);
    }

    void  Begin          (Word pc, CallBreakKind bottom);
    void  End            ();
    void  OnReset        (Word pc, bool isPowerCycle);
    void  RelabelBottom  (CallBreakKind from, CallBreakKind to);

    //  The registers after the last instruction. Called between instructions,
    //  before the record is read.
    void  Settle         (Word pc, Word sp);

    bool                   IsActive  () const { return m_record.isActive; }
    const Z80CallRecord  & GetRecord () const { return m_record; }
    void                   SetRecord (const Z80CallRecord & record);

    // IZ80InstructionWatcher
    void  OnZ80Instruction (IZ80DebugInfo & z80, uint64_t position) override;

private:
    static constexpr size_t  kMaxFrames = 256;

    enum class Effect
    {
        None,
        Call,
        Restart,
        Return,
        Jump,
        Pop,
        ExchangeTop,
        LoadSp,
    };

    struct Pending
    {
        Word      pc     = 0;
        Word      sp     = 0;
        Byte      opcode = 0;    // after a prefix
        Effect    effect = Effect::None;
        uint64_t  cycle  = 0;
    };

    static Effect  GetEffect         (Byte opcode);
    static Effect  GetPrefixedEffect (Byte prefix, Byte opcode);
    static int     GetDistance       (Word from, Word to) { return (int16_t) (Word) (to - from); }
    static Word    GetReturnAddress  (const CallStackFrame & frame);

    void    NoteTurn          (Word pc);
    void    Apply             (const Pending & held, Word pc, Word sp);
    bool    TryApplyInterrupt (const Pending & held, Word pc, Word sp);
    void    Push              (CallFrameKind kind, const Pending & held, Word target);
    void    Return            (const Pending & held, Word pc, Word sp);
    void    ReturnByJump      (Word pc, Word sp);
    void    EndFrame          (Word pc, const Pending * held);
    void    Pull              (const Pending & held, Word sp);
    void    ExchangeTop       (const Pending & held);
    void    LoadSp            (const Pending & held, Word sp);
    bool    TryGoBack         (Word sp);
    void    DropBelow         (Word sp, int margin);
    void    PopFrame          ();
    void    AddBreak          (CallBreakKind kind, const Pending & held);
    size_t  GetStackStart     () const;
    bool    HasStackFrame     () const { return m_record.frames.size() > GetStackStart(); }

    CallStackPeek               m_peek;
    std::function<uint64_t ()>  m_clock;
    std::function<Word ()>      m_locateHostPc;
    std::function<Word ()>      m_locateHostStore;
    const IZ80DebugInfo       * m_z80        = nullptr;    // the one the record is of, only compared with
    std::optional<Pending>      m_pending;
    Z80CallRecord               m_record;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Z80StackWalker
//
//  The calls found on the stack with no record of them: each word from SP up
//  that is the address after a CALL. RST isn't looked for, because FF fills
//  unused memory and is RST 38H. The Z80's stack has no fixed end, so the walk
//  goes a fixed distance.
//
////////////////////////////////////////////////////////////////////////////////

class Z80StackWalker
{
public:
    static constexpr int  kMaxBytes = 0x100;

    static std::vector<CallStackFrame>  Walk (Word sp, const CallStackPeek & peek);
};
