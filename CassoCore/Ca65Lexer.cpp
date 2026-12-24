#include "Pch.h"

#include "Ca65Lexer.h"
#include "Ca65Diagnostics.h"
#include "Ca65Features.h"
#include "Ca65Listing.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::Ca65Lexer
//
////////////////////////////////////////////////////////////////////////////////

Ca65Lexer::Ca65Lexer (
    Source                 source,
    const Ca65Features   & features,
    Ca65SourceLines      & lines,
    Ca65Listing          & listing,
    Ca65Diagnostics      & diagnostics) :
    m_source      (std::move (source)),
    m_features    (features),
    m_lines       (lines),
    m_listing     (listing),
    m_diagnostics (diagnostics)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::Next
//
////////////////////////////////////////////////////////////////////////////////

Ca65Token Ca65Lexer::Next()
{
    Ca65Token  token;
    size_t     start  = 0;
    char       c      = '\0';
    bool       isLine = m_isInLine || TryReadLine();



    if (!isLine)
    {
        CheckEndOfFile();
        token.kind          = Ca65TokenKind::EndOfFile;
        token.position.line = m_lineIndex;
        return token;
    }

    start = m_at;
    SkipBlanksAndComments();

    token.hasSpaceBefore  = m_at > start;
    token.position.line   = m_lineIndex;
    token.position.column = (int) m_at + 1;

    c = Peek();

    if (c == '\0')
    {
        token.kind = Ca65TokenKind::EndOfLine;
        m_isInLine = false;
        CheckEndOfFile();
    }
    else if (c == '$' || c == '%')
    {
        LexPrefixedNumber (token, c == '$' ? kHexBase : 2);
    }
    else if (isdigit ((Byte) c))
    {
        LexNumber (token);
    }
    else if (c == '.' && IsIdentifierStart (Peek (1)))
    {
        LexKeyword (token);
    }
    else if (c == m_features.localPrefix)
    {
        LexCheapLocal (token);
    }
    else if (IsIdentifierStart (c))
    {
        LexWord (token);
    }
    else if (c == '"' || c == '\'')
    {
        LexQuoted (token);
    }
    else
    {
        LexPunctuation (token);
    }

    return token;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::TryReadLine
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Lexer::TryReadLine()
{
    size_t  end     = 0;
    bool    hasLine = m_nextLineAt < m_source.text.size();



    if (hasLine)
    {
        end = m_source.text.find ('\n', m_nextLineAt);

        if (end == std::string::npos)
        {
            end = m_source.text.size();
        }

        m_line       = m_source.text.substr (m_nextLineAt, end - m_nextLineAt);
        m_nextLineAt = end + 1;
        m_lineNumber++;

        while (!m_line.empty() && isspace ((Byte) m_line.back()))
        {
            m_line.pop_back();
        }

        m_lineIndex = m_lines.Add ({ m_source.file, m_lineNumber, m_line, m_source.isBuiltIn, m_source.depth, m_source.fileIndex });
        m_at        = 0;
        m_isInLine  = true;
        m_listing.AddLine (m_lineIndex);
    }

    return hasLine;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::CheckEndOfFile
//
//  ca65 reads the next line at the end of each one, so the listing has the row
//  for the end of the file before the last statement writes its last value.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Lexer::CheckEndOfFile()
{
    if (!m_isListed && m_nextLineAt >= m_source.text.size())
    {
        m_isListed = true;
        m_listing.AddEndOfFile (m_source.file, m_source.depth);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::Peek
//
//  Returns zero at the end of the line. A zero byte in the source also ends the
//  line, which is an error in ca65 as well.
//
////////////////////////////////////////////////////////////////////////////////

char Ca65Lexer::Peek (size_t ahead) const
{
    return m_at + ahead < m_line.size() ? m_line[m_at + ahead] : '\0';
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::Take
//
////////////////////////////////////////////////////////////////////////////////

char Ca65Lexer::Take()
{
    char  c = Peek();



    if (m_at < m_line.size())
    {
        m_at++;
    }

    return c;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::TryTake
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Lexer::TryTake (char wanted)
{
    bool  isNext = Peek() == wanted;



    if (isNext)
    {
        m_at++;
    }

    return isNext;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::SkipBlanksAndComments
//
//  A backslash at the end of a line joins the next line to it when the
//  line_continuations feature is on.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Lexer::SkipBlanksAndComments()
{
    bool  isDone = false;



    while (!isDone)
    {
        char  c = Peek();

        if (c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v')
        {
            m_at++;
        }
        else if (c == ';')
        {
            m_at = m_line.size();
        }
        else if (c == '/' && Peek (1) == '*' && m_features.cComments)
        {
            SkipBlockComment();
        }
        else if (c == '\\' && m_at + 1 == m_line.size() && m_features.lineContinuations)
        {
            isDone = !TryReadLine();
        }
        else
        {
            isDone = true;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::SkipBlockComment
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Lexer::SkipBlockComment()
{
    Ca65Token  start;
    size_t     end     = std::string::npos;
    bool       hasLine = true;



    start.position = { m_lineIndex, (int) m_at + 1 };
    m_at          += 2;

    while (hasLine && end == std::string::npos)
    {
        end = m_line.find ("*/", m_at);

        if (end == std::string::npos)
        {
            hasLine = TryReadLine();
        }
    }

    if (hasLine)
    {
        m_at = end + 2;
    }
    else
    {
        m_at = m_line.size();
        Report (start, "Unterminated comment");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::LexPrefixedNumber
//
//  $ and % numbers. A $ with no digits is the program counter when the
//  dollar_is_pc feature is on.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Lexer::LexPrefixedNumber (Ca65Token & token, uint32_t base)
{
    bool         isHex = base == kHexBase;
    std::string  digits;



    m_at++;
    digits     = TakeDigits (isHex);
    token.kind = Ca65TokenKind::Integer;

    if (!digits.empty())
    {
        token.value = ParseDigits (digits, base, token);
    }
    else if (isHex && m_features.dollarIsPc)
    {
        token.kind = Ca65TokenKind::ProgramCounter;
    }
    else
    {
        Report (token, isHex ? "Expected a hexadecimal digit after $" : "Expected a binary digit after %");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::LexNumber
//
//  A number is decimal unless it ends in h.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Lexer::LexNumber (Ca65Token & token)
{
    std::string  digits = TakeDigits (true);
    bool         isHex  = TryTake ('h') || TryTake ('H');



    token.kind  = Ca65TokenKind::Integer;
    token.value = ParseDigits (digits, isHex ? kHexBase : kDecimalBase, token);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::TakeDigits
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65Lexer::TakeDigits (bool isHex)
{
    std::string  digits;
    bool         isDone = false;



    while (!isDone)
    {
        char  c = Peek();

        if (isHex ? IsHexDigit (c) : (c == '0' || c == '1'))
        {
            digits += Take();
        }
        else if (c == '_' && m_features.underlineInNumbers)
        {
            m_at++;
        }
        else
        {
            isDone = true;
        }
    }

    return digits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::ParseDigits
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65Lexer::ParseDigits (const std::string & digits, uint32_t base, const Ca65Token & token)
{
    uint64_t  value = 0;
    uint32_t  digit = 0;



    for (char c : digits)
    {
        digit = isdigit ((Byte) c) ? (uint32_t) (c - '0')
                                   : (uint32_t) (toupper ((Byte) c) - 'A') + kDecimalBase;

        if (digit >= base)
        {
            Report (token, "Invalid digit in number: " + digits);
            value = 0;
            break;
        }

        value = value * base + digit;

        if (value > UINT32_MAX)
        {
            Report (token, "Number is too large: " + digits);
            value = 0;
            break;
        }
    }

    return (int32_t) (uint32_t) value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::LexKeyword
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Lexer::LexKeyword (Ca65Token & token)
{
    const Ca65KeywordTable::Entry  * entry = nullptr;
    std::string                      name;
    std::string                      upper;



    m_at++;
    name  = TakeIdentifier();
    upper = name;

    for (char & c : upper)
    {
        c = (char) toupper ((Byte) c);
    }

    entry      = Ca65KeywordTable::Find (upper);
    token.text = "." + name;

    if (entry != nullptr)
    {
        token.kind    = entry->kind;
        token.keyword = entry->keyword;
    }
    else if (m_features.leadingDotInIdentifiers)
    {
        token.kind = Ca65TokenKind::Identifier;
    }
    else
    {
        Report (token, "Unknown directive: " + token.text);
        m_at       = m_line.size();
        token.kind = Ca65TokenKind::EndOfLine;
        m_isInLine = false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::LexCheapLocal
//
//  The prefix alone starts an unnamed label reference: @- is the same as :-.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Lexer::LexCheapLocal (Ca65Token & token)
{
    char  prefix = Take();



    if (IsIdentifierChar (Peek()))
    {
        token.kind = Ca65TokenKind::CheapLocal;
        token.text = prefix + TakeIdentifier();
    }
    else
    {
        LexUnnamed (token);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::LexUnnamed
//
//  Counts the run of + or - after the prefix. < and > are the same as - and +.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Lexer::LexUnnamed (Ca65Token & token)
{
    char  sign  = Peek();
    int   step  = (sign == '+' || sign == '>') ? 1 : -1;
    bool  isRun = sign == '+' || sign == '>' || sign == '-' || sign == '<';



    token.kind = Ca65TokenKind::UnnamedReference;

    while (isRun && TryTake (sign))
    {
        token.value += step;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::LexWord
//
//  A, X, and Y are registers and cannot be symbols. A letter followed directly
//  by a colon is an address size override.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Lexer::LexWord (Ca65Token & token)
{
    char  letter   = '\0';
    bool  hasColon = false;



    token.text = TakeIdentifier();
    token.kind = Ca65TokenKind::Identifier;

    if (token.text.size() == 1)
    {
        letter   = (char) toupper ((Byte) token.text[0]);
        hasColon = Peek() == ':';

        switch (letter)
        {
            case 'A':
                token.kind = hasColon ? Ca65TokenKind::OverrideAbsolute : Ca65TokenKind::RegisterA;
                break;

            case 'F':
                token.kind = hasColon ? Ca65TokenKind::OverrideFar : Ca65TokenKind::Identifier;
                break;

            case 'X':
                token.kind = Ca65TokenKind::RegisterX;
                break;

            case 'Y':
                token.kind = Ca65TokenKind::RegisterY;
                break;

            case 'Z':
                token.kind = hasColon ? Ca65TokenKind::OverrideZeroPage : Ca65TokenKind::Identifier;
                break;

            default:
                break;
        }

        if (token.kind == Ca65TokenKind::OverrideAbsolute || token.kind == Ca65TokenKind::OverrideFar ||
            token.kind == Ca65TokenKind::OverrideZeroPage)
        {
            m_at++;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::LexQuoted
//
//  Double quotes make a string and single quotes make a character. With the
//  loose_string_term feature, single quotes make a string too.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Lexer::LexQuoted (Ca65Token & token)
{
    char  quote  = Take();
    bool  isChar = quote == '\'' && !m_features.looseStringTerm;



    if (isChar)
    {
        token.kind = Ca65TokenKind::Character;

        if (Peek() != '\0')
        {
            token.text  = TakeCharacter();
            token.value = (Byte) token.text[0];
        }

        if (token.text.empty() || (!TryTake (quote) && !m_features.missingCharTerm))
        {
            Report (token, "A character constant is one character in single quotes");
        }
    }
    else
    {
        token.kind = Ca65TokenKind::String;

        while (Peek() != '\0' && Peek() != quote)
        {
            token.text += TakeCharacter();
        }

        if (!TryTake (quote))
        {
            Report (token, "The string has no closing quote");
        }

        if (quote == '\'' && token.text.size() == 1)
        {
            token.kind  = Ca65TokenKind::Character;
            token.value = (Byte) token.text[0];
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::TakeCharacter
//
//  One character of a string or character constant. A backslash is an ordinary
//  character unless the string_escapes feature is on.
//
////////////////////////////////////////////////////////////////////////////////

char Ca65Lexer::TakeCharacter()
{
    constexpr int  kMaxOctalDigits = 3;
    constexpr int  kMaxByte        = 0xFF;
    constexpr int  kMaxHexDigits   = 2;
    constexpr int  kOctalShift     = 3;
    constexpr int  kHexShift       = 4;
    Ca65Token      where;
    char           c               = Take();
    int            value           = 0;
    int            digits          = 0;



    if (c != '\\' || !m_features.stringEscapes)
    {
        return c;
    }

    where.position = { m_lineIndex, (int) m_at };
    c              = Take();

    switch (c)
    {
        case '\\':
        case '?':
        case '\'':
        case '"':
            break;

        case 'n':
            c = '\n';
            break;

        case 'r':
            c = '\r';
            break;

        case 't':
            c = '\t';
            break;

        case 'x':
        case 'X':
            for (digits = 0; digits < kMaxHexDigits && IsHexDigit (Peek()); digits++)
            {
                c     = (char) toupper ((Byte) Take());
                value = (value << kHexShift) + (isdigit ((Byte) c) ? c - '0' : c - 'A' + (int) kDecimalBase);
            }

            c = (char) value;

            if (digits == 0)
            {
                Report (where, "Expected a hexadecimal digit after \\x");
            }

            break;

        default:
            if (c >= '0' && c <= '7')
            {
                value = c - '0';

                for (digits = 1; digits < kMaxOctalDigits && Peek() >= '0' && Peek() <= '7'; digits++)
                {
                    value = (value << kOctalShift) + (Take() - '0');
                }

                if (value > kMaxByte)
                {
                    Report (where, "An octal character must be from \\0 to \\377");
                }

                c = (char) value;
            }
            else
            {
                Report (where, "Unknown escape sequence in a string");
            }

            break;
    }

    return c;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::LexPunctuation
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Lexer::LexPunctuation (Ca65Token & token)
{
    using enum Ca65TokenKind;

    char  c = Take();



    token.text = c;

    switch (c)
    {
        case '+':
            token.kind = Plus;
            break;

        case '-':
            token.kind = Minus;
            break;

        case '*':
            token.kind = Star;
            break;

        case '/':
            token.kind = Slash;
            break;

        case '^':
            token.kind = Xor;
            break;

        case '~':
            token.kind = Not;
            break;

        case '!':
            token.kind = BoolNot;
            break;

        case '=':
            token.kind = Equal;
            break;

        case ',':
            token.kind = Comma;
            break;

        case '#':
            token.kind = Hash;
            break;

        case '.':
            token.kind = Dot;
            break;

        case '(':
            token.kind = LeftParen;
            break;

        case ')':
            token.kind = RightParen;
            break;

        case '[':
            token.kind = LeftBracket;
            break;

        case ']':
            token.kind = RightBracket;
            break;

        case '{':
            token.kind = LeftBrace;
            break;

        case '}':
            token.kind = RightBrace;
            break;

        case '&':
            token.kind = TryTake ('&') ? BoolAnd : And;
            break;

        case '|':
            token.kind = TryTake ('|') ? BoolOr : Or;
            break;

        case '<':
            token.kind = TryTake ('=') ? LessEqual
                       : TryTake ('<') ? ShiftLeft
                       : TryTake ('>') ? NotEqual
                                       : Less;
            break;

        case '>':
            token.kind = TryTake ('=') ? GreaterEqual
                       : TryTake ('>') ? ShiftRight
                                       : Greater;
            break;

        case ':':
            if (TryTake (':'))
            {
                token.kind = Scope;
            }
            else if (TryTake ('='))
            {
                token.kind = Assign;
            }
            else if (Peek() == '+' || Peek() == '-' || Peek() == '<' || Peek() == '>')
            {
                LexUnnamed (token);
            }
            else
            {
                token.kind = Colon;
            }

            break;

        default:
            Report (token, std::format ("Invalid character in the source: ${:02X}", (Byte) c));
            m_at       = m_line.size();
            m_isInLine = false;
            token.kind = EndOfLine;
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::TakeIdentifier
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65Lexer::TakeIdentifier()
{
    std::string  name;



    while (IsIdentifierChar (Peek()))
    {
        name += Take();
    }

    if (m_features.ignoreCase)
    {
        for (char & c : name)
        {
            c = (char) toupper ((Byte) c);
        }
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::Report
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Lexer::Report (const Ca65Token & token, const std::string & message)
{
    m_diagnostics.AddError (token.position, message);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::IsIdentifierStart
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Lexer::IsIdentifierStart (char c)
{
    return isalpha ((Byte) c) || c == '_';
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::IsIdentifierChar
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Lexer::IsIdentifierChar (char c) const
{
    return isalnum ((Byte) c) || c == '_' ||
           (c == '@' && m_features.atInIdentifiers) ||
           (c == '$' && m_features.dollarInIdentifiers);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer::IsHexDigit
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Lexer::IsHexDigit (char c)
{
    return isxdigit ((Byte) c) != 0;
}
