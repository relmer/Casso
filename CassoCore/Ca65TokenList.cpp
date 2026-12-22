#include "Pch.h"

#include "Ca65TokenList.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenList::Ca65TokenList
//
////////////////////////////////////////////////////////////////////////////////

Ca65TokenList::Ca65TokenList (std::vector<Ca65Token> tokens, int32_t passes, std::string counter) :
    m_tokens  (std::move (tokens)),
    m_passes  (passes),
    m_counter (std::move (counter))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenList::TryNext
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65TokenList::TryNext (Ca65Token & token)
{
    bool  hasToken = false;



    if (m_next == m_tokens.size())
    {
        m_next = 0;
        m_pass++;
    }

    hasToken = !m_tokens.empty() && m_pass < m_passes;

    if (hasToken)
    {
        token = m_tokens[m_next];
        m_next++;

        if (token.Is (Ca65TokenKind::Identifier) && !m_counter.empty() && token.text == m_counter)
        {
            token.kind  = Ca65TokenKind::Integer;
            token.value = m_pass;
        }
    }

    return hasToken;
}
