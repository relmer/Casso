#pragma once

#include "Debugger/Pascal/PascalSyntax.h"
#include "Debugger/Pascal/PascalTokenizer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParser
//
//  Reads an expression as a Pascal program has it: NOT binds the tightest, then
//  the operators of a product with AND, those of a sum with OR, and then one
//  comparison or IN. A number is decimal, or hexadecimal after `$`.
//
////////////////////////////////////////////////////////////////////////////////

class PascalExpressionParser
{
public:

    //  False with outError, which has the column from 1, for a text that isn't
    //  an expression.
    static bool  TryParse (std::string_view text, PascalSyntax & outSyntax, std::string & outError);

private:

    //  Parentheses, brackets, and signs in one another.
    static constexpr int  kMaxDepth = 64;

    explicit PascalExpressionParser (std::string_view text);

    const PascalToken &  Peek () const { return m_tokens[m_at]; }

    bool  TryTake       (std::string_view symbol);
    bool  TryNeed       (std::string_view symbol);
    bool  Fail          (const std::string & problem);

    bool  ParseWhole    (PascalSyntax & outSyntax);
    bool  ParseRelation (PascalSyntax & outSyntax);
    bool  ParseSum      (PascalSyntax & outSyntax);
    bool  ParseTerm     (PascalSyntax & outSyntax);
    bool  ParseFactor   (PascalSyntax & outSyntax);
    bool  ParseParts    (PascalSyntax & ioSyntax);
    bool  ParseIndexes  (PascalSyntax & ioSyntax);
    bool  ParseSet      (PascalSyntax & outSyntax);
    bool  ParseCall     (PascalSyntax & ioSyntax);
    bool  ParseNumber   (PascalSyntax & outSyntax);
    void  ParseString   (PascalSyntax & outSyntax);

    static PascalOperator  FindOperator (const PascalToken & token, std::span<const PascalOperator> operators);
    static bool            IsReserved   (const PascalToken & token);
    static void            Wrap         (PascalSyntax & ioSyntax, PascalSyntax::Kind kind, size_t column);
    static void            Join         (PascalSyntax & ioLeft, PascalOperator op, size_t column, PascalSyntax && right);

    std::vector<PascalToken>  m_tokens;       // with one more that has no text, for the end
    size_t                    m_at          = 0;
    int                       m_depth       = 0;
    bool                      m_isInComment = false;
    bool                      m_isInString  = false;
    std::string               m_error;
};
