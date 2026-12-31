#include "Pch.h"

#include "Debugger/Reverse/ReverseStepper.h"
#include "Debugger/DebugMemoryView.h"
#include "Debugger/DebugZ80.h"
#include "IZ80DebugInfo.h"
#include "Debugger/Reverse/HistorySpan.h"
#include "Debugger/Reverse/IReverseSeeker.h"
#include "Debugger/Reverse/IReverseStopTest.h"
#include "Debugger/Reverse/KeyframeStore.h"
#include "Debugger/Reverse/Replayer.h"
#include "Debugger/Reverse/ReplayStepTable.h"
#include "Debugger/Reverse/ReverseSeeker.h"
#include "Debugger/Reverse/Z80CallSearch.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::ReverseStepper
//
////////////////////////////////////////////////////////////////////////////////

ReverseStepper::ReverseStepper (
    MachineHost       & machine,
    KeyframeStore     & keyframes,
    HistoryTimeline   & timeline,
    Replayer          & replayer,
    HistorySpan       & span,
    ReplayStepTable   & stepTable,
    IReverseSeeker    & seeker) :
    m_machine   (machine),
    m_keyframes (keyframes),
    m_timeline  (timeline),
    m_replayer  (replayer),
    m_span      (span),
    m_stepTable (stepTable),
    m_seeker    (seeker)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::Release
//
//  Frees the stack-level buffer and the caller links.
//
////////////////////////////////////////////////////////////////////////////////

void ReverseStepper::Release()
{
    DiscardCallerLinks();

    m_stackLevels = std::vector<ReplayStackLevel>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::DiscardCallerLinks
//
////////////////////////////////////////////////////////////////////////////////

void ReverseStepper::DiscardCallerLinks()
{
    m_callerLinks.clear();

    m_callerDepth   = 0;
    m_callerLanding = UINT64_MAX;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::StepBack
//
//  To the instruction before this one. The first step into a stretch builds
//  its table. Where both processors run, it is the one before for the current
//  processor.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseStepper::StepBack (ReverseResult & result)
{
    HRESULT     hr       = S_OK;
    uint64_t    position = m_machine.GetRunner().GetPosition();
    uint64_t    oldest   = GetOldestPosition();
    uint64_t    target   = position - 1;
    ReplayStep  step;



    if (position <= oldest)
    {
        hr = m_seeker.LandAt (oldest, ReverseOutcome::AtHistoryStart, result);
        CHR (hr);
        BAIL_OUT_IF (true, S_OK);
    }

    m_isCut = false;

    hr = GetStep (target, step);
    CHR (hr);

    if (!m_isCut && IsParallelMachine())
    {
        hr = FindParallelStep (oldest, step, target);
        CHR (hr);
    }

    if (m_isCut)
    {
        result = m_cutResult;
        BAIL_OUT_IF (true, S_OK);
    }

    hr = m_seeker.LandAt (target, ReverseOutcome::Moved, result);
    CHR (hr);

    result.processor = GetNextProcessor();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::FindParallelStep
//
//  The newest instruction of the current processor at or before target. Few of
//  the other's instructions fit in the time of one, so with more than
//  kMaxOthers of them the current processor was stopped, and the step is to
//  target.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseStepper::FindParallelStep (
    uint64_t           oldest,
    const ReplayStep & newest,
    uint64_t         & target)
{
    constexpr uint64_t  kMaxOthers = 64;
    HRESULT             hr         = S_OK;
    DebugProcessor      processor  = GetProcessor();
    ReplayStep          step       = newest;
    uint64_t            q          = target;



    while (step.processor != processor && q > oldest && target - q < kMaxOthers)
    {
        q--;

        hr = GetStep (q, step);
        CHR (hr);

        BAIL_OUT_IF (m_isCut, S_OK);
    }

    if (step.processor == processor)
    {
        target = q;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::GetProcessor
//
//  The processor a step is for: the debugger's current one, or the one whose
//  instruction is next when none has been set.
//
////////////////////////////////////////////////////////////////////////////////

DebugProcessor ReverseStepper::GetProcessor() const
{
    bool  hasZ80 = DebugZ80::Find (m_machine).cpu != nullptr;



    return hasZ80 ? m_processor.value_or (GetNextProcessor()) : DebugProcessor::M6502;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::GetNextProcessor
//
////////////////////////////////////////////////////////////////////////////////

DebugProcessor ReverseStepper::GetNextProcessor() const
{
    return DebugZ80::Find (m_machine).isNext ? DebugProcessor::Z80 : DebugProcessor::M6502;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::IsParallelMachine
//
////////////////////////////////////////////////////////////////////////////////

bool ReverseStepper::IsParallelMachine() const
{
    DebugZ80  z80 = DebugZ80::Find (m_machine);



    return z80.cpu != nullptr && !z80.isExclusive;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::StepBackOver
//
//  To the instruction before this one at the same stack depth: when the one
//  before was a return, back over the whole call to its JSR. The other
//  processor's instructions are passed over. With none of the current
//  processor's earlier in history, it is one instruction back.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseStepper::StepBackOver (ReverseResult & result)
{
    HRESULT   hr      = S_OK;
    uint64_t  current = m_machine.GetRunner().GetPosition();
    bool      isFound = false;
    uint64_t  target  = 0;



    m_isCut     = false;
    m_isStopped = false;

    if (GetProcessor() == DebugProcessor::Z80)
    {
        hr = FindZ80Target (current, false, isFound, target);
        CHR (hr);
    }
    else
    {
        hr = FindStepOverTarget (current, m_machine.GetCpu()->GetSP(), isFound, target);
        CHR (hr);
    }

    hr = Land (isFound, target, result);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::StepBackOut
//
//  To the JSR, or the interrupt, that entered the current routine. Live,
//  the debugger's call record returns at once when no call in history
//  entered it, and the machine stays where it is; when it has the call, the
//  machine seeks straight to it. Otherwise the search walks back, and ends
//  at the call it finds.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseStepper::StepBackOut (ReverseResult & result)
{
    HRESULT   hr      = S_OK;
    uint64_t  current = m_machine.GetRunner().GetPosition();
    int       spNow   = m_machine.GetCpu()->GetSP();
    bool      isZ80   = GetProcessor() == DebugProcessor::Z80;
    bool      isDone  = false;
    bool      isFound = false;
    uint64_t  target  = 0;



    if (!isZ80 && HasNoCaller())
    {
        ReverseSeeker::FillResult (m_machine, result);
        result.outcome = ReverseOutcome::NoCaller;
        BAIL_OUT_IF (true, S_OK);
    }

    m_isCut     = false;
    m_isStopped = false;

    if (isZ80)
    {
        hr = FindZ80Target (current, true, isFound, target);
        CHR (hr);
    }
    else
    {
        hr = StepOutByRecord (isDone, result);
        CHR (hr);

        BAIL_OUT_IF (isDone, S_OK);

        hr = FindStepOutTarget (current, spNow, isFound, target);
        CHR (hr);
    }

    hr = Land (isFound, target, result);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::Land
//
//  Where a search ended: the cut it made, the target it found, where the
//  user stopped it, or the start of history.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseStepper::Land (bool isFound, uint64_t target, ReverseResult & result)
{
    HRESULT         hr      = S_OK;
    ReverseOutcome  outcome = ReverseOutcome::Moved;



    if (m_isCut)
    {
        result = m_cutResult;
        BAIL_OUT_IF (true, S_OK);
    }

    outcome = isFound ? ReverseOutcome::Moved : ReverseOutcome::AtHistoryStart;
    outcome = m_isStopped ? ReverseOutcome::Stopped : outcome;

    hr = m_seeker.LandAt (isFound ? target : GetOldestPosition(), outcome, result);
    CHR (hr);

    result.processor = GetNextProcessor();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::StepBackCycles
//
//  Back by a cycle count, a scanline or a frame, to the first instruction
//  boundary at or after the target cycle.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseStepper::StepBackCycles (
    uint64_t         cycles,
    ReverseResult  & result)
{
    HRESULT   hr          = S_OK;
    EmuCpu  * cpu         = m_machine.GetCpu();
    uint64_t  now         = 0;
    uint64_t  oldestCycle = 0;
    uint64_t  target      = 0;
    bool      isBeforeAll = false;



    CBRA (cpu);

    now         = cpu->GetHistoryCycles();
    oldestCycle = (m_keyframes.GetArena().GetCount() > 0) ? m_keyframes.GetArena().GetInfo (0).cycle : now;
    target      = (now > cycles) ? now - cycles : 0;
    isBeforeAll = target < oldestCycle;

    hr = m_seeker.SeekToCycle (isBeforeAll ? oldestCycle : target, result);
    CHR (hr);

    if (isBeforeAll && result.outcome == ReverseOutcome::Moved)
    {
        result.outcome = ReverseOutcome::AtHistoryStart;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::PrepareRecentSteps
//
//  Behind live, the step table gets the instructions that led to the
//  current position, so the trace pane can list them: a step command has
//  usually built it already; otherwise the stretch is replayed once and the
//  machine put back where it was. A replay that diverges cuts history, and
//  result then reports the cut in place of the command's outcome.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseStepper::PrepareRecentSteps (ReverseResult & result)
{
    HRESULT        hr        = S_OK;
    uint64_t       position  = m_machine.GetRunner().GetPosition();
    ReplayStep     step;
    ReverseResult  landed;



    BAIL_OUT_IF (!m_span.IsInHistory() || position <= GetOldestPosition() || m_stepTable.Leads (position), S_OK);

    m_isCut = false;

    hr = GetStep (position - 1, step);
    CHR (hr);

    if (m_isCut)
    {
        result = m_cutResult;
        BAIL_OUT_IF (true, S_OK);
    }

    BAIL_OUT_IF (m_machine.GetRunner().GetPosition() == position, S_OK);

    hr = m_seeker.SeekToPosition (position, landed);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::GetRecentSteps
//
////////////////////////////////////////////////////////////////////////////////

void ReverseStepper::GetRecentSteps (
    size_t                     count,
    std::vector<ReplayStep>  & outSteps) const
{
    m_stepTable.GetRecent (m_machine.GetRunner().GetPosition(), count, outSteps);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::GetStep
//
//  The registers the instruction at position began with, from the table of
//  its stretch, which is built first when the table has another stretch or
//  none. The machine is where building the table left it, so the caller
//  seeks afterward.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseStepper::GetStep (
    uint64_t      position,
    ReplayStep  & outStep)
{
    HRESULT  hr      = S_OK;
    bool     isFound = false;
    Stretch  stretch;



    hr = m_seeker.LeaveLive();
    CHR (hr);

    hr = m_keyframes.WaitForPending();
    CHR (hr);

    isFound = TryFindStretch (position, stretch);
    CBRAEx (isFound, E_INVALIDARG);

    if (!m_stepTable.IsBuiltFor (stretch.start, stretch.end))
    {
        hr = BuildStepTable (stretch);
        CHR (hr);

        BAIL_OUT_IF (m_isCut, S_OK);
    }

    outStep = m_stepTable.Get (position);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::BuildStepTable
//
//  Replays the whole stretch once from its keyframe, filling the registers
//  of every instruction in it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseStepper::BuildStepTable (const Stretch & stretch)
{
    HRESULT                    hr     = S_OK;
    std::vector<ReplayStep>  & steps  = m_stepTable.BeginFill();
    ReplayTarget               target;
    ReplayReport               report;



    hr = m_replayer.RestoreKeyframe (stretch.keyframe);
    CHR (hr);

    target.position = stretch.end;

    hr = m_replayer.RunTo (target, stretch.end, nullptr, report, &steps);
    CHR (hr);

    if (report.isDiverged)
    {
        m_stepTable.Discard();

        hr = Cut (report);
        CHR (hr);
        BAIL_OUT_IF (true, S_OK);
    }

    hr = m_stepTable.Commit (stretch.start, stretch.end);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::Cut
//
//  A replay for a step diverged: history is cut, and the step reports the
//  cut.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseStepper::Cut (const ReplayReport & report)
{
    HRESULT  hr = S_OK;



    hr = m_seeker.HandleDivergence (report, m_cutResult);
    CHR (hr);

    m_isCut = true;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::ReplayStackLevels
//
//  The stack pointer each instruction from the start of the stretch that
//  has end - 1 up to end began with, into m_stackLevels: a replay from
//  the stretch's keyframe.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseStepper::ReplayStackLevels (
    uint64_t    end,
    Stretch   & outStretch)
{
    HRESULT       hr      = S_OK;
    bool          isFound = false;
    size_t        count   = 0;
    ReplayTarget  target;
    ReplayReport  report;



    hr = m_seeker.LeaveLive();
    CHR (hr);

    hr = m_keyframes.WaitForPending();
    CHR (hr);

    isFound = TryFindStretch (end - 1, outStretch);
    CBRAEx (isFound, E_INVALIDARG);

    m_stackLevels.clear();

    hr = m_replayer.RestoreKeyframe (outStretch.keyframe);
    CHR (hr);

    target.position = end;

    hr = m_replayer.RunTo (target, outStretch.end, nullptr, report, nullptr, &m_stackLevels);
    CHR (hr);

    if (report.isDiverged)
    {
        hr = Cut (report);
        CHR (hr);
        BAIL_OUT_IF (true, S_OK);
    }

    count = m_stackLevels.size();
    CBRA (count == end - outStretch.start);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::FindPrevious
//
//  Moves the walk to the newest instruction of its processor before where it
//  is, replaying one stretch at a time. outFound is false at the start of
//  history, after a cut, and when the user stopped the search.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseStepper::FindPrevious (
    StackWalk  & walk,
    bool       & outFound)
{
    HRESULT   hr     = S_OK;
    uint64_t  oldest = GetOldestPosition();



    outFound = false;

    while (!outFound && walk.position > oldest)
    {
        if (!walk.isLoaded || walk.position == walk.stretch.start)
        {
            m_isStopped = (walk.isLoaded || walk.isFirstAsked) && m_seeker.IsStopDue (walk.from, walk.position);
            BAIL_OUT_IF (m_isStopped, S_OK);

            hr = ReplayStackLevels (walk.position, walk.stretch);
            CHR (hr);

            BAIL_OUT_IF (m_isCut, S_OK);

            walk.isLoaded = true;
        }

        walk.position--;
        walk.level = m_stackLevels[static_cast<size_t> (walk.position - walk.stretch.start)];
        outFound   = walk.level.processor == walk.processor;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::FindStepOverTarget
//
//  The instruction before current, unless it was a return: an instruction
//  that began with the stack two or more bytes deeper than now. Then the
//  target is the newest instruction before it that began no deeper than now,
//  which is the JSR (or the interrupted instruction) the return came back
//  over.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseStepper::FindStepOverTarget (
    uint64_t    current,
    int         spNow,
    bool      & outFound,
    uint64_t  & outTarget)
{
    constexpr int  kRtsRise  = 2;
    constexpr int  kRtiRise  = 3;
    HRESULT        hr        = S_OK;
    int            rise      = 0;
    bool           isEarlier = false;
    StackWalk      walk      { current, current, DebugProcessor::M6502 };



    outFound = false;

    hr = FindPrevious (walk, isEarlier);
    CHR (hr);

    BAIL_OUT_IF (m_isCut, S_OK);

    if (!isEarlier)
    {
        outFound  = walk.position < current;
        outTarget = m_isStopped ? walk.position : current - 1;
        BAIL_OUT_IF (true, S_OK);
    }

    //  An RTS raises the stack pointer by two and an RTI by three. A
    //  larger rise is a TXS that reset the stack, which is one instruction
    //  to step back over and no return to search for the call of.
    rise     = spNow - static_cast<int> (walk.level.sp);
    outFound = rise != kRtsRise && rise != kRtiRise;

    while (!outFound && isEarlier)
    {
        hr = FindPrevious (walk, isEarlier);
        CHR (hr);

        BAIL_OUT_IF (m_isCut, S_OK);

        outFound = m_isStopped || (isEarlier && static_cast<int> (walk.level.sp) >= spNow);
    }

    outTarget = walk.position;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::FindStepOutTarget
//
//  Walking back, the call that entered the current routine is the newest
//  JSR (the stack two bytes deeper after it) or interrupt (three bytes)
//  whose stack after it is as shallow as anything since: a call that already
//  returned left a shallower stack behind it. The search replays one stretch
//  at a time, newest first. The progress runs to where the search ended, the
//  last stretch included.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseStepper::FindStepOutTarget (
    uint64_t    current,
    int         spNow,
    bool      & outFound,
    uint64_t  & outTarget)
{
    constexpr int  kCallDepth      = 2;
    constexpr int  kInterruptDepth = 3;
    HRESULT        hr              = S_OK;
    int            spNext          = spNow;
    int            ceiling         = spNow;
    int            pushed          = 0;
    bool           isEarlier       = true;
    bool           isStopDue       = false;
    StackWalk      walk            { current, current, DebugProcessor::M6502, true };



    outFound = false;

    while (!outFound && isEarlier)
    {
        hr = FindPrevious (walk, isEarlier);
        CHR (hr);

        BAIL_OUT_IF (m_isCut, S_OK);

        if (isEarlier)
        {
            pushed   = static_cast<int> (walk.level.sp) - spNext;
            outFound = (pushed == kCallDepth || pushed == kInterruptDepth) && spNext >= ceiling;
            spNext   = walk.level.sp;
            ceiling  = std::max (ceiling, spNext);
        }
    }

    outFound  = outFound || m_isStopped;
    outTarget = walk.position;
    isStopDue = m_seeker.IsStopDue (current, walk.position);
    IGNORE_RETURN_VALUE (isStopDue, false);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::FindZ80Target
//
//  Where a step back over or out of Z80 code lands.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseStepper::FindZ80Target (
    uint64_t    current,
    bool        isOut,
    bool      & outFound,
    uint64_t  & outTarget)
{
    HRESULT                hr        = S_OK;
    Z80Registers           registers = DebugZ80::Find (m_machine).cpu->GetRegisters();
    Z80CallSearch::Result  found     = Z80CallSearch::Result::Search;
    bool                   isEarlier = true;
    bool                   isStopDue = false;
    uint64_t               first     = current;
    uint64_t               previous  = current;
    Z80CallSearch          search;
    StackWalk              walk      { current, current, DebugProcessor::Z80, isOut };



    outFound = false;

    if (isOut)
    {
        search.BeginOut (registers.sp);
    }
    else
    {
        search.BeginOver (registers.pc, registers.sp);
    }

    while (!outFound && isEarlier)
    {
        previous = walk.position;

        hr = FindPrevious (walk, isEarlier);
        CHR (hr);

        BAIL_OUT_IF (m_isCut, S_OK);

        if (isEarlier)
        {
            first    = (first == current) ? walk.position : first;
            found    = search.TakeEarlier (walk.level);
            outFound = found != Z80CallSearch::Result::Search;
        }
    }

    outTarget = (found == Z80CallSearch::Result::First) ? first : (found == Z80CallSearch::Result::Previous) ? previous : walk.position;

    if (m_isStopped)
    {
        outFound = true;
    }
    else if (!outFound && search.IsInBlock())
    {
        outFound  = true;
        outTarget = previous;
    }
    else if (!outFound && !isOut && first == current && walk.position < current)
    {
        outFound  = true;
        outTarget = current - 1;
    }

    isStopDue = isOut && m_seeker.IsStopDue (current, walk.position);
    IGNORE_RETURN_VALUE (isStopDue, false);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::HasNoCaller
//
//  Only live: the call record follows the machine as it runs, and stands
//  for where history ends, not for a position inside it.
//
////////////////////////////////////////////////////////////////////////////////

bool ReverseStepper::HasNoCaller() const
{
    bool  isAskable = m_span.IsRecording() && m_span.IsLive() && m_callerProbe && m_keyframes.GetArena().GetCount() > 0;



    return isAskable && m_callerProbe (m_keyframes.GetArena().GetInfo (0).cycle);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::StepOutByRecord
//
//  The innermost link the call record gives is the call the search would
//  find, so the machine seeks straight to the cycle it began at: one
//  keyframe loaded and at most one stretch replayed. The landing is checked
//  against the link (the cycle, PC and stack pointer, and the JSR or BRK
//  there), and on a mismatch, with no link, or with a link older than
//  history, outIsDone stays false and the search runs.
//  A replay that diverges cuts history, and result then reports the cut.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseStepper::StepOutByRecord (
    bool           & outIsDone,
    ReverseResult  & result)
{
    HRESULT     hr       = S_OK;
    size_t      count    = 0;
    bool        hasLinks = false;
    bool        isUsable = false;
    CallerLink  link;



    outIsDone = false;

    hr = m_keyframes.WaitForPending();
    CHR (hr);

    hasLinks = TryGetCallerLinks (count);
    BAIL_OUT_IF (!hasLinks || count == 0, S_OK);

    link     = m_callerLinks[count - 1];
    isUsable = link.cycle >= m_keyframes.GetArena().GetInfo (0).cycle;

    if (!isUsable)
    {
        DiscardCallerLinks();
        BAIL_OUT_IF (true, S_OK);
    }

    hr = m_seeker.SeekToCycle (link.cycle, result);
    CHR (hr);

    if (result.outcome == ReverseOutcome::HistoryCut)
    {
        outIsDone = true;
        BAIL_OUT_IF (true, S_OK);
    }

    //  Z80 instructions can come before it at the same cycle.
    while (GetNextProcessor() == DebugProcessor::Z80 && m_machine.GetCpu()->GetHistoryCycles() == link.cycle && !m_span.IsLive())
    {
        hr = m_seeker.SeekToPosition (m_machine.GetRunner().GetPosition() + 1, result);
        CHR (hr);
    }

    if (!IsAtCallerLink (link))
    {
        DiscardCallerLinks();
        BAIL_OUT_IF (true, S_OK);
    }

    if (m_stepTable.HasSteps() && !m_stepTable.Contains (result.position))
    {
        m_stepTable.Discard();
    }

    m_callerDepth   = count - 1;
    m_callerLanding = m_machine.GetRunner().GetPosition();
    result.outcome   = ReverseOutcome::Moved;
    result.processor = DebugProcessor::M6502;
    outIsDone        = true;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::TryGetCallerLinks
//
//  How many of the links step back out may use from where the machine is:
//  live, the record is read now and all of them; behind live, the ones
//  outside the call the last step back out landed on, while the machine is
//  on it. From that call, the search would find the next link out: any call
//  between the two that the stack has not risen above since is in the
//  record, as a link between them.
//
////////////////////////////////////////////////////////////////////////////////

bool ReverseStepper::TryGetCallerLinks (size_t & outCount)
{
    bool  isAskable = m_span.IsRecording() && m_span.IsLive() && m_callerLinksProbe && m_keyframes.GetArena().GetCount() > 0;
    bool  isLanded  = !m_span.IsLive() && m_machine.GetRunner().GetPosition() == m_callerLanding;



    if (isAskable)
    {
        m_callerLinksProbe (m_callerLinks);

        m_callerDepth   = m_callerLinks.size();
        m_callerLanding = m_machine.GetRunner().GetPosition();
    }

    outCount = m_callerDepth;

    return isAskable || isLanded;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::IsAtCallerLink
//
//  The machine is where the link's call began: at its cycle, with its PC
//  and stack pointer, and on a JSR or BRK when it was one.
//
////////////////////////////////////////////////////////////////////////////////

bool ReverseStepper::IsAtCallerLink (const CallerLink & link)
{
    const EmuCpu     * cpu    = m_machine.GetCpu();
    DebugMemoryView    memory (m_machine);
    Byte               opcode = 0;
    bool               isRead = memory.TryPeek (link.callSite, opcode);
    bool               isCall = link.isInterrupt || (isRead && opcode == link.opcode);



    return cpu->GetHistoryCycles() == link.cycle && cpu->GetPC() == link.callSite && cpu->GetSP() == link.stackLevel && isCall;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::TryFindStretch
//
////////////////////////////////////////////////////////////////////////////////

bool ReverseStepper::TryFindStretch (uint64_t position, Stretch & outStretch) const
{
    return m_timeline.TryFindStretch (position, m_span.GetLiveEndPosition (m_machine.GetRunner().GetPosition()), outStretch);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseStepper::GetOldestPosition
//
////////////////////////////////////////////////////////////////////////////////

uint64_t ReverseStepper::GetOldestPosition() const
{
    return m_timeline.GetOldestPosition (m_machine.GetRunner().GetPosition());
}
