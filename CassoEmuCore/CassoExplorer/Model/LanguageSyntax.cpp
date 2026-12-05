#include "Pch.h"

#include "CassoExplorer/Model/LanguageSyntax.h"
#include "Core/TextEncoding.h"





//  Apple Pascal's reserved words and Turbo Pascal's additions.
static constexpr const wchar_t * s_kpszPascalKeywords[] =
{
    L"ABSOLUTE", L"AND", L"ARRAY", L"BEGIN", L"CASE", L"CONST", L"DIV", L"DO",
    L"DOWNTO", L"ELSE", L"END", L"EXTERNAL", L"FILE", L"FOR", L"FORWARD",
    L"FUNCTION", L"GOTO", L"IF", L"IMPLEMENTATION", L"IN", L"INLINE",
    L"INTERFACE", L"LABEL", L"MOD", L"NIL", L"NOT", L"OF", L"OR", L"OVERLAY",
    L"PACKED", L"PROCEDURE", L"PROGRAM", L"RECORD", L"REPEAT", L"SEGMENT",
    L"SET", L"SHL", L"SHR", L"STRING", L"THEN", L"TO", L"TYPE", L"UNIT",
    L"UNTIL", L"USES", L"VAR", L"WHILE", L"WITH", L"XOR",
};



//  The statement keywords and types of FORTRAN-80, which is FORTRAN 66 with
//  some of FORTRAN 77.
static constexpr const wchar_t * s_kpszFortranKeywords[] =
{
    L"ASSIGN", L"BACKSPACE", L"BLOCK", L"BYTE", L"CALL", L"CHARACTER",
    L"CLOSE", L"COMMON", L"COMPLEX", L"CONTINUE", L"DATA", L"DIMENSION", L"DO",
    L"DOUBLE", L"ELSE", L"END", L"ENDFILE", L"ENDIF", L"ENTRY", L"EQUIVALENCE",
    L"EXTERNAL", L"FORMAT", L"FUNCTION", L"GO", L"GOTO", L"IF", L"IMPLICIT",
    L"INTEGER", L"INTRINSIC", L"LOGICAL", L"OPEN", L"PARAMETER", L"PAUSE",
    L"PRECISION", L"PRINT", L"PROGRAM", L"READ", L"REAL", L"RETURN", L"REWIND",
    L"SAVE", L"STOP", L"SUBROUTINE", L"THEN", L"TO", L"WRITE",
};



//  The words a line of a Pascal program or unit can start with that a line
//  of prose is unlikely to.
static constexpr const wchar_t * s_kpszPascalOpeners[] =
{
    L"PROGRAM", L"UNIT", L"PROCEDURE", L"FUNCTION", L"SEGMENT",
};





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::GetLanguageForName
//
////////////////////////////////////////////////////////////////////////////////

SourceLanguage LanguageSyntax::GetLanguageForName (const std::string & fileName)
{
    return GetLanguageForName (TextEncoding::NarrowToWide (fileName));
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::GetLanguageForName
//
////////////////////////////////////////////////////////////////////////////////

SourceLanguage LanguageSyntax::GetLanguageForName (const std::wstring & fileName)
{
    size_t        dot       = fileName.rfind (L'.');
    std::wstring  extension = (dot == std::wstring::npos) ? std::wstring() : fileName.substr (dot + 1);



    if (_wcsicmp (extension.c_str(), L"PAS") == 0)
    {
        return SourceLanguage::Pascal;
    }

    if (_wcsicmp (extension.c_str(), L"FOR") == 0 || _wcsicmp (extension.c_str(), L"FTN") == 0)
    {
        return SourceLanguage::Fortran;
    }

    return SourceLanguage::None;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::IsPascalSource
//
////////////////////////////////////////////////////////////////////////////////

bool LanguageSyntax::IsPascalSource (const std::vector<std::wstring> & lines)
{
    for (const std::wstring & line : lines)
    {
        size_t        start = line.find_first_not_of (L' ');
        std::wstring  word  = (start == std::wstring::npos) ? std::wstring() : line.substr (start, ScanWord (line, start) - start);

        if (word.empty())
        {
            continue;
        }

        if (std::any_of (std::begin (s_kpszPascalOpeners), std::end (s_kpszPascalOpeners),
                         [&word] (const wchar_t * opener) { return _wcsicmp (opener, word.c_str()) == 0; }))
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::GetLineRuns
//
////////////////////////////////////////////////////////////////////////////////

std::vector<SourceSyntax::Run> LanguageSyntax::GetLineRuns (const std::wstring & line, SourceLanguage language, State & ioState)
{
    if (language == SourceLanguage::Pascal)
    {
        return GetPascalRuns (line, ioState);
    }

    if (language == SourceLanguage::Fortran)
    {
        return GetFortranRuns (line);
    }

    return {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::GetPascalRuns
//
//  A string is between single quotes, two of them in a row a quote inside
//  it, and a # and a number is a character as Turbo Pascal writes one. A
//  number is decimal, with a fraction and an exponent, or $ and hex digits.
//  A comment that starts with $, such as (*$S+*) or {$I FILE}, is a
//  compiler directive.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<SourceSyntax::Run> LanguageSyntax::GetPascalRuns (const std::wstring & line, State & ioState)
{
    std::vector<SourceSyntax::Run>  runs;
    size_t                          at     = 0;
    size_t                          end    = 0;
    size_t                          opener = 0;
    wchar_t                         ch     = 0;
    wchar_t                         next   = 0;



    if (ioState != State::Normal)
    {
        at = ScanComment (line, 0, ioState);
        AddRun (runs, 0, at, SourceSyntax::Token::Comment);
    }

    while (at < line.size())
    {
        ch   = line[at];
        next = (at + 1 < line.size()) ? line[at + 1] : L'\0';

        if (ch == L'{' || (ch == L'(' && next == L'*'))
        {
            ioState = (ch == L'{') ? State::BraceComment : State::StarComment;
            opener  = at + ((ch == L'{') ? 1 : 2);
            end     = ScanComment (line, opener, ioState);
            AddRun (runs, at, end, (opener < line.size() && line[opener] == L'$') ? SourceSyntax::Token::Directive : SourceSyntax::Token::Comment);
        }
        else if (ch == L'\'')
        {
            end = ScanString (line, at);
            AddRun (runs, at, end, SourceSyntax::Token::String);
        }
        else if (ch == L'#' && iswdigit (next))
        {
            end = ScanNumber (line, at + 1, L"");
            AddRun (runs, at, end, SourceSyntax::Token::String);
        }
        else if (iswdigit (ch))
        {
            end = ScanNumber (line, at, L"E");
            AddRun (runs, at, end, SourceSyntax::Token::Number);
        }
        else if (ch == L'$' && iswxdigit (next))
        {
            end = at + 1;

            while (end < line.size() && iswxdigit (line[end]))
            {
                end++;
            }

            AddRun (runs, at, end, SourceSyntax::Token::Number);
        }
        else if (iswalpha (ch) || ch == L'_')
        {
            end = ScanWord (line, at);

            if (IsPascalKeyword (line.substr (at, end - at)))
            {
                AddRun (runs, at, end, SourceSyntax::Token::Mnemonic);
            }
        }
        else
        {
            end = at + 1;
        }

        at = end;
    }

    return runs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::GetFortranRuns
//
//  After the label, column 6 marks a continuation line, and the statement
//  follows. A line that starts with a tab has its statement after the tab.
//  An operator or a logical constant is between dots, as .EQ. and .TRUE.
//  are. A format's descriptor, such as F8.2, is plain. A Hollerith
//  constant, such as 5HHELLO, is a string.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<SourceSyntax::Run> LanguageSyntax::GetFortranRuns (const std::wstring & line)
{
    std::vector<SourceSyntax::Run>  runs;
    size_t                          at  = 0;
    size_t                          end = 0;
    wchar_t                         ch  = 0;



    if (line.empty())
    {
        return runs;
    }

    if (towupper (line[0]) == L'C' || line[0] == L'*')
    {
        AddRun (runs, 0, line.size(), SourceSyntax::Token::Comment);
        return runs;
    }

    at = ScanFortranLabel (line, runs);

    while (at < line.size())
    {
        ch = line[at];

        if (ch == L'\'')
        {
            end = ScanString (line, at);
            AddRun (runs, at, end, SourceSyntax::Token::String);
        }
        else if (iswdigit (ch) && ScanHollerith (line, at) > at)
        {
            end = ScanHollerith (line, at);
            AddRun (runs, at, end, SourceSyntax::Token::String);
        }
        else if (iswdigit (ch) || (ch == L'.' && at + 1 < line.size() && iswdigit (line[at + 1])))
        {
            end = ScanNumber (line, at, L"ED");
            AddRun (runs, at, end, SourceSyntax::Token::Number);
        }
        else if (ch == L'.' && ScanDotOperator (line, at) > at)
        {
            end = ScanDotOperator (line, at);
            AddRun (runs, at, end, SourceSyntax::Token::Mnemonic);
        }
        else if (iswalpha (ch))
        {
            end = ScanWord (line, at);

            if (IsFortranKeyword (line.substr (at, end - at)))
            {
                AddRun (runs, at, end, SourceSyntax::Token::Mnemonic);
            }
            else if (end + 1 < line.size() && line[end] == L'.' && iswdigit (line[end + 1]))
            {
                end = ScanWord (line, end + 1);
            }
        }
        else
        {
            end = at + 1;
        }

        at = end;
    }

    return runs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::ScanFortranLabel
//
//  Adds a run for the digits of the label in columns 1-5, and returns where
//  the statement starts: after a tab in those columns, or column 7.
//
////////////////////////////////////////////////////////////////////////////////

size_t LanguageSyntax::ScanFortranLabel (const std::wstring & line, std::vector<SourceSyntax::Run> & ioRuns)
{
    size_t  tab       = line.find (L'\t');
    bool    tabbed    = tab != std::wstring::npos && tab <= kFortranLabelColumns;
    size_t  labelEnd  = tabbed ? tab : (std::min) (line.size(), kFortranLabelColumns);
    size_t  statement = tabbed ? tab + 1 : (std::min) (line.size(), kFortranLabelColumns + 1);
    size_t  start     = line.find_first_not_of (L' ');
    size_t  end       = start;



    while (end < labelEnd && iswdigit (line[end]))
    {
        end++;
    }

    if (start < labelEnd)
    {
        AddRun (ioRuns, start, end, SourceSyntax::Token::Symbol);
    }

    return statement;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::ScanDotOperator
//
//  Where a dot operator such as .AND. ends, past its second dot, or `at`
//  for a dot that doesn't start one.
//
////////////////////////////////////////////////////////////////////////////////

size_t LanguageSyntax::ScanDotOperator (const std::wstring & line, size_t at)
{
    size_t  end = at + 1;



    while (end < line.size() && iswalpha (line[end]))
    {
        end++;
    }

    return (end > at + 1 && end < line.size() && line[end] == L'.') ? end + 1 : at;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::ScanHollerith
//
//  Where a Hollerith constant that starts with the count at `at` ends: the
//  digits of the count, an H, and that many characters, or the end of the
//  line for a constant cut short. Returns `at` for digits not followed by
//  an H.
//
////////////////////////////////////////////////////////////////////////////////

size_t LanguageSyntax::ScanHollerith (const std::wstring & line, size_t at)
{
    size_t  end   = at;
    size_t  count = 0;



    while (end < line.size() && iswdigit (line[end]))
    {
        count = count * 10 + (size_t) (line[end] - L'0');
        end++;
    }

    if (count == 0 || end >= line.size() || towupper (line[end]) != L'H')
    {
        return at;
    }

    return (std::min) (line.size(), end + 1 + count);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::ScanComment
//
//  Where a comment that continues from `from` ends, past its closing brace
//  or *), with the state set back to Normal; or the end of the line, with
//  the state left as it is, for a comment that continues on the next line.
//
////////////////////////////////////////////////////////////////////////////////

size_t LanguageSyntax::ScanComment (const std::wstring & line, size_t from, State & ioState)
{
    const wchar_t * closer = (ioState == State::BraceComment) ? L"}" : L"*)";
    size_t          found  = line.find (closer, (std::min) (from, line.size()));



    if (found == std::wstring::npos)
    {
        return line.size();
    }

    ioState = State::Normal;

    return found + wcslen (closer);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::ScanString
//
//  Where a string that starts with the quote at `at` ends, past its closing
//  quote, two quotes in a row a quote inside it; or the end of the line for
//  a string left open.
//
////////////////////////////////////////////////////////////////////////////////

size_t LanguageSyntax::ScanString (const std::wstring & line, size_t at)
{
    size_t  end = at + 1;



    for (;;)
    {
        end = line.find (L'\'', end);

        if (end == std::wstring::npos)
        {
            return line.size();
        }

        if (end + 1 < line.size() && line[end + 1] == L'\'')
        {
            end += 2;
            continue;
        }

        return end + 1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::ScanNumber
//
//  Digits, a fraction of a dot and digits, and an exponent of one of the
//  letters in `exponents`, a sign and digits. A dot followed by anything
//  but a digit isn't part of it, so the range 1..10 is two numbers.
//
////////////////////////////////////////////////////////////////////////////////

size_t LanguageSyntax::ScanNumber (const std::wstring & line, size_t at, const wchar_t * exponents)
{
    size_t  end      = at;
    size_t  exponent = 0;



    while (end < line.size() && iswdigit (line[end]))
    {
        end++;
    }

    if (end + 1 < line.size() && line[end] == L'.' && iswdigit (line[end + 1]))
    {
        end++;

        while (end < line.size() && iswdigit (line[end]))
        {
            end++;
        }
    }

    if (end < line.size() && *exponents != L'\0' && wcschr (exponents, towupper (line[end])) != nullptr)
    {
        exponent = end + 1;

        if (exponent < line.size() && (line[exponent] == L'+' || line[exponent] == L'-'))
        {
            exponent++;
        }

        if (exponent < line.size() && iswdigit (line[exponent]))
        {
            end = exponent;

            while (end < line.size() && iswdigit (line[end]))
            {
                end++;
            }
        }
    }

    return end;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::ScanWord
//
//  Where an identifier of letters, digits and underscores ends.
//
////////////////////////////////////////////////////////////////////////////////

size_t LanguageSyntax::ScanWord (const std::wstring & line, size_t at)
{
    size_t  end = at;



    while (end < line.size() && (iswalnum (line[end]) || line[end] == L'_'))
    {
        end++;
    }

    return end;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::IsPascalKeyword
//
////////////////////////////////////////////////////////////////////////////////

bool LanguageSyntax::IsPascalKeyword (const std::wstring & word)
{
    return std::any_of (std::begin (s_kpszPascalKeywords), std::end (s_kpszPascalKeywords),
                        [&word] (const wchar_t * keyword) { return _wcsicmp (keyword, word.c_str()) == 0; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::IsFortranKeyword
//
////////////////////////////////////////////////////////////////////////////////

bool LanguageSyntax::IsFortranKeyword (const std::wstring & word)
{
    return std::any_of (std::begin (s_kpszFortranKeywords), std::end (s_kpszFortranKeywords),
                        [&word] (const wchar_t * keyword) { return _wcsicmp (keyword, word.c_str()) == 0; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageSyntax::AddRun
//
//  An empty run is dropped, and a run that continues the one before it in
//  the same token joins it, so a string with a quote inside it is one run.
//
////////////////////////////////////////////////////////////////////////////////

void LanguageSyntax::AddRun (std::vector<SourceSyntax::Run> & ioRuns, size_t start, size_t end, SourceSyntax::Token token)
{
    if (end <= start)
    {
        return;
    }

    if (!ioRuns.empty() && ioRuns.back().token == token && (size_t) (ioRuns.back().start + ioRuns.back().length) == start)
    {
        ioRuns.back().length += (int) (end - start);
        return;
    }

    ioRuns.push_back ({ (int) start, (int) (end - start), token });
}
