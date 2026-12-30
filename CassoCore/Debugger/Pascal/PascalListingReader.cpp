#include "Pch.h"

#include "Debugger/Pascal/PascalListingReader.h"

#include "Debugger/Pascal/PascalTokenizer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListing::FindProcedure
//
//  The identifier, or an empty string.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalListing::FindProcedure (int segment, int procedure) const
{
    auto  found = procedures.find ({ segment, procedure });



    return (found != procedures.end()) ? found->second : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingReader::TryTakeInt
//
//  Takes spaces and a decimal number off the front of the text.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalListingReader::TryTakeInt (std::string_view & ioText, int & outValue)
{
    size_t                  start  = (std::min) (ioText.find_first_not_of (' '), ioText.size());
    std::from_chars_result  result;



    ioText.remove_prefix (start);
    result = std::from_chars (ioText.data(), ioText.data() + ioText.size(), outValue);

    if (result.ec != std::errc() || outValue < 0)
    {
        return false;
    }

    ioText.remove_prefix ((size_t) (result.ptr - ioText.data()));

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingReader::IsListing
//
//  A row has more punctuation than a line of any other file the debugger loads.
//  A page heading can come before the first.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalListingReader::IsListing (std::string_view text)
{
    constexpr int      kLines = 8;
    constexpr int      kRows  = 2;
    PascalListingLine  line;
    int                rows   = 0;



    for (int i = 0; i < kLines && !text.empty(); i++)
    {
        size_t            end = std::min (text.find_first_of ("\r\n"), text.size());
        std::string_view  row = text.substr (0, end);



        text.remove_prefix (std::min (text.find_first_not_of ("\r\n", end), text.size()));
        rows += TryReadRow (row, line) ? 1 : 0;
    }

    return rows >= kRows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingReader::TryReadRow
//
////////////////////////////////////////////////////////////////////////////////

bool PascalListingReader::TryReadRow (std::string_view text, PascalListingLine & outLine)
{
    if (!TryTakeInt (text, outLine.number)  || !text.starts_with (' ') ||
        !TryTakeInt (text, outLine.segment) || !text.starts_with (' ') ||
        !TryTakeInt (text, outLine.procedure) || !text.starts_with (':'))
    {
        return false;
    }

    text.remove_prefix (1);
    outLine.isDeclaration = text.starts_with ('D');

    if (outLine.isDeclaration)
    {
        text.remove_prefix (1);
    }
    else if (!TryTakeInt (text, outLine.level))
    {
        return false;
    }

    if (!text.starts_with (' ') || !TryTakeInt (text, outLine.offset) || (!text.empty() && text[0] != ' '))
    {
        return false;
    }

    outLine.text = text.empty() ? std::string_view() : text.substr (1);

    return outLine.number > 0 && outLine.procedure > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingReader::NoteHeadings
//
//  The identifiers after PROGRAM, UNIT, PROCEDURE and FUNCTION. A heading has the
//  numbers of the procedure it declares. A procedure of an interface section is
//  declared again without its parameters in the implementation.
//
////////////////////////////////////////////////////////////////////////////////

void PascalListingReader::NoteHeadings (PascalListing & ioListing, bool & outHasEnd)
{
    PascalTokenizer           tokenizer;
    std::vector<PascalToken>  tokens;
    PascalToken               previous;
    bool                      isSegment = false;



    outHasEnd = false;

    for (const PascalListingLine & line : ioListing.lines)
    {
        tokenizer.Tokenize (line.text, tokens);

        for (size_t i = 0; i < tokens.size(); i++)
        {
            const PascalToken  & token     = tokens[i];
            bool                 isProgram = previous.Is ("PROGRAM") || previous.Is ("UNIT");
            bool                 isRoutine = previous.Is ("PROCEDURE") || previous.Is ("FUNCTION");



            if (line.isDeclaration && token.kind == PascalToken::Kind::Identifier && isProgram && ioListing.identifier.empty())
            {
                ioListing.identifier             = token.text;
                ioListing.isUnit                 = previous.Is ("UNIT");
                ioListing.segments[line.segment] = token.text;
            }

            if (line.isDeclaration && token.kind == PascalToken::Kind::Identifier && isRoutine)
            {
                ioListing.procedures[{ line.segment, line.procedure }] = token.text;

                if (isSegment)
                {
                    ioListing.segments[line.segment] = token.text;
                }
            }

            //  A unit has its number from its interface on.
            if (line.isDeclaration && ioListing.isUnit && token.Is ("INTERFACE"))
            {
                ioListing.segments = { { line.segment, ioListing.identifier } };
            }

            isSegment = previous.Is ("SEGMENT") || (isSegment && !token.Is (";"));
            outHasEnd = token.Is (".") && previous.Is ("END");
            previous  = token;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingReader::Read
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PascalListingReader::Read (const std::string & text, PascalListing & outListing, std::string & outError)
{
    HRESULT  hr       = S_OK;
    size_t   at       = 0;
    bool     hasLines = false;
    bool     hasEnd   = false;



    outListing = PascalListing();
    outError.clear();

    while (at < text.size())
    {
        size_t             end = (std::min) (text.find_first_of ("\r\n", at), text.size());
        PascalListingLine  line;
        bool               isRow = TryReadRow (std::string_view (text).substr (at, end - at), line);



        if (isRow && !outListing.lines.empty() && outListing.lines.back().number == line.number)
        {
            outListing.lines.pop_back();
        }

        if (isRow)
        {
            outListing.lines.push_back (std::move (line));
        }

        at = end + 1;
    }

    hasLines = !outListing.lines.empty();

    if (!hasLines)
    {
        outError = "This file is not an Apple Pascal compiler listing.";
    }

    CBREx (hasLines, HRESULT_FROM_WIN32 (ERROR_BAD_FORMAT));

    NoteHeadings (outListing, hasEnd);

    if (!hasEnd)
    {
        outError = "The listing stops before the end of the program.";
    }

    CBREx (hasEnd, HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF));



Error:
    return hr;
}
