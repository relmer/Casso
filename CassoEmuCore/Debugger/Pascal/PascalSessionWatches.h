#pragma once

#include "Debugger/CWatchRow.h"

class DebugSession;
class PascalTips;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSessionWatches
//
//  The Pascal variables of a debug session's stop, for the panes and commands. A
//  frame is an index in the Pascal call stack, the running procedure first.
//
////////////////////////////////////////////////////////////////////////////////

class PascalSessionWatches
{
public:
    //  Whether a text is a variable of a loaded listing, or a part of one.
    static bool                    IsVariable   (const DebugSession & session, const std::string & text);

    //  Whether a listing has the frame's procedure.
    static bool                    IsDeclared   (DebugSession & session, size_t frame);
    static std::vector<CWatchRow>  GetFrameRows (DebugSession & session, size_t frame);

    //  A variable, or a part of one as a row's path has it, with the rows under
    //  it; or one row with the reason that it can't be read.
    static std::vector<CWatchRow>  Evaluate     (DebugSession & session, const std::string & text, size_t frame);

    static std::shared_ptr<const PascalTips>  GetTips (DebugSession & session, size_t frame);

private:
    //  The first identifier of a text.
    static std::string  GetIdentifier (const std::string & text);
};
