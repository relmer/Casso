#include "Pch.h"

#include "Ca65TokenStream.h"
#include "Ca65Diagnostics.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenStream::Ca65TokenStream
//
////////////////////////////////////////////////////////////////////////////////

Ca65TokenStream::Ca65TokenStream (Ca65Diagnostics & diagnostics) :
    m_diagnostics (diagnostics)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenStream::Advance
//
////////////////////////////////////////////////////////////////////////////////

void Ca65TokenStream::Advance()
{
    bool  isFunction = false;



    AdvanceWithoutFunctions();

    isFunction = m_current.kind == Ca65TokenKind::Keyword && Ca65KeywordTable::IsFunction (m_current.keyword);

    if (isFunction && !IsRaw() && m_hooks != nullptr)
    {
        m_hooks->RunTokenFunction();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenStream::AdvanceWithoutFunctions
//
//  Reads the next token and expands .define macros, which apply everywhere,
//  including in raw text.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65TokenStream::AdvanceWithoutFunctions()
{
    bool  isExpanded = false;



    do
    {
        if (m_isEnded)
        {
            m_current.kind = Ca65TokenKind::EndOfFile;
            isExpanded     = false;
        }
        else
        {
            if (!TryNextExpanded())
            {
                AdvanceInFile();
            }

            isExpanded = m_current.Is (Ca65TokenKind::Identifier) && m_defineSuspensions == 0 &&
                         m_hooks != nullptr && m_hooks->TryExpandDefine();
        }
    }
    while (isExpanded);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenStream::TryNextExpanded
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65TokenStream::TryNextExpanded()
{
    bool  hasToken = false;



    while (!hasToken && !m_expansions.empty())
    {
        hasToken = m_expansions.back()->TryNext (m_current);

        if (!hasToken)
        {
            m_expansions.pop_back();
        }
    }

    m_expandedCount += hasToken ? 1 : 0;

    if (m_expandedCount > kMaxExpanded && !m_isEnded)
    {
        ReportHere ("The macros and .repeat blocks expand to too much source");
        m_expansions.clear();
        m_isEnded = true;
    }

    return hasToken;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenStream::AdvanceInFile
//
//  At the end of an included file, reading goes on in the file that included
//  it.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65TokenStream::AdvanceInFile()
{
    bool  isDone = false;



    m_current      = {};
    m_current.kind = Ca65TokenKind::EndOfFile;

    while (!isDone && !m_files.empty())
    {
        m_current = m_files.back()->Next();
        isDone    = !m_current.Is (Ca65TokenKind::EndOfFile);

        if (!isDone && m_hooks != nullptr)
        {
            m_hooks->OnEndOfFile (m_files.size());
        }

        isDone = isDone || m_files.size() == 1;

        if (!isDone)
        {
            m_files.pop_back();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenStream::PushFile
//
//  The current token becomes the end of a line, so the first token of the new
//  file is the next one read.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65TokenStream::PushFile (std::unique_ptr<Ca65Lexer> lexer)
{
    m_files.push_back (std::move (lexer));
    m_current.kind = Ca65TokenKind::EndOfLine;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenStream::PushTokens
//
////////////////////////////////////////////////////////////////////////////////

void Ca65TokenStream::PushTokens (std::unique_ptr<ICa65TokenSource> source)
{
    m_expansions.push_back (std::move (source));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenStream::GetDirectory
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65TokenStream::GetDirectory() const
{
    return m_files.empty() ? std::string() : m_files.back()->GetDirectory();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenStream::IsEndOfLine
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65TokenStream::IsEndOfLine() const
{
    return m_current.Is (Ca65TokenKind::EndOfLine) || m_current.Is (Ca65TokenKind::EndOfFile);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenStream::TryAccept
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65TokenStream::TryAccept (Ca65TokenKind kind)
{
    bool  isKind = m_current.Is (kind);



    if (isKind)
    {
        Advance();
    }

    return isKind;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenStream::TryExpect
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65TokenStream::TryExpect (Ca65TokenKind kind, const char * description)
{
    bool  isKind = m_current.Is (kind);



    if (!isKind)
    {
        ReportExpected (description);
    }

    return isKind;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenStream::TryConsume
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65TokenStream::TryConsume (Ca65TokenKind kind, const char * description)
{
    bool  isKind = TryExpect (kind, description);



    if (isKind)
    {
        Advance();
    }

    return isKind;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenStream::ConsumeEndOfLine
//
////////////////////////////////////////////////////////////////////////////////

void Ca65TokenStream::ConsumeEndOfLine()
{
    if (!IsEndOfLine())
    {
        ReportExpected ("the end of the line");
        SkipToEndOfLine();
    }

    if (m_current.Is (Ca65TokenKind::EndOfLine))
    {
        Advance();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenStream::SkipToEndOfLine
//
////////////////////////////////////////////////////////////////////////////////

void Ca65TokenStream::SkipToEndOfLine()
{
    BeginRaw();

    while (!IsEndOfLine())
    {
        Advance();
    }

    EndRaw();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenStream::ReportHere
//
////////////////////////////////////////////////////////////////////////////////

void Ca65TokenStream::ReportHere (const std::string & message)
{
    m_diagnostics.AddError (m_current.position, message);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenStream::ReportExpected
//
////////////////////////////////////////////////////////////////////////////////

void Ca65TokenStream::ReportExpected (const char * description)
{
    ReportHere (std::string ("Expected ") + description + ", found " + DescribeCurrent());
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenStream::DescribeCurrent
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65TokenStream::DescribeCurrent() const
{
    std::string  text;



    switch (m_current.kind)
    {
        case Ca65TokenKind::EndOfFile:
            text = "the end of the file";
            break;

        case Ca65TokenKind::EndOfLine:
            text = "the end of the line";
            break;

        case Ca65TokenKind::Integer:
            text = std::format ("{}", m_current.value);
            break;

        case Ca65TokenKind::String:
            text = "\"" + m_current.text + "\"";
            break;

        case Ca65TokenKind::Character:
            text = "'" + m_current.text + "'";
            break;

        case Ca65TokenKind::UnnamedReference:
            text = "an unnamed label";
            break;

        default:
            text = m_current.text;
            break;
    }

    return text;
}
