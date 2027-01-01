#include "Pch.h"

#include "Debugger/Pascal/PascalLineReferences.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLineReferences::Get
//
////////////////////////////////////////////////////////////////////////////////

std::vector<PascalReference> PascalLineReferences::Get (std::string_view line)
{
    PascalTokenizer               tokenizer;
    std::vector<PascalToken>      tokens;
    std::vector<PascalReference>  references;



    tokenizer.Tokenize (line, tokens);
    Scan (tokens, 0, tokens.size(), references);
    return references;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLineReferences::FindClose
//
//  The token that closes a bracket, or the count of the tokens when the line
//  doesn't have it.
//
////////////////////////////////////////////////////////////////////////////////

size_t PascalLineReferences::FindClose (Tokens tokens, size_t open)
{
    int     depth = 0;
    size_t  at    = open;



    for (; at < tokens.size(); at++)
    {
        depth += (tokens[at].Is ("(") || tokens[at].Is ("[")) ? 1 : 0;
        depth -= (tokens[at].Is (")") || tokens[at].Is ("]")) ? 1 : 0;

        if (depth == 0)
        {
            break;
        }
    }

    return at;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLineReferences::FindEnd
//
//  The token after the variable that starts at `from`, with its fields, indexes,
//  and pointers.
//
////////////////////////////////////////////////////////////////////////////////

size_t PascalLineReferences::FindEnd (Tokens tokens, size_t from)
{
    size_t  at     = from + 1;
    bool    isPart = true;



    while (isPart && at < tokens.size())
    {
        size_t  close   = tokens[at].Is ("[") ? FindClose (tokens, at) : tokens.size();
        bool    isField = tokens[at].Is (".") && at + 1 < tokens.size() && tokens[at + 1].kind == PascalToken::Kind::Identifier;



        isPart = isField || tokens[at].Is ("^") || close < tokens.size();
        at     = !isPart ? at : isField ? at + 2 : tokens[at].Is ("^") ? at + 1 : close + 1;
    }

    return at;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLineReferences::Join
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalLineReferences::Join (Tokens tokens)
{
    std::string  text;
    bool         wasWord = false;



    for (const PascalToken & token : tokens)
    {
        bool  isWord = token.kind == PascalToken::Kind::Identifier || token.kind == PascalToken::Kind::Number;



        text += (wasWord && isWord) ? " " : "";

        if (token.kind == PascalToken::Kind::String)
        {
            text += '\'';

            for (char ch : token.text)
            {
                text += (ch == '\'') ? std::string ("''") : std::string (1, ch);
            }

            text += '\'';
        }
        else
        {
            text += token.text;
        }

        wasWord = isWord;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLineReferences::Scan
//
////////////////////////////////////////////////////////////////////////////////

void PascalLineReferences::Scan (Tokens tokens, size_t from, size_t to, std::vector<PascalReference> & ioReferences)
{
    size_t  readEnd = 0;     // the end of the parameters of READ or READLN



    for (size_t at = from; at < to; at++)
    {
        size_t  end = at;



        if (tokens[at].kind != PascalToken::Kind::Identifier || (at > 0 && tokens[at - 1].Is (".")))
        {
            continue;
        }

        if (at + 1 < tokens.size() && tokens[at + 1].Is ("("))
        {
            readEnd = (tokens[at].Is ("READ") || tokens[at].Is ("READLN")) ? FindClose (tokens, at + 1) : readEnd;
            continue;
        }

        end = FindEnd (tokens, at);
        ioReferences.push_back ({ Join (tokens.subspan (at, end - at)), tokens[at].text, at < readEnd || (end < tokens.size() && tokens[end].Is (":=")) });
        Scan (tokens, at + 1, end, ioReferences);
        at = end - 1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLineReferences::ResolveIndexes
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalLineReferences::ResolveIndexes (const std::string & reference, const IndexFn & getIndex)
{
    PascalTokenizer           tokenizer;
    std::vector<PascalToken>  tokens;
    std::string               text;
    size_t                    first = 0;     // of what isn't in the text yet



    tokenizer.Tokenize (reference, tokens);

    for (size_t at = 0; at < tokens.size(); at++)
    {
        size_t  close = tokens[at].Is ("[") ? FindClose (tokens, at) : tokens.size();



        if (close == tokens.size())
        {
            continue;
        }

        text += Join (Tokens (tokens).subspan (first, at - first + 1));
        first = at + 1;

        for (size_t end = first; end <= close; end++)
        {
            size_t  inner = (tokens[end].Is ("(") || tokens[end].Is ("[")) ? FindClose (tokens, end) : end;



            if (end == close || tokens[end].Is (","))
            {
                std::string  index = Join (Tokens (tokens).subspan (first, end - first));



                text += getIndex (index).value_or (index) + tokens[end].text;
                first = end + 1;
            }

            end = inner;
        }

        at = close;
    }

    return text + Join (Tokens (tokens).subspan (first));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLineReferences::IsOnPath
//
////////////////////////////////////////////////////////////////////////////////

bool PascalLineReferences::IsOnPath (const std::string & path, const std::string & reference)
{
    std::string  above = PascalTokenizer::GetKey (path);
    std::string  whole = PascalTokenizer::GetKey (reference);



    return whole.starts_with (above) && (whole.size() == above.size() || std::string_view (".^[").contains (whole[above.size()]));
}
