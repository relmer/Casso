#pragma once

#include "Debugger/IDebugExpressionContext.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExpressionOperator
//
////////////////////////////////////////////////////////////////////////////////

enum class ExpressionOperator
{
    Add,
    Subtract,
    Multiply,
    Divide,
    Modulo,
    And,
    Or,
    Xor,
    Less,
    Greater,
    LessOrEqual,
    GreaterOrEqual,
    Equal,
    NotEqual,
    LogicalAnd,
    LogicalOr,
    ShiftLeft,
    ShiftRight,
    Negate,
    Identity,
    LogicalNot,
    Complement,
    LowByte,
    HighByte,
    Dereference,
    DereferenceWord,
    OpenParen,
};





////////////////////////////////////////////////////////////////////////////////
//
//  ExpressionToken
//
//  A Name is a bare word, read when the expression is evaluated as a symbol
//  first, then as a register when isRegisterName is set, or isZ80Name in a
//  context with the Z80's registers, then as the hex
//  number in value when isHexNumber is set. isNumberFirst puts the number
//  ahead of the register. A Register's name is the 6502's register and nameZ80
//  the Z80's, either one empty where that processor has no such register.
//  notSymbolRevision is the context's symbol revision
//  when the name was last found not to be a symbol.
//
////////////////////////////////////////////////////////////////////////////////

struct ExpressionToken
{
    enum class Kind
    {
        Number,
        Register,
        Symbol,
        Name,
        Operator,
    };

    Kind                kind              = Kind::Number;
    int32_t             value             = 0;
    std::string         name;
    std::string         nameZ80;
    ExpressionOperator  op                = ExpressionOperator::Add;
    bool                isRegisterName    = false;
    bool                isZ80Name         = false;
    bool                isHexNumber       = false;
    bool                isNumberFirst     = false;
    mutable uint64_t    notSymbolRevision = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Expression
//
//  A parsed expression in postfix order. Registers, memory and symbols are
//  read when it is evaluated, so a breakpoint condition parsed once sees the
//  machine as it is at each evaluation. `isC` marks a condition only C's
//  grammar reads, which has no postfix and is evaluated from its text, and
//  `isPascal` one that only Pascal's does.
//
////////////////////////////////////////////////////////////////////////////////

struct Expression
{
    std::string                   text;
    std::vector<ExpressionToken>  postfix;
    bool                          isC      = false;
    bool                          isPascal = false;
    std::string                   otherError;       // of isPascal: why the other grammars don't read it

    bool  IsEmpty() const { return postfix.empty() && !isC && !isPascal; }
};





////////////////////////////////////////////////////////////////////////////////
//
//  EvaluationMode
//
//  Check evaluates an expression to find what it reads, not for its value: a
//  division by zero gives 0 there, since the divisor comes from a machine that
//  will have changed by the time the expression is used.
//
////////////////////////////////////////////////////////////////////////////////

enum class EvaluationMode
{
    Evaluate,
    Check,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator
//
////////////////////////////////////////////////////////////////////////////////

class DebugExpressionEvaluator
{
public:
    static HRESULT  Parse            (const std::string             & text,
                                      Expression                    & expression,
                                      std::string                   & error,
                                      NumberSyntax                    syntax = NumberSyntax::AppleWin);
    static HRESULT  Evaluate         (const Expression              & expression,
                                      const IDebugExpressionContext & context,
                                      int32_t                       & value,
                                      std::string                   & error,
                                      EvaluationMode                  mode = EvaluationMode::Evaluate);
    static HRESULT  ParseCondition   (const std::string             & text,
                                      Expression                    & expression,
                                      std::string                   & error,
                                      NumberSyntax                    syntax = NumberSyntax::AppleWin);
    static HRESULT  ParseAndEvaluate (const std::string             & text,
                                      const IDebugExpressionContext & context,
                                      int32_t                       & value,
                                      std::string                   & error);

    //  A, X, Y, P, S or PC, in either case.
    static bool     IsRegisterLetter (const std::string & name);

private:
    struct OperatorSpelling
    {
        const char          * spelling;
        ExpressionOperator    op;
        int                   precedence;
    };

    using OperatorStack = std::vector<ExpressionOperator>;

    static constexpr int           kShiftBits = 32;

    static const OperatorSpelling  s_kBinaryOperators[20];
    static const OperatorSpelling  s_kUnaryOperators[8];

    static bool         TryParseOperandPosition  (const std::string & text, size_t & pos, NumberSyntax syntax, bool & expectOperand, OperatorStack & stack, Expression & expression, std::string & error);
    static bool         TryParseOperatorPosition (const std::string & text, size_t & pos, bool & expectOperand, OperatorStack & stack, Expression & expression, std::string & error);
    static bool         TryReadOperand           (const std::string & text, size_t & pos, NumberSyntax syntax, ExpressionToken & token, std::string & error);
    static size_t       FindWidthSuffix          (const std::string & text, size_t pos);
    static bool         TryReadSuffixed          (const std::string & text, size_t cut, size_t & pos, NumberSyntax syntax, ExpressionToken & token, ExpressionOperator & op, std::string & error);
    static bool         TryReadOperator          (const std::string & text, size_t & pos, std::span<const OperatorSpelling> table, ExpressionOperator & op);
    static bool         TryParseNumber           (const std::string & digits, int base, int32_t & value);
    static bool         TryReadAtRegister        (const std::string & text, size_t & pos, NumberSyntax syntax, ExpressionToken & token, std::string & error);
    static std::string  GetNotRegisterText       (const std::string & name, NumberSyntax syntax, bool isZ80);
    static bool         IsRegisterName           (const std::string & upperName);
    static bool         IsSoftRegisterName       (const std::string & upperName);
    static bool         IsUnary                  (ExpressionOperator op);
    static int          GetPrecedence            (ExpressionOperator op);
    static void         EmitOperator             (ExpressionOperator op, Expression & expression);
    static bool         TryApplyToken            (const ExpressionToken & token, const IDebugExpressionContext & context, EvaluationMode mode, std::vector<int32_t> & values, std::string & error);
    static bool         TryResolveOperand        (const ExpressionToken & token, const IDebugExpressionContext & context, int32_t & value, std::string & error);
    static bool         TryResolveName           (const ExpressionToken & token, const IDebugExpressionContext & context, int32_t & value);
    static bool         TryApplyUnary            (ExpressionOperator op, int32_t operand, const IDebugExpressionContext & context, int32_t & result, std::string & error);
    static bool         TryApplyBinary           (ExpressionOperator op, int32_t lhs, int32_t rhs, EvaluationMode mode, int32_t & result, std::string & error);
};
