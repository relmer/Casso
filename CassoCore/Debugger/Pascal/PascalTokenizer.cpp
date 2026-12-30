#include "Pch.h"

#include "Debugger/Pascal/PascalTokenizer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTokenizer::GetSignificant
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalTokenizer::GetSignificant (std::string_view identifier)
{
    std::string  text;



    for (char ch : identifier)
    {
        if (ch != '_' && text.size() < kSignificantChars)
        {
            text += (char) toupper ((Byte) ch);
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTokenizer::SkipComment
//
//  The place after the end of the open comment, or the end of the line when the
//  comment goes on.
//
////////////////////////////////////////////////////////////////////////////////

size_t PascalTokenizer::SkipComment (std::string_view line, size_t from)
{
    std::string_view  close = (m_comment == Comment::Brace) ? "}" : "*)";
    size_t            at    = line.find (close, from);



    if (at == std::string_view::npos)
    {
        return line.size();
    }

    m_comment = Comment::None;

    return at + close.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTokenizer::AddToken
//
//  The token at `from`, and the place after it.
//
////////////////////////////////////////////////////////////////////////////////

size_t PascalTokenizer::AddToken (std::string_view line, size_t from, std::vector<PascalToken> & ioTokens) const
{
    static constexpr std::string_view  kPairs[] = { ":=", "<=", ">=", "<>", ".." };
    PascalToken                        token;
    size_t                             at       = from;
    Byte                               first    = (Byte) line[from];
    bool                               isWord   = isalpha (first) != 0;



    token.column = from;

    if (isWord)
    {
        token.kind = PascalToken::Kind::Identifier;

        while (at < line.size() && (isalnum ((Byte) line[at]) || line[at] == '_'))
        {
            token.text += (char) toupper ((Byte) line[at++]);
        }
    }
    else if (isdigit (first) || first == '$')
    {
        token.kind  = PascalToken::Kind::Number;
        token.text += line[at++];

        //  `1..5` is a number and a range, not a real.
        while (at < line.size() && (isalnum ((Byte) line[at]) || (line[at] == '.' && at + 1 < line.size() && isdigit ((Byte) line[at + 1]))))
        {
            bool  isExponent = toupper ((Byte) line[at]) == 'E' && first != '$';



            token.text += (char) toupper ((Byte) line[at++]);

            if (isExponent && at < line.size() && (line[at] == '+' || line[at] == '-'))
            {
                token.text += line[at++];
            }
        }
    }
    else if (first == '\'')
    {
        token.kind = PascalToken::Kind::String;

        for (at++; at < line.size(); at++)
        {
            bool  isQuote = line[at] == '\'';
            bool  isPair  = isQuote && at + 1 < line.size() && line[at + 1] == '\'';



            if (isQuote && !isPair)
            {
                break;
            }

            token.text += line[at];
            at         += isPair ? 1 : 0;
        }

        at = (std::min) (at + 1, line.size());
    }
    else
    {
        bool  isPair = std::ranges::find (kPairs, line.substr (from, 2)) != std::end (kPairs);



        token.text = line.substr (from, isPair ? 2 : 1);
        at         = from + token.text.size();
    }

    ioTokens.push_back (std::move (token));

    return at;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTokenizer::Tokenize
//
////////////////////////////////////////////////////////////////////////////////

void PascalTokenizer::Tokenize (std::string_view line, std::vector<PascalToken> & outTokens)
{
    size_t  at = 0;



    outTokens.clear();

    while (at < line.size())
    {
        if (m_comment != Comment::None)
        {
            at = SkipComment (line, at);
        }
        else if (line[at] == '{')
        {
            m_comment = Comment::Brace;
            at++;
        }
        else if (line.substr (at, 2) == "(*")
        {
            m_comment = Comment::Paren;
            at       += 2;
        }
        else if ((Byte) line[at] <= ' ')
        {
            at++;
        }
        else
        {
            at = AddToken (line, at, outTokens);
        }
    }
}
