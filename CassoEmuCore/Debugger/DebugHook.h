#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  DebugHookFilter
//
//  Which instructions MachineHost asks a hook about. An instruction on a page
//  marked in pages is asked about with ShouldStopBefore, and OnInstruction if
//  it runs; any other runs without the hook. While everyInstruction or
//  opcodesStop is set every page is marked, so the test before each
//  instruction is one load; with opcodesStop alone, only an instruction whose
//  opcode is marked in opcodes, or cannot be read without side effects, is
//  then actually asked.
//
//  Without everyInstruction, the hook promises that no stop is raised during
//  an instruction, so HasPendingStop is not asked either.
//
//  z80Pages marks the pages of Z80 addresses whose instructions the hook is
//  called before. It is empty unless a Z80 stop condition is set.
//
////////////////////////////////////////////////////////////////////////////////

struct DebugHookFilter
{
    static constexpr size_t  kCount = 0x100;

    using Table = std::array<bool, kCount>;

    static constexpr Table  s_kAllMarked = [] { Table all {}; all.fill (true); return all; }();

    bool   everyInstruction = true;
    bool   opcodesStop      = false;
    Table  pages            = s_kAllMarked;
    Table  opcodes          = {};
    Table  z80Pages         = {};
};





////////////////////////////////////////////////////////////////////////////////
//
//  DebugHook
//
//  Consulted by MachineHost before the instructions its filter names while a
//  debugger has a stop condition or a run in progress. ShouldStopBefore stops the machine
//  before the instruction at pc executes. HasPendingStop reports a stop raised
//  during the instruction that just ran, such as a watchpoint hit, which takes
//  effect at the next instruction boundary. OnInstruction is told of each
//  instruction that is about to execute, after the stop test let it through,
//  and OnInterrupt in its place when an interrupt is dispatched first.
//  ShouldStopAtRunStart is asked instead of ShouldStopBefore about the
//  instruction a run or a resume begins on, which a breakpoint there must not
//  stop again. ShouldStopAfterInterrupt is asked before the first instruction
//  of an interrupt handler, with the handler's address.
//
//  The Z80 functions are the same for the Z80 on a card, with its PC.
//
//  A hook with the default filter is called before every 6502 instruction and no
//  Z80 instruction.
//
////////////////////////////////////////////////////////////////////////////////

class DebugHook
{
public:
    virtual ~DebugHook() = default;

    virtual bool  ShouldStopBefore         (Word pc)  = 0;
    virtual bool  HasPendingStop           () const   = 0;
    virtual void  OnInstruction            (Word)     {}
    virtual void  OnInterrupt              (Word)     {}
    virtual bool  ShouldStopAtRunStart     (Word)     { return false; }
    virtual bool  ShouldStopAfterInterrupt (Word)     { return false; }
    virtual bool  ShouldStopBeforeZ80      (Word)     { return false; }
    virtual void  OnZ80Instruction         (Word)     {}
    virtual bool  ShouldStopAtZ80RunStart  (Word)     { return false; }

    const DebugHookFilter &  GetFilter () const { return *m_filter; }

protected:
    static constexpr DebugHookFilter  s_kEveryInstruction {};

    void  SetFilter (const DebugHookFilter * filter) { m_filter = filter; }

private:
    const DebugHookFilter  * m_filter = &s_kEveryInstruction;
};
