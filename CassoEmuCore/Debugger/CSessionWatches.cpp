#include "Pch.h"

#include "Debugger/CSessionWatches.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CWatchContext.h"
#include "Debugger/CWatchEvaluator.h"
#include "Debugger/CWatchTipText.h"
#include "Debugger/DebugSession.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CSessionWatches::IsCPath
//
////////////////////////////////////////////////////////////////////////////////

bool CSessionWatches::IsCPath (const DebugSession & session, const std::string & text)
{
    std::shared_ptr<const CDebugInfo>  info = session.GetFiles().GetCDebugInfo();



    return info != nullptr && CWatchEvaluator::IsCPath (*info, text);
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

    return RunWith (session, info, body);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSessionWatches::RunWith
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CWatchRow> CSessionWatches::RunWith (DebugSession & session, const std::shared_ptr<const CDebugInfo> & info, const Body & body)
{
    IDebugTarget     & target    = session.GetTarget();
    CWatchFrame        frame     = { target.GetRegisters().pc, CWatchContext::ReadSoftStackPointer (target, info->registerMap) };
    CWatchContext      context     (target, *info, frame);
    CWatchEvaluator    evaluator   (info, context, [&session] (Word address, std::string & name)
    {
        SymbolTableId  table = SymbolTableId::Main;

        return session.GetSymbols().TryFindName (address, name, table);
    });



    return body (evaluator);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSessionWatches::GetTips
//
//  Globals first, so a local of the same name replaces its tip.
//
////////////////////////////////////////////////////////////////////////////////

std::map<std::string, std::string> CSessionWatches::GetTips (DebugSession & session)
{
    std::shared_ptr<const CDebugInfo>   info = session.GetFiles().GetCDebugInfo();
    std::map<std::string, std::string>  tips;
    std::vector<CWatchRow>              rows;
    std::vector<CWatchRow>              one;



    if (info == nullptr || info->FindFunctionAt (session.GetTarget().GetRegisters().pc) < 0)
    {
        return tips;
    }

    for (const CVariable & variable : info->variables)
    {
        if ((variable.scope == CVariableScope::Global || variable.scope == CVariableScope::FileStatic) && !tips.contains (variable.name))
        {
            tips[variable.name] = CWatchTipText::Build (Evaluate (session, variable.name));
        }
    }

    rows = GetFrameRows (session);

    for (size_t i = 0; i < rows.size(); i++)
    {
        if (rows[i].depth != 0)
        {
            continue;
        }

        one.assign (rows.begin() + (std::ptrdiff_t) i, rows.end());
        tips[rows[i].name] = CWatchTipText::Build (one);
    }

    return tips;
}
