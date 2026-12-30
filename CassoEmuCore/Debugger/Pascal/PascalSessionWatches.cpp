#include "Pch.h"

#include "Debugger/DebugSession.h"
#include "Debugger/Pascal/PascalSessionWatches.h"
#include "Debugger/Pascal/PascalTips.h"
#include "Debugger/Pascal/PascalTokenizer.h"
#include "Debugger/Pascal/PascalWatchRows.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSessionWatches::GetIdentifier
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalSessionWatches::GetIdentifier (const std::string & text)
{
    PascalTokenizer           tokenizer;
    std::vector<PascalToken>  tokens;



    tokenizer.Tokenize (text, tokens);
    return (!tokens.empty() && tokens[0].kind == PascalToken::Kind::Identifier) ? tokens[0].text : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSessionWatches::IsVariable
//
//  An identifier with only indexes, fields, and dereferences after it. Any other
//  text is an expression of the debugger's.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSessionWatches::IsVariable (const DebugSession & session, const std::string & text)
{
    PascalTokenizer           tokenizer;
    std::vector<PascalToken>  tokens;
    std::string               identifier = GetIdentifier (text);
    bool                      isPart     = !identifier.empty();
    bool                      isIndex    = false;



    tokenizer.Tokenize (text, tokens);

    for (size_t i = 1; i < tokens.size() && isPart; i++)
    {
        isIndex = isIndex || tokens[i].Is ("[");
        isPart  = isIndex || tokens[i].Is (".") || tokens[i].Is ("^") || (tokens[i].kind == PascalToken::Kind::Identifier && tokens[i - 1].Is ("."));
        isIndex = isIndex && !tokens[i].Is ("]");
    }

    if (!isPart || isIndex)
    {
        return false;
    }

    return std::ranges::any_of (*session.GetPascalSources(), [&identifier] (const std::shared_ptr<const PascalSource> & source)
    {
        return std::ranges::any_of (source->declarations->scopes, [&identifier] (const PascalScope & scope) { return scope.FindVariable (identifier) != nullptr; });
    });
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
    std::string                              key     = PascalTokenizer::GetKey (text);
    std::vector<CWatchRow>                   rows;
    int                                      depth   = 0;



    if (view == nullptr)
    {
        return { PascalWatchRows::MakeErrorRow (text, "No Pascal program is stopped.") };
    }

    PascalWatchContext  context (*view, frame, *sources, session.GetTarget());

    rows = PascalWatchRows (context).GetVariableRows (GetIdentifier (text));

    if (rows.front().isError)
    {
        rows.front().path = text;
        rows.front().name = text;
        return rows;
    }

    auto  first = std::ranges::find_if (rows, [&key] (const CWatchRow & row) { return PascalTokenizer::GetKey (row.path) == key; });

    if (first == rows.end())
    {
        return { PascalWatchRows::MakeErrorRow (text, std::format ("{} has no such part.", GetIdentifier (text))) };
    }

    depth = first->depth;

    auto  last = std::find_if (first + 1, rows.end(), [depth] (const CWatchRow & row) { return row.depth <= depth; });

    rows = std::vector<CWatchRow> (first, last);

    for (CWatchRow & row : rows)
    {
        row.depth -= depth;
    }

    rows.front().name = text;
    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSessionWatches::GetTips
//
//  The selected procedure and those it is declared in, and then each other active
//  procedure, in the call nearest to the selected one.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const PascalTips> PascalSessionWatches::GetTips (DebugSession & session, size_t frame)
{
    std::shared_ptr<const PascalView>        view    = session.GetPascalView();
    std::shared_ptr<const PascalSourceList>  sources = session.GetPascalSources();
    std::shared_ptr<PascalTips>              tips    = std::make_shared<PascalTips>();
    std::vector<size_t>                      order;



    if (view == nullptr || sources->empty())
    {
        return nullptr;
    }

    for (size_t i = 0; i < view->frames.size(); i++)
    {
        order.push_back (i);
    }

    std::ranges::stable_sort (order, {}, [frame] (size_t i) { return (i > frame) ? i - frame : frame - i; });

    for (size_t i : order)
    {
        PascalWatchContext  context (*view, i, *sources, session.GetTarget());
        PascalWatchRows     rows (context);
        auto                source = std::ranges::find_if (*sources, [&context] (const std::shared_ptr<const PascalSource> & each) { return each.get() == context.GetSource(); });



        if (source == sources->end() || tips->HasScope ((*source)->id, context.GetScope()))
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
