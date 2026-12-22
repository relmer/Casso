#pragma once

#include "Ca65Token.h"





struct Ca65Context;
class  Ca65ExprParser;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenFunctions
//
//  The functions whose result is a token or a list of tokens: .concat, .ident,
//  .left, .mid, .right, .sprintf, and .string.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65TokenFunctions
{
public:
    Ca65TokenFunctions (Ca65Context & context, Ca65ExprParser & exprs);

    //  Replaces the current token with the function's result. Other functions
    //  are left for the expression parser.
    void  Run();

private:
    void  RunConcat   ();
    void  RunIdent    ();
    void  RunStringOf ();
    void  RunSprintf  ();
    void  RunSlice    (Ca65Keyword function);

    bool         TryReadString  (std::string & text);
    void         Finish         (Ca65TokenKind kind, const std::string & text);
    std::string  TakeFormat     (const std::string & format, size_t & at);
    std::string  FormatArgument (const std::string & specifier, char conversion);
    void         ReportFormat   ();

    template <typename Value>
    static std::string  Print     (const std::string & specifier, Value value);

    Ca65Context     & m_context;
    Ca65ExprParser  & m_exprs;
};
