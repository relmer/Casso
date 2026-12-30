#pragma once

#include "Pch.h"

#include "Debugger/DebugHook.h"
#include "Debugger/Pascal/PascalMachine.h"
#include "Debugger/Reply.h"

class BreakpointTable;
class IDebugExpressionContext;
struct Breakpoint;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStepKind / PascalStop
//
//  breakpointId is absent for a step.
//
////////////////////////////////////////////////////////////////////////////////

enum class PascalStepKind
{
    Into,
    Over,
    Out,
};

struct PascalStop
{
    StopReason          reason = StopReason::PascalStep;
    std::optional<int>  breakpointId;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitor
//
//  The Pascal breakpoints and steps of a debug session, tested where the
//  interpreter fetches a p-code instruction, so nothing is tested between two
//  fetches and nothing at all while no Pascal breakpoint is enabled and no
//  step is under way.
//
//  A step is a run that ends at a fetch: into at the next one, over at the
//  next one in the same procedure or its caller, and out in the caller. A
//  procedure's frame is below its caller's in memory, so a call made by the
//  step has a lower MP.
//
//  A replay of history has a monitor with no counting and no stop to report.
//
////////////////////////////////////////////////////////////////////////////////

class PascalStopMonitor
{
public:
    PascalStopMonitor (BreakpointTable & table, IPascalMemory & memory);

    //  True when the machine stops before the instruction at pc.
    bool                Poll          (Word pc, const IDebugExpressionContext & context);

    bool                TryBeginStep  (PascalStepKind kind, uint32_t count, std::string & outError);
    void                EndStep       ()       { m_step.reset(); }
    bool                HasStep       () const { return m_step.has_value(); }

    bool                HasStop       () const { return m_stop.has_value(); }
    const PascalStop  & GetStop       () const { return *m_stop; }
    void                ClearStop     ()       { m_stop.reset(); }

    void                SetReplay     ()       { m_isReplay = true; }

    //  The step a replay ends at, for a step back from the frame at mp. The
    //  breakpoints are not tested while there is one.
    void                SetReplayStep (std::optional<PascalStepKind> kind, Word mp);

    //  The pages of the addresses where an interpreter fetches, while there is
    //  anything to test.
    void                MarkPages     (DebugHookFilter::Table & pages);

    //  After a reset, a move through history, or a write by the debugger.
    void                Rebase        ();

    PascalMachine     & GetMachine    ()       { return m_machine; }

    //  The hash of the segment that ends at `last`, or an empty string.
    const std::string & GetHash       (Word last);

private:
    //  mp is the frame the step began in.
    struct Step
    {
        PascalStepKind  kind  = PascalStepKind::Into;
        uint32_t        count = 1;
        Word            mp    = 0;
    };

    bool  IsArmed          () const;
    bool  IsFetchOfAnother (Word pc) const;
    bool  PollInstruction  (const IDebugExpressionContext & context);
    bool  IsAt             (const Breakpoint & entry, const PascalLocation & location, Word seg);
    bool  IsStepDone       (Word mp);
    void  NoteLoad         (Word ipc);

    BreakpointTable              & m_table;
    PascalMachine                  m_machine;
    std::optional<Step>            m_step;
    std::optional<PascalStop>      m_stop;
    std::map<Word, std::string>    m_hashes;     // by the address of the segment's last word
    bool                           m_isReplay = false;
};
