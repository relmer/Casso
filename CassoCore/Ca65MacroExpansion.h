#pragma once

#include "Ca65MacroTable.h"
#include "Ca65TokenStream.h"





struct Ca65Context;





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

    Ca65MacroExpansion (Ca65Context & context, Ca65MacroTable::MacroPtr macro, Arguments arguments);
    ~Ca65MacroExpansion() override;

    //  The token after the last argument of a .define macro has been read
    //  already. It is returned after the body, when the expansion has ended.
    void  SetFinalToken (const Ca65Token & token) { m_finalToken = token; }

    bool    TryNext (Ca65Token & token) override;
    bool    IsDone  () const override { return m_isDone; }
    size_t  GetSize () const override;

private:
    static constexpr int  kNoLine = -1;

    bool  TryNextInArgument (Ca65Token & token);
    bool  TryNextInBody     (Ca65Token & token);
    void  RenameLocal       (Ca65Token & token) const;
    void  Finish            ();

    Ca65Context                   & m_context;
    Ca65MacroTable::MacroPtr        m_macro;
    Arguments                       m_arguments;
    size_t                          m_conditionDepth = 0;
    int32_t                         m_givenCount     = 0;   // what .paramcount returns
    int                             m_firstLocal     = 0;
    size_t                          m_next           = 0;
    const std::vector<Ca65Token>  * m_argument       = nullptr;   // being replayed
    size_t                          m_nextInArgument = 0;
    std::optional<Ca65Token>        m_finalToken;
    int                             m_depth          = 0;         // macros in progress, with this one
    int                             m_line           = kNoLine;   // the active line of the body, in Ca65LineInfos
    int                             m_argumentLine   = kNoLine;
    bool                            m_isFirstLine    = true;
    bool                            m_isDone         = false;
};
