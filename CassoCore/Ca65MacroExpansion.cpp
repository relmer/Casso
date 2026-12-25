#include "Pch.h"

#include "Ca65MacroExpansion.h"
#include "Ca65Context.h"
#include "Cc65/Cc65Object.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65MacroExpansion::Ca65MacroExpansion
//
////////////////////////////////////////////////////////////////////////////////

Ca65MacroExpansion::Ca65MacroExpansion (Ca65Context & context, Ca65MacroTable::MacroPtr macro, Arguments arguments) :
    m_context        (context),
    m_macro          (std::move (macro)),
    m_arguments      (std::move (arguments)),
    m_conditionDepth (context.conditions.GetDepth()),
    m_givenCount     ((int32_t) m_arguments.size()),
    m_firstLocal     (context.macros.ReserveLocals (m_macro->locals.size()))
{
    m_arguments.resize (std::max (m_arguments.size(), m_macro->parameters.size()));
    m_context.macros.Enter (*m_macro);
    m_depth = m_context.macros.GetActiveCount();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65MacroExpansion::~Ca65MacroExpansion
//
////////////////////////////////////////////////////////////////////////////////

Ca65MacroExpansion::~Ca65MacroExpansion()
{
    Finish();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65MacroExpansion::Finish
//
////////////////////////////////////////////////////////////////////////////////

void Ca65MacroExpansion::Finish()
{
    if (!m_isDone)
    {
        m_context.lineInfos.End (m_argumentLine);
        m_context.lineInfos.End (m_line);
        m_context.macros.Leave (*m_macro);
        m_isDone = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65MacroExpansion::GetSize
//
////////////////////////////////////////////////////////////////////////////////

size_t Ca65MacroExpansion::GetSize() const
{
    size_t  size = 0;



    for (const std::vector<Ca65Token> & argument : m_arguments)
    {
        size += ICa65TokenSource::GetSize (argument);
    }

    return size;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65MacroExpansion::TryNext
//
//  .exitmacro may be inside .if blocks of the macro. Leaving the macro closes
//  them.
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65MacroExpansion::TryNext (Ca65Token & token)
{
    bool  hasToken = false;



    if (m_context.macros.TryTakeExit())
    {
        m_context.conditions.CloseAbove (m_conditionDepth);
        m_next     = m_macro->tokens.size();
        m_argument = nullptr;
        m_finalToken.reset();
    }

    while (!hasToken && (m_argument != nullptr || m_next < m_macro->tokens.size()))
    {
        hasToken = m_argument != nullptr ? TryNextInArgument (token) : TryNextInBody (token);
    }

    if (!hasToken && m_finalToken.has_value())
    {
        token    = *m_finalToken;
        hasToken = true;
        m_finalToken.reset();
        Finish();
    }
    else if (!hasToken)
    {
        m_context.listing.EndMacro();
    }

    return hasToken;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65MacroExpansion::TryNextInArgument
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65MacroExpansion::TryNextInArgument (Ca65Token & token)
{
    bool  hasToken = m_nextInArgument < m_argument->size();



    m_context.lineInfos.End (m_argumentLine);
    m_argumentLine = kNoLine;

    if (hasToken)
    {
        token          = (*m_argument)[m_nextInArgument];
        m_argumentLine = m_context.lineInfos.Start (token.position, Cc65Format::kLineMacroArgument, m_depth);
        m_nextInArgument++;
    }
    else
    {
        m_argument = nullptr;
    }

    return hasToken;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65MacroExpansion::TryNextInBody
//
//  False for a parameter, whose argument is next.
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65MacroExpansion::TryNextInBody (Ca65Token & token)
{
    bool  isParameter = false;
    bool  isLineStart = m_context.listing.AddExpandedLine (std::span (m_macro->tokens).subspan (m_next), m_context.tokens.GetExpansionDepth(),
                                                           Ca65Listing::Expansion::Macro, m_isFirstLine);



    token         = m_macro->tokens[m_next];
    isParameter   = token.Is (Ca65TokenKind::MacroParameter);
    m_isFirstLine = m_isFirstLine && !isLineStart;
    m_next++;

    m_context.lineInfos.End (m_line);
    m_line = m_context.lineInfos.Start (token.position, Cc65Format::kLineMacro, m_depth);

    if (isParameter)
    {
        m_argument       = &m_arguments[(size_t) token.value];
        m_nextInArgument = 0;
    }
    else if (token.Is (Ca65Keyword::ParamCount))
    {
        token.kind    = Ca65TokenKind::Integer;
        token.keyword = Ca65Keyword::None;
        token.value   = m_givenCount;
    }
    else
    {
        RenameLocal (token);
    }

    return !isParameter;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65MacroExpansion::RenameLocal
//
//  Each expansion has its version of a .local symbol. The new name has
//  characters that no identifier in the source can have.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65MacroExpansion::RenameLocal (Ca65Token & token) const
{
    std::vector<std::string>::const_iterator  found;
    bool                                      isName = token.Is (Ca65TokenKind::Identifier) || token.Is (Ca65TokenKind::CheapLocal);



    if (isName)
    {
        found = std::find (m_macro->locals.begin(), m_macro->locals.end(), token.text);

        if (found != m_macro->locals.end())
        {
            token.text = std::format ("{}.{}", token.text, m_firstLocal + (int) (found - m_macro->locals.begin()));
        }
    }
}
