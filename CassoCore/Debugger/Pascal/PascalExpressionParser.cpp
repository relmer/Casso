#include "Pch.h"

#include "Debugger/Pascal/PascalExpressionParser.h"





static constexpr PascalOperator  s_kRelations[] = { PascalOperator::Equal, PascalOperator::NotEqual, PascalOperator::Less, PascalOperator::LessEqual,
                                                    PascalOperator::Greater, PascalOperator::GreaterEqual, PascalOperator::In };
static constexpr PascalOperator  s_kSums[]      = { PascalOperator::Add, PascalOperator::Subtract, PascalOperator::Or };
static constexpr PascalOperator  s_kTerms[]     = { PascalOperator::Multiply, PascalOperator::Divide, PascalOperator::Div, PascalOperator::Mod, PascalOperator::And };

static constexpr std::string_view  s_kReserved[] = { "AND", "DIV", "IN", "MOD", "NIL", "NOT", "OR" };





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParser::PascalExpressionParser
//
//  The quotes in a string are in pairs, so an odd one opens a string with no end.
//
////////////////////////////////////////////////////////////////////////////////

PascalExpressionParser::PascalExpressionParser (std::string_view text)
{
    PascalTokenizer  tokenizer;
    PascalToken      end;



    tokenizer.Tokenize (text, m_tokens);
    end.column    = text.size();
    m_isInComment = tokenizer.IsInComment();
    m_isInString  = std::ranges::count (text, '\'') % 2 != 0;
    m_tokens.push_back (end);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParser::TryParse
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionParser::TryParse (std::string_view text, PascalSyntax & outSyntax, std::string & outError)
{
    PascalExpressionParser  parser (text);
    PascalSyntax            syntax;
    bool                    isParsed = parser.ParseWhole (syntax);



    if (isParsed)
    {
        outSyntax = std::move (syntax);
    }

    outError = parser.m_error;
    return isParsed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParser::Fail
//
//  The first problem is the one that is returned.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionParser::Fail (const std::string & problem)
{
    if (m_error.empty())
    {
        m_error = std::format ("{} at column {}.", problem, Peek().column + 1);
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParser::TryTake
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionParser::TryTake (std::string_view symbol)
{
    bool  isNext = Peek().Is (symbol);



    m_at += isNext ? 1 : 0;
    return isNext;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParser::TryNeed
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionParser::TryNeed (std::string_view symbol)
{
    return TryTake (symbol) || Fail (std::format ("{} is missing", symbol));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParser::IsReserved
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionParser::IsReserved (const PascalToken & token)
{
    return token.kind == PascalToken::Kind::Identifier && std::ranges::contains (s_kReserved, std::string_view (token.text));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParser::FindOperator
//
////////////////////////////////////////////////////////////////////////////////

PascalOperator PascalExpressionParser::FindOperator (const PascalToken & token, std::span<const PascalOperator> operators)
{
    auto  found = std::ranges::find_if (operators, [&token] (PascalOperator op) { return token.Is (PascalOperators::GetText (op)); });



    return (found != operators.end()) ? *found : PascalOperator::None;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParser::Wrap
//
//  Makes a part the first part of another.
//
////////////////////////////////////////////////////////////////////////////////

void PascalExpressionParser::Wrap (PascalSyntax & ioSyntax, PascalSyntax::Kind kind, size_t column)
{
    PascalSyntax  whole;



    whole.kind   = kind;
    whole.column = column;
    whole.parts.push_back (std::move (ioSyntax));
    ioSyntax = std::move (whole);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParser::Join
//
////////////////////////////////////////////////////////////////////////////////

void PascalExpressionParser::Join (PascalSyntax & ioLeft, PascalOperator op, size_t column, PascalSyntax && right)
{
    Wrap (ioLeft, PascalSyntax::Kind::Binary, column);
    ioLeft.op = op;
    ioLeft.parts.push_back (std::move (right));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParser::ParseWhole
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionParser::ParseWhole (PascalSyntax & outSyntax)
{
    if (m_isInComment || m_isInString)
    {
        m_at = m_tokens.size() - 1;
        return Fail (m_isInComment ? "The end of the comment is missing" : "The closing quote is missing");
    }

    if (!ParseRelation (outSyntax))
    {
        return false;
    }

    return m_at + 1 == m_tokens.size() || Fail (std::format ("An operator is missing before {}", Peek().text));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParser::ParseRelation
//
//  A < B < C isn't Pascal, so there is one comparison.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionParser::ParseRelation (PascalSyntax & outSyntax)
{
    PascalOperator  op     = PascalOperator::None;
    size_t          column = 0;
    PascalSyntax    right;



    if (++m_depth > kMaxDepth)
    {
        return Fail ("The expression has too many parentheses");
    }

    if (!ParseSum (outSyntax))
    {
        return false;
    }

    op     = FindOperator (Peek(), s_kRelations);
    column = Peek().column;

    if (op != PascalOperator::None)
    {
        m_at++;

        if (!ParseSum (right))
        {
            return false;
        }

        Join (outSyntax, op, column, std::move (right));
    }

    m_depth--;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParser::ParseSum
//
//  A sign is that of the first product: -A + B is (-A) + B.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionParser::ParseSum (PascalSyntax & outSyntax)
{
    size_t  column     = Peek().column;
    bool    isNegative = TryTake ("-");



    if (!isNegative)
    {
        TryTake ("+");
    }

    if (!ParseTerm (outSyntax))
    {
        return false;
    }

    if (isNegative)
    {
        Wrap (outSyntax, PascalSyntax::Kind::Unary, column);
        outSyntax.op = PascalOperator::Negate;
    }

    for (PascalOperator op = FindOperator (Peek(), s_kSums); op != PascalOperator::None; op = FindOperator (Peek(), s_kSums))
    {
        PascalSyntax  right;



        column = Peek().column;
        m_at++;

        if (!ParseTerm (right))
        {
            return false;
        }

        Join (outSyntax, op, column, std::move (right));
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParser::ParseTerm
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionParser::ParseTerm (PascalSyntax & outSyntax)
{
    if (!ParseFactor (outSyntax))
    {
        return false;
    }

    for (PascalOperator op = FindOperator (Peek(), s_kTerms); op != PascalOperator::None; op = FindOperator (Peek(), s_kTerms))
    {
        size_t        column = Peek().column;
        PascalSyntax  right;



        m_at++;

        if (!ParseFactor (right))
        {
            return false;
        }

        Join (outSyntax, op, column, std::move (right));
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParser::ParseFactor
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionParser::ParseFactor (PascalSyntax & outSyntax)
{
    const PascalToken  & token   = Peek();
    bool                 hasNone = token.text.empty() && token.kind != PascalToken::Kind::String;



    outSyntax.column = token.column;

    if (TryTake ("NOT"))
    {
        if (++m_depth > kMaxDepth || !ParseFactor (outSyntax))
        {
            return Fail ("The expression has too many parentheses");
        }

        m_depth--;
        Wrap (outSyntax, PascalSyntax::Kind::Unary, token.column);
        outSyntax.op = PascalOperator::Not;
        return true;
    }

    if (TryTake ("("))
    {
        return ParseRelation (outSyntax) && TryNeed (")");
    }

    if (TryTake ("["))
    {
        return ParseSet (outSyntax);
    }

    if (TryTake ("NIL"))
    {
        outSyntax.kind = PascalSyntax::Kind::Nil;
        return true;
    }

    if (hasNone || IsReserved (token) || token.kind == PascalToken::Kind::Symbol)
    {
        return Fail (hasNone ? std::string ("A value is missing") : std::format ("There is {} in place of a value", token.text));
    }

    if (token.kind == PascalToken::Kind::Number)
    {
        return ParseNumber (outSyntax);
    }

    if (token.kind == PascalToken::Kind::String)
    {
        ParseString (outSyntax);
        return true;
    }

    outSyntax.kind       = PascalSyntax::Kind::Identifier;
    outSyntax.identifier = token.text;
    m_at++;
    return ParseParts (outSyntax);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParser::ParseParts
//
//  What is after an identifier: indexes, fields, dereferences, or a function's
//  arguments.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionParser::ParseParts (PascalSyntax & ioSyntax)
{
    if (TryTake ("("))
    {
        return ParseCall (ioSyntax);
    }

    while (true)
    {
        size_t  column = Peek().column;



        if (TryTake ("^"))
        {
            Wrap (ioSyntax, PascalSyntax::Kind::Deref, column);
        }
        else if (TryTake ("."))
        {
            if (Peek().kind != PascalToken::Kind::Identifier)
            {
                return Fail ("A field is missing");
            }

            Wrap (ioSyntax, PascalSyntax::Kind::Field, Peek().column);
            ioSyntax.identifier = Peek().text;
            m_at++;
        }
        else if (TryTake ("["))
        {
            if (!ParseIndexes (ioSyntax))
            {
                return false;
            }
        }
        else
        {
            return true;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParser::ParseIndexes
//
//  A[1, 2] is A[1][2]. The bracket is taken.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionParser::ParseIndexes (PascalSyntax & ioSyntax)
{
    do
    {
        PascalSyntax  index;
        size_t        column = Peek().column;



        if (!ParseRelation (index))
        {
            return false;
        }

        Wrap (ioSyntax, PascalSyntax::Kind::Index, column);
        ioSyntax.parts.push_back (std::move (index));
    }
    while (TryTake (","));

    return TryNeed ("]");
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParser::ParseSet
//
//  The bracket is taken.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionParser::ParseSet (PascalSyntax & outSyntax)
{
    outSyntax.kind = PascalSyntax::Kind::Set;

    if (TryTake ("]"))
    {
        return true;
    }

    do
    {
        PascalSyntax  member;
        PascalSyntax  last;
        size_t        column = Peek().column;



        if (!ParseRelation (member))
        {
            return false;
        }

        if (TryTake (".."))
        {
            if (!ParseRelation (last))
            {
                return false;
            }

            Wrap (member, PascalSyntax::Kind::Range, column);
            member.parts.push_back (std::move (last));
        }

        outSyntax.parts.push_back (std::move (member));
    }
    while (TryTake (","));

    return TryNeed ("]");
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParser::ParseCall
//
//  The parenthesis is taken.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionParser::ParseCall (PascalSyntax & ioSyntax)
{
    ioSyntax.kind = PascalSyntax::Kind::Call;

    do
    {
        PascalSyntax  argument;



        if (!ParseRelation (argument))
        {
            return false;
        }

        ioSyntax.parts.push_back (std::move (argument));
    }
    while (TryTake (","));

    return TryNeed (")");
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParser::ParseNumber
//
//  One more than MAXINT is a long integer. A hexadecimal number is a word, so
//  $FFFF is -1.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionParser::ParseNumber (PascalSyntax & outSyntax)
{
    constexpr int           kHex   = 16;
    std::string_view        text   = Peek().text;
    bool                    isHex  = text.starts_with ('$');
    bool                    isReal = !isHex && text.find_first_of (".E") != std::string_view::npos;
    bool                    isLong = !isHex && !isReal && text.find_first_not_of ("0123456789") == std::string_view::npos;
    Word                    word   = 0;
    std::from_chars_result  result = {};
    PascalConstant          constant;



    text.remove_prefix (isHex ? 1 : 0);

    if (isReal)
    {
        constant.kind = PascalConstant::Kind::Real;
        constant.type = PascalTypes::kReal;
        result        = std::from_chars (text.data(), text.data() + text.size(), constant.real);
    }
    else
    {
        result           = std::from_chars (text.data(), text.data() + text.size(), word, isHex ? kHex : 10);
        constant.type    = PascalTypes::kInteger;
        constant.ordinal = (int16_t) word;
    }

    if (isLong && (result.ec != std::errc() || word > INT16_MAX))
    {
        text.remove_prefix ((std::min) (text.find_first_not_of ('0'), text.size()));

        if (text.size() > (size_t) PascalTypes::kMaxLongDigits)
        {
            return Fail (std::format ("There is a number of more than {} digits", PascalTypes::kMaxLongDigits));
        }

        constant.kind = PascalConstant::Kind::LongInteger;
        constant.text = text;
    }
    else if (result.ec != std::errc() || result.ptr != text.data() + text.size())
    {
        return Fail (std::format ("{} isn't a number", Peek().text));
    }

    outSyntax.kind     = PascalSyntax::Kind::Constant;
    outSyntax.constant = constant;
    m_at++;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParser::ParseString
//
//  One character is a CHAR.
//
////////////////////////////////////////////////////////////////////////////////

void PascalExpressionParser::ParseString (PascalSyntax & outSyntax)
{
    const std::string  & text = Peek().text;
    PascalConstant       constant;



    if (text.size() == 1)
    {
        constant.type    = PascalTypes::kChar;
        constant.ordinal = (Byte) text[0];
    }
    else
    {
        constant.kind = PascalConstant::Kind::String;
        constant.type = PascalTypes::kString;
        constant.text = text;
    }

    outSyntax.kind     = PascalSyntax::Kind::Constant;
    outSyntax.constant = constant;
    m_at++;
}
