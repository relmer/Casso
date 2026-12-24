#pragma once

#include "Ca65MacroExpansion.h"





struct Ca65Context;
class  Ca65ExprParser;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Macros
//
//  Reads macro definitions, macro calls, and .repeat blocks.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65Macros
{
public:
    Ca65Macros (Ca65Context & context, Ca65ExprParser & exprs);

    //  Each starts at the token of its directive.
    void  DefineMacro ();                        // .macro
    void  DefineText  ();                         // .define
    void  Remove      (bool isDefine);      // .delmacro and .undefine
    void  Repeat      ();

    //  Starts at the macro's name.
    void  Expand          (const Ca65MacroTable::MacroPtr & macro);

    //  True when the current token was a .define macro and its expansion has
    //  started.
    bool  TryExpandText();

private:
    static constexpr int  kMaxNesting = 256;

    Ca65MacroTable::MacroPtr  BeginDefinition (bool isDefine, const Ca65Position & position);
    void                      ReadParameters  (Ca65Macro & macro);
    void                      ReadLocals      (Ca65Macro & macro);
    void                      AddToBody       (Ca65Macro & macro, Ca65Token token) const;
    void                      SkipDefinition  (const Ca65Position & position);
    bool                      CanExpand       (const Ca65Macro & macro, const Ca65Position & position);
    std::vector<Ca65Token>    ReadArgument    ();

    Ca65Context     & m_context;
    Ca65ExprParser  & m_exprs;
};
