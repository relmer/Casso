#pragma once

#include "Pch.h"

class  PCodeCalleeTable;
struct PascalCodeSegment;
struct PascalListing;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingCheck
//
//  Whether a listing is of the code it is to be used for. A listing has no
//  checksum, so this compares the length and the data size of every procedure,
//  the place of every line with where the instructions are, and what each line
//  uses with what its p-code does.
//
////////////////////////////////////////////////////////////////////////////////

class PascalListingCheck
{
public:
    //  A segment of the code for each segment of the listing that has code
    //  lines, by its number in the listing.
    using Segments = std::map<int, const PascalCodeSegment *>;

    //  False, with the first difference as the reason, when the listing is of
    //  another version or of another program.
    static bool  TryMatch (const PascalListing                         & listing,
                           std::span<const PascalCodeSegment * const>    code,
                           Segments                                    & outSegments,
                           std::string                                 & outReason);

    //  Whether the code has the program or unit the listing is of, by the
    //  segment's identifier, so a listing that doesn't match is of another
    //  version of it.
    static bool  IsSameProgram (const PascalListing & listing, std::span<const PascalCodeSegment * const> code);

    //  Whether a listing's date in the directory is before its code file's.
    //  A date is Pascal's: the month, the day, and the year in the low 4, next
    //  5 and top 7 bits. 0 is no date.
    static bool  IsOlder  (Word listingDate, Word codeDate);

private:
    static const PascalCodeSegment *  FindSegment    (const PascalListing & listing, int segment, std::span<const PascalCodeSegment * const> code);
    static bool                       CheckSegment   (const PascalListing & listing, int segment, const PascalCodeSegment & code, std::string & outReason);
    static bool                       CheckProcedure (const PascalListing & listing, int segment, int procedure, const PascalCodeSegment & code, std::string & outReason);
    static bool                       CheckUses      (const PascalListing & listing, const Segments & segments, std::string & outReason);
    static bool                       HasExitAtEnd   (const PascalListing & listing, int segment, int procedure, const PascalCodeSegment & code);
};
