#include "Pch.h"

#include "Debugger/DebugSession.h"
#include "Debugger/Pascal/PascalExpressionParser.h"
#include "Debugger/Pascal/PascalSessionWatches.h"
#include "Debugger/Pascal/PascalTips.h"
#include "Debugger/Pascal/PascalWatchRows.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSessionWatches::IsExpression
//
//  Any other text is an expression of the debugger's.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSessionWatches::IsExpression (const DebugSession & session, const std::string & text)
{
    PascalSyntax  syntax;
    std::string   error;



    return PascalExpressionParser::TryParse (text, syntax, error) && PascalSources::HasVariable (*session.GetPascalSources(), syntax);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSessionWatches::HasError
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSessionWatches::HasError (const DebugSession & session, const std::string & text, std::string & outError)
{
    PascalSyntax                                 syntax;
    PascalSyntax                                 first;
    std::string                                  error;
    auto                                         isPart = [] (char ch) { return std::isalnum ((unsigned char) ch) != 0 || ch == '_'; };
    size_t                                       length = (size_t) (std::ranges::find_if_not (text, isPart) - text.begin());



    if (length == 0 || PascalExpressionParser::TryParse (text, syntax, error))
    {
        return false;
    }

    first.kind       = PascalSyntax::Kind::Identifier;
    first.identifier = text.substr (0, length);
    outError         = error;
    return PascalSources::HasVariable (*session.GetPascalSources(), first);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSessionWatches::IsDeclared
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSessionWatches::IsDeclared (DebugSession & session, size_t frame)
{
    std::shared_ptr<const PascalView>        view    = session.GetPascalView();
    std::shared_ptr<const PascalSourceList>  sources = session.GetPascalSources();



    return view != nullptr && PascalWatchContext (*view, frame, *sources, session.GetTarget()).GetScope() >= 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSessionWatches::GetFrameRows
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CWatchRow> PascalSessionWatches::GetFrameRows (DebugSession & session, size_t frame)
{
    std::shared_ptr<const PascalView>        view    = session.GetPascalView();
    std::shared_ptr<const PascalSourceList>  sources = session.GetPascalSources();



    if (view == nullptr)
    {
        return {};
    }

    PascalWatchContext  context (*view, frame, *sources, session.GetTarget());

    return PascalWatchRows (context).GetFrameRows();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSessionWatches::Evaluate
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CWatchRow> PascalSessionWatches::Evaluate (DebugSession & session, const std::string & text, size_t frame)
{
    std::shared_ptr<const PascalView>        view    = session.GetPascalView();
    std::shared_ptr<const PascalSourceList>  sources = session.GetPascalSources();



    if (view == nullptr)
    {
        return { PascalWatchRows::MakeErrorRow (text, "No Pascal program is stopped.") };
    }

    PascalWatchContext  context (*view, frame, *sources, session.GetTarget());

    return PascalWatchRows (context).GetExpressionRows (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSessionWatches::GetTips
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const PascalTips> PascalSessionWatches::GetTips (DebugSession & session, size_t frame)
{
    std::shared_ptr<const PascalView>        view    = session.GetPascalView();
    std::shared_ptr<const PascalSourceList>  sources = session.GetPascalSources();
    const IDebugTarget                     & target  = session.GetTarget();



    if (view == nullptr || sources->empty())
    {
        return nullptr;
    }

    return MakeTips (*view, *sources, frame, [&target] (Word address, Byte & outValue) { return target.TryPeek (address, outValue); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSessionWatches::MakeTips
//
//  The selected procedure and those it is declared in, and then each other active
//  procedure, in the call nearest to the selected one.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const PascalTips> PascalSessionWatches::MakeTips (const PascalView & view, const PascalSourceList & sources, size_t frame, const PascalWatchContext::Peek & peek)
{
    std::shared_ptr<PascalTips>  tips = std::make_shared<PascalTips>();
    std::vector<size_t>          order;



    for (size_t i = 0; i < view.frames.size(); i++)
    {
        order.push_back (i);
    }

    std::ranges::stable_sort (order, {}, [frame] (size_t i) { return (i > frame) ? i - frame : frame - i; });

    for (size_t i : order)
    {
        PascalWatchContext  context (view, i, sources, peek);
        PascalWatchRows     rows (context);
        auto                source = std::ranges::find_if (sources, [&context] (const std::shared_ptr<const PascalSource> & each) { return each.get() == context.GetSource(); });



        if (source == sources.end() || tips->HasScope ((*source)->id, context.GetScope()))
        {
            continue;
        }

        for (int scope = context.GetScope(); scope >= 0; scope = context.GetDeclarations()->scopes[(size_t) scope].parent)
        {
            tips->AddScope (*source, scope, tips->HasScope ((*source)->id, scope) ? std::vector<CWatchRow>() : rows.GetScopeRows (scope));
        }

        for (int scope : context.GetDeclarations()->extraScopes)
        {
            tips->AddScope (*source, scope, tips->HasScope ((*source)->id, scope) ? std::vector<CWatchRow>() : rows.GetScopeRows (scope));
        }
    }

    return tips;
}
