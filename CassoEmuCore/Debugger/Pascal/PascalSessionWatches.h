#pragma once

#include "Debugger/CWatchRow.h"
#include "Debugger/Pascal/PascalWatchContext.h"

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
    //  Whether a text is a Pascal expression with a variable of a listing, or of
    //  the Pascal made from a program.
    static bool                    IsExpression (const DebugSession & session, const std::string & text);

    //  Whether a text begins with a variable of a listing and isn't a Pascal
    //  expression, with the reason.
    static bool                    HasError     (const DebugSession & session, const std::string & text, std::string & outError);

    //  Whether a listing has the frame's procedure.
    static bool                    IsDeclared   (DebugSession & session, size_t frame);
    static std::vector<CWatchRow>  GetFrameRows (DebugSession & session, size_t frame);

    //  An expression, with the rows under it for a variable or a part of one; or
    //  one row with the reason that it has no value.
    static std::vector<CWatchRow>  Evaluate     (DebugSession & session, const std::string & text, size_t frame);

    static std::shared_ptr<const PascalTips>  GetTips (DebugSession & session, size_t frame);

    //  The same for a view, and the memory its variables are in.
    static std::shared_ptr<const PascalTips>  MakeTips (const PascalView & view, const PascalSourceList & sources, size_t frame, const PascalWatchContext::Peek & peek);
};
