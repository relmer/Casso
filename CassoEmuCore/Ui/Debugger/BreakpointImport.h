#pragma once

#include "Debugger/DebugCommand.h"

class DebugSession;
struct Reply;





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointImport
//
//  Import in the breakpoints pane (FR-121): the breakpoints of a script in
//  any console dialect -- the AppleWin form BPSAVE writes, or WinDbg's or
//  GSSquared's commands -- added to those already set. Only breakpoint lines
//  are read. A MODE line sets the dialect tried first for the lines after it.
//  A line that sets a breakpoint in some dialect runs as typed, in that
//  dialect, as does BRKUNINIT ON or BRKUNSTABLE ON; a line that disables,
//  enables or changes one is applied to the breakpoint its number stands for
//  -- the script counts its breakpoints from 0, as it would after its own
//  clear-all -- and every other line, a clear among them, is skipped rather
//  than run. A breakpoint whose definition is the same as one already set is
//  removed again, so a load doesn't add copies, and the script's lines that
//  change it are passed over.
//
////////////////////////////////////////////////////////////////////////////////

class BreakpointImport
{
public:
    using LineRunner = std::function<Reply (const std::string & line, CommandMode mode)>;

    //  Runs the script's breakpoint lines through `run` and gives how many
    //  of its lines were skipped. Blank lines and MODE lines are not counted.
    static int  Run (DebugSession & session, const std::string & script, const LineRunner & run);

private:
    //  A script's breakpoint that was a copy of one already set.
    static constexpr int  kDuplicate = -2;

    static bool  IsClearAll    (const std::string & line);
    static bool  IsStopSetting (const DebugCommand & command);
    static int   RemoveCopy    (DebugSession & session, int added);
    static bool  TryReadMode   (const std::string & line, CommandMode & mode);
    static bool  TryParse      (DebugSession & session, const std::string & line, CommandMode mode, DebugCommand & command);
    static bool  TryApply      (const std::string & line, const DebugCommand & command, const std::vector<int> & created, const LineRunner & run);
    static bool  TryApplyFlags (const std::string & line, const std::vector<int> & created, const LineRunner & run);
};
