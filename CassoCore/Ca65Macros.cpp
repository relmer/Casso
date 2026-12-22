#include "Pch.h"

#include "Ca65Macros.h"
#include "Ca65Context.h"
#include "Ca65ExprParser.h"
#include "Ca65TokenList.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Macros::Ca65Macros
//
////////////////////////////////////////////////////////////////////////////////

Ca65Macros::Ca65Macros (Ca65Context & context, Ca65ExprParser & exprs) :
    m_context (context),
    m_exprs   (exprs)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Macros::DefineMacro
//
//  .macro name parameters. The body is every token up to .endmacro at the start
//  of a line.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Macros::DefineMacro()
{
    Ca65TokenStream           & tokens       = m_context.tokens;
    Ca65Position                position     = tokens.Current().position;
    Ca65MacroTable::MacroPtr    macro;
    bool                        isLineStart  = true;



    tokens.Advance();
    macro = BeginDefinition (false, position);

    if (macro == nullptr)
    {
        SkipDefinition (position);
        return;
    }

    tokens.BeginRaw();
    tokens.Advance();

    if (!tokens.IsEndOfLine())
    {
        ReadParameters (*macro);
    }

    tokens.ConsumeEndOfLine();

    while (!tokens.Is (Ca65TokenKind::EndOfFile) && !(isLineStart && tokens.Is (Ca65Keyword::EndMacro)))
    {
        if (tokens.Is (Ca65Keyword::Local))
        {
            ReadLocals (*macro);
        }
        else
        {
            AddToBody (*macro, tokens.Current());
            isLineStart = tokens.IsEndOfLine();
            tokens.Advance();
        }
    }

    if (tokens.Is (Ca65TokenKind::EndOfFile))
    {
        m_context.diagnostics.AddError (position, "Macro has no .endmacro: " + macro->name);
    }
    else
    {
        macro->isComplete = true;
        tokens.Advance();
    }

    tokens.EndRaw();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Macros::DefineText
//
//  .define name(parameters) text. The body is the rest of the line. The name is
//  read as written, because it may be a .define macro already.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Macros::DefineText()
{
    Ca65TokenStream           & tokens   = m_context.tokens;
    Ca65Position                position = tokens.Current().position;
    Ca65MacroTable::MacroPtr    macro;



    tokens.SuspendDefines();
    tokens.Advance();
    tokens.ResumeDefines();
    macro = BeginDefinition (true, position);

    if (macro == nullptr)
    {
        tokens.SkipToEndOfLine();
        return;
    }

    tokens.BeginRaw();
    tokens.Advance();

    if (tokens.TryAccept (Ca65TokenKind::LeftParen))
    {
        ReadParameters (*macro);
        tokens.TryConsume (Ca65TokenKind::RightParen, "a closing parenthesis");
    }

    while (!tokens.IsEndOfLine())
    {
        AddToBody (*macro, tokens.Current());
        tokens.Advance();
    }

    macro->isComplete = true;
    tokens.EndRaw();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Macros::BeginDefinition
//
////////////////////////////////////////////////////////////////////////////////

Ca65MacroTable::MacroPtr Ca65Macros::BeginDefinition (bool isDefine, const Ca65Position & position)
{
    Ca65TokenStream           & tokens = m_context.tokens;
    std::string                 name   = tokens.Current().text;
    Ca65MacroTable::MacroPtr    macro;



    if (!tokens.TryExpect (Ca65TokenKind::Identifier, "a macro name"))
    {
        return macro;
    }

    if (!m_context.features.ubiquitousIdentifiers && m_context.processor.IsInstruction (name))
    {
        tokens.ReportHere ("An instruction cannot be a macro name: " + name);
    }
    else if (m_context.macros.Find (name) != nullptr)
    {
        tokens.ReportHere ("Macro is already defined: " + name);
    }
    else
    {
        macro = m_context.macros.Add (name, isDefine, position);
    }

    return macro;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Macros::ReadParameters
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Macros::ReadParameters (Ca65Macro & macro)
{
    Ca65TokenStream  & tokens  = m_context.tokens;
    std::string        name;
    bool               hasMore = true;



    while (hasMore && tokens.TryExpect (Ca65TokenKind::Identifier, "a parameter name"))
    {
        name = tokens.Current().text;

        if (std::find (macro.parameters.begin(), macro.parameters.end(), name) != macro.parameters.end())
        {
            tokens.ReportHere ("Two parameters have the same name: " + name);
        }

        macro.parameters.push_back (name);
        tokens.Advance();
        hasMore = tokens.TryAccept (Ca65TokenKind::Comma);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Macros::ReadLocals
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Macros::ReadLocals (Ca65Macro & macro)
{
    Ca65TokenStream  & tokens  = m_context.tokens;
    bool               hasMore = true;



    tokens.Advance();

    while (hasMore)
    {
        hasMore = tokens.Is (Ca65TokenKind::Identifier) || tokens.Is (Ca65TokenKind::CheapLocal);

        if (hasMore)
        {
            macro.locals.push_back (tokens.Current().text);
            tokens.Advance();
            hasMore = tokens.TryAccept (Ca65TokenKind::Comma);
        }
        else
        {
            tokens.ReportExpected ("an identifier");
        }
    }

    tokens.ConsumeEndOfLine();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Macros::AddToBody
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Macros::AddToBody (Ca65Macro & macro, Ca65Token token) const
{
    std::vector<std::string>::const_iterator  found = macro.parameters.end();



    if (token.Is (Ca65TokenKind::Identifier))
    {
        found = std::find (macro.parameters.begin(), macro.parameters.end(), token.text);

        if (found != macro.parameters.end())
        {
            token.kind  = Ca65TokenKind::MacroParameter;
            token.value = (int32_t) (found - macro.parameters.begin());
        }
    }

    macro.tokens.push_back (std::move (token));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Macros::SkipDefinition
//
//  After a definition with an error, skips the body. Otherwise its lines would
//  be assembled, with an error for each.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Macros::SkipDefinition (const Ca65Position & position)
{
    Ca65TokenStream  & tokens = m_context.tokens;



    tokens.BeginRaw();

    while (!tokens.Is (Ca65Keyword::EndMacro) && !tokens.Is (Ca65TokenKind::EndOfFile))
    {
        tokens.Advance();
    }

    if (tokens.Is (Ca65TokenKind::EndOfFile))
    {
        m_context.diagnostics.AddError (position, "Macro has no .endmacro");
    }
    else
    {
        tokens.Advance();
    }

    tokens.EndRaw();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Macros::Remove
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Macros::Remove (bool isDefine)
{
    Ca65TokenStream           & tokens = m_context.tokens;
    Ca65MacroTable::MacroPtr    macro;



    if (isDefine)
    {
        tokens.SuspendDefines();
    }

    tokens.Advance();

    if (isDefine)
    {
        tokens.ResumeDefines();
    }

    if (!tokens.TryExpect (Ca65TokenKind::Identifier, "a macro name"))
    {
        tokens.SkipToEndOfLine();
        return;
    }

    macro = m_context.macros.Find (tokens.Current().text, isDefine);

    if (macro == nullptr)
    {
        tokens.ReportHere ("There is no such macro: " + tokens.Current().text);
    }
    else if (macro->activeCount > 0)
    {
        tokens.ReportHere ("A macro cannot be deleted while it is expanded: " + macro->name);
    }
    else
    {
        m_context.macros.Remove (macro->name);
    }

    tokens.Advance();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Macros::CanExpand
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Macros::CanExpand (const Ca65Macro & macro, const Ca65Position & position)
{
    std::string  problem;



    if (!macro.isComplete)
    {
        problem = "Macro is used before its definition ends: ";
    }
    else if (m_context.macros.GetActiveCount() >= kMaxNesting)
    {
        problem = "Macros are nested too deeply: ";
    }

    if (!problem.empty())
    {
        m_context.diagnostics.AddError (position, problem + macro.name);
    }

    return problem.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Macros::ReadArgument
//
//  One argument, up to a comma, or anything in braces.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Ca65Token> Ca65Macros::ReadArgument()
{
    Ca65TokenStream         & tokens   = m_context.tokens;
    std::vector<Ca65Token>    argument;
    bool                      isBraced = tokens.TryAccept (Ca65TokenKind::LeftBrace);
    Ca65TokenKind             end      = isBraced ? Ca65TokenKind::RightBrace : Ca65TokenKind::Comma;



    while (!tokens.Is (end) && !tokens.IsEndOfLine())
    {
        argument.push_back (tokens.Current());
        tokens.Advance();
    }

    if (isBraced)
    {
        tokens.TryConsume (Ca65TokenKind::RightBrace, "a closing brace");
    }

    return argument;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Macros::Expand
//
//  A call with too few arguments is valid: the others are blank.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Macros::Expand (const Ca65MacroTable::MacroPtr & macro)
{
    Ca65TokenStream                & tokens    = m_context.tokens;
    Ca65Position                     position  = tokens.Current().position;
    Ca65MacroExpansion::Arguments    arguments;
    bool                             hasMore   = false;



    tokens.Advance();

    if (!CanExpand (*macro, position))
    {
        tokens.SkipToEndOfLine();
        return;
    }

    hasMore = !tokens.IsEndOfLine();

    while (hasMore)
    {
        if (arguments.size() >= macro->parameters.size())
        {
            tokens.ReportHere ("Too many arguments for macro " + macro->name);
            tokens.SkipToEndOfLine();
            break;
        }

        arguments.push_back (ReadArgument());
        hasMore = tokens.TryAccept (Ca65TokenKind::Comma);
    }

    if (!tokens.IsEndOfLine())
    {
        tokens.ReportExpected ("a comma or the end of the line");
        tokens.SkipToEndOfLine();
    }

    tokens.PushTokens (std::make_unique<Ca65MacroExpansion> (m_context.macros, m_context.conditions, macro, std::move (arguments)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Macros::TryExpandText
//
//  Every parameter of a .define macro needs an argument.
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Macros::TryExpandText()
{
    Ca65TokenStream                      & tokens    = m_context.tokens;
    Ca65Position                           position  = tokens.Current().position;
    Ca65MacroTable::MacroPtr               macro     = m_context.macros.Find (tokens.Current().text, true);
    Ca65MacroExpansion::Arguments          arguments;
    std::unique_ptr<Ca65MacroExpansion>    expansion;
    size_t                                 count     = macro != nullptr ? macro->parameters.size() : 0;



    if (macro == nullptr)
    {
        return false;
    }

    tokens.Advance();

    if (!CanExpand (*macro, position))
    {
        return false;
    }

    while (arguments.size() < count)
    {
        arguments.push_back (ReadArgument());

        if (arguments.back().empty())
        {
            tokens.ReportHere (std::format ("Argument {} of {} is empty", arguments.size(), macro->name));
            tokens.SkipToEndOfLine();
            return false;
        }

        if (arguments.size() < count)
        {
            tokens.TryConsume (Ca65TokenKind::Comma, "a comma");
        }
    }

    expansion = std::make_unique<Ca65MacroExpansion> (m_context.macros, m_context.conditions, macro, std::move (arguments));
    expansion->SetFinalToken (tokens.Current());
    tokens.PushTokens (std::move (expansion));

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Macros::Repeat
//
//  .repeat count, counter
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Macros::Repeat()
{
    Ca65TokenStream         & tokens   = m_context.tokens;
    Ca65Position              position = tokens.Current().position;
    std::vector<Ca65Token>    body;
    std::string               counter;
    int32_t                   count    = 0;
    int                       depth    = 0;



    tokens.Advance();
    count = m_exprs.ParseConstant();

    if (count < 0)
    {
        tokens.ReportHere (std::format ("The repeat count is negative: {}", count));
        count = 0;
    }

    if (tokens.TryAccept (Ca65TokenKind::Comma) && tokens.TryExpect (Ca65TokenKind::Identifier, "a counter name"))
    {
        counter = tokens.Current().text;
        tokens.Advance();
    }

    tokens.BeginRaw();
    tokens.ConsumeEndOfLine();

    while (!tokens.Is (Ca65TokenKind::EndOfFile) && (depth > 0 || !tokens.Is (Ca65Keyword::EndRepeat)))
    {
        if (tokens.Is (Ca65Keyword::Repeat))
        {
            depth++;
        }
        else if (tokens.Is (Ca65Keyword::EndRepeat))
        {
            depth--;
        }

        body.push_back (tokens.Current());
        tokens.Advance();
    }

    if (tokens.Is (Ca65TokenKind::EndOfFile))
    {
        m_context.diagnostics.AddError (position, ".repeat has no .endrepeat");
    }
    else
    {
        tokens.Advance();

        if (count > 0 && !body.empty())
        {
            tokens.PushTokens (std::make_unique<Ca65TokenList> (std::move (body), count, counter));
        }
    }

    tokens.EndRaw();
}
