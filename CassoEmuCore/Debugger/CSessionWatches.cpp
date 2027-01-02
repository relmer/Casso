#include "Pch.h"

#include "Debugger/CSessionWatches.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CFrameUnwinder.h"
#include "Debugger/CSoftStackRows.h"
#include "Debugger/CWatchContext.h"
#include "Debugger/CWatchEvaluator.h"
#include "Debugger/CWatchTipText.h"
#include "Debugger/DebugSession.h"
#include "Debugger/IDebugTarget.h"
#include "Debugger/Reply.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CSessionWatches::IsCExpression
//
////////////////////////////////////////////////////////////////////////////////

bool CSessionWatches::IsCExpression (const DebugSession & session, const std::string & text)
{
    std::shared_ptr<const CDebugInfo>  info = session.GetFiles().GetCDebugInfo();



    return info != nullptr && CWatchEvaluator::IsCExpression (*info, text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSessionWatches::GetFrameRows
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CWatchRow> CSessionWatches::GetFrameRows (DebugSession & session)
{
    return Run (session, [] (CWatchEvaluator & evaluator) { return evaluator.GetFrameRows(); });
}



std::vector<CWatchRow> CSessionWatches::GetFrameRows (DebugSession & session, const CWatchFrame & frame)
{
    std::shared_ptr<const CDebugInfo>  info = session.GetFiles().GetCDebugInfo();



    if (info == nullptr)
    {
        return {};
    }

    return RunWith (session, session.GetTarget(), info, frame, [] (CWatchEvaluator & evaluator) { return evaluator.GetFrameRows(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSessionWatches::GetFrames
//
//  The call stack's frames, recorded or walked, give the callers. Code with
//  no C function and no C caller, such as a ROM routine, has no C frames.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CFrame> CSessionWatches::GetFrames (DebugSession & session, const CallStackData & calls)
{
    std::shared_ptr<const CDebugInfo>    info   = session.GetFiles().GetCDebugInfo();
    std::vector<CallStackFrame>          callers;
    std::vector<CFrame>                  frames;
    IDebugTarget                       & target = session.GetTarget();



    //  The debug info is of 6502 code.
    if (info == nullptr || calls.processor == DebugProcessor::Z80)
    {
        return frames;
    }

    for (const CallStackRow & row : calls.rows)
    {
        if (row.frame.has_value())
        {
            callers.push_back (*row.frame);
        }
    }

    frames = CFrameUnwinder::Unwind (*info, target.GetRegisters().pc, CWatchContext::ReadSoftStackPointer (target, info->registerMap), callers);

    if (std::ranges::none_of (frames, [] (const CFrame & frame) { return frame.function >= 0; }))
    {
        frames.clear();
    }

    return frames;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSessionWatches::GetStopFrames
//
//  Read only while llvm-mos debug info is loaded, so a session without it
//  does not walk the call stack at a stop.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<StopFrame> CSessionWatches::GetStopFrames (DebugSession & session)
{
    std::vector<StopFrame>  stopFrames;
    std::vector<CFrame>     frames;



    if (session.GetFiles().GetCDebugInfo() == nullptr)
    {
        return stopFrames;
    }

    frames = GetFrames (session, session.GetCallStack());

    for (const CFrame & frame : frames)
    {
        if (frame.function >= 0)
        {
            stopFrames.push_back ({ frame.name, frame.path, frame.line, frame.isInlined });
        }
    }

    return stopFrames;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSessionWatches::GetSoftStack
//
//  Each frame's variables name its bytes: the scalar rows of the frame's
//  locals that are in consecutive memory.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CSoftStackLine> CSessionWatches::GetSoftStack (DebugSession & session, const std::vector<CFrame> & frames)
{
    std::shared_ptr<const CDebugInfo>         info   = session.GetFiles().GetCDebugInfo();
    std::vector<std::vector<CSoftStackSlot>>  slots;
    IDebugTarget                            & target = session.GetTarget();



    if (info == nullptr)
    {
        return {};
    }

    for (const CFrame & frame : frames)
    {
        slots.push_back (CSoftStackRows::GetSlots (GetFrameRows (session, CFrameUnwinder::GetWatchFrame (frame))));
    }

    return CSoftStackRows::Build (frames, slots, info->softStackTop, [&target] (Word address, Byte & value) { return target.TryPeek (address, value); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSessionWatches::Evaluate
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CWatchRow> CSessionWatches::Evaluate (DebugSession & session, const std::string & text)
{
    return Run (session, [&text] (CWatchEvaluator & evaluator) { return evaluator.Evaluate (text); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSessionWatches::Evaluate
//
//  In a frame of the call stack, as its Locals are read.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CWatchRow> CSessionWatches::Evaluate (DebugSession & session, const std::string & text, const CWatchFrame & frame)
{
    std::shared_ptr<const CDebugInfo>  info = session.GetFiles().GetCDebugInfo();



    if (info == nullptr)
    {
        return {};
    }

    return RunWith (session, session.GetTarget(), info, frame, [&text] (CWatchEvaluator & evaluator) { return evaluator.Evaluate (text); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSessionWatches::Run
//
//  An evaluator of the innermost frame, with the session's symbols for the
//  addresses in pointers; no rows without C debug info.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CWatchRow> CSessionWatches::Run (DebugSession & session, const Body & body)
{
    std::shared_ptr<const CDebugInfo>  info = session.GetFiles().GetCDebugInfo();



    if (info == nullptr)
    {
        return {};
    }

    return RunWith (session, session.GetTarget(), info, std::nullopt, body);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSessionWatches::RunWith
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CWatchRow> CSessionWatches::RunWith (
    const DebugSession                        & session,
    IDebugTarget                              & target,
    const std::shared_ptr<const CDebugInfo>   & info,
    const std::optional<CWatchFrame>          & chosen,
    const Body                                & body)
{
    CWatchFrame        frame     = chosen.value_or (CWatchFrame { target.GetRegisters().pc, CWatchContext::ReadSoftStackPointer (target, info->registerMap) });
    CWatchContext      context     (target, *info, frame);
    CWatchEvaluator    evaluator   (info, context, [&session] (Word address, std::string & name)
    {
        SymbolTableId  table = SymbolTableId::Main;

        return session.GetSymbols (DebugProcessor::M6502).TryFindName (address, name, table);
    },
    [&session] (const std::string & name, Word & address)
    {
        return session.TryResolveSymbol (name, address);
    });



    return body (evaluator);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSessionWatches::EvaluateNumber
//
//  The value is cut to 32 bits, as 035's conditions are.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CSessionWatches::EvaluateNumber (
    const DebugSession  & session,
    IDebugTarget        & target,
    const std::string   & text,
    int32_t             & value,
    std::string         & error)
{
    HRESULT                            hr     = S_OK;
    std::shared_ptr<const CDebugInfo>  info   = session.GetFiles().GetCDebugInfo();
    int64_t                            number = 0;



    value = 0;
    CBRF (info, error = "No C program is loaded.");

    RunWith (session, target, info, std::nullopt, [&] (CWatchEvaluator & evaluator)
    {
        hr = evaluator.EvaluateNumber (text, number, error);
        return std::vector<CWatchRow>();
    });
    CHR (hr);

    value = (int32_t) number;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSessionWatches::GetTips
//
//  Each global's, while the PC is in C code.
//
////////////////////////////////////////////////////////////////////////////////

std::map<std::string, std::string> CSessionWatches::GetTips (DebugSession & session)
{
    std::shared_ptr<const CDebugInfo>   info = session.GetFiles().GetCDebugInfo();
    std::map<std::string, std::string>  tips;



    if (info == nullptr || info->FindFunctionAt (session.GetTarget().GetRegisters().pc) < 0)
    {
        return tips;
    }

    for (const CVariable & variable : info->variables)
    {
        if ((variable.scope == CVariableScope::Global || variable.scope == CVariableScope::FileStatic) && !tips.contains (variable.name))
        {
            AddRowTips (Evaluate (session, variable.name), tips);
        }
    }

    return tips;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSessionWatches::GetFrameTips
//
//  The tip of each row of a frame's variables, with the rows under it for a
//  struct, array, or pointer target.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::map<std::string, std::string>> CSessionWatches::GetFrameTips (DebugSession & session, const std::vector<CFrame> & frames)
{
    std::vector<std::map<std::string, std::string>>  all;
    std::vector<CWatchRow>                           rows;



    for (const CFrame & frame : frames)
    {
        std::map<std::string, std::string>  tips;

        rows = GetFrameRows (session, CFrameUnwinder::GetWatchFrame (frame));

        AddRowTips (rows, tips);
        all.push_back (std::move (tips));
    }

    return all;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSessionWatches::AddRowTips
//
//  A member, element, or pointer target has the tip of its path, so the
//  source view has one over `b->x` and `a[2]` as over `b`. The first row of a
//  path has the tip, and the last row of a name, as an inner block's variable
//  hides an outer one.
//
////////////////////////////////////////////////////////////////////////////////

void CSessionWatches::AddRowTips (const std::vector<CWatchRow> & rows, std::map<std::string, std::string> & tips)
{
    for (size_t i = 0; i < rows.size(); i++)
    {
        const std::string  & key = (rows[i].depth == 0 || rows[i].path.empty()) ? rows[i].name : rows[i].path;

        if (rows[i].depth == 0 || !tips.contains (key))
        {
            tips[key] = CWatchTipText::Build (std::span<const CWatchRow> (rows).subspan (i));
        }
    }
}
