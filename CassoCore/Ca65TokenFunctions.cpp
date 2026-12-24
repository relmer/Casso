#include "Pch.h"

#include "Ca65TokenFunctions.h"
#include "Ca65Context.h"
#include "Ca65ExprParser.h"
#include "Ca65TokenList.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenFunctions::Ca65TokenFunctions
//
////////////////////////////////////////////////////////////////////////////////

Ca65TokenFunctions::Ca65TokenFunctions (Ca65Context & context, Ca65ExprParser & exprs) :
    m_context (context),
    m_exprs   (exprs)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenFunctions::Run
//
////////////////////////////////////////////////////////////////////////////////

void Ca65TokenFunctions::Run()
{
    Ca65Keyword  function = m_context.tokens.Current().keyword;



    switch (function)
    {
        case Ca65Keyword::Concat:
            RunConcat();
            break;

        case Ca65Keyword::Ident:
            RunIdent();
            break;

        case Ca65Keyword::StringOf:
            RunStringOf();
            break;

        case Ca65Keyword::Sprintf:
            RunSprintf();
            break;

        case Ca65Keyword::Left:
        case Ca65Keyword::Mid:
        case Ca65Keyword::Right:
            RunSlice (function);
            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenFunctions::TryReadString
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65TokenFunctions::TryReadString (std::string & text)
{
    bool  isString = m_context.tokens.TryExpect (Ca65TokenKind::String, "a string");



    if (isString)
    {
        text = m_context.tokens.Current().text;
        m_context.tokens.Advance();
    }

    return isString;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenFunctions::Finish
//
//  The closing parenthesis becomes the result, so the token after the function
//  has not been read yet.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65TokenFunctions::Finish (Ca65TokenKind kind, const std::string & text)
{
    Ca65Token  result = m_context.tokens.Current();



    if (m_context.tokens.TryExpect (Ca65TokenKind::RightParen, "a closing parenthesis"))
    {
        result.kind = kind;
        result.text = text;
        m_context.tokens.Replace (result);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenFunctions::RunConcat
//
////////////////////////////////////////////////////////////////////////////////

void Ca65TokenFunctions::RunConcat()
{
    std::string  result;
    std::string  part;
    bool         hasMore = true;



    m_context.tokens.Advance();
    m_context.tokens.TryConsume (Ca65TokenKind::LeftParen, "an opening parenthesis");

    while (hasMore && TryReadString (part))
    {
        result += part;
        hasMore = m_context.tokens.TryAccept (Ca65TokenKind::Comma);
    }

    Finish (Ca65TokenKind::String, result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenFunctions::RunIdent
//
////////////////////////////////////////////////////////////////////////////////

void Ca65TokenFunctions::RunIdent()
{
    std::string  text;
    bool         isCheap = false;
    bool         isValid = false;
    size_t       start   = 0;



    m_context.tokens.Advance();
    m_context.tokens.TryConsume (Ca65TokenKind::LeftParen, "an opening parenthesis");

    if (!TryReadString (text))
    {
        return;
    }

    isCheap = !text.empty() && text[0] == m_context.features.localPrefix;
    start   = isCheap ? 1 : 0;
    isValid = text.size() > start && (isalpha ((Byte) text[start]) || text[start] == '_');

    for (size_t i = start; i < text.size(); i++)
    {
        isValid = isValid && (isalnum ((Byte) text[i]) || text[i] == '_' ||
                              (text[i] == '@' && m_context.features.atInIdentifiers) ||
                              (text[i] == '$' && m_context.features.dollarInIdentifiers));

        if (m_context.features.ignoreCase)
        {
            text[i] = (char) toupper ((Byte) text[i]);
        }
    }

    if (!isValid)
    {
        m_context.tokens.ReportHere ("Not a valid identifier: \"" + text + "\"");
    }

    Finish (isCheap ? Ca65TokenKind::CheapLocal : Ca65TokenKind::Identifier, text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenFunctions::RunStringOf
//
//  The name of a symbol, or the value of an expression in decimal.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65TokenFunctions::RunStringOf()
{
    Ca65TokenStream  & tokens  = m_context.tokens;
    std::string        text;
    bool               isScope = false;
    bool               hasMore = true;



    tokens.Advance();
    tokens.TryConsume (Ca65TokenKind::LeftParen, "an opening parenthesis");

    if (tokens.Is (Ca65TokenKind::CheapLocal))
    {
        text = tokens.Current().text;
        tokens.Advance();
    }
    else if (tokens.Is (Ca65TokenKind::Scope) || tokens.Is (Ca65TokenKind::Identifier))
    {
        while (hasMore)
        {
            isScope = tokens.Is (Ca65TokenKind::Scope);
            text   += isScope ? "::" : tokens.Current().text;
            tokens.Advance();
            hasMore = tokens.Is (isScope ? Ca65TokenKind::Identifier : Ca65TokenKind::Scope);
        }
    }
    else
    {
        text = std::format ("{}", m_exprs.ParseConstant());
    }

    Finish (Ca65TokenKind::String, text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenFunctions::RunSlice
//
//  .left (count, tokens), .mid (start, count, tokens), .right (count, tokens)
//
////////////////////////////////////////////////////////////////////////////////

void Ca65TokenFunctions::RunSlice (Ca65Keyword function)
{
    Ca65TokenStream         & tokens = m_context.tokens;
    std::vector<Ca65Token>    list;
    size_t                    start  = 0;
    size_t                    count  = 0;



    tokens.Advance();
    tokens.TryConsume (Ca65TokenKind::LeftParen, "an opening parenthesis");

    if (function == Ca65Keyword::Mid)
    {
        start = (size_t) std::max (m_exprs.ParseConstant(), 0);
        tokens.TryConsume (Ca65TokenKind::Comma, "a comma");
    }

    count = (size_t) std::max (m_exprs.ParseConstant(), 0);
    tokens.TryConsume (Ca65TokenKind::Comma, "a comma");
    list = m_exprs.ParseTokenList (Ca65TokenKind::RightParen);
    tokens.TryConsume (Ca65TokenKind::RightParen, "a closing parenthesis");

    if (function == Ca65Keyword::Right)
    {
        start = list.size() - std::min (count, list.size());
    }

    start = std::min (start, list.size());
    count = std::min (count, list.size() - start);
    list  = std::vector<Ca65Token> (list.begin() + (ptrdiff_t) start, list.begin() + (ptrdiff_t) (start + count));

    list.push_back (tokens.Current());
    tokens.PushTokens (std::make_unique<Ca65TokenList> (m_context, std::move (list)));
    tokens.Advance();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenFunctions::RunSprintf
//
////////////////////////////////////////////////////////////////////////////////

void Ca65TokenFunctions::RunSprintf()
{
    Ca65TokenStream  & tokens = m_context.tokens;
    std::string        text;
    std::string        result;
    Format             format;
    size_t             at     = 0;



    tokens.Advance();
    tokens.TryConsume (Ca65TokenKind::LeftParen, "an opening parenthesis");

    if (!TryReadString (text))
    {
        return;
    }

    while (at < text.size())
    {
        if (text[at] != '%')
        {
            result += text[at];
            at++;
        }
        else if (at + 1 < text.size() && text[at + 1] == '%')
        {
            result += '%';
            at     += 2;
        }
        else
        {
            format = TakeFormat (text, at);

            if (at == text.size())
            {
                ReportFormat();
                break;
            }

            tokens.TryConsume (Ca65TokenKind::Comma, "a comma");
            result += FormatArgument (format, text[at]);
            at++;
        }
    }

    Finish (Ca65TokenKind::String, result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenFunctions::TakeFormat
//
//  The flags, width, and precision of one conversion. On return, `at` is
//  the index of the conversion letter.
//
////////////////////////////////////////////////////////////////////////////////

Ca65TokenFunctions::Format Ca65TokenFunctions::TakeFormat (const std::string & text, size_t & at)
{
    Format  format;



    at++;

    while (at < text.size() && TryTakeFlag (format, text[at]))
    {
        at++;
    }

    format.width = TakeNumber (text, at);

    if (at < text.size() && text[at] == '.')
    {
        at++;
        format.precision = TakeNumber (text, at);
    }

    return format;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenFunctions::TryTakeFlag
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65TokenFunctions::TryTakeFlag (Format & format, char flag)
{
    bool  isFlag = true;



    switch (flag)
    {
        case '-':
            format.isLeft = true;
            break;

        case '+':
            format.hasPlus = true;
            break;

        case ' ':
            format.hasSpace = true;
            break;

        case '#':
            format.hasPrefix = true;
            break;

        case '0':
            format.isZeroed = true;
            break;

        default:
            isFlag = false;
            break;
    }

    return isFlag;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenFunctions::TakeNumber
//
//  A width or a precision. Zero when there is no digit.
//
////////////////////////////////////////////////////////////////////////////////

size_t Ca65TokenFunctions::TakeNumber (const std::string & text, size_t & at)
{
    constexpr size_t  kMaxNumber = 0xFFFF;
    constexpr size_t  kBase      = 10;
    size_t            number     = 0;
    bool              isTooLarge = false;



    while (at < text.size() && isdigit ((Byte) text[at]))
    {
        number     = number * kBase + (size_t) (text[at] - '0');
        isTooLarge = isTooLarge || number > kMaxNumber;
        number     = isTooLarge ? 0 : number;
        at++;
    }

    if (isTooLarge)
    {
        ReportFormat();
    }

    return number;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenFunctions::FormatArgument
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65TokenFunctions::FormatArgument (const Format & format, char conversion)
{
    constexpr int32_t  kMaxCharacter = 255;
    std::string        text;
    std::string        result;
    int32_t            value         = 0;



    switch (conversion)
    {
        case 'd':
        case 'i':
        case 'o':
        case 'u':
        case 'x':
        case 'X':
            result = FormatInteger (format, conversion, m_exprs.ParseConstant());
            break;

        case 'c':
            value = m_exprs.ParseConstant();

            if (value <= 0 || value > kMaxCharacter)
            {
                m_context.tokens.ReportHere (std::format ("Not a character code: {}", value));
                value = ' ';
            }

            result = FormatText (format, std::string (1, (char) value));
            break;

        case 's':
            if (TryReadString (text))
            {
                result = FormatText (format, text);
            }

            break;

        default:
            ReportFormat();
            break;
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenFunctions::FormatInteger
//
//  ca65 differs from C here. The sign flags apply to the unsigned conversions
//  too, and # adds a prefix to zero.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65TokenFunctions::FormatInteger (const Format & format, char conversion, int32_t value)
{
    bool         isSigned  = conversion == 'd' || conversion == 'i';
    bool         isHex     = conversion == 'x' || conversion == 'X';
    size_t       precision = format.precision.value_or (1);
    uint32_t     magnitude = isSigned && value < 0 ? 0u - (uint32_t) value : (uint32_t) value;
    std::string  digits;
    std::string  prefix;
    size_t       length    = 0;
    size_t       padding   = 0;



    if (magnitude != 0)
    {
        digits = conversion == 'x' ? std::format ("{:x}", magnitude)
               : conversion == 'X' ? std::format ("{:X}", magnitude)
               : conversion == 'o' ? std::format ("{:o}", magnitude)
               :                     std::format ("{}",   magnitude);
    }

    if (isSigned && value < 0)
    {
        prefix = "-";
    }
    else if (format.hasPlus || format.hasSpace)
    {
        prefix = format.hasPlus ? "+" : " ";
    }

    if (format.hasPrefix && isHex)
    {
        prefix += std::string ("0") + conversion;
    }
    else if (format.hasPrefix && conversion == 'o' && precision <= digits.size())
    {
        prefix += "0";
    }

    digits.insert (0, precision > digits.size() ? precision - digits.size() : 0, '0');

    length  = prefix.size() + digits.size();
    padding = format.width > length ? format.width - length : 0;

    if (format.isLeft)
    {
        digits.append (padding, ' ');
    }
    else if (format.isZeroed && !format.precision.has_value())
    {
        digits.insert (0, padding, '0');
    }
    else
    {
        prefix.insert (0, padding, ' ');
    }

    return prefix + digits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenFunctions::FormatText
//
//  The spaces are on the other side than in C: on the right by default, and on
//  the left with the - flag.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65TokenFunctions::FormatText (const Format & format, const std::string & text)
{
    std::string  result  = text.substr (0, format.precision.value_or (text.size()));
    size_t       padding = format.width > result.size() ? format.width - result.size() : 0;



    result.insert (format.isLeft ? 0 : result.size(), padding, ' ');

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenFunctions::ReportFormat
//
////////////////////////////////////////////////////////////////////////////////

void Ca65TokenFunctions::ReportFormat()
{
    m_context.tokens.ReportHere ("Invalid .sprintf format");
}
