#include "Pch.h"

#include "Debugger/Z80CallStackRecorder.h"

#include "IZ80DebugInfo.h"




static constexpr Byte  s_kDd           = 0xDD;    // IX in place of HL
static constexpr Byte  s_kEd           = 0xED;
static constexpr Byte  s_kFd           = 0xFD;    // IY
static constexpr Word  s_kNmiHandler   = 0x0066;
static constexpr int   s_kAddressBytes = 2;
static constexpr int   s_kCallBytes    = 3;





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::Begin
//
////////////////////////////////////////////////////////////////////////////////

void Z80CallStackRecorder::Begin (Word pc, CallBreakKind bottom)
{
    Pending  at;



    m_pending.reset();

    m_z80             = nullptr;
    m_record          = Z80CallRecord();
    m_record.isActive = true;

    at.pc = pc;
    AddBreak (bottom, at);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::End
//
////////////////////////////////////////////////////////////////////////////////

void Z80CallStackRecorder::End()
{
    m_pending.reset();
    m_z80    = nullptr;
    m_record = Z80CallRecord();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::OnReset
//
//  A reset of the machine resets the Z80 too, which ends all of its calls.
//
////////////////////////////////////////////////////////////////////////////////

void Z80CallStackRecorder::OnReset (Word pc, bool isPowerCycle)
{
    if (m_record.isActive)
    {
        Begin (pc, isPowerCycle ? CallBreakKind::PowerOn : CallBreakKind::Reset);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::RelabelBottom
//
////////////////////////////////////////////////////////////////////////////////

void Z80CallStackRecorder::RelabelBottom (CallBreakKind from, CallBreakKind to)
{
    for (CallStackRecorder::Break & each : m_record.breaks)
    {
        if (each.depth == 0 && each.info.kind == from)
        {
            each.info.kind = to;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::SetRecord
//
////////////////////////////////////////////////////////////////////////////////

void Z80CallStackRecorder::SetRecord (const Z80CallRecord & record)
{
    m_pending.reset();
    m_z80    = nullptr;
    m_record = record;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::OnZ80Instruction
//
//  The Z80 has the bus from its first instruction after one of the 6502's, which
//  is where the 6502 passed control to it.
//
////////////////////////////////////////////////////////////////////////////////

void Z80CallStackRecorder::OnZ80Instruction (IZ80DebugInfo & z80, uint64_t position)
{
    Z80Registers  registers;
    Pending       next;



    if (!m_record.isActive)
    {
        return;
    }

    //  A machine can have two cards with a Z80. The record is of the last one
    //  that ran.
    if (m_z80 != nullptr && m_z80 != &z80)
    {
        Begin (z80.GetRegisters().pc, CallBreakKind::TrackingRestarted);
    }

    m_z80       = &z80;
    registers   = z80.GetRegisters();
    next.pc     = registers.pc;
    next.sp     = registers.sp;
    next.opcode = z80.PeekMemory (next.pc);
    next.effect = GetEffect (next.opcode);

    if (registers.isHalted)
    {
        next.effect = Effect::None;
    }
    else if (next.opcode == s_kDd || next.opcode == s_kEd || next.opcode == s_kFd)
    {
        next.effect = GetPrefixedEffect (next.opcode, z80.PeekMemory ((Word) (next.pc + 1)));
        next.opcode = z80.PeekMemory ((Word) (next.pc + 1));
    }

    next.cycle = m_clock ? m_clock() : 0;

    Settle (next.pc, next.sp);

    if (m_locateHostPc && (!m_record.hasRun || position != m_record.lastPosition + 1))
    {
        NoteTurn (next.pc);
    }

    m_record.hasRun       = true;
    m_record.lastPc       = next.pc;
    m_record.lastCycle    = next.cycle;
    m_record.lastPosition = position;
    m_pending             = next;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::NoteTurn
//
//  The first turn after a reset or power-on is where the Z80 started, so the store
//  that began it is under every call the Z80 makes.
//
////////////////////////////////////////////////////////////////////////////////

void Z80CallStackRecorder::NoteTurn (Word pc)
{
    bool  isStart = !m_record.hasRun && !m_record.breaks.empty() && !CallStackRecorder::IsMidRunBottom (m_record.breaks.front().info.kind);



    m_record.hostPc = m_locateHostPc();

    if (isStart)
    {
        m_record.start = Z80CallRecord::Start { m_locateHostStore(), pc };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::Settle
//
////////////////////////////////////////////////////////////////////////////////

void Z80CallStackRecorder::Settle (Word pc, Word sp)
{
    Pending  held;



    if (!m_pending.has_value())
    {
        return;
    }

    held = *m_pending;
    m_pending.reset();
    Apply (held, pc, sp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::GetEffect
//
//  INC SP removes a byte from the stack, as half of a POP does. A relative jump
//  stays in its routine, so it has no effect here.
//
////////////////////////////////////////////////////////////////////////////////

Z80CallStackRecorder::Effect Z80CallStackRecorder::GetEffect (Byte opcode)
{
    static constexpr Byte  kConditionMask = 0xC7;    // the opcodes with a condition or a restart address in bits 3 to 5



    switch (opcode)
    {
    case 0xCD:                                  return Effect::Call;
    case 0xC9:                                  return Effect::Return;
    case 0xC3: case 0xE9:                       return Effect::Jump;
    case 0xC1: case 0xD1: case 0xE1: case 0xF1:
    case 0x33:                                  return Effect::Pop;
    case 0xE3:                                  return Effect::ExchangeTop;
    case 0x31: case 0xF9:                       return Effect::LoadSp;
    default:                                    break;
    }

    switch (opcode & kConditionMask)
    {
    case 0xC4: return Effect::Call;
    case 0xC0: return Effect::Return;
    case 0xC2: return Effect::Jump;
    case 0xC7: return Effect::Restart;
    default:   return Effect::None;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::GetPrefixedEffect
//
//  DD and FD change the HL forms to IX and IY.
//
////////////////////////////////////////////////////////////////////////////////

Z80CallStackRecorder::Effect Z80CallStackRecorder::GetPrefixedEffect (Byte prefix, Byte opcode)
{
    if (prefix == s_kEd)
    {
        bool  isReturn = opcode >= 0x40 && opcode < 0x80 && (opcode & 0x07) == 0x05;    // RETN and RETI



        return isReturn ? Effect::Return : (opcode == 0x7B) ? Effect::LoadSp : Effect::None;
    }

    switch (opcode)
    {
    case 0xE1: return Effect::Pop;
    case 0xE3: return Effect::ExchangeTop;
    case 0xE9: return Effect::Jump;
    case 0xF9: return Effect::LoadSp;
    default:   return Effect::None;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::GetReturnAddress
//
////////////////////////////////////////////////////////////////////////////////

Word Z80CallStackRecorder::GetReturnAddress (const CallStackFrame & frame)
{
    switch (frame.kind)
    {
    case CallFrameKind::Call: return (Word) (frame.callSite + s_kCallBytes);
    case CallFrameKind::Rst:  return (Word) (frame.callSite + 1);
    default:                  return frame.callSite;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::Apply
//
//  A conditional call or return that isn't taken doesn't move SP.
//
////////////////////////////////////////////////////////////////////////////////

void Z80CallStackRecorder::Apply (const Pending & held, Word pc, Word sp)
{
    int  moved = GetDistance (held.sp, sp);



    if (TryApplyInterrupt (held, pc, sp))
    {
        return;
    }

    switch (held.effect)
    {
    case Effect::Call:
    case Effect::Restart:
        if (moved == -s_kAddressBytes)
        {
            Push (held.effect == Effect::Call ? CallFrameKind::Call : CallFrameKind::Rst, held, pc);
        }

        break;

    case Effect::Return:
        if (moved == s_kAddressBytes)
        {
            Return (held, pc, sp);
        }

        break;

    case Effect::Jump:        ReturnByJump (pc, sp);  break;
    case Effect::Pop:         Pull (held, sp);        break;
    case Effect::ExchangeTop: ExchangeTop (held);     break;
    case Effect::LoadSp:      LoadSp (held, sp);      break;
    default:                                          break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::TryApplyInterrupt
//
//  An interrupt is taken in place of an instruction, and pushes that
//  instruction's address. A PUSH moves SP the same way, but the PC is then after
//  it.
//
////////////////////////////////////////////////////////////////////////////////

bool Z80CallStackRecorder::TryApplyInterrupt (const Pending & held, Word pc, Word sp)
{
    Word  pushed = 0;



    if (GetDistance (held.sp, sp) != -s_kAddressBytes || !m_peek)
    {
        return false;
    }

    pushed = (Word) (m_peek (sp) | (m_peek ((Word) (sp + 1)) << 8));

    if (pushed != held.pc || GetDistance (held.pc, pc) == 1 || GetDistance (held.pc, pc) == 2)
    {
        return false;
    }

    Push ((pc == s_kNmiHandler) ? CallFrameKind::Nmi : CallFrameKind::Irq, held, pc);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::Push
//
//  A frame with SP above it has ended. One with SP at its level had its return
//  address removed, and its routine can be running.
//
////////////////////////////////////////////////////////////////////////////////

void Z80CallStackRecorder::Push (CallFrameKind kind, const Pending & held, Word target)
{
    CallStackFrame  * frame = nullptr;
    size_t            start = GetStackStart();



    DropBelow (held.sp, 0);

    if (m_record.frames.size() >= start + 2 && m_record.frames[m_record.frames.size() - 2].stackLevel == held.sp)
    {
        PopFrame();
    }

    //  Without the oldest frame, a break below it has nothing to be about.
    if (m_record.frames.size() >= kMaxFrames)
    {
        m_record.frames.erase (m_record.frames.begin());
        std::erase_if (m_record.breaks, [] (const CallStackRecorder::Break & each) { return each.depth == 0 && !CallStackRecorder::IsBottom (each.info.kind); });

        for (CallStackRecorder::Break & each : m_record.breaks)
        {
            each.depth -= (each.depth > 0) ? 1 : 0;
        }
    }

    frame             = &m_record.frames.emplace_back();
    frame->processor  = DebugProcessor::Z80;
    frame->callSite   = held.pc;
    frame->target     = target;
    frame->kind       = kind;
    frame->provenance = CallProvenance::Recorded;
    frame->stackLevel = held.sp;
    frame->cycle      = held.cycle;

    m_record.lastReturn.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::Return
//
//  After a return with SP below the frame's level, the PC is an address the
//  routine pushed.
//
////////////////////////////////////////////////////////////////////////////////

void Z80CallStackRecorder::Return (const Pending & held, Word pc, Word sp)
{
    DropBelow (sp, 0);

    if (HasStackFrame() && m_record.frames.back().stackLevel == sp)
    {
        EndFrame (pc, &held);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::ReturnByJump
//
//  JP (HL) to just after the call, with the return address already removed.
//
////////////////////////////////////////////////////////////////////////////////

void Z80CallStackRecorder::ReturnByJump (Word pc, Word sp)
{
    int  past = 0;



    if (!HasStackFrame() || m_record.frames.back().stackLevel != sp)
    {
        return;
    }

    past = GetDistance (GetReturnAddress (m_record.frames.back()), pc);

    if (past >= 0 && past < kMaxInlineBytes)
    {
        EndFrame (pc, nullptr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::EndFrame
//
//  Removes the innermost frame. The instruction is null for a return by a jump.
//
////////////////////////////////////////////////////////////////////////////////

void Z80CallStackRecorder::EndFrame (Word pc, const Pending * held)
{
    CallStackFrame  frame    = m_record.frames.back();
    int             past     = GetDistance (GetReturnAddress (frame), pc);
    bool            isClean  = frame.isRewritten || past == 0;
    bool            isInline = !isClean && past > 0 && past < kMaxInlineBytes && (frame.kind == CallFrameKind::Call || frame.kind == CallFrameKind::Rst);



    PopFrame();

    if (isInline)
    {
        frame.note          = "returned past inline parameters";
        m_record.lastReturn = std::move (frame);
    }
    else if (!isClean && held != nullptr)
    {
        AddBreak (CallBreakKind::ReturnMismatch, *held);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::Pull
//
//  A POP of the innermost frame's return address. One that goes past
//  it ends the frame.
//
////////////////////////////////////////////////////////////////////////////////

void Z80CallStackRecorder::Pull (const Pending & held, Word sp)
{
    size_t  depth    = 0;
    bool    isMarked = false;
    bool    isPulled = false;



    DropBelow (sp, 0);

    depth    = m_record.frames.size();
    isPulled = HasStackFrame() && GetDistance (sp, m_record.frames.back().stackLevel) < s_kAddressBytes;
    isMarked = std::ranges::any_of (m_record.breaks, [depth] (const CallStackRecorder::Break & each)
    {
        return each.depth == depth && each.info.kind == CallBreakKind::PulledReturn;
    });

    if (isPulled && !isMarked)
    {
        AddBreak (CallBreakKind::PulledReturn, held);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::ExchangeTop
//
//  EX (SP),HL replaces the return address when nothing is above it on the stack.
//
////////////////////////////////////////////////////////////////////////////////

void Z80CallStackRecorder::ExchangeTop (const Pending & held)
{
    if (HasStackFrame() && GetDistance (held.sp, m_record.frames.back().stackLevel) == s_kAddressBytes)
    {
        m_record.frames.back().isRewritten = true;
        m_record.frames.back().note        = std::format ("return address changed by the EX (SP) at Z80:${:04X}", held.pc);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::LoadSp
//
//  SP back in an older stack ends the calls made on the ones after it. SP above
//  every frame of this stack is a change to another. Anything else moves in this
//  stack, as a program does to make room for variables or to exit several
//  routines at one time.
//
////////////////////////////////////////////////////////////////////////////////

void Z80CallStackRecorder::LoadSp (const Pending & held, Word sp)
{
    size_t                    start    = GetStackStart();
    size_t                    depth    = m_record.frames.size();
    Word                      left     = held.sp;
    CallStackRecorder::Break  added;



    if (m_record.frames.empty() || TryGoBack (sp))
    {
        return;
    }

    if (depth == start || GetDistance (m_record.frames[start].stackLevel, sp) <= 0)
    {
        DropBelow (sp, 1);
        return;
    }

    std::erase_if (m_record.breaks, [depth] (const CallStackRecorder::Break & each) { return each.depth >= depth && !CallStackRecorder::IsBottom (each.info.kind); });

    added.info  = { CallBreakKind::Txs, held.pc, held.opcode, DebugProcessor::Z80 };
    added.depth = depth;
    added.sp    = left;
    m_record.breaks.push_back (added);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::TryGoBack
//
//  Whether SP is now in a stack that the Z80 left: from where SP was when it
//  left, up to that stack's outermost frame.
//
////////////////////////////////////////////////////////////////////////////////

bool Z80CallStackRecorder::TryGoBack (Word sp)
{
    size_t  start = 0;



    for (size_t i = 0; i < m_record.breaks.size(); i++)
    {
        const CallStackRecorder::Break  & each = m_record.breaks[i];
        Word                              low  = each.sp;
        size_t                            end  = each.depth;



        if (each.info.kind != CallBreakKind::Txs)
        {
            continue;
        }

        if (end > start && GetDistance (low, sp) >= 0 && GetDistance (sp, m_record.frames[start].stackLevel) >= 0)
        {
            m_record.frames.resize (end);
            std::erase_if (m_record.breaks, [end] (const CallStackRecorder::Break & other) { return other.depth > end || (other.depth == end && other.info.kind == CallBreakKind::Txs); });
            DropBelow (sp, 1);
            return true;
        }

        start = end;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::DropBelow
//
//  Removes this stack's frames whose level is less than SP, or with a margin of 1,
//  also the ones at SP.
//
////////////////////////////////////////////////////////////////////////////////

void Z80CallStackRecorder::DropBelow (Word sp, int margin)
{
    while (HasStackFrame() && GetDistance (m_record.frames.back().stackLevel, sp) >= 1 - margin)
    {
        PopFrame();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::PopFrame
//
//  A break above more frames than are left was about the frames that ended.
//
////////////////////////////////////////////////////////////////////////////////

void Z80CallStackRecorder::PopFrame()
{
    size_t  depth = m_record.frames.size() - 1;



    m_record.frames.pop_back();
    std::erase_if (m_record.breaks, [depth] (const CallStackRecorder::Break & each) { return each.depth > depth; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::AddBreak
//
//  A break replaces one above the same frames, except a change of stack, which
//  TryGoBack uses.
//
////////////////////////////////////////////////////////////////////////////////

void Z80CallStackRecorder::AddBreak (CallBreakKind kind, const Pending & held)
{
    size_t                    depth = m_record.frames.size();
    CallStackRecorder::Break  added;



    std::erase_if (m_record.breaks, [depth] (const CallStackRecorder::Break & each)
    {
        return each.depth >= depth && each.info.kind != CallBreakKind::Txs && !CallStackRecorder::IsBottom (each.info.kind);
    });

    added.info  = { kind, held.pc, held.opcode, DebugProcessor::Z80 };
    added.depth = depth;
    m_record.breaks.push_back (added);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallStackRecorder::GetStackStart
//
//  The number of frames on the stacks before the one in use.
//
////////////////////////////////////////////////////////////////////////////////

size_t Z80CallStackRecorder::GetStackStart() const
{
    size_t  start = 0;



    for (const CallStackRecorder::Break & each : m_record.breaks)
    {
        start = (each.info.kind == CallBreakKind::Txs) ? each.depth : start;
    }

    return start;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80StackWalker::Walk
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CallStackFrame> Z80StackWalker::Walk (Word sp, const CallStackPeek & peek)
{
    std::vector<CallStackFrame>  frames;
    int                          offset = 0;



    while (offset < kMaxBytes)
    {
        Word            at     = (Word) (sp + offset);
        Word            after  = (Word) (peek (at) | (peek ((Word) (at + 1)) << 8));
        Word            site   = (Word) (after - s_kCallBytes);
        Byte            opcode = peek (site);
        CallStackFrame  frame;



        if (opcode != 0xCD && (opcode & 0xC7) != 0xC4)
        {
            offset++;
            continue;
        }

        frame.processor  = DebugProcessor::Z80;
        frame.callSite   = site;
        frame.target     = (Word) (peek ((Word) (site + 1)) | (peek ((Word) (site + 2)) << 8));
        frame.kind       = CallFrameKind::Call;
        frame.provenance = CallProvenance::Guessed;
        frame.stackLevel = (Word) (at + s_kAddressBytes);
        frames.push_back (frame);

        offset += s_kAddressBytes;
    }

    return frames;
}
