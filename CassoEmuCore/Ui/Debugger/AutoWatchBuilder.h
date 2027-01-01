#pragma once

#include "Ui/Debugger/DebuggerViewSnapshot.h"
#include "Ui/Debugger/InstructionTouches.h"
#include "Ui/Debugger/PascalAutoWatches.h"
#include "Ui/Debugger/Z80InstructionTouches.h"

class DebugSession;





////////////////////////////////////////////////////////////////////////////////
//
//  AutoWatchBuilder
//
//  The automatic watches of a stopped machine: what the instruction at the
//  PC touches and, after a step, what the instruction that just ran touched.
//  At a line of C or Pascal, also the variables and members the line reads
//  or writes, and what the line before it assigned; and in a Pascal program, what
//  its p-code instruction touches. The Autos pane lists the ones of the code on
//  screen.
//
////////////////////////////////////////////////////////////////////////////////

class AutoWatchBuilder
{
public:
    //  Notes the stop a build arrives at. Before the code views, which mark
    //  the line a step just ran.
    void  UpdateLastStop   (DebugSession & session, DebuggerViewSnapshot & snapshot) const;
    void  BuildAutoWatches (DebugSession & session, DebuggerViewSnapshot & snapshot) const;

    //  The C frame's parameters and locals, and the source view's tips.
    void  BuildCWatches    (DebugSession & session, size_t frame, DebuggerViewSnapshot & snapshot) const;

    //  After BuildCWatches: when the selected frame is a C function with line
    //  info, the variables and members of its source line, and what the
    //  statement above it assigned.
    void  BuildCAutoWatches      (DebugSession & session, DebuggerViewSnapshot & snapshot) const;
    void  BuildPascalWatches     (DebugSession & session, DebuggerViewSnapshot & snapshot) const;
    void  BuildPascalAutoWatches (DebugSession & session, DebuggerViewSnapshot & snapshot) const { m_pascal.Build (session, snapshot); }

    //  A variable, or a member expression of one, in a line of C: `p`, `p->x`, `a[2]`. `root`
    //  is the variable it starts with, and `start` and `end` are its place in
    //  the line.
    struct Reference
    {
        std::string  text;
        std::string  root;
        size_t       start = 0;
        size_t       end   = 0;
    };

    //  The references in a line of C in the order they appear, a subscript's
    //  after the one it is in, leaving out comments, string and character
    //  literals, and a name that is called.
    static std::vector<Reference>  GetReferences (const std::string & text);

    //  The references the line assigns: left of `=` or of a compound
    //  assignment, and operands of `++` and `--`.
    static std::vector<Reference>  GetAssigned (const std::string & text);

    //  The identifiers in a line of C source, leaving out comments, string and
    //  character literals, and a member after `.` or `->`.
    static std::set<std::string>  GetIdentifiers (const std::string & text);

    //  A reference with each subscript that is not a number replaced by its
    //  value: `gGrid[r][col]` becomes `gGrid[0][1]`. A subscript whose value
    //  `getIndex` returns false for, or that is not an integer, is left as it is.
    using IndexFn = std::function<bool (const std::string & expression, std::string & value)>;
    static std::string  ResolveSubscripts (const std::string & text, const IndexFn & getIndex);

    //  What the statement at the stop before this one assigned, its
    //  subscripts as they were then.
    const std::vector<Reference> &  GetPreviousAssigned() const { return m_lastCStop.previousAssigned; }

private:
    void         UpdateLastZ80Stop (DebugSession & session, DebuggerViewSnapshot & snapshot) const;
    static bool  IsSameRegisters   (const Cpu6502Registers & left, const Cpu6502Registers & right);
    static void  ResolveBanks      (const IDebugTarget & target, InstructionTouches::Result & touches);
    static void  AddAutoWatches  (DebugSession & session, const InstructionTouches::Result & touches,
                                  const Cpu6502Registers & now, bool isPrevious,
                                  std::vector<DebuggerViewSnapshot::AutoWatchLine> & lines);
    static void  AddZ80AutoWatches (DebugSession & session, const Z80InstructionTouches::Result & touches, const Z80Registers & now,
                                    bool isPrevious, std::vector<DebuggerViewSnapshot::AutoWatchLine> & lines);
    static void  AddUnlisted       (DebuggerViewSnapshot::AutoWatchLine && line, std::vector<DebuggerViewSnapshot::AutoWatchLine> & lines);

    //  The instruction at the last stop and where it would leave the
    //  machine. At the next stop, if the registers are exactly that, it IS
    //  the instruction that just ran -- a step -- and its touches are shown
    //  as the previous instruction's. After a free run they are not, and it
    //  is left out rather than shown for an instruction that did not just run.
    //
    //  A paused machine rebuilds on every click, so the stop is recognized by
    //  its registers: the same registers are the same stop, and what was
    //  worked out on arriving there stands.
    struct LastStop
    {
        Cpu6502Registers                           at       = {};
        InstructionTouches::Result                 here;
        std::optional<InstructionTouches::Result>  previous;
        bool                                       isValid  = false;
    };

    mutable LastStop  m_lastStop;

    //  The same for the Z80. `target` is where the instruction at the stop
    //  branches or calls, and `branchedFrom` is the address of the one that ran
    //  before the stop, when it branched there.
    struct LastZ80Stop
    {
        Z80Registers                                  at;
        Z80InstructionTouches::Result                 here;
        std::optional<Z80InstructionTouches::Result>  previous;
        std::optional<Word>                           target;
        std::optional<Word>                           branchedFrom;
        bool                                          isValid = false;
    };

    mutable LastZ80Stop  m_lastZ80Stop;

    //  The innermost C frame at the last stop, recognized by its PC, and the
    //  line of the stop before it in the same function, or 0. `assigned` is
    //  what the stop's line assigns, with the subscripts' values at the stop,
    //  which are the ones the statement uses. `previousAssigned` is the same
    //  for the stop before.
    struct LastCStop
    {
        uint32_t                pc           = 0;
        int                     file         = -1;
        int                     function     = -1;
        uint32_t                line         = 0;
        uint32_t                previousLine = 0;
        bool                    isValid      = false;
        std::vector<Reference>  assigned;
        std::vector<Reference>  previousAssigned;
    };

    mutable LastCStop          m_lastCStop;
    mutable PascalAutoWatches  m_pascal;

    static void  ScanReferences          (const std::string & text, size_t from, size_t to, std::vector<Reference> & references);
    static bool  TryGetPreviousStatement (const DebugSession & session, int file, int line, std::string & text);
    static bool  IsGlobalName            (const DebugSession & session, const std::string & name);
    static bool  IsOnPath                (const std::string & path, const std::string & text);
    static bool  TryGetIndex             (DebugSession & session, const DebuggerViewSnapshot & snapshot, const CWatchFrame & frame,
                                          const std::string & expression, std::string & value);
};
