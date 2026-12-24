#include "Pch.h"

#include "Cc65/Ld65ConfigScanner.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigScanner::Ld65ConfigScanner
//
////////////////////////////////////////////////////////////////////////////////

Ld65ConfigScanner::Ld65ConfigScanner (const std::string & text, const std::string & outputFile) :
    m_text       (text),
    m_outputFile (outputFile)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigScanner::Read
//
////////////////////////////////////////////////////////////////////////////////

Ld65ConfigToken Ld65ConfigScanner::Read()
{
    static constexpr std::string_view  kMarks = "-+*/(){};.,=:";
    Ld65ConfigToken                    token;
    unsigned char                      c      = 0;



    SkipSpace();

    token.line = m_line;
    c          = (unsigned char) Peek();

    if (m_position >= m_text.size())
    {
        token.kind = Ld65ConfigToken::Kind::End;
    }
    else if (isalpha (c) || c == '_')
    {
        ReadName (token);
    }
    else if (isdigit (c) || c == '$')
    {
        ReadNumber (token);
    }
    else if (c == '"')
    {
        ReadText (token);
    }
    else if (c == '%')
    {
        ReadPercent (token);
    }
    else if (kMarks.find ((char) c) != std::string_view::npos)
    {
        token.kind = Ld65ConfigToken::Kind::Mark;
        token.text = std::string (1, (char) c);
        m_position++;
    }
    else
    {
        SetInvalid (token, isprint (c) ? std::format ("Unexpected character '{}'", (char) c)
                                       : std::format ("Unexpected character ${:02X}", c));
    }

    return token;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigScanner::SkipSpace
//
//  A comment starts with # and ends with its line.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigScanner::SkipSpace()
{
    bool  isComment = false;



    while (m_position < m_text.size() && (isComment || Peek() == '#' || isspace ((unsigned char) Peek())))
    {
        isComment = (isComment || Peek() == '#') && Peek() != '\n';
        m_line   += Peek() == '\n';
        m_position++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigScanner::ReadName
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigScanner::ReadName (Ld65ConfigToken & token)
{
    token.kind = Ld65ConfigToken::Kind::Name;

    while (isalnum ((unsigned char) Peek()) || Peek() == '_')
    {
        token.text += Peek();
        m_position++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigScanner::ReadNumber
//
//  Decimal, or hexadecimal after a dollar sign.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigScanner::ReadNumber (Ld65ConfigToken & token)
{
    constexpr int    kDecimal = 10;
    constexpr int    kHex     = 16;
    bool             isHex    = Peek() == '$';
    const char     * begin    = nullptr;
    const char     * end      = m_text.data() + m_text.size();
    uint32_t         value    = 0;



    m_position += isHex;
    begin       = m_text.data() + m_position;

    std::from_chars_result  read = std::from_chars (begin, end, value, isHex ? kHex : kDecimal);

    m_position += (size_t) (read.ptr - begin);

    if (read.ec == std::errc::result_out_of_range)
    {
        SetInvalid (token, "The number is larger than 32 bits");
    }
    else if (read.ec != std::errc())
    {
        SetInvalid (token, "Expected a hexadecimal number after $");
    }
    else
    {
        token.kind  = Ld65ConfigToken::Kind::Number;
        token.value = value;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigScanner::ReadText
//
//  In quotes, %O is the output file and %% is a percent sign.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigScanner::ReadText (Ld65ConfigToken & token)
{
    token.kind = Ld65ConfigToken::Kind::Text;
    m_position++;

    while (m_position < m_text.size() && Peek() != '"' && Peek() != '\n')
    {
        if (Peek() == '%' && (Peek (1) == 'O' || Peek (1) == '%'))
        {
            token.text += Peek (1) == 'O' ? m_outputFile : "%";
            m_position++;
        }
        else
        {
            token.text += Peek();
        }

        m_position++;
    }

    if (Peek() == '"')
    {
        m_position++;
    }
    else
    {
        SetInvalid (token, "The text has no closing quote");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigScanner::ReadPercent
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigScanner::ReadPercent (Ld65ConfigToken & token)
{
    if (Peek (1) == 'O')
    {
        token.kind  = Ld65ConfigToken::Kind::Text;
        token.text  = m_outputFile;
        m_position += 2;
    }
    else if (Peek (1) == 'S')
    {
        token.kind  = Ld65ConfigToken::Kind::StartAddress;
        m_position += 2;
    }
    else
    {
        SetInvalid (token, "Expected %O or %S");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigScanner::Peek
//
//  A null character past the end of the text.
//
////////////////////////////////////////////////////////////////////////////////

char Ld65ConfigScanner::Peek (size_t ahead) const
{
    return m_position + ahead < m_text.size() ? m_text[m_position + ahead] : '\0';
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigScanner::SetInvalid
//
//  The scan ends here.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65ConfigScanner::SetInvalid (Ld65ConfigToken & token, const std::string & problem)
{
    token.kind = Ld65ConfigToken::Kind::Invalid;
    token.text = problem;
    m_position = m_text.size();
}
