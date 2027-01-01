#include "Pch.h"

#include "Debugger/DebugExpressionEvaluator.h"
#include "Debugger/CDebug/CExpressionParser.h"
#include "Debugger/CDebug/CRegisterMap.h"
#include "Debugger/Pascal/PascalExpressionParser.h"

#include "Debugger/IDebugExpressionContext.h"
#include "Z80/Z80RegisterNames.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Operator tables
//
//  Longer spellings come first so the scan is longest-match: `<=` is never
//  read as `<` followed by `=`. Higher precedence binds tighter; every unary
//  operator binds tighter than any binary one.
//
//  `<<` and `>>` are the shifts, as in C. A comparison with a low or high
//  byte takes a space: `A < <ADDR`.
//
////////////////////////////////////////////////////////////////////////////////

const DebugExpressionEvaluator::OperatorSpelling DebugExpressionEvaluator::s_kBinaryOperators[20] =
{
    { "<<", ExpressionOperator::ShiftLeft,      8 },
    { ">>", ExpressionOperator::ShiftRight,     8 },
    { "//", ExpressionOperator::Divide,         10 },
    { "<=", ExpressionOperator::LessOrEqual,    7 },
    { ">=", ExpressionOperator::GreaterOrEqual, 7 },
    { "==", ExpressionOperator::Equal,          6 },
    { "!=", ExpressionOperator::NotEqual,       6 },
    { "&&", ExpressionOperator::LogicalAnd,     2 },
    { "||", ExpressionOperator::LogicalOr,      1 },
    { "*",  ExpressionOperator::Multiply,       10 },
    { "/",  ExpressionOperator::Divide,         10 },
    { "%",  ExpressionOperator::Modulo,         10 },
    { "+",  ExpressionOperator::Add,            9 },
    { "-",  ExpressionOperator::Subtract,       9 },
    { "<",  ExpressionOperator::Less,           7 },
    { ">",  ExpressionOperator::Greater,        7 },
    { "=",  ExpressionOperator::Equal,          6 },
    { "&",  ExpressionOperator::And,            5 },
    { "^",  ExpressionOperator::Xor,            4 },
    { "|",  ExpressionOperator::Or,             3 },
};

//  A symbol is its address, so & before one, as in C, doesn't change the
//  value.
const DebugExpressionEvaluator::OperatorSpelling DebugExpressionEvaluator::s_kUnaryOperators[8] =
{
    { "-",  ExpressionOperator::Negate,         11 },
    { "+",  ExpressionOperator::Identity,       11 },
    { "&",  ExpressionOperator::Identity,       11 },
    { "!",  ExpressionOperator::LogicalNot,     11 },
    { "~",  ExpressionOperator::Complement,     11 },
    { "<",  ExpressionOperator::LowByte,        11 },
    { ">",  ExpressionOperator::HighByte,       11 },
    { "*",  ExpressionOperator::Dereference,    11 },
};





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::Parse
//
//  Converts infix text to postfix. A bare name is read when the expression is
//  evaluated: a defined symbol first, then a register, then a hex number. @
//  and a register's name is always the register. $ forces hex, and so does
//  #, as in AppleWin; 0n forces decimal, and in WinDbg's syntax 0x also
//  forces hex.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DebugExpressionEvaluator::Parse (
    const std::string  & text,
    Expression         & expression,
    std::string        & error,
    NumberSyntax         syntax)
{
    HRESULT        hr            = S_OK;
    OperatorStack  stack;
    size_t         pos           = 0;
    bool           expectOperand = true;
    bool           isValid       = true;
    bool           isBalanced    = true;



    expression      = Expression();
    expression.text = text;
    error.clear();

    while (pos < text.size())
    {
        if (isspace ((unsigned char) text[pos]))
        {
            ++pos;
            continue;
        }

        isValid = expectOperand ? TryParseOperandPosition  (text, pos, syntax, expectOperand, stack, expression, error)
                                : TryParseOperatorPosition (text, pos, expectOperand, stack, expression, error);
        CBR (isValid);
    }

    CBRF (!expectOperand, error = "The expression is incomplete.");

    while (!stack.empty())
    {
        isBalanced = stack.back() != ExpressionOperator::OpenParen;
        CBRF (isBalanced, error = "The parentheses do not balance.");

        EmitOperator (stack.back(), expression);
        stack.pop_back();
    }

Error:
    if (FAILED (hr))
    {
        expression.postfix.clear();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::ParseCondition
//
//  A breakpoint's IF expression: this grammar's, or C's when only C's reads
//  it, such as `b->y == 23`, or Pascal's when only that does, such as
//  `CH = 'A'`. At the stop, a condition with a variable of the loaded program is
//  evaluated by that program's grammar. A text that none of them reads has this
//  grammar's error.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DebugExpressionEvaluator::ParseCondition (
    const std::string  & text,
    Expression         & expression,
    std::string        & error,
    NumberSyntax         syntax)
{
    HRESULT       hr       = S_OK;
    HRESULT       hrC      = S_OK;
    CExpression   cExpression;
    PascalSyntax  pascalExpression;
    std::string   otherError;
    bool          isC      = false;
    bool          isPascal = false;



    hr = Parse (text, expression, error, syntax);

    if (FAILED (hr))
    {
        hrC      = CExpressionParser::Parse (text, nullptr, cExpression, otherError);
        isC      = SUCCEEDED (hrC);
        isPascal = !isC && PascalExpressionParser::TryParse (text, pascalExpression, otherError);
        CBREx (isC || isPascal, hr);

        hr = S_OK;
        expression            = Expression();
        expression.text       = text;
        expression.isC        = isC;
        expression.isPascal   = isPascal;
        expression.otherError = isPascal ? error : std::string();
        error.clear();
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::Evaluate
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DebugExpressionEvaluator::Evaluate (
    const Expression               & expression,
    const IDebugExpressionContext  & context,
    int32_t                        & value,
    std::string                    & error,
    EvaluationMode                   mode)
{
    HRESULT               hr        = S_OK;
    std::vector<int32_t>  values;
    bool                  isApplied = true;
    bool                  isSingle  = false;



    value = 0;
    error.clear();

    for (const ExpressionToken & token : expression.postfix)
    {
        isApplied = TryApplyToken (token, context, mode, values, error);
        CBR (isApplied);
    }

    isSingle = values.size() == 1;
    CBRF (isSingle, error = "The expression is incomplete.");

    value = values.back();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::ParseAndEvaluate
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DebugExpressionEvaluator::ParseAndEvaluate (
    const std::string              & text,
    const IDebugExpressionContext  & context,
    int32_t                        & value,
    std::string                    & error)
{
    HRESULT     hr = S_OK;
    Expression  expression;



    value = 0;

    hr = Parse (text, expression, error, context.GetNumberSyntax());
    CHR (hr);

    hr = Evaluate (expression, context, value, error);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::TryParseOperandPosition
//
//  Where a value is expected: an opening parenthesis, a prefix operator, or
//  the value itself.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugExpressionEvaluator::TryParseOperandPosition (
    const std::string  & text,
    size_t             & pos,
    NumberSyntax         syntax,
    bool               & expectOperand,
    OperatorStack      & stack,
    Expression         & expression,
    std::string        & error)
{
    ExpressionToken     token;
    ExpressionOperator  op        = ExpressionOperator::Add;
    bool                isRead    = false;
    size_t              cut       = 0;



    if (text[pos] == '(')
    {
        stack.push_back (ExpressionOperator::OpenParen);
        ++pos;
        return true;
    }

    if (TryReadOperator (text, pos, s_kUnaryOperators, op))
    {
        stack.push_back (op);
        return true;
    }

    //  A width suffix reads memory at the operand's value, as a watch does:
    //  .b the byte there, .w the word. .s is text, read in a watch alone. The
    //  operand is read without it, so $3E.w is the number $3E.
    cut    = FindWidthSuffix (text, pos);
    op     = ExpressionOperator::Add;
    isRead = (cut == std::string::npos) ? TryReadOperand (text, pos, syntax, token, error)
                                        : TryReadSuffixed (text, cut, pos, syntax, token, op, error);

    if (isRead)
    {
        expression.postfix.push_back (token);
        expectOperand = false;

        if (op == ExpressionOperator::Dereference || op == ExpressionOperator::DereferenceWord)
        {
            EmitOperator (op, expression);
        }
    }
    else if (error.empty())
    {
        error = std::format ("A value was expected at column {}.", pos + 1);
    }

    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::TryParseOperatorPosition
//
//  Where an operator is expected: a closing parenthesis or a binary
//  operator. Binary operators are left-associative.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugExpressionEvaluator::TryParseOperatorPosition (
    const std::string  & text,
    size_t             & pos,
    bool               & expectOperand,
    OperatorStack      & stack,
    Expression         & expression,
    std::string        & error)
{
    ExpressionOperator  op = ExpressionOperator::Add;



    if (text[pos] == ')')
    {
        while (!stack.empty() && stack.back() != ExpressionOperator::OpenParen)
        {
            EmitOperator (stack.back(), expression);
            stack.pop_back();
        }

        if (stack.empty())
        {
            error = "The parentheses do not balance.";
            return false;
        }

        stack.pop_back();
        ++pos;
        return true;
    }

    if (!TryReadOperator (text, pos, s_kBinaryOperators, op))
    {
        error = std::format ("An operator was expected at column {}.", pos + 1);
        return false;
    }

    while (!stack.empty() && stack.back() != ExpressionOperator::OpenParen && GetPrecedence (stack.back()) >= GetPrecedence (op))
    {
        EmitOperator (stack.back(), expression);
        stack.pop_back();
    }

    stack.push_back (op);
    expectOperand = true;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::TryReadOperand
//
//  A character literal, $hex, #hex, or a name. The error is empty when
//  nothing at pos can start a value.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugExpressionEvaluator::TryReadOperand (
    const std::string  & text,
    size_t             & pos,
    NumberSyntax         syntax,
    ExpressionToken    & token,
    std::string        & error)
{
    static constexpr size_t  kLiteralLength = 3;
    size_t                   start          = pos;
    std::string              word;
    std::string              upper;
    char                     lead           = text[pos];
    bool                     isNumber       = false;



    if (lead == '\'')
    {
        if (pos + kLiteralLength > text.size() || text[pos + 2] != '\'')
        {
            error = "A character value is written as 'c'.";
            return false;
        }

        token.value = (unsigned char) text[pos + 1];
        pos        += kLiteralLength;
        return true;
    }

    //  @ and a register's name is the register, ahead of any symbol.
    if (lead == '@' && pos + 1 < text.size() && isalpha ((unsigned char) text[pos + 1]))
    {
        return TryReadAtRegister (text, pos, syntax, token, error);
    }

    // @n is search result n, resolved by the session like a symbol.
    if (lead == '@')
    {
        ++pos;

        while (pos < text.size() && isdigit ((unsigned char) text[pos]))
        {
            word += text[pos++];
        }

        if (word.empty())
        {
            error = "A search result is written @n.";
            return false;
        }

        token.kind = ExpressionToken::Kind::Symbol;
        token.name = "@" + word;
        return true;
    }

    //  # marks hex only in AppleWin's syntax.
    lead = (lead == '#' && syntax != NumberSyntax::AppleWin) ? '\0' : lead;

    if (lead == '$' || lead == '#')
    {
        ++pos;
    }

    while (pos < text.size() && (isalnum ((unsigned char) text[pos]) || text[pos] == '_' || text[pos] == '.'))
    {
        word  += text[pos];
        upper += (char) toupper ((unsigned char) text[pos]);
        ++pos;
    }

    if (word.empty())
    {
        pos = start;
        return false;
    }

    if (lead == '#' || lead == '$')
    {
        isNumber = TryParseNumber (word, 16, token.value);

        if (!isNumber)
        {
            error = std::format ("{} is not a hex number.", text.substr (start, pos - start));
        }

        return isNumber;
    }

    if (upper.size() > 2 && (upper.starts_with ("0N") || upper.starts_with ("0X")))
    {
        isNumber = TryParseNumber (word.substr (2), upper[1] == 'N' ? 10 : 16, token.value);

        if (!isNumber)
        {
            error = std::format ("{} is not a {} number.", word, upper[1] == 'N' ? "decimal" : "hex");
        }

        return isNumber;
    }

    //  AF' is the Z80's alternate AF.
    if (pos < text.size() && text[pos] == '\'' && Z80RegisterNames::IsName (upper + "'"))
    {
        word  += '\'';
        upper += '\'';
        ++pos;
    }

    token.kind           = ExpressionToken::Kind::Name;
    token.name           = word;
    token.isRegisterName = IsRegisterName (upper);
    token.isZ80Name      = Z80RegisterNames::IsName (upper);
    token.isHexNumber    = TryParseNumber (word, 16, token.value);

    //  WinDbg reads a bare word as a number before a register, so a is $0A.
    token.isNumberFirst  = syntax == NumberSyntax::WinDbg && upper == "A";

    if (!token.isRegisterName && !token.isHexNumber && isdigit ((unsigned char) lead))
    {
        error = std::format ("{} is not a hex number.", word);
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::FindWidthSuffix
//
//  Where the .b, .w or .s at the end of the word at pos begins, after any $ or
//  # before it; npos when the word has none.
//
////////////////////////////////////////////////////////////////////////////////

size_t DebugExpressionEvaluator::FindWidthSuffix (const std::string & text, size_t pos)
{
    static constexpr size_t  kSuffixLength = 2;
    size_t                   start         = pos;
    size_t                   end           = pos;
    char                     last          = '.';



    if (start < text.size() && (text[start] == '$' || text[start] == '#'))
    {
        start++;
    }

    end = start;

    while (end < text.size() && (isalnum ((unsigned char) text[end]) || text[end] == '_' || text[end] == '.'))
    {
        end++;
    }

    if (end - start <= kSuffixLength || text[end - kSuffixLength] != '.')
    {
        return std::string::npos;
    }

    last = (char) tolower ((unsigned char) text[end - 1]);

    //  P.B is the Break flag, not the byte at P.
    if (last == 'b' && end - start == kSuffixLength + 1 && tolower ((unsigned char) text[start]) == 'p')
    {
        return std::string::npos;
    }

    //  F.S is the Z80's Sign flag, not the text at $0F. $F.S is the text.
    if (last == 's' && end - pos == kSuffixLength + 1 && tolower ((unsigned char) text[start]) == 'f')
    {
        return std::string::npos;
    }

    return (last == 'b' || last == 'w' || last == 's') ? end - kSuffixLength : std::string::npos;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::TryReadSuffixed
//
//  The operand before the suffix at cut, read alone, and op the read the
//  suffix asks for; pos moves past the suffix.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugExpressionEvaluator::TryReadSuffixed (
    const std::string   & text,
    size_t                cut,
    size_t              & pos,
    NumberSyntax          syntax,
    ExpressionToken     & token,
    ExpressionOperator  & op,
    std::string         & error)
{
    static constexpr size_t  kSuffixLength = 2;
    char                     last          = (char) tolower ((unsigned char) text[cut + 1]);
    std::string              head          = text.substr (0, cut);
    bool                     isRead        = false;



    if (last == 's')
    {
        error = std::format ("{} is text, read in a watch alone; an expression takes .b or .w.", text.substr (pos, cut + kSuffixLength - pos));
        return false;
    }

    isRead = TryReadOperand (head, pos, syntax, token, error) && pos == cut;

    if (isRead)
    {
        op   = (last == 'b') ? ExpressionOperator::Dereference : ExpressionOperator::DereferenceWord;
        pos += kSuffixLength;
    }

    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::TryReadOperator
//
////////////////////////////////////////////////////////////////////////////////

bool DebugExpressionEvaluator::TryReadOperator (
    const std::string                  & text,
    size_t                             & pos,
    std::span<const OperatorSpelling>    table,
    ExpressionOperator                 & op)
{
    for (const OperatorSpelling & entry : table)
    {
        if (text.compare (pos, strlen (entry.spelling), entry.spelling) == 0)
        {
            op   = entry.op;
            pos += strlen (entry.spelling);
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::TryParseNumber
//
//  Digits only, in the given base, up to 32 bits.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugExpressionEvaluator::TryParseNumber (
    const std::string  & digits,
    int                  base,
    int32_t            & value)
{
    static constexpr int64_t  kMaxValue = 0xFFFFFFFF;
    int64_t                   total     = 0;



    for (char ch : digits)
    {
        int digit = isdigit ((unsigned char) ch) ? ch - '0' : (isxdigit ((unsigned char) ch) ? toupper ((unsigned char) ch) - 'A' + 10 : base);

        if (digit >= base)
        {
            return false;
        }

        total = total * base + digit;

        if (total > kMaxValue)
        {
            return false;
        }
    }

    value = (int32_t) total;
    return !digits.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::IsRegisterLetter
//
////////////////////////////////////////////////////////////////////////////////

bool DebugExpressionEvaluator::IsRegisterLetter (const std::string & name)
{
    static constexpr const char  * kRegisters[] = { "A", "X", "Y", "P", "S", "PC" };



    return std::ranges::any_of (kRegisters, [&name] (const char * each) { return _stricmp (each, name.c_str()) == 0; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::IsRegisterName
//
////////////////////////////////////////////////////////////////////////////////

bool DebugExpressionEvaluator::IsRegisterName (const std::string & upperName)
{
    return IsRegisterLetter (upperName) || IsSoftRegisterName (upperName);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::IsSoftRegisterName
//
////////////////////////////////////////////////////////////////////////////////

bool DebugExpressionEvaluator::IsSoftRegisterName (const std::string & upperName)
{
    CRegister  soft;



    return CRegisterMap::TryParseName (upperName, soft);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::TryReadAtRegister
//
//  @A, @X, @Y, @P, @S or @PC at pos, as the register, in any syntax; WinDbg's
//  @sp and @fl too, and the imaginary registers @RC0-@RC31 and @RS0-@RS15 in
//  any case.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugExpressionEvaluator::TryReadAtRegister (
    const std::string  & text,
    size_t             & pos,
    NumberSyntax         syntax,
    ExpressionToken    & token,
    std::string        & error)
{
    static constexpr std::pair<const char *, const char *>  kNames[] =
    {
        { "A", "A" }, { "X", "X" }, { "Y", "Y" }, { "P", "P" }, { "S", "S" }, { "PC", "PC" }, { "SP", "S" }, { "FL", "P" },
    };
    size_t       start = pos;
    std::string  upper;



    ++pos;

    while (pos < text.size() && (isalnum ((unsigned char) text[pos]) || text[pos] == '_'))
    {
        upper += (char) toupper ((unsigned char) text[pos]);
        ++pos;
    }

    if (pos < text.size() && text[pos] == '\'' && Z80RegisterNames::IsName (upper + "'"))
    {
        upper += '\'';
        ++pos;
    }

    token.nameZ80 = Z80RegisterNames::IsName (upper) ? upper : std::string();

    for (const auto & [windbg, register6502] : kNames)
    {
        if (upper == windbg)
        {
            token.kind = ExpressionToken::Kind::Register;
            token.name = register6502;
            return true;
        }
    }

    if (!token.nameZ80.empty())
    {
        token.kind = ExpressionToken::Kind::Register;
        return true;
    }

    if (IsSoftRegisterName (upper))
    {
        token.kind = ExpressionToken::Kind::Register;
        token.name = upper;
        return true;
    }

    error = GetNotRegisterText (text.substr (start, pos - start), syntax, false);
    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::GetNotRegisterText
//
////////////////////////////////////////////////////////////////////////////////

std::string DebugExpressionEvaluator::GetNotRegisterText (const std::string & name, NumberSyntax syntax, bool isZ80)
{
    const char  * registers = syntax == NumberSyntax::WinDbg ? "@a, @x, @y, @sp, @pc and @fl" : "@A, @X, @Y, @P, @S and @PC";



    return std::format ("{} is not a register. The registers are {}.", name, isZ80 ? Z80RegisterNames::kpszList : registers);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::IsUnary
//
////////////////////////////////////////////////////////////////////////////////

bool DebugExpressionEvaluator::IsUnary (ExpressionOperator op)
{
    if (op == ExpressionOperator::DereferenceWord)
    {
        return true;
    }

    for (const OperatorSpelling & entry : s_kUnaryOperators)
    {
        if (entry.op == op)
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::GetPrecedence
//
////////////////////////////////////////////////////////////////////////////////

int DebugExpressionEvaluator::GetPrecedence (ExpressionOperator op)
{
    for (const OperatorSpelling & entry : s_kUnaryOperators)
    {
        if (entry.op == op)
        {
            return entry.precedence;
        }
    }

    for (const OperatorSpelling & entry : s_kBinaryOperators)
    {
        if (entry.op == op)
        {
            return entry.precedence;
        }
    }

    return 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::EmitOperator
//
////////////////////////////////////////////////////////////////////////////////

void DebugExpressionEvaluator::EmitOperator (ExpressionOperator op, Expression & expression)
{
    ExpressionToken  token;



    token.kind = ExpressionToken::Kind::Operator;
    token.op   = op;
    expression.postfix.push_back (token);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::TryApplyToken
//
////////////////////////////////////////////////////////////////////////////////

bool DebugExpressionEvaluator::TryApplyToken (
    const ExpressionToken          & token,
    const IDebugExpressionContext  & context,
    EvaluationMode                   mode,
    std::vector<int32_t>           & values,
    std::string                    & error)
{
    int32_t  lhs    = 0;
    int32_t  rhs    = 0;
    int32_t  result = 0;
    bool     isDone = false;
    size_t   needed = 0;



    if (token.kind != ExpressionToken::Kind::Operator)
    {
        isDone = TryResolveOperand (token, context, result, error);
    }
    else
    {
        needed = IsUnary (token.op) ? 1 : 2;

        if (values.size() < needed)
        {
            error = "The expression is incomplete.";
            return false;
        }

        rhs = values.back();
        values.pop_back();

        if (needed == 1)
        {
            isDone = TryApplyUnary (token.op, rhs, context, result, error);
        }
        else
        {
            lhs = values.back();
            values.pop_back();
            isDone = TryApplyBinary (token.op, lhs, rhs, mode, result, error);
        }
    }

    if (isDone)
    {
        values.push_back (result);
    }

    return isDone;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::TryResolveOperand
//
////////////////////////////////////////////////////////////////////////////////

bool DebugExpressionEvaluator::TryResolveOperand (
    const ExpressionToken          & token,
    const IDebugExpressionContext  & context,
    int32_t                        & value,
    std::string                    & error)
{
    Word  resolved = 0;
    bool  isFound  = true;



    switch (token.kind)
    {
    case ExpressionToken::Kind::Register:
    {
        const std::string  & name = context.IsZ80() ? token.nameZ80 : token.name;



        if (name.empty())
        {
            error = GetNotRegisterText ("@" + (context.IsZ80() ? token.name : token.nameZ80), context.GetNumberSyntax(), context.IsZ80());
            return false;
        }

        isFound = context.TryGetRegister (name, resolved);
        break;
    }

    case ExpressionToken::Kind::Symbol:
        isFound = context.TryResolveSymbol (token.name, resolved);
        break;

    case ExpressionToken::Kind::Name:
        if (TryResolveName (token, context, value))
        {
            return true;
        }

        isFound = false;
        break;

    default:
        value = token.value;
        return true;
    }

    if (!isFound)
    {
        error = std::format ("{} is not a symbol, register, or hex number.", token.name);
        return false;
    }

    value = resolved;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::TryResolveName
//
//  A defined symbol, then the register or the number in the token's order.
//  A register breakpoint's condition is evaluated at every instruction, so
//  the symbol lookup is skipped while the symbols are those the name was
//  last not found in.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugExpressionEvaluator::TryResolveName (
    const ExpressionToken          & token,
    const IDebugExpressionContext  & context,
    int32_t                        & value)
{
    Word         resolved = 0;
    std::string  upper    = token.name;
    uint64_t     revision = context.GetSymbolRevision (token.name);



    if (revision == 0 || revision != token.notSymbolRevision)
    {
        if (context.TryResolveSymbol (token.name, resolved))
        {
            value = resolved;
            return true;
        }

        token.notSymbolRevision = revision;
    }

    if (token.isHexNumber && token.isNumberFirst)
    {
        value = token.value;
        return true;
    }

    std::ranges::transform (upper, upper.begin(), [] (char ch) { return (char) toupper ((unsigned char) ch); });

    if ((context.IsZ80() ? token.isZ80Name : token.isRegisterName) && context.TryGetRegister (upper, resolved))
    {
        value = resolved;
        return true;
    }

    if (token.isHexNumber)
    {
        value = token.value;
        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::TryApplyUnary
//
//  ~ complements within 16 bits, since values are addresses and bytes, and
//  ! is logical: 1 for zero, 0 for anything else.
//  < and > take the low and high byte. * reads one byte through the context.
//  Negating INT_MIN is an error, as a binary operator's overflow is.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugExpressionEvaluator::TryApplyUnary (
    ExpressionOperator               op,
    int32_t                          operand,
    const IDebugExpressionContext  & context,
    int32_t                        & result,
    std::string                    & error)
{
    static constexpr int32_t  kWordMask = 0xFFFF;
    static constexpr int32_t  kByteMask = 0xFF;
    static constexpr int      kByteBits = 8;
    Byte                      byte      = 0;
    Byte                      high      = 0;
    bool                      isRead    = true;
    bool                      isInRange = true;



    switch (op)
    {
    case ExpressionOperator::Negate:
        isInRange = operand != std::numeric_limits<int32_t>::min();
        result    = isInRange ? -operand : 0;
        break;

    case ExpressionOperator::Complement: result = ~operand & kWordMask;                break;
    case ExpressionOperator::LogicalNot: result = operand == 0;                        break;
    case ExpressionOperator::LowByte:    result = operand & kByteMask;                 break;
    case ExpressionOperator::HighByte:   result = (operand >> kByteBits) & kByteMask;  break;

    case ExpressionOperator::Dereference:
        isRead = context.TryPeek ((Word) operand, byte);
        result = byte;
        break;

    case ExpressionOperator::DereferenceWord:
        isRead = context.TryPeek ((Word) operand, byte) && context.TryPeek ((Word) (operand + 1), high);
        result = byte | (high << kByteBits);
        break;

    default:
        result = operand;
        break;
    }

    if (!isRead)
    {
        error = std::format ("The byte at ${:04X} cannot be read.", (Word) operand);
    }

    if (!isInRange)
    {
        error = "The expression overflows 32 bits.";
    }

    return isRead && isInRange;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluator::TryApplyBinary
//
//  Comparisons and the logical operators produce 1 or 0. Both sides of && and
//  || are always evaluated. The arithmetic is done in 64 bits, so a result
//  past 32 bits, INT_MIN / -1 among them, is an error rather than a wrapped
//  value or a hardware fault. A check passes an overflow and a zero divisor,
//  since the values at a hit can differ.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugExpressionEvaluator::TryApplyBinary (
    ExpressionOperator   op,
    int32_t              lhs,
    int32_t              rhs,
    EvaluationMode       mode,
    int32_t            & result,
    std::string        & error)
{
    bool     isDivision = op == ExpressionOperator::Divide || op == ExpressionOperator::Modulo;
    bool     isInRange  = true;
    int64_t  wide       = 0;



    if (isDivision && rhs == 0 && mode == EvaluationMode::Check)
    {
        result = 0;
        return true;
    }

    if (isDivision && rhs == 0)
    {
        error = "The expression divides by zero.";
        return false;
    }

    switch (op)
    {
    case ExpressionOperator::Add:            wide = (int64_t) lhs + rhs;  break;
    case ExpressionOperator::Subtract:       wide = (int64_t) lhs - rhs;  break;
    case ExpressionOperator::Multiply:       wide = (int64_t) lhs * rhs;  break;
    case ExpressionOperator::Divide:         wide = (int64_t) lhs / rhs;  break;
    case ExpressionOperator::Modulo:         wide = (int64_t) lhs % rhs;  break;
    case ExpressionOperator::And:            wide = lhs & rhs;            break;
    case ExpressionOperator::Or:             wide = lhs | rhs;            break;
    case ExpressionOperator::Xor:            wide = lhs ^ rhs;            break;
    case ExpressionOperator::Less:           wide = lhs <  rhs;           break;
    case ExpressionOperator::Greater:        wide = lhs >  rhs;           break;
    case ExpressionOperator::LessOrEqual:    wide = lhs <= rhs;           break;
    case ExpressionOperator::GreaterOrEqual: wide = lhs >= rhs;           break;
    case ExpressionOperator::Equal:          wide = lhs == rhs;           break;
    case ExpressionOperator::NotEqual:       wide = lhs != rhs;           break;
    case ExpressionOperator::LogicalAnd:     wide = lhs && rhs;           break;
    case ExpressionOperator::LogicalOr:      wide = lhs || rhs;           break;
    case ExpressionOperator::ShiftLeft:      wide = (rhs >= 0 && rhs < kShiftBits) ? (int64_t) lhs * ((int64_t) 1 << rhs) : (lhs == 0 ? 0 : INT64_MAX);  break;
    case ExpressionOperator::ShiftRight:     wide = (rhs >= 0) ? (int64_t) (lhs >> (std::min) (rhs, kShiftBits - 1)) : INT64_MAX;                    break;
    default:                                 wide = 0;                    break;
    }

    isInRange = wide >= std::numeric_limits<int32_t>::min() && wide <= std::numeric_limits<int32_t>::max();

    if (!isInRange && mode == EvaluationMode::Check)
    {
        result = 0;
        return true;
    }

    if (!isInRange)
    {
        error = "The expression overflows 32 bits.";
        return false;
    }

    result = (int32_t) wide;
    return true;
}
