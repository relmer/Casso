#include "Pch.h"

#include "Ca65MacroExpansion.h"
#include "Ca65ConditionStack.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65MacroExpansion::Ca65MacroExpansion
//
////////////////////////////////////////////////////////////////////////////////

Ca65MacroExpansion::Ca65MacroExpansion (
    Ca65MacroTable           & table,
    Ca65ConditionStack       & conditions,
    Ca65MacroTable::MacroPtr   macro,
    Arguments                  arguments) :
    m_table          (table),
    m_conditions     (conditions),
    m_macro          (std::move (macro)),
    m_arguments      (std::move (arguments)),
    m_conditionDepth (conditions.GetDepth()),
    m_givenCount     ((int32_t) m_arguments.size()),
    m_firstLocal     (table.ReserveLocals (m_macro->locals.size()))
{
    m_arguments.resize (std::max (m_arguments.size(), m_macro->parameters.size()));
    m_table.Enter (*m_macro);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65MacroExpansion::~Ca65MacroExpansion
//
////////////////////////////////////////////////////////////////////////////////

Ca65MacroExpansion::~Ca65MacroExpansion()
{
    m_table.Leave (*m_macro);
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



    if (m_table.TryTakeExit())
    {
        m_conditions.CloseAbove (m_conditionDepth);
        m_next     = m_macro->tokens.size();
        m_argument = nullptr;
        m_finalToken.reset();
    }

    while (!hasToken && (m_argument != nullptr || m_next < m_macro->tokens.size()))
    {
        if (m_argument != nullptr)
        {
            hasToken = m_nextInArgument < m_argument->size();

            if (hasToken)
            {
                token = (*m_argument)[m_nextInArgument];
                m_nextInArgument++;
            }
            else
            {
                m_argument = nullptr;
            }
        }
        else
        {
            token = m_macro->tokens[m_next];
            m_next++;
            hasToken = !token.Is (Ca65TokenKind::MacroParameter);

            if (!hasToken)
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
        }
    }

    if (!hasToken && m_finalToken.has_value())
    {
        token = *m_finalToken;
        m_finalToken.reset();
        hasToken = true;
    }

    return hasToken;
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
