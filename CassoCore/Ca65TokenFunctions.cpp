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
    std::string        format;
    std::string        result;
    std::string        specifier;
    size_t             at     = 0;



    tokens.Advance();
    tokens.TryConsume (Ca65TokenKind::LeftParen, "an opening parenthesis");

    if (!TryReadString (format))
    {
        return;
    }

    while (at < format.size())
    {
        if (format[at] != '%')
        {
            result += format[at];
            at++;
        }
        else if (at + 1 < format.size() && format[at + 1] == '%')
        {
            result += '%';
            at     += 2;
        }
        else
        {
            specifier = TakeFormat (format, at);

            if (at == format.size())
            {
                ReportFormat();
                break;
            }

            tokens.TryConsume (Ca65TokenKind::Comma, "a comma");
            result += FormatArgument (specifier, format[at]);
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

std::string Ca65TokenFunctions::TakeFormat (const std::string & format, size_t & at)
{
    constexpr size_t  kMaxLength = 8;
    size_t            start      = at;
    std::string       specifier;



    at++;

    while (at < format.size() && std::string_view ("-+ #0").find (format[at]) != std::string_view::npos)
    {
        at++;
    }

    while (at < format.size() && isdigit ((Byte) format[at]))
    {
        at++;
    }

    if (at < format.size() && format[at] == '.')
    {
        at++;

        while (at < format.size() && isdigit ((Byte) format[at]))
        {
            at++;
        }
    }

    specifier = format.substr (start, at - start);

    if (specifier.size() > kMaxLength)
    {
        ReportFormat();
        specifier = "%";
    }

    return specifier;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenFunctions::FormatArgument
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65TokenFunctions::FormatArgument (const std::string & specifier, char conversion)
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
            result = Print (specifier + conversion, m_exprs.ParseConstant());
            break;

        case 'c':
            value = m_exprs.ParseConstant();

            if (value <= 0 || value > kMaxCharacter)
            {
                m_context.tokens.ReportHere (std::format ("Not a character code: {}", value));
                value = ' ';
            }

            result = Print (specifier + conversion, value);
            break;

        case 's':
            if (TryReadString (text))
            {
                result = Print (specifier + conversion, text.c_str());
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
//  Ca65TokenFunctions::Print
//
//  The specifier is one conversion that TakeFormat has checked.
//
////////////////////////////////////////////////////////////////////////////////

template <typename Value>
std::string Ca65TokenFunctions::Print (const std::string & specifier, Value value)
{
    int          length = _scprintf (specifier.c_str(), value);
    std::string  text   ((size_t) std::max (length, 0) + 1, '\0');



    snprintf (text.data(), text.size(), specifier.c_str(), value);
    text.pop_back();

    return text;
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
