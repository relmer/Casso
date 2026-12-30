#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingLine
//
//  A line of a compiler's listing. The compiler prints the numbers before it reads
//  the line: the offset is the count of code bytes in the procedure so far, or on
//  a declaration line the word where the next variable goes.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalListingLine
{
    int          number        = 0;
    int          segment       = 0;
    int          procedure     = 0;
    bool         isDeclaration = false;
    int          level         = 0;         // of nesting, on a code line
    int          offset        = 0;
    std::string  text;

    bool  operator== (const PascalListingLine & other) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListing
//
//  The listing of one compilation, a program or a unit. A line number occurs once:
//  the compiler prints a line that includes a file twice, and the copy with the
//  number of the line before it is dropped.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalListing
{
    std::string                                 identifier;     // of the program or unit, empty when the listing starts after it
    bool                                        isUnit = false;
    std::vector<PascalListingLine>              lines;
    std::map<std::pair<int, int>, std::string>  procedures;     // identifiers, by segment and number
    std::map<int, std::string>                  segments;       // identifiers, by number

    std::string  FindProcedure (int segment, int procedure) const;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingReader
//
//  Reads the text of a listing the Apple Pascal compiler writes. A row is the line
//  number in 6 columns, the segment in 4, the procedure in 5, a colon, D or the
//  nesting level, the offset in 6 columns, a space, and the text. A line that
//  is not a row, as a page heading is, is skipped.
//
////////////////////////////////////////////////////////////////////////////////

class PascalListingReader
{
public:
    static HRESULT  Read      (const std::string & text, PascalListing & outListing, std::string & outError);

    //  Whether a file is a listing, by its first rows.
    static bool     IsListing (std::string_view text);

private:
    static bool  TryReadRow   (std::string_view text, PascalListingLine & outLine);
    static bool  TryTakeInt   (std::string_view & ioText, int & outValue);
    static void  NoteHeadings (PascalListing & ioListing, bool & outHasEnd);
};
