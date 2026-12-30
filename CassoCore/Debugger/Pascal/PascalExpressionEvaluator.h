#pragma once

#include "Debugger/Pascal/IPascalExpressionContext.h"
#include "Debugger/Pascal/PascalSyntax.h"
#include "Debugger/Pascal/PascalValue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator
//
//  The value of an expression in an active procedure, by the rules of the
//  program's types: an INTEGER result has 16 bits, and a REAL is a single.
//
//  Each function that can fail returns false, with the reason in outError.
//
////////////////////////////////////////////////////////////////////////////////

class PascalExpressionEvaluator
{
public:
    explicit PascalExpressionEvaluator (const IPascalExpressionContext & context) : m_context (context) {}

    bool  TryEvaluate  (const PascalSyntax & syntax, PascalValue & outValue, std::string & outError);

    //  Where a variable or a part of one is, or the state of EOF and EOLN.
    bool  TryFindPlace (const PascalSyntax & syntax, PascalPlace & outPlace, std::string & outError);

    //  Whether a condition is true. One that isn't BOOLEAN fails.
    bool  TryTest      (const PascalSyntax & syntax, bool & outIsTrue, std::string & outError);

private:
    enum class Function
    {
        None,
        Abs, Chr, Eof, Eoln, Length, Odd, Ord, Pred, Round, Sqr, Succ, Trunc,
    };

    static constexpr int  kMaxDepth = 256;       // of an expression made of many operators

    bool  Fail               (const std::string & reason);
    bool  FailTypes          (PascalOperator op, const PascalValue & left, const PascalValue & right);

    bool  Evaluate           (const PascalSyntax & syntax, PascalValue & outValue);
    bool  EvaluatePart       (const PascalSyntax & syntax, PascalValue & outValue);
    bool  EvaluateIdentifier (const PascalSyntax & syntax, PascalValue & outValue);
    bool  EvaluateSet        (const PascalSyntax & syntax, PascalValue & outValue);
    bool  EvaluateUnary      (const PascalSyntax & syntax, PascalValue & outValue);
    bool  EvaluateBinary     (const PascalSyntax & syntax, PascalValue & outValue);
    bool  EvaluateCall       (const PascalSyntax & syntax, PascalValue & outValue);
    bool  Read               (const PascalPlace & place, PascalValue & outValue);

    bool  FindPlace          (const PascalSyntax & syntax, PascalPlace & outPlace);
    bool  FindElement        (const PascalSyntax & syntax, PascalPlace & ioPlace);
    bool  FindField          (const PascalSyntax & syntax, PascalPlace & ioPlace);
    bool  FindTarget         (PascalPlace & ioPlace);
    bool  FindFileState      (const PascalSyntax & syntax, PascalPlace & outPlace);

    bool  Calculate          (PascalOperator op, const PascalValue & left, const PascalValue & right, PascalValue & outValue);
    bool  CalculateLong      (PascalOperator op, const PascalValue & left, const PascalValue & right, PascalValue & outValue);
    bool  Combine            (PascalOperator op, const PascalValue & left, const PascalValue & right, PascalValue & outValue);
    bool  Compare            (PascalOperator op, const PascalValue & left, const PascalValue & right, PascalValue & outValue);
    bool  CompareSets        (PascalOperator op, const PascalValue & left, const PascalValue & right, PascalValue & outValue);

    const PascalTypes      & GetTypes      () const { return m_context.GetDeclarations()->types; }
    bool                     IsOf          (const PascalValue & value, int type) const;
    bool                     IsSameType    (const PascalValue & left, const PascalValue & right) const;
    bool                     IsNumber      (const PascalValue & value) const;
    static bool              IsText        (const PascalValue & value);
    static std::string       GetText       (const PascalValue & value);
    static double            GetReal       (const PascalValue & value);
    static PascalLongInteger GetLong       (const PascalValue & value);
    static Function          FindFunction  (const std::string & identifier);
    static bool              IsMet         (PascalOperator op, std::partial_ordering order);
    static PascalValue       MakeConstant  (const PascalConstant & constant);

    const IPascalExpressionContext  & m_context;
    std::string                       m_error;
    int                               m_depth = 0;
};
