#pragma once

#include "Ca65TokenStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenList
//
//  Replays a list of tokens one or more times. In a .repeat block with a
//  counter, the counter's name is replaced with the number of the pass.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65TokenList : public ICa65TokenSource
{
public:
    explicit Ca65TokenList (std::vector<Ca65Token> tokens, int32_t passes = 1, std::string counter = {});

    bool  TryNext (Ca65Token & token) override;

private:
    std::vector<Ca65Token>  m_tokens;
    int32_t                 m_passes = 1;
    std::string             m_counter;
    int32_t                 m_pass   = 0;
    size_t                  m_next   = 0;
};
