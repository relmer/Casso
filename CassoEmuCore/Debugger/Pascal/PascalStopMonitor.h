#pragma once

#include "Pch.h"

#include "Debugger/DebugHook.h"
#include "Debugger/Pascal/PascalChangeMonitor.h"
#include "Debugger/Pascal/PascalExpressionCache.h"
#include "Debugger/Pascal/PascalFrameWalker.h"
#include "Debugger/Pascal/PascalMachine.h"
#include "Debugger/Pascal/PascalSources.h"
#include "Debugger/Reply.h"

class  BreakpointTable;
class  IDebugExpressionContext;
class  PascalWatchContext;
struct Breakpoint;
struct PascalView;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStepKind / PascalStop
//
//  breakpointId is absent for a step. variable and its values are those of a
//  change breakpoint, and error is an execution error's number. assembly is the
//  6502 procedure a step into its call ended at.
//
////////////////////////////////////////////////////////////////////////////////

enum class PascalStepKind
{
    Into,
    Over,
    Out,
};

//  The line a step by line begins in, which it does not stop at again in the
//  same frame. The source's id is 0 for none.
struct PascalStepLine
{
    int  source = 0;
    int  line   = 0;

    bool  operator== (const PascalStepLine & other) const = default;
};

struct PascalStop
{
    StopReason          reason = StopReason::PascalStep;
    std::optional<int>  breakpointId;
    std::string         variable;
    std::string         previous;
    std::string         value;
    std::optional<int>  error;

    std::optional<PascalPosition>  assembly;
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
//  A step by line goes on from there to the start of a line, so it runs
//  through a procedure that has no source, and through the operating system
//  unless it began there. In a procedure with none, a step is
//  by p-code instruction.
//
//  A step into a call of an assembly procedure ends at its first 6502
//  instruction, which is not at a fetch, so every instruction is tested during a
//  step into.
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

    bool                TryBeginStep  (PascalStepKind kind, uint32_t count, bool isByLine, std::string & outError);
    void                EndStep       ()       { m_step.reset(); m_call.reset(); }
    bool                HasStep       () const { return m_step.has_value(); }

    bool                HasStop       () const { return m_stop.has_value(); }
    const PascalStop  & GetStop       () const { return *m_stop; }
    void                ClearStop     ()       { m_stop.reset(); }

    //  Whether an address is in an assembly procedure of a segment in memory.
    bool                IsInAssembly  (Word pc);

    //  Whether the 6502 is in one, and whether its next instruction returns.
    bool                IsInAssembly      ();
    bool                IsLeavingAssembly ();

    void                SetReplay     ()       { m_isReplay = true; }

    //  The step a replay ends at, for a step back from the frame at mp. The
    //  breakpoints are not tested while there is one.
    void                SetReplayStep (std::optional<PascalStepKind> kind, Word mp, const std::optional<PascalStepLine> & line);

    //  The line the program is in the code of, when a step can go by line from
    //  here. isAtStart is whether a step could have stopped here.
    std::optional<PascalStepLine>  GetLine (bool & outIsAtStart);

    //  The sources a step by line stops in.
    void                SetSources    (std::shared_ptr<const PascalSourceList> sources) { m_sources = std::move (sources); }

    //  The pages of the addresses where an interpreter fetches, while there is
    //  anything to test.
    void                MarkPages     (DebugHookFilter::Table & pages);

    //  After a reset, a move through history, or a write by the debugger.
    void                Rebase        ();

    PascalMachine     & GetMachine    ()       { return m_machine; }

    //  Called at the first instruction after the interpreter loads a segment.
    void                SetOnLoad     (std::function<void ()> onLoad) { m_onLoad = std::move (onLoad); }

    //  Whether a condition is an expression with a variable of a source, and its
    //  value in the running procedure. TryTest is false with outError for one
    //  that has no value there.
    bool                IsExpression  (const std::string & text) { return m_expressions.Find (m_sources, text) != nullptr; }
    bool                TryTest       (const std::string & text, bool & outIsTrue, std::string & outError);

    //  The hash of the segment that ends at `last`, or an empty string.
    const std::string & GetHash       (PCodeAddress last);

private:
    //  mp is the frame the step began in.
    struct Step
    {
        PascalStepKind  kind  = PascalStepKind::Into;
        uint32_t        count = 1;
        Word            mp    = 0;

        std::optional<PascalStepLine>  line;                 // absent for a step by p-code instruction
        bool                           isSystem = false;     // it began in the operating system
    };

    //  The call the last instruction makes, during a step into. seg is 0 for a call
    //  to another segment, which can load at the call.
    struct Call
    {
        int           segment   = 0;
        int           procedure = 0;
        PCodeAddress  seg       = 0;
    };

    bool         IsArmed     () const;
    static void  MarkFetches (const PascalInterpreterInfo & info, DebugHookFilter::Table & pages);

    void  NoteCall         (const PascalRegisters & registers, const PascalLocation & location);
    bool  PollAssembly     (Word pc);
    bool  IsFetchOfAnother (Word pc) const;
    bool  PollInstruction  (const IDebugExpressionContext & context);
    bool  PollError        (const IDebugExpressionContext & context);
    bool  IsAt             (const Breakpoint & entry, const PascalLocation & location, PCodeAddress seg);
    bool  IsStepDone       (Word mp, const PascalLocation & location, PCodeAddress seg);
    bool  IsLineStepDone   (Word mp, const PascalLocation & location, PCodeAddress seg);

    std::optional<PascalStepLine>  FindLine (const PascalLocation & location, PCodeAddress seg, bool & outIsAtStart);
    bool                           IsSystem (const std::optional<PascalStepLine> & line) const;
    void                           NoteLoad (PCodeAddress ipc);

    std::shared_ptr<const PascalCodeSegment>  FindCode      (PCodeAddress last);
    void                                      MakeFrameView (const PascalFrame & frame, const PascalRegisters & registers, PascalView & outView);
    bool                                      ReadChange    (const Breakpoint & entry, const PascalFrame & running, const PascalRegisters & registers, int runningSource, PascalChangeSample & outSample);
    bool                                      FindFrame     (const PascalPosition & scope, const PascalFrame & running, PascalFrame & outFrame);
    void                                      PollChanges   (const PascalRegisters & registers, const PascalLocation & location);

    BreakpointTable                          & m_table;
    PascalMachine                              m_machine;
    std::optional<Step>                        m_step;
    std::optional<PascalStop>                  m_stop;
    std::function<void ()>                     m_onLoad;
    bool                                     m_isLoading   = false;
    std::optional<Call>                      m_call;
    std::shared_ptr<const PascalSourceList>  m_sources     = std::make_shared<const PascalSourceList>();
    PascalExpressionCache                    m_expressions;
    PascalChangeMonitor                      m_changes;

    //  The segments that were looked at, by the address of the last word. Null
    //  for one that can't be read.
    std::map<PCodeAddress, std::shared_ptr<const PascalCodeSegment>>  m_segments;
    bool                                       m_isReplay = false;
};
