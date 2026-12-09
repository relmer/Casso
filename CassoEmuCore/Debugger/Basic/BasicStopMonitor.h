#pragma once

#include "Pch.h"

#include "Debugger/Basic/ApplesoftProgram.h"
#include "Debugger/Basic/BasicProgramFactory.h"
#include "Debugger/DebugHook.h"
#include "Debugger/Reply.h"

class BreakpointTable;
class IDebugExpressionContext;
class IDebugTarget;





////////////////////////////////////////////////////////////////////////////////
//
//  BasicStepKind
//
////////////////////////////////////////////////////////////////////////////////

enum class BasicStepKind
{
    Statement,
    Line,
    Out,
};





////////////////////////////////////////////////////////////////////////////////
//
//  BasicStop
//
//  The stop Poll found: a breakpoint's, with its id, a step's end, or an
//  error, and what the stop reports.
//
////////////////////////////////////////////////////////////////////////////////

struct BasicStop
{
    StopReason           reason = StopReason::Breakpoint;
    std::optional<int>   breakpointId;
    BasicStopReport      report;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BasicStopMonitor
//
//  The BASIC breakpoints, the error stop and the BASIC steps for Applesoft
//  and the Apple ///'s Business BASIC (research R19), tested where the
//  interpreter's code passes (research R-043). For Applesoft: the JSR to the statement
//  dispatcher, which executes in NEWSTT and in BASIC.SYSTEM's statement
//  loop under ProDOS with CURLIN set and TXTPTR on the statement's first
//  token; NEWSTT finding the end of the program; and ERROR, with the
//  error's code in X. The hook filter marks those pages only while an entry
//  or a step is armed, so a run with none pays nothing.
//
//  A line begins where TXTPTR is just past the high byte of the line's
//  number, as it is after a new line's header; after a colon it is just
//  past the colon. A variable entry compares the value at each statement
//  boundary of the program with the value at the one before, so the
//  statement that made a change stops at the boundary after it. A boundary
//  after one in direct mode only takes the values, so RUN's clearing and a
//  value typed at the prompt stop nothing.
//
////////////////////////////////////////////////////////////////////////////////

class BasicStopMonitor
{
public:
    static constexpr Word  kSignature  = 0xD81D;    // NEWSTT's JSR CHRGET, JSR the dispatcher: Applesoft's mark
    static constexpr Word  kStatement  = 0xD820;    // the JSR to the statement dispatcher: a statement begins
    static constexpr Word  kProgramEnd = 0xD826;    // NEWSTT at the program's end
    static constexpr Word  kError      = 0xD412;    // ERROR, the error's code in X
    static constexpr Word  kMessages   = 0xD260;    // the error messages, each one's last character with its high bit set

    explicit BasicStopMonitor (BreakpointTable & table) : m_table (table) {}

    //  Applesoft's statement loop at its address, as it is in the ][+, //e,
    //  enhanced //e and //c ROMs; false while the $D000 bank has other code.
    static bool  IsApplesoftVisible (const IDebugExpressionContext & context);

    //  The same test of the ROM image, true too while the language card
    //  banks RAM over Applesoft, as ProDOS does during its calls.
    static bool  IsApplesoftInRom   (const IDebugTarget & target);

    //  The pages the enabled entries are tested on.
    void  MarkPages            (DebugHookFilter::Table & pages) const;
    void  ForgetDisabledValues ();

    //  A step to the next statement, the next line, or the statement after
    //  the newest GOSUB returns; false, with the reason, where Applesoft is
    //  not in memory or no GOSUB is active.
    bool  TryBeginStep (BasicStepKind kind, const IDebugExpressionContext & context, std::string & error);
    void  EndStep      ()       { m_step.reset(); }
    bool  IsStepping   () const { return m_step.has_value(); }

    //  Clears the values the variable entries compare against, for a reset
    //  or a different machine: the next boundary takes them again.
    void  Rebase();

    //  Takes the values the variable entries compare against from memory as
    //  it is now, for a machine whose memory changed other than by the
    //  program: a move through history, a replay's snapshot, an edit. A
    //  change the program makes from here on stops at the next boundary.
    void  TakeValues (const IDebugExpressionContext & context);

    //  Before the instruction at pc: true when an entry or the step stops.
    //  Every entry that matches counts the hit.
    bool  Poll (Word pc, const IDebugExpressionContext & context);

    bool                     HasStop   () const { return m_stop.has_value(); }
    const BasicStop        & GetStop   () const { return *m_stop; }
    void                     ClearStop ()       { m_stop.reset(); }

    //  For a replay's stop test: Poll counts no hit and makes no report
    //  beyond whether an entry stops.
    void  SetReplay() { m_isReplay = true; }

    //  Where the program is read from: the interpreter in memory, or for a
    //  test, a program over a memory image.
    using ProgramSource = std::function<std::unique_ptr<IBasicProgram> (const IDebugExpressionContext &, std::string &)>;
    void  SetProgramSource (ProgramSource source) { m_create = std::move (source); }

private:
    struct Step
    {
        BasicStepKind  kind  = BasicStepKind::Statement;
        Word           frame = 0;      // Out: the GOSUB frame's first byte
    };

    using Peek = ApplesoftProgram::Peek;

    bool  PollBoundary (Word pc, const IBasicProgram & program, const IDebugExpressionContext & context);
    bool  PollError    (const IBasicProgram & program, const IDebugExpressionContext & context);
    bool  IsStepDone   (bool isLine, const IBasicProgram & program) const;

    static Peek         MakePeek        (const IDebugExpressionContext & context);
    static bool         IsApplesoftIn   (const Peek & peek);

    BreakpointTable                      & m_table;
    std::map<int, std::vector<Byte>>       m_values;
    bool                                   m_wasProgram = false;
    std::optional<Word>                    m_lastLine;
    std::optional<Step>                    m_step;
    std::optional<BasicStop>               m_stop;
    bool                                   m_isReplay   = false;
    ProgramSource                          m_create     = &BasicProgramFactory::Create;
};
