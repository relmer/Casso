#pragma once

#include "Ca65TokenStream.h"





struct Ca65Context;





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
    Ca65TokenList (Ca65Context & context, std::vector<Ca65Token> tokens, int32_t passes = 1, std::string counter = {});
    ~Ca65TokenList() override;

    bool    TryNext (Ca65Token & token) override;
    size_t  GetSize () const override { return ICa65TokenSource::GetSize (m_tokens); }

private:
    static constexpr int  kNoLine = -1;

    Ca65Context           & m_context;
    std::vector<Ca65Token>  m_tokens;
    int32_t                 m_passes = 1;
    std::string             m_counter;
    int32_t                 m_pass   = 0;
    size_t                  m_next   = 0;
    int                     m_line   = kNoLine;     // the active line of this list, in Ca65LineInfos
};
