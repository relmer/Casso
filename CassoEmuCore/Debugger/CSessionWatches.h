#pragma once

#include "Debugger/CWatchRow.h"

class CDebugInfo;
struct CFrame;
struct CSoftStackLine;
struct StopFrame;
struct CallStackData;
class CWatchEvaluator;
class DebugSession;
class IDebugTarget;





////////////////////////////////////////////////////////////////////////////////
//
//  CSessionWatches
//
//  C watches of a debug session's stopped machine: the loaded llvm-mos debug
//  info read through the innermost frame, at the live PC and RS0, or through
//  a frame of the call stack.
//
////////////////////////////////////////////////////////////////////////////////

class CSessionWatches
{
public:
    //  Whether a name in the text is a C variable of the loaded program.
    static bool  IsCExpression (const DebugSession & session, const std::string & text);

    //  The parameters and locals in scope while the PC is in C code with
    //  debug info; none otherwise.
    static std::vector<CWatchRow>  GetFrameRows (DebugSession & session);
    static std::vector<CWatchRow>  GetFrameRows (DebugSession & session, const CWatchFrame & frame);

    //  The C frames of the call stack, innermost first; none without debug
    //  info or without a frame in C code.
    static std::vector<CFrame>     GetFrames    (DebugSession & session, const CallStackData & calls);

    //  The same frames as a stop reports them, innermost first: the function,
    //  its file, and the line. Frames in no function are left out.
    static std::vector<StopFrame>  GetStopFrames (DebugSession & session);

    //  The Stack pane's Soft stack section for the frames of the call stack.
    static std::vector<CSoftStackLine>  GetSoftStack (DebugSession & session, const std::vector<CFrame> & frames);

    static std::vector<CWatchRow>  Evaluate (DebugSession & session, const std::string & text);
    static std::vector<CWatchRow>  Evaluate (DebugSession & session, const std::string & text, const CWatchFrame & frame);

    //  A C expression's value at the innermost frame, for a condition.
    static HRESULT  EvaluateNumber (const DebugSession & session, IDebugTarget & target, const std::string & text, int32_t & value, std::string & error);

    //  The source view's tip text for each global, by the name the source has.
    static std::map<std::string, std::string>  GetTips (DebugSession & session);

    //  The tip text for each parameter and local in scope of each frame, in
    //  the order of the frames.
    static std::vector<std::map<std::string, std::string>>  GetFrameTips (DebugSession & session, const std::vector<CFrame> & frames);

private:
    //  The tip of each row of `rows`: a top-level one by its name, and a row
    //  under another by its path, with the rows under it.
    static void  AddRowTips (const std::vector<CWatchRow> & rows, std::map<std::string, std::string> & tips);

    using Body = std::function<std::vector<CWatchRow> (CWatchEvaluator & evaluator)>;

    static std::vector<CWatchRow>  Run     (DebugSession & session, const Body & body);
    static std::vector<CWatchRow>  RunWith (const DebugSession & session, IDebugTarget & target, const std::shared_ptr<const CDebugInfo> & info, const std::optional<CWatchFrame> & frame, const Body & body);
};
