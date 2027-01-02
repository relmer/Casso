#include "Pch.h"

#include "Debugger/CallStack.h"

#include "Debugger/Z80CallStackRecorder.h"
#include "Disassembler.h"





static constexpr Byte  s_kBrk         = 0x00;
static constexpr Byte  s_kPhp         = 0x08;
static constexpr Byte  s_kJsr         = 0x20;
static constexpr Byte  s_kPlp         = 0x28;
static constexpr Byte  s_kRti         = 0x40;
static constexpr Byte  s_kPha         = 0x48;
static constexpr Byte  s_kJmp         = 0x4C;
static constexpr Byte  s_kPhy         = 0x5A;
static constexpr Byte  s_kRts         = 0x60;
static constexpr Byte  s_kPla         = 0x68;
static constexpr Byte  s_kJmpIndirect = 0x6C;
static constexpr Byte  s_kPly         = 0x7A;
static constexpr Byte  s_kJmpIndexed  = 0x7C;
static constexpr Byte  s_kTxs         = 0x9A;
static constexpr Byte  s_kTas         = 0x9B;    // 6502 undocumented: SP = A & X
static constexpr Byte  s_kLas         = 0xBB;    // 6502 undocumented: SP = SP & operand
static constexpr Byte  s_kPhx         = 0xDA;
static constexpr Byte  s_kPlx         = 0xFA;

static constexpr Word  s_kStackPage   = 0x0100;
static constexpr Word  s_kNmiVector   = 0xFFFA;
static constexpr int   s_kStackTop    = 0xFF;
static constexpr int   s_kReturnBytes = 2;         // the return address a JSR pushes
static constexpr int   s_kCallBytes   = 3;         // a JSR





////////////////////////////////////////////////////////////////////////////////
//
//  StackWalker::Walk
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CallStackFrame> StackWalker::Walk (Byte sp, const CallStackPeek & peek, const std::set<Word> * routineEntries)
{
    std::vector<CallStackFrame>  frames;
    CallStackFrame               frame;
    Word                         pushed = 0;
    Word                         site   = 0;
    Word                         target = 0;
    int                          i      = sp + 1;



    while (i + 1 <= s_kStackTop)
    {
        pushed = (Word) (peek ((Word) (s_kStackPage + i)) | (peek ((Word) (s_kStackPage + i + 1)) << 8));
        site   = (Word) (pushed - 2);

        if (peek (site) == s_kJsr)
        {
            target = (Word) (peek ((Word) (site + 1)) | (peek ((Word) (site + 2)) << 8));

            if (routineEntries == nullptr || routineEntries->contains (target))
            {
                frame            = CallStackFrame();
                frame.callSite   = site;
                frame.target     = target;
                frame.kind       = CallFrameKind::Call;
                frame.provenance = CallProvenance::Guessed;
                frame.stackLevel = (Byte) (i + 1);

                frames.push_back (frame);
                i += 2;
                continue;
            }
        }

        i++;
    }

    return frames;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::Begin
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::Begin (
    Word  pc,
    Byte  opcode,
    bool  isPowerOn)
{
    Begin (pc, opcode, isPowerOn ? CallBreakKind::PowerOn : CallBreakKind::TrackingBegan);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::Begin
//
//  The bottom is where recording began, power-on, or where history starts
//  for a record rebuilt from it or begun again after a move through it.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::Begin (
    Word           pc,
    Byte           opcode,
    CallBreakKind  bottom)
{
    Pending  at;



    m_active     = true;
    m_startCycle = m_clock ? m_clock() : 0;
    m_pending.reset();
    m_frames.clear();
    m_breaks.clear();
    m_lastReturn.reset();

    at.pc     = pc;
    at.opcode = opcode;
    AddBreak (bottom, at);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::End
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::End()
{
    m_active = false;
    m_pending.reset();
    m_frames.clear();
    m_breaks.clear();
    m_lastReturn.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::OnInstruction
//
//  The instruction at pc is about to execute. The pending one before it has
//  run, so apply its effect now and make this one pending. The stack page is
//  looked up once for both.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::OnInstruction (Word pc, Byte sp, Byte opcode)
{
    DebugAddress  stack;



    if (!m_active)
    {
        return;
    }

    stack = GetStack();

    SettleOnStack (pc, sp, stack);
    m_pending = Pending { pc, sp, opcode, m_clock ? m_clock() : 0, stack, std::nullopt };
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::OnFetches
//
//  Each fetch has the registers the one before it left. The stack page is the
//  one in use now for them all, so a machine that can move its stack gives its
//  fetches one at a time.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::OnFetches (std::span<const WatchedFetch> fetches)
{
    size_t        i     = 0;
    DebugAddress  stack = GetStack();



    if (!m_active || fetches.empty())
    {
        return;
    }

    SettleOnStack (fetches[0].pc, fetches[0].sp, stack);

    for (i = 1; i < fetches.size(); i++)
    {
        const WatchedFetch  & held = fetches[i - 1];
        const WatchedFetch  & next = fetches[i];



        if (!TryApplyPlain (held, next.pc, next.sp))
        {
            MakeFrames (stack);
            Apply (MakePending (held, stack), next.pc, next.sp);
        }

        //  A call with no frame yet hasn't risen, nor has any outside it:
        //  the stack pointer is below its return address after each fetch
        //  that TryApplyPlain takes.
        if (m_openCalls.empty())
        {
            MarkRisenFrames (next.sp, stack);
        }
    }

    MakeFrames (stack);
    m_pending = MakePending (fetches.back(), stack);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::MakeFrames
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::MakeFrames (const DebugAddress & stack)
{
    for (const WatchedFetch * call : m_openCalls)
    {
        Push (CallFrameKind::Call, MakePending (*call, stack), call[1].pc);
    }

    m_openCalls.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::MakePending
//
//  Only a JSR came with its source. BRK and an interrupt are judged while
//  their pushes are in memory, and their source is looked up then.
//
////////////////////////////////////////////////////////////////////////////////

CallStackRecorder::Pending CallStackRecorder::MakePending (const WatchedFetch & fetch, const DebugAddress & stack) const
{
    Pending  held { fetch.pc, fetch.sp, fetch.opcode, fetch.cycle, stack, std::nullopt };



    if (fetch.opcode == s_kJsr)
    {
        held.source = fetch.source;
    }

    return held;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::TryApplyPlain
//
//  Apply's result for nearly every fetch a program makes: a call, the return
//  to just past it, a jump within a routine, and a push, a pull or anything
//  else with no effect on the frames. False, with nothing done, for the
//  rest: a stack pointer that wrapped or didn't move as the opcode moves it,
//  an interrupt, or a return address changed.
//
////////////////////////////////////////////////////////////////////////////////

__forceinline bool CallStackRecorder::TryApplyPlain (const WatchedFetch & held, Word pc, Byte sp)
{
    bool  hasFrame = !m_openCalls.empty() || !m_frames.empty();
    int   moved    = (int) sp - (int) held.sp;
    int   level    = 0;



    if (moved != GetStackDelta (held.opcode) || held.opcode == s_kBrk || held.opcode == s_kTxs || IsDiskBoot (held.pc, held.opcode, pc))
    {
        return false;
    }

    if (held.opcode == s_kJsr)
    {
        //  Past the limit, a call drops the oldest frame.
        if (m_frames.size() + m_openCalls.size() >= kMaxFrames)
        {
            return false;
        }

        m_openCalls.push_back (&held);
        m_lastReturn.reset();
        return true;
    }

    if (!hasFrame)
    {
        return true;
    }

    if (held.opcode == s_kRts)
    {
        return TryReturnPlain (pc, sp);
    }

    //  With the return address on the stack whole, the frame stays open, and
    //  a pull took none of it.
    level = m_openCalls.empty() ? m_frames.back().stackLevel : m_openCalls.back()->sp;

    return sp <= level - s_kReturnBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::TryReturnPlain
//
//  Ends the innermost call if this is its return, to just past its JSR.
//
////////////////////////////////////////////////////////////////////////////////

__forceinline bool CallStackRecorder::TryReturnPlain (Word pc, Byte sp)
{
    bool  isPlain = false;



    if (!m_openCalls.empty())
    {
        isPlain = m_openCalls.back()->sp == sp && pc == (Word) (m_openCalls.back()->pc + s_kCallBytes);

        if (isPlain)
        {
            m_openCalls.pop_back();
        }
    }
    else
    {
        const CallStackFrame  & top = m_frames.back();



        isPlain = top.stackLevel == sp && top.kind == CallFrameKind::Call && !top.isRewritten && pc == GetExpectedReturn (top);

        if (isPlain)
        {
            PopFrame();
        }
    }

    return isPlain;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::Settle
//
//  The registers after the held instruction ran. Called at a stop and before
//  the chain is read, between instructions, so the record includes the last
//  instruction executed.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::Settle (Word pc, Byte sp)
{
    if (m_pending.has_value())
    {
        SettleOnStack (pc, sp, GetStack());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::SettleOnStack
//
//  Settle, with the stack page in use now. An instruction that moved the stack
//  page doesn't change any frame: its stack pointer after is on another page.
//  An interrupt dispatched in its place adds a frame on the new page.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::SettleOnStack (Word pc, Byte sp, const DebugAddress & stack)
{
    Pending  held;



    if (!m_pending.has_value())
    {
        return;
    }

    held = *m_pending;
    m_pending.reset();

    //  An interrupt taken after the move pushes onto the new page from the
    //  same stack pointer.
    if (held.stack != stack)
    {
        held.stack = stack;

        if (TryApplyInterrupt (held, pc, sp))
        {
            MarkRisenFrames (sp, stack);
        }

        return;
    }

    Apply (held, pc, sp);
    MarkRisenFrames (sp, stack);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::OnReset
//
//  Every frame recorded is void; the reset itself is the bottom of the chain,
//  and a power cycle is also the start of everything the machine has run.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::OnReset (Word pc, Byte opcode, bool isPowerCycle)
{
    Pending  at;



    if (!m_active)
    {
        return;
    }

    m_pending.reset();
    m_frames.clear();
    m_breaks.clear();
    m_lastReturn.reset();

    //  The cycle count starts over at a power cycle, so the record dates
    //  from it; a reset leaves it whole, abandoning the calls before it.
    if (isPowerCycle)
    {
        m_startCycle = m_clock ? m_clock() : 0;
    }

    at.pc     = pc;
    at.opcode = opcode;
    AddBreak (isPowerCycle ? CallBreakKind::PowerOn : CallBreakKind::Reset, at);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::OnStackWrite
//
//  A frame's return address is the two bytes at its level and the one below.
//  A push -- the instruction's own, or an interrupt's -- writes at or below
//  SP as the instruction began, which the held instruction carries: a marked
//  opcode is held while it runs, and any other leaves SP where the one held
//  before it did. Only a store above that SP reaches a live frame.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::OnStackWrite (Word address, Byte value, std::optional<Byte> previous)
{
    Byte          offset = (Byte) address;
    Word          writer = 0;
    DebugAddress  stack;



    if (!m_active || m_frames.empty() || (previous.has_value() && *previous == value))
    {
        return;
    }

    if (m_pending.has_value() && offset <= m_pending->sp)
    {
        return;
    }

    stack = GetStack();

    for (auto it = m_frames.rbegin(); it != m_frames.rend(); ++it)
    {
        if (it->stack != stack || (offset != it->stackLevel && offset != (Byte) (it->stackLevel - 1)))
        {
            continue;
        }

        writer          = m_locateWriter ? m_locateWriter() : 0;
        it->isRewritten = true;
        it->note        = std::format ("return address changed by the store at ${:04X}", writer);
        return;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::GetRecord
//
////////////////////////////////////////////////////////////////////////////////

CallRecord CallStackRecorder::GetRecord() const
{
    return CallRecord { m_active, m_frames, m_breaks, m_lastReturn, m_startCycle };
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::SetRecord
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::SetRecord (const CallRecord & record)
{
    m_active     = record.isActive;
    m_frames     = record.frames;
    m_breaks     = record.breaks;
    m_lastReturn = record.lastReturn;
    m_startCycle = record.startCycle;
    m_pending.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::GetBottom
//
////////////////////////////////////////////////////////////////////////////////

std::optional<CallStackBreak> CallStackRecorder::GetBottom() const
{
    std::optional<CallStackBreak>  bottom;



    for (const Break & each : m_breaks)
    {
        if (m_active && each.depth == 0 && IsBottom (each.info.kind))
        {
            bottom = each.info;
            break;
        }
    }

    return bottom;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::RelabelBottom
//
//  The bottom of the chain, when it is of kind from, becomes of kind to,
//  where it stands; nothing else changes.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::RelabelBottom (
    CallBreakKind  from,
    CallBreakKind  to)
{
    for (Break & each : m_breaks)
    {
        if (each.depth == 0 && IsBottom (each.info.kind))
        {
            if (each.info.kind == from)
            {
                each.info.kind = to;
            }

            return;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::HasNoCallSince
//
//  A record without a clock cannot date anything, and says nothing. Calls
//  are made in order, so the innermost frame is the newest.
//
////////////////////////////////////////////////////////////////////////////////

bool CallStackRecorder::HasNoCallSince (uint64_t cycle) const
{
    bool  isDated   = m_active && m_clock;
    bool  isEmpty   = m_frames.empty();
    bool  isCovered = isDated && isEmpty && m_startCycle <= cycle;
    bool  isOlder   = isDated && !isEmpty && m_frames.back().cycle < cycle;



    return isCovered || isOlder;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::GetCallerLinks
//
//  Every frame the stack pointer has not risen above since its call. A frame
//  that has risen is passed over; the frames outside it may still hold. A
//  record without a clock cannot date a call, and gives none.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::GetCallerLinks (std::vector<CallerLink> & outLinks) const
{
    bool        isDated = m_active && m_clock;
    CallerLink  link;



    outLinks.clear();

    if (!isDated)
    {
        return;
    }

    for (const CallStackFrame & frame : m_frames)
    {
        if (frame.hasRisen)
        {
            continue;
        }

        link.cycle       = frame.cycle;
        link.callSite    = frame.callSite;
        link.stackLevel  = (Byte) frame.stackLevel;
        link.opcode      = (frame.kind == CallFrameKind::Call) ? s_kJsr : s_kBrk;
        link.isInterrupt = frame.kind == CallFrameKind::Irq || frame.kind == CallFrameKind::Nmi;

        outLinks.push_back (link);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::MarkOpcodes
//
//  Apply's opcodes, the pushes it counts toward a stack wrap, and the two
//  undocumented 6502 instructions that load the stack pointer, which Apply
//  treats as TXS.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::MarkOpcodes (bool * opcodes)
{
    static constexpr Byte  kMarked[] =
    {
        s_kBrk, s_kPhp, s_kJsr, s_kPlp, s_kRti, s_kPha, s_kJmp, s_kPhy, s_kRts, s_kPla,
        s_kJmpIndirect, s_kPly, s_kJmpIndexed, s_kTxs, s_kTas, s_kLas, s_kPhx, s_kPlx,
    };



    for (Byte opcode : kMarked)
    {
        opcodes[opcode] = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::FindStoreInProgress
//
//  Called from inside a bus write. The CPU has fetched the whole instruction
//  by the time it stores, so PC is already past it; a store that can reach
//  the stack page is three bytes (absolute, absolute indexed) or two
//  (indirect), and the one whose length ends at PC is the one running.
//
////////////////////////////////////////////////////////////////////////////////

Word CallStackRecorder::FindStoreInProgress (
    const Microcode      * set,
    Word                   pc,
    const CallStackPeek  & peek)
{
    Disassembler  disassembler (set);



    if (set == nullptr)
    {
        return pc;
    }

    for (Word length : { (Word) 3, (Word) 2 })
    {
        if (disassembler.GetLength (peek ((Word) (pc - length))) == length)
        {
            return (Word) (pc - length);
        }
    }

    return pc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::Apply
//
//  An instruction whose stack pointer did not move as its opcode moves it
//  did not do what the opcode says -- a 6502 running a 65C02 push as a NOP
//  -- and is left alone. A push or pull that crossed the page edge wrapped.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::Apply (const Pending & held, Word pc, Byte sp)
{
    int   delta    = GetStackDelta (held.opcode);
    int   level    = held.sp + delta;
    bool  isAsSaid = delta != 0 && sp == (Byte) level;



    if (TryApplyInterrupt (held, pc, sp))
    {
        return;
    }

    switch (held.opcode)
    {
    case s_kJsr:
        if (isAsSaid)
        {
            Push (CallFrameKind::Call, held, pc);
        }

        break;

    case s_kBrk:
        if (isAsSaid)
        {
            Push (CallFrameKind::Brk, held, pc);
        }

        break;

    case s_kRts:
    case s_kRti:
        Return (held, pc, sp);
        break;

    case s_kJmp:
        if (IsDiskBoot (held.pc, held.opcode, pc))
        {
            StartAtBoot (held);
            break;
        }

        Jump (held, sp);
        break;

    case s_kJmpIndirect:
    case s_kJmpIndexed:
        Jump (held, sp);
        break;

    case s_kPla:
    case s_kPlp:
    case s_kPlx:
    case s_kPly:
        if (isAsSaid)
        {
            Pull (held, sp);
        }

        break;

    case s_kTxs:
        ReloadStack (held, sp);
        break;

    case s_kTas:
    case s_kLas:
        //  A 65C02 runs both as a NOP; where SP did not move, nothing did.
        if (sp != held.sp)
        {
            ReloadStack (held, sp);
        }

        break;

    default:
        break;
    }

    if (isAsSaid && (level < 0 || level > s_kStackTop))
    {
        AddBreak (CallBreakKind::StackWrap, held);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::TryApplyInterrupt
//
//  An interrupt is dispatched in place of the held instruction: three bytes
//  pushed, the first two the held instruction's own address. BRK pushes its
//  address plus two, and nothing else pushes three, so this is exact.
//
////////////////////////////////////////////////////////////////////////////////

bool CallStackRecorder::TryApplyInterrupt (const Pending & held, Word pc, Byte sp)
{
    static constexpr int  kPushed = 3;
    Word                  pushed  = 0;
    Word                  nmi     = 0;



    if (sp != (Byte) (held.sp - kPushed))
    {
        return false;
    }

    pushed = (Word) (m_peek ((Word) (s_kStackPage + (Byte) (sp + 2))) | (m_peek ((Word) (s_kStackPage + (Byte) (sp + 3))) << 8));

    if (pushed != held.pc)
    {
        return false;
    }

    nmi = PeekWord (s_kNmiVector);
    Push ((pc == nmi) ? CallFrameKind::Nmi : CallFrameKind::Irq, held, pc);

    if (held.sp < kPushed)
    {
        AddBreak (CallBreakKind::StackWrap, held);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::Push
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::Push (CallFrameKind kind, const Pending & held, Word target)
{
    CallStackFrame  * frame = nullptr;



    //  Dropping the oldest frame drops a break below it too: it described a
    //  chain no longer kept, and a runaway recursion that wraps the stack
    //  again and again would otherwise pile its breaks up at the bottom
    //  without end. The bottom markers stay, as they do in AddBreak.
    if (m_frames.size() >= kMaxFrames)
    {
        m_frames.erase (m_frames.begin());

        std::erase_if (m_breaks, [] (const Break & each)
        {
            return each.depth == 0 && !IsBottom (each.info.kind);
        });

        for (Break & each : m_breaks)
        {
            each.depth = (each.depth > 0) ? each.depth - 1 : 0;
        }
    }

    frame             = &m_frames.emplace_back();
    frame->callSite   = held.pc;
    frame->target     = target;
    frame->kind       = kind;
    frame->provenance = CallProvenance::Recorded;
    frame->stackLevel = held.sp;
    frame->stack      = held.stack;
    frame->cycle      = held.cycle;

    if (held.source.has_value())
    {
        frame->source = *held.source;
    }
    else if (m_locateSource)
    {
        frame->source = m_locateSource (held.pc);
    }

    if (m_locateSpace)
    {
        frame->targetSpace = DebugAddress::MakeInSpace (m_locateSpace (target), 0);
    }

    AddSoftStack (*frame);

    m_lastReturn.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::Return
//
//  Frames the return passed over entirely had their return addresses pulled
//  already, and go. The frame at the level the return reached is the one it
//  ends: to the address pushed is a clean return, a few bytes past it from
//  an RTS is a return past inline parameters, and anywhere else is a break.
//  A frame whose return address a store changed returns wherever the store
//  sent it, which the frame's note already says.
//  A return that leaves SP below the frame's level is not the frame's own --
//  an RTS used as a computed jump -- and changes nothing.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::Return (const Pending & held, Word pc, Byte sp)
{
    CallStackFrame  * frame    = nullptr;
    Word              past     = 0;
    bool              isClean  = false;
    bool              isInline = false;
    size_t            top      = FindInnermost (held.stack);



    while (top != SIZE_MAX && m_frames[top].stackLevel < sp)
    {
        PopFrames (top);
        top = FindInnermost (held.stack);
    }

    if (top == SIZE_MAX || m_frames[top].stackLevel != sp)
    {
        return;
    }

    frame    = &m_frames[top];
    past     = (Word) (pc - GetExpectedReturn (*frame));
    isClean  = frame->isRewritten || past == 0;
    isInline = !isClean && held.opcode == s_kRts && frame->kind == CallFrameKind::Call && past <= kInlineParameterLimit;

    if (isInline)
    {
        frame->note  = "returned past inline parameters";
        m_lastReturn = std::move (*frame);
    }

    PopFrames (top);

    if (!isClean && !isInline)
    {
        AddBreak (CallBreakKind::ReturnMismatch, held);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::StartAtBoot
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::StartAtBoot (const Pending & held)
{
    m_frames.clear();
    m_breaks.clear();
    m_lastReturn.reset();

    AddBreak (CallBreakKind::DiskBoot, held);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::Jump
//
//  A jump with SP back at a frame's level ends that frame without a return.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::Jump (const Pending & held, Byte sp)
{
    size_t  top = FindInnermost (held.stack);



    if (top == SIZE_MAX || sp < m_frames[top].stackLevel)
    {
        return;
    }

    while (top != SIZE_MAX && m_frames[top].stackLevel <= sp)
    {
        PopFrames (top);
        top = FindInnermost (held.stack);
    }

    AddBreak (CallBreakKind::EndedByJump, held);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::Pull
//
//  A pull that reaches a byte of the innermost frame's return address. The
//  break stands until the frame ends; a frame that then returns cleanly or
//  past inline parameters takes the break with it.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::Pull (const Pending & held, Byte sp)
{
    size_t  depth    = m_frames.size();
    bool    isMarked = false;
    size_t  top      = FindInnermost (held.stack);



    if (top == SIZE_MAX || (int) sp < (int) m_frames[top].stackLevel - 1)
    {
        return;
    }

    isMarked = std::any_of (m_breaks.begin(), m_breaks.end(), [depth] (const Break & each)
    {
        return each.depth == depth && each.info.kind == CallBreakKind::PulledReturn;
    });

    if (!isMarked)
    {
        AddBreak (CallBreakKind::PulledReturn, held);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::ReloadStack
//
//  TXS: frames whose return address is now above SP are gone; the rest are
//  unverified.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::ReloadStack (const Pending & held, Byte sp)
{
    size_t  top = FindInnermost (held.stack);



    while (top != SIZE_MAX && m_frames[top].stackLevel <= sp)
    {
        PopFrames (top);
        top = FindInnermost (held.stack);
    }

    AddBreak (CallBreakKind::Txs, held);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::PopFrame
//
//  A break above more frames than remain was about frames that are gone. The
//  breaks are in order of depth, so the last one is the first to go.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::PopFrame()
{
    size_t  depth = 0;



    m_frames.pop_back();
    depth = m_frames.size();


    while (!m_breaks.empty() && m_breaks.back().depth > depth)
    {
        m_breaks.pop_back();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::PopFrames
//
//  The frame at index and every frame pushed after it, on any stack page.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::PopFrames (size_t index)
{
    while (m_frames.size() > index)
    {
        PopFrame();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::FindInnermost
//
//  The index of the innermost frame pushed on the given stack page, or
//  SIZE_MAX if no frame is on that page.
//
////////////////////////////////////////////////////////////////////////////////

size_t CallStackRecorder::FindInnermost (const DebugAddress & stack) const
{
    for (size_t index = m_frames.size(); index > 0; index--)
    {
        if (m_frames[index - 1].stack == stack)
        {
            return index - 1;
        }
    }

    return SIZE_MAX;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::GetStack
//
////////////////////////////////////////////////////////////////////////////////

DebugAddress CallStackRecorder::GetStack() const
{
    return m_locateStack ? m_locateStack() : DebugAddress (s_kStackPage);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::MarkRisenFrames
//
//  A call leaves the stack pointer two bytes below its level, or three for
//  BRK and an interrupt. A stack pointer above that, with the frame still
//  held, means the return address was pulled or skipped. Inner frames sit
//  lower on the stack, so the first frame from the inside that holds ends
//  the search. A frame on another stack page is passed over.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::MarkRisenFrames (Byte sp, const DebugAddress & stack)
{
    static constexpr int  kCallDepth      = 2;
    static constexpr int  kInterruptDepth = 3;
    int                   depth           = 0;



    for (auto it = m_frames.rbegin(); it != m_frames.rend(); ++it)
    {
        if (it->stack != stack)
        {
            continue;
        }

        depth = (it->kind == CallFrameKind::Call) ? kCallDepth : kInterruptDepth;

        if ((int) sp <= (int) it->stackLevel - depth)
        {
            break;
        }

        it->hasRisen = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::AddBreak
//
//  A new break over the same frames as an older one replaces it, so a
//  program that reloads its stack in a loop keeps one break, not thousands.
//  Where recording began, a reset and power-on stay: they are the bottom of
//  the chain.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::AddBreak (CallBreakKind kind, const Pending & held)
{
    size_t  depth = m_frames.size();
    Break   added;



    std::erase_if (m_breaks, [depth] (const Break & each)
    {
        return each.depth >= depth && !IsBottom (each.info.kind);
    });

    added.info.kind   = kind;
    added.info.pc     = held.pc;
    added.info.opcode = held.opcode;
    added.depth       = depth;

    m_breaks.push_back (added);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::IsBottom
//
//  A reset, power-on, or a bottom placed while the program ran: the bottom
//  of the chain, which no later break or dropped frame removes.
//
////////////////////////////////////////////////////////////////////////////////

bool CallStackRecorder::IsBottom (CallBreakKind kind)
{
    return kind == CallBreakKind::Reset || kind == CallBreakKind::PowerOn || kind == CallBreakKind::DiskBoot || IsMidRunBottom (kind);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::IsMidRunBottom
//
//  Where recording began or began again, and where the history a rebuilt
//  record replayed starts: the program was already running there, so calls
//  it made before may still be on the stack.
//
////////////////////////////////////////////////////////////////////////////////

bool CallStackRecorder::IsMidRunBottom (CallBreakKind kind)
{
    return kind == CallBreakKind::TrackingBegan || kind == CallBreakKind::HistoryBegan || kind == CallBreakKind::TrackingRestarted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::PeekWord
//
////////////////////////////////////////////////////////////////////////////////

Word CallStackRecorder::PeekWord (Word address) const
{
    return (Word) (m_peek (address) | (m_peek ((Word) (address + 1)) << 8));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::AddSoftStack
//
//  While llvm-mos debug info is loaded: RS0, the RC pair at RC0, and the
//  registers as the call was made. A JSR changes none of them.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackRecorder::AddSoftStack (CallStackFrame & frame) const
{
    std::optional<Word>  rc0       = m_locateRc0 ? m_locateRc0() : std::nullopt;
    CallRegisters        registers;
    Cpu6502Registers     cpu       = {};



    if (!rc0.has_value())
    {
        return;
    }

    if (m_readRegisters)
    {
        cpu         = m_readRegisters();
        registers.a = cpu.a;
        registers.x = cpu.x;
        registers.y = cpu.y;
        registers.p = cpu.p;
    }

    for (size_t i = 0; i < CallRegisters::kRcCount; i++)
    {
        registers.rc[i] = m_peek ((Word) (*rc0 + i));
    }

    frame.softStackPointer = PeekWord (*rc0);
    frame.registers        = registers;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::GetStackDelta
//
//  How far each instruction that moves the stack pointer moves it; zero for
//  the rest, and for TXS, which sets it.
//
////////////////////////////////////////////////////////////////////////////////

int CallStackRecorder::GetStackDelta (Byte opcode)
{
    //  A table, since most fetches of a run are looked up here.
    static constexpr std::array<signed char, 0x100>  kDeltas = []
    {
        std::array<signed char, 0x100>  deltas = {};



        deltas[s_kJsr] = -2;
        deltas[s_kBrk] = -3;
        deltas[s_kPha] = -1;
        deltas[s_kPhp] = -1;
        deltas[s_kPhx] = -1;
        deltas[s_kPhy] = -1;
        deltas[s_kPla] = 1;
        deltas[s_kPlp] = 1;
        deltas[s_kPlx] = 1;
        deltas[s_kPly] = 1;
        deltas[s_kRts] = 2;
        deltas[s_kRti] = 3;

        return deltas;
    }();



    return kDeltas[opcode];
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder::GetExpectedReturn
//
//  Where a clean return from the frame lands: past the JSR, past BRK and
//  its signature byte, or back at the interrupted instruction.
//
////////////////////////////////////////////////////////////////////////////////

Word CallStackRecorder::GetExpectedReturn (const CallStackFrame & frame)
{
    switch (frame.kind)
    {
    case CallFrameKind::Call:
        return (Word) (frame.callSite + s_kCallBytes);

    case CallFrameKind::Brk:
        return (Word) (frame.callSite + 2);

    default:
        return frame.callSite;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStack::Build
//
//  Hybrid walks below the recorded frames only where the record began after
//  the program did: where recording began or began again, or where the
//  history a rebuilt record replayed starts. Below a reset there is nothing
//  to find. A recorder that never began has no record, and hybrid is then
//  the walk.
//
////////////////////////////////////////////////////////////////////////////////

CallStackData CallStack::Build (
    CallStackMechanism          mechanism,
    const CallStackRecorder   & recorder,
    Byte                        sp,
    const CallStackPeek       & peek,
    const std::set<Word>      * routineEntries)
{
    return Build (mechanism, recorder.GetRecord(), sp, peek, routineEntries);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStack::Build
//
//  From a copy of the record, which can be built on any thread.
//
////////////////////////////////////////////////////////////////////////////////

CallStackData CallStack::Build (
    CallStackMechanism          mechanism,
    const CallRecord          & record,
    Byte                        sp,
    const CallStackPeek       & peek,
    const std::set<Word>      * routineEntries)
{
    CallStackData  data;
    Byte           walkFrom = sp;



    data.mechanism = mechanism;

    if (mechanism == CallStackMechanism::Walk || (mechanism == CallStackMechanism::Hybrid && !record.isActive))
    {
        for (const CallStackFrame & frame : StackWalker::Walk (sp, peek, routineEntries))
        {
            data.rows.push_back ({ frame, std::nullopt });
        }

        return data;
    }

    AddRecorded (record.frames, record.breaks, data);
    data.lastReturn = record.lastReturn;

    if (!IsWalkedBelow (mechanism, record.breaks))
    {
        return data;
    }

    if (!record.frames.empty())
    {
        walkFrom = (Byte) record.frames.front().stackLevel;
    }

    for (CallStackFrame frame : StackWalker::Walk (walkFrom, peek, routineEntries))
    {
        frame.isVerified = false;
        data.rows.push_back ({ frame, std::nullopt });
    }

    return data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStack::IsWalkedBelow
//
//  Hybrid walks the stack below the recorded frames where the record began while
//  the program was running.
//
////////////////////////////////////////////////////////////////////////////////

bool CallStack::IsWalkedBelow (CallStackMechanism mechanism, const std::vector<CallStackRecorder::Break> & breaks)
{
    return mechanism == CallStackMechanism::Hybrid &&
           std::any_of (breaks.begin(), breaks.end(), [] (const CallStackRecorder::Break & each)
           {
               return each.depth == 0 && CallStackRecorder::IsMidRunBottom (each.info.kind);
           });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStack::BuildZ80
//
////////////////////////////////////////////////////////////////////////////////

CallStackData CallStack::BuildZ80 (
    CallStackMechanism     mechanism,
    const Z80CallRecord  & record,
    Word                   sp,
    const CallStackPeek  & peek)
{
    CallStackData  data;
    bool           isWalk = mechanism == CallStackMechanism::Walk || (mechanism == CallStackMechanism::Hybrid && !record.isActive);
    Word           from   = record.frames.empty() || isWalk ? sp : record.frames.front().stackLevel;



    data.processor = DebugProcessor::Z80;
    data.mechanism = mechanism;

    if (!isWalk)
    {
        AddRecorded (record.frames, record.breaks, data);
        data.lastReturn = record.lastReturn;

        if (!IsWalkedBelow (mechanism, record.breaks))
        {
            return data;
        }
    }

    for (CallStackFrame & frame : Z80StackWalker::Walk (from, peek))
    {
        frame.isVerified = isWalk;
        data.rows.push_back ({ std::move (frame), std::nullopt });
    }

    return data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStack::AddRecorded
//
//  Innermost first: at each depth the breaks above it, newest first, then
//  the frame. Every frame after the first break is unverified. A Z80 program's
//  change to another stack is not such a break.
//
////////////////////////////////////////////////////////////////////////////////

void CallStack::AddRecorded (
    const std::vector<CallStackFrame>            & frames,
    const std::vector<CallStackRecorder::Break>  & breaks,
    CallStackData                                & data)
{
    bool            isBelow = false;
    CallStackFrame  frame;



    for (size_t depth = frames.size(); ; depth--)
    {
        for (auto it = breaks.rbegin(); it != breaks.rend(); ++it)
        {
            if (it->depth == depth)
            {
                bool  isStackChange = it->info.processor == DebugProcessor::Z80 && it->info.kind == CallBreakKind::Txs;



                data.rows.push_back ({ std::nullopt, it->info });
                isBelow = isBelow || !isStackChange;
            }
        }

        if (depth == 0)
        {
            break;
        }

        frame            = frames[depth - 1];
        frame.isVerified = !isBelow;
        data.rows.push_back ({ frame, std::nullopt });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStack::GetMechanismName
//
////////////////////////////////////////////////////////////////////////////////

const char * CallStack::GetMechanismName (CallStackMechanism mechanism)
{
    switch (mechanism)
    {
    case CallStackMechanism::Recorded: return "RECORDED";
    case CallStackMechanism::Walk:     return "WALK";
    default:                           return "HYBRID";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStack::GetKindName
//
////////////////////////////////////////////////////////////////////////////////

const char * CallStack::GetKindName (const CallStackFrame & frame)
{
    bool  isZ80 = frame.processor == DebugProcessor::Z80;



    switch (frame.kind)
    {
    case CallFrameKind::Brk:    return "BRK";
    case CallFrameKind::Irq:    return isZ80 ? "INT" : "IRQ";
    case CallFrameKind::Nmi:    return "NMI";
    case CallFrameKind::Rst:    return "RST";
    case CallFrameKind::Switch: return "switch";
    default:                    return isZ80 ? "CALL" : "JSR";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStack::GetTargetProcessor
//
////////////////////////////////////////////////////////////////////////////////

DebugProcessor CallStack::GetTargetProcessor (const CallStackFrame & frame)
{
    return (frame.kind == CallFrameKind::Switch) ? DebugProcessorText::GetOther (frame.processor) : frame.processor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStack::GetBreakKindName
//
////////////////////////////////////////////////////////////////////////////////

const char * CallStack::GetBreakKindName (CallBreakKind kind)
{
    switch (kind)
    {
    case CallBreakKind::Txs:               return "txs";
    case CallBreakKind::PulledReturn:      return "pulledReturn";
    case CallBreakKind::EndedByJump:       return "endedByJump";
    case CallBreakKind::ReturnMismatch:    return "returnMismatch";
    case CallBreakKind::StackWrap:         return "stackWrap";
    case CallBreakKind::Reset:             return "reset";
    case CallBreakKind::PowerOn:           return "powerOn";
    case CallBreakKind::HistoryBegan:      return "historyBegan";
    case CallBreakKind::TrackingRestarted: return "trackingRestarted";
    case CallBreakKind::DiskBoot:          return "diskBoot";
    default:                               return "trackingBegan";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStack::DescribeBreak
//
////////////////////////////////////////////////////////////////////////////////

std::string CallStack::DescribeBreak (const CallStackBreak & chainBreak)
{
    const char  * mnemonic = GetMnemonic (chainBreak.opcode);
    Word          pc       = chainBreak.pc;



    if (chainBreak.processor == DebugProcessor::Z80)
    {
        return DescribeZ80Break (chainBreak);
    }

    switch (chainBreak.kind)
    {
    case CallBreakKind::Txs:               return std::format ("{} at ${:04X}", (chainBreak.opcode == s_kTas || chainBreak.opcode == s_kLas) ? mnemonic : "TXS", pc);
    case CallBreakKind::PulledReturn:      return std::format ("{} at ${:04X} pulled a return address", mnemonic, pc);
    case CallBreakKind::EndedByJump:       return std::format ("{} at ${:04X} ended a call without a return", mnemonic, pc);
    case CallBreakKind::ReturnMismatch:    return std::format ("{} at ${:04X} returned to an address its call did not push", mnemonic, pc);
    case CallBreakKind::StackWrap:         return std::format ("{} at ${:04X} wrapped the stack pointer", mnemonic, pc);
    case CallBreakKind::Reset:             return std::format ("reset at ${:04X}", pc);
    case CallBreakKind::PowerOn:           return std::format ("power-on at ${:04X}, cycle 0", pc);
    case CallBreakKind::HistoryBegan:      return std::format ("Calls before history starts at ${:04X} are not available.", pc);
    case CallBreakKind::TrackingRestarted: return std::format ("Calls before ${:04X} are not available.", pc);
    case CallBreakKind::DiskBoot:          return std::format ("disk boot at ${:04X}", pc);
    default:                               return std::format ("debugger opened at ${:04X}, and no calls before it were recorded", pc);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStack::DescribeZ80Break
//
////////////////////////////////////////////////////////////////////////////////

std::string CallStack::DescribeZ80Break (const CallStackBreak & chainBreak)
{
    const char  * mnemonic = GetZ80Mnemonic (chainBreak.opcode);
    Word          pc       = chainBreak.pc;



    switch (chainBreak.kind)
    {
    case CallBreakKind::Txs:               return std::format ("LD SP at Z80:${:04X} changed to another stack", pc);
    case CallBreakKind::PulledReturn:      return std::format ("{} at Z80:${:04X} pulled a return address", mnemonic, pc);
    case CallBreakKind::ReturnMismatch:    return std::format ("{} at Z80:${:04X} returned to an address its call did not push", mnemonic, pc);
    case CallBreakKind::Reset:             return std::format ("reset at Z80:${:04X}", pc);
    case CallBreakKind::PowerOn:           return std::format ("power-on at Z80:${:04X}, cycle 0", pc);
    case CallBreakKind::HistoryBegan:      return std::format ("Calls before history starts at Z80:${:04X} are not available.", pc);
    case CallBreakKind::TrackingRestarted: return std::format ("Calls before Z80:${:04X} are not available.", pc);
    default:                               return std::format ("debugger opened at Z80:${:04X}, and no calls before it were recorded", pc);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStack::GetZ80Mnemonic
//
//  The instructions that can break the Z80's chain, by the opcode after any prefix.
//
////////////////////////////////////////////////////////////////////////////////

const char * CallStack::GetZ80Mnemonic (Byte opcode)
{
    static constexpr Byte  kIncSp = 0x33;
    static constexpr Byte  kReti  = 0x4D;
    static constexpr Byte  kEdEnd = 0x80;



    if (opcode == kIncSp)
    {
        return "INC SP";
    }

    if (opcode < kEdEnd)
    {
        return (opcode == kReti) ? "RETI" : "RETN";
    }

    return ((opcode & 0xCF) == 0xC1) ? "POP" : "RET";
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStack::GetMnemonic
//
//  The instructions that can break a chain. A wrap raised by an interrupt
//  names the instruction it interrupted, which may be any.
//
////////////////////////////////////////////////////////////////////////////////

const char * CallStack::GetMnemonic (Byte opcode)
{
    switch (opcode)
    {
    case s_kBrk:         return "BRK";
    case s_kPhp:         return "PHP";
    case s_kJsr:         return "JSR";
    case s_kPlp:         return "PLP";
    case s_kRti:         return "RTI";
    case s_kPha:         return "PHA";
    case s_kJmp:
    case s_kJmpIndirect:
    case s_kJmpIndexed:  return "JMP";
    case s_kPhy:         return "PHY";
    case s_kRts:         return "RTS";
    case s_kPla:         return "PLA";
    case s_kPly:         return "PLY";
    case s_kTxs:         return "TXS";
    case s_kTas:         return "TAS";
    case s_kLas:         return "LAS";
    case s_kPhx:         return "PHX";
    case s_kPlx:         return "PLX";
    default:             return "interrupt";
    }
}
