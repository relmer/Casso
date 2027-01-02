#pragma once





struct Ca65Context;
class  Ca65ExprParser;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Conditionals
//
//  .if and its relatives. A false condition skips tokens to the next
//  conditional directive, which need not start a line.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65Conditionals
{
public:
    Ca65Conditionals (Ca65Context & context, Ca65ExprParser & exprs);

    //  False when the current token is not a conditional directive.
    bool  TryRun();

private:
    static bool  IsConditional (enum class Ca65Keyword keyword);

    void  RunOne          ();
    void  RunElse         ();
    void  RunElseIf       ();
    void  RunEndIf        ();
    void  RunIf           ();
    bool  Evaluate        (Ca65Keyword keyword);
    bool  TestSymbol      (bool isDefinition);
    bool  TestConstant    ();
    bool  TestBlank       ();
    void  ExpectEndOfLine ();

    Ca65Context     & m_context;
    Ca65ExprParser  & m_exprs;
};
