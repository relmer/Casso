#include "Pch.h"

#include "Debugger/Basic/BusinessBasicTokenizer.h"
#include "Debugger/Basic/BusinessBasicRelease.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicTokenizer::Tokenize
//
//  The lines are stored in the order of their numbers, whatever their order
//  in the listing. Nothing is returned for a listing with a line that
//  Business BASIC would not store as typed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BusinessBasicTokenizer::Tokenize (
    const std::string           & listing,
    const BusinessBasicRelease  & release,
    std::vector<Byte>           & program,
    ApplesoftListingError       & error)
{
    HRESULT            hr        = S_OK;
    std::vector<Line>  lines;
    size_t             at        = 0;
    size_t             index     = 0;
    bool               isParsed  = true;
    bool               hasLines  = false;
    bool               isUnique  = true;



    program.clear();
    error = {};

    while (isParsed && at < listing.size())
    {
        size_t            end  = std::min (listing.find ('\n', at), listing.size());
        std::string_view  text = std::string_view (listing).substr (at, end - at);
        Line              line;



        index++;
        at = end + 1;

        if (text.find_first_not_of (" \t\r") == std::string_view::npos)
        {
            continue;
        }

        isParsed = TryParseLine (text, index, release, line, error);

        if (isParsed)
        {
            lines.push_back (std::move (line));
        }
    }

    CBR (isParsed);

    hasLines = !lines.empty();

    if (!hasLines)
    {
        error.reason = "the listing has no numbered lines";
    }

    CBR (hasLines);

    std::ranges::stable_sort (lines, {}, &Line::number);

    for (size_t i = 1; isUnique && i < lines.size(); i++)
    {
        if (lines[i].number == lines[i - 1].number)
        {
            error.reason        = "shares its number with another line";
            error.lineNumber    = lines[i].number;
            error.hasLineNumber = true;
            isUnique            = false;
        }
    }

    CBR (isUnique);

    for (const Line & line : lines)
    {
        program.push_back ((Byte) (kHeaderBytes + line.body.size() + 1));
        program.push_back ((Byte) (line.number & 0xFF));
        program.push_back ((Byte) (line.number >> 8));
        program.insert (program.end(), line.body.begin(), line.body.end());
        program.push_back (0);
    }

    program.insert (program.end(), kHeaderBytes, 0);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicTokenizer::TryParseLine
//
//  A line of a listing: spaces, the number, spaces and the statements.
//
////////////////////////////////////////////////////////////////////////////////

bool BusinessBasicTokenizer::TryParseLine (
    std::string_view              text,
    size_t                        index,
    const BusinessBasicRelease  & release,
    Line                        & line,
    ApplesoftListingError       & error)
{
    size_t    at     = text.find_first_not_of (" \t");
    size_t    digits = 0;
    uint64_t  number = 0;



    while (!text.empty() && (text.back() == '\r' || text.back() == ' ' || text.back() == '\t'))
    {
        text.remove_suffix (1);
    }

    error.sourceLine      = std::string (text);
    error.sourceLineIndex = index;

    while (at < text.size() && std::isdigit ((unsigned char) text[at]) && number <= kMaxLineNumber)
    {
        number = number * 10 + (uint64_t) (text[at] - '0');
        digits++;
        at++;
    }

    if (digits == 0)
    {
        error.reason = "has no line number, so there is no program line to make of it";
        return false;
    }

    error.lineNumber    = (uint32_t) number;
    error.hasLineNumber = true;

    if (number > kMaxLineNumber)
    {
        error.reason = "is numbered above the highest Business BASIC accepts, which is 63999";
        return false;
    }

    at          = std::min (text.find_first_not_of (" \t", at), text.size());
    line.number = (uint32_t) number;
    line.body   = TokenizeLine (text.substr (at), release);

    if (line.body.empty())
    {
        error.reason = "has a line number and no statement, which Business BASIC reads as deleting that line";
        return false;
    }

    if (kHeaderBytes + line.body.size() + 1 > kMaxLineBytes)
    {
        error.reason = "is too long for a Business BASIC line once tokenized";
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicTokenizer::TokenizeLine
//
//  CRUNCH for a program line. `?` is PRINT, and `!` is REM in the releases
//  that have it. The text after REM is stored to the line's end, and the
//  text of a string through its closing quote. After DATA, IMAGE and CAT
//  nothing is a token and spaces are stored, to the next colon outside a
//  string. A character that starts
//  no word is stored with its case as typed.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> BusinessBasicTokenizer::TokenizeLine (std::string_view text, const BusinessBasicRelease & release)
{
    std::vector<Byte>  body;
    size_t             at       = 0;
    bool               isText   = false;



    while (at < text.size())
    {
        Byte    ch       = (Byte) (text[at] & kLowBits);
        Byte    token    = 0;
        bool    isEscape = false;
        size_t  end      = 0;



        if (ch == ':')
        {
            isText = false;
        }

        if (!isText && ch < kFirstShown)
        {
            at++;
        }
        else if (!isText && ch == '!' && release.HasShortRem())
        {
            body.push_back (kRem);
            at = CopyThrough (text, at + 1, '\0', body);
        }
        else if (!isText && ch == '?')
        {
            body.push_back (kPrint);
            at++;
        }
        else if (isText || ch < '?' || !TryMatchAnyWord (text, at, release, token, isEscape, end))
        {
            body.push_back (ch);
            at = (ch == '"') ? CopyThrough (text, at + 1, '"', body) : at + 1;
        }
        else
        {
            if (isEscape)
            {
                body.push_back (kEscape);
            }

            body.push_back (token);

            at     = (!isEscape && token == kRem) ? CopyThrough (text, end, '\0', body) : end;
            isText = !isEscape && token >= kData && token <= kCat;
        }
    }

    return body;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicTokenizer::TryMatchAnyWord
//
//  The first word of the statement list, then of the list after $FF, that
//  is at `at` between separators. The character after the word is not
//  checked for a word that ends in a separator, as TAB( and TIME$ do, for
//  EXFN. and EXFN%., for FN, and for DATA in release 1.0.
//
////////////////////////////////////////////////////////////////////////////////

bool BusinessBasicTokenizer::TryMatchAnyWord (
    std::string_view              text,
    size_t                        at,
    const BusinessBasicRelease  & release,
    Byte                        & token,
    bool                        & isEscape,
    size_t                      & end)
{
    static constexpr int  kLists  = 2;
    Byte                  before  = (at > 0) ? (Byte) text[at - 1] : (Byte) 0;
    bool                  isFound = false;



    if (!IsSeparator (before, release))
    {
        return false;
    }

    for (int list = 0; !isFound && list < kLists; list++)
    {
        for (int candidate = kFirstToken; !isFound && candidate < kEscape; candidate++)
        {
            const char  * word     = release.GetKeyword ((Byte) candidate, list != 0);
            size_t        wordEnd  = 0;
            Byte          after    = 0;
            bool          isJoined = candidate == kExfn || candidate == kExfnInt || (list != 0 && candidate == kFn) || (list == 0 && candidate == kData && release.IsDataJoined());



            if (word == nullptr || !TryMatchWord (text, at, word, wordEnd))
            {
                continue;
            }

            after = (wordEnd < text.size()) ? (Byte) (text[wordEnd] & kLowBits) : (Byte) 0;

            if (IsSeparator (after, release) || IsSeparator ((Byte) std::string_view (word).back(), release) || isJoined)
            {
                token    = (Byte) candidate;
                isEscape = list != 0;
                end      = wordEnd;
                isFound  = true;
            }
        }
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicTokenizer::TryMatchWord
//
//  Spaces inside the typed word are skipped, and a lowercase letter matches
//  its capital.
//
////////////////////////////////////////////////////////////////////////////////

bool BusinessBasicTokenizer::TryMatchWord (std::string_view text, size_t at, std::string_view word, size_t & end)
{
    bool  isMatch = true;



    for (size_t i = 0; isMatch && i < word.size(); i++)
    {
        while (at < text.size() && (Byte) (text[at] & kLowBits) < kFirstShown)
        {
            at++;
        }

        isMatch = at < text.size() && (char) std::toupper (text[at] & kLowBits) == word[i];
        at++;
    }

    end = at;
    return isMatch;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicTokenizer::IsSeparator
//
//  CKSEP: anything but a letter, a digit and, after release 1.0, a period.
//
////////////////////////////////////////////////////////////////////////////////

bool BusinessBasicTokenizer::IsSeparator (Byte ch, const BusinessBasicRelease & release)
{
    return !(ch < kFirstToken && (std::isalnum (ch) || (ch == '.' && !release.IsPeriodSeparator())));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicTokenizer::CopyThrough
//
//  Stores the text from `at` through `last` or to the line's end, and
//  returns where the text after it starts.
//
////////////////////////////////////////////////////////////////////////////////

size_t BusinessBasicTokenizer::CopyThrough (std::string_view text, size_t at, char last, std::vector<Byte> & body)
{
    bool  isDone = false;



    while (!isDone && at < text.size())
    {
        body.push_back ((Byte) text[at]);

        isDone = text[at] == last;
        at++;
    }

    return at;
}
