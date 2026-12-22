#pragma once

#include "Ca65MacroTable.h"
#include "Ca65TokenStream.h"





class Ca65ConditionStack;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65MacroExpansion
//
//  Replays a macro body with its arguments in place of its parameters.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65MacroExpansion : public ICa65TokenSource
{
public:
    using Arguments = std::vector<std::vector<Ca65Token>>;

    Ca65MacroExpansion (Ca65MacroTable           & table,
                        Ca65ConditionStack       & conditions,
                        Ca65MacroTable::MacroPtr   macro,
                        Arguments                  arguments);
    ~Ca65MacroExpansion() override;

    //  The token after the last argument of a .define macro has been read
    //  already. It is returned after the body.
    void  SetFinalToken (const Ca65Token & token) { m_finalToken = token; }

    bool  TryNext       (Ca65Token & token) override;

private:
    void  RenameLocal   (Ca65Token & token) const;

    Ca65MacroTable                & m_table;
    Ca65ConditionStack            & m_conditions;
    Ca65MacroTable::MacroPtr        m_macro;
    Arguments                       m_arguments;
    size_t                          m_conditionDepth = 0;
    int32_t                         m_givenCount     = 0;   // what .paramcount returns
    int                             m_firstLocal     = 0;
    size_t                          m_next           = 0;
    const std::vector<Ca65Token>  * m_argument       = nullptr;   // being replayed
    size_t                          m_nextInArgument = 0;
    std::optional<Ca65Token>        m_finalToken;
};
