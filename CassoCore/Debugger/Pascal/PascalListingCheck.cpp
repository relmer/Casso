#include "Pch.h"

#include "Debugger/Pascal/PascalListingCheck.h"

#include "Debugger/Pascal/PCodeCalleeTable.h"
#include "Debugger/Pascal/PascalCodeImage.h"
#include "Debugger/Pascal/PascalListingLines.h"
#include "Debugger/Pascal/PascalListingReader.h"
#include "Debugger/Pascal/PascalUseCheck.h"
#include "Debugger/Pascal/PascalTokenizer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingCheck::IsOlder
//
////////////////////////////////////////////////////////////////////////////////

bool PascalListingCheck::IsOlder (Word listingDate, Word codeDate)
{
    constexpr int  kMonthBits = 4;
    constexpr int  kDayBits   = 5;
    auto           getKey     = [] (Word date)
    {
        int  month = date & ((1 << kMonthBits) - 1);
        int  day   = (date >> kMonthBits) & ((1 << kDayBits) - 1);
        int  year  = date >> (kMonthBits + kDayBits);



        return std::make_tuple (year, month, day);
    };



    return listingDate != 0 && codeDate != 0 && getKey (listingDate) < getKey (codeDate);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingCheck::FindSegment
//
//  By number, and a unit's by its identifier, since the linker can change a
//  unit's number.
//
////////////////////////////////////////////////////////////////////////////////

const PascalCodeSegment * PascalListingCheck::FindSegment (const PascalListing & listing, int segment, std::span<const PascalCodeSegment * const> code)
{
    auto                       name       = listing.segments.find (segment);
    std::string                identifier = (name != listing.segments.end()) ? PascalTokenizer::GetSignificant (name->second) : std::string();
    const PascalCodeSegment  * found      = nullptr;



    for (const PascalCodeSegment * candidate : code)
    {
        bool  isSameName = candidate->name.empty() || identifier.empty() || PascalTokenizer::GetSignificant (candidate->name) == identifier;
        bool  isMatch    = isSameName && (candidate->number == segment || (listing.isUnit && !candidate->name.empty()));



        if (found == nullptr && isMatch)
        {
            found = candidate;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingCheck::IsSameProgram
//
////////////////////////////////////////////////////////////////////////////////

bool PascalListingCheck::IsSameProgram (const PascalListing & listing, std::span<const PascalCodeSegment * const> code)
{
    std::string  identifier = PascalTokenizer::GetSignificant (listing.identifier);



    return !identifier.empty() && std::ranges::any_of (code, [&identifier] (const PascalCodeSegment * segment)
    {
        return PascalTokenizer::GetSignificant (segment->name) == identifier;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingCheck::HasExitAtEnd
//
//  Whether the code of the procedure's last line starts where the procedure's
//  exit is. The listing has the length of a procedure only when another line of
//  it follows the END.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalListingCheck::HasExitAtEnd (const PascalListing & listing, int segment, int procedure, const PascalCodeSegment & code)
{
    const PascalCodeProcedure     * found   = code.FindProcedure (procedure);
    PCodeCalleeTable                callees;
    std::vector<PascalLineRange>    ranges;
    int                             last    = 0;
    int                             offset  = -1;



    callees.AddSegment (code);
    PascalListingLines::AddRanges (listing, segment, code, callees, ranges);

    for (const PascalLineRange & range : ranges)
    {
        if (range.first.procedure == procedure && range.isStart && range.line >= last)
        {
            last   = range.line;
            offset = range.first.offset;
        }
    }

    return offset == (int) (found->exit - found->enter);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingCheck::CheckProcedure
//
//  The word after the last declaration can be past the words the code has only in
//  another version. The code can have more: the compiler adds a word for the
//  limit of a FOR and the record of a WITH.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalListingCheck::CheckProcedure (const PascalListing & listing, int segment, int procedure, const PascalCodeSegment & code, std::string & outReason)
{
    const PascalCodeProcedure  * found    = code.FindProcedure (procedure);
    std::vector<PCodeLine>       lines;
    std::set<int>                offsets;
    int                          total    = 0;
    int                          words    = 0;
    int                          last     = 0;
    int                          exit     = 0;



    code.GetInstructions (procedure, lines);

    if (found == nullptr || lines.empty())
    {
        outReason = std::format ("procedure {} of segment {} is not p-code in the code file", procedure, code.number);
        return false;
    }

    total   = (int) (found->attributes + 2 - found->enter);
    words   = (found->parameterBytes + found->dataBytes) / 2;
    exit    = (int) (found->exit - found->enter);

    for (const PCodeLine & line : lines)
    {
        offsets.insert ((int) line.offset);
    }

    for (const PascalListingLine & line : listing.lines)
    {
        if (line.segment != segment || line.procedure != procedure)
        {
            continue;
        }

        if (line.isDeclaration && line.offset > words + 1)
        {
            outReason = std::format ("procedure {} of segment {} has {} words of data in the code file, and line {} is at word {}", procedure, code.number, words, line.number, line.offset);
            return false;
        }

        if (!line.isDeclaration && line.offset <= exit && !offsets.contains (line.offset))
        {
            outReason = std::format ("line {} is at offset {} of procedure {}, which is inside an instruction", line.number, line.offset, procedure);
            return false;
        }

        last = line.isDeclaration ? last : line.offset;
    }

    if (last != total && (last > exit || !HasExitAtEnd (listing, segment, procedure, code)))
    {
        outReason = std::format ("procedure {} of segment {} is {} bytes in the code file and {} in the listing", procedure, code.number, total, last);
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingCheck::CheckSegment
//
////////////////////////////////////////////////////////////////////////////////

bool PascalListingCheck::CheckSegment (const PascalListing & listing, int segment, const PascalCodeSegment & code, std::string & outReason)
{
    std::set<int>  procedures;



    for (const PascalListingLine & line : listing.lines)
    {
        if (!line.isDeclaration && line.segment == segment)
        {
            procedures.insert (line.procedure);
        }
    }

    return std::ranges::all_of (procedures, [&] (int procedure) { return CheckProcedure (listing, segment, procedure, code, outReason); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingCheck::CheckUses
//
////////////////////////////////////////////////////////////////////////////////

bool PascalListingCheck::CheckUses (const PascalListing & listing, const Segments & segments, std::string & outReason)
{
    PascalUseCheck  uses (listing, segments);



    return std::ranges::all_of (segments, [&] (const auto & segment) { return uses.Check (segment.first, *segment.second, outReason); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingCheck::TryMatch
//
//  A unit's listing has code lines in segment 1 for the END of the compilation,
//  which no code file has.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalListingCheck::TryMatch (
    const PascalListing                         & listing,
    std::span<const PascalCodeSegment * const>    code,
    Segments                                    & outSegments,
    std::string                                 & outReason)
{
    std::set<int>  segments;



    outSegments.clear();
    outReason.clear();

    for (const PascalListingLine & line : listing.lines)
    {
        if (!line.isDeclaration && (!listing.isUnit || listing.segments.contains (line.segment)))
        {
            segments.insert (line.segment);
        }
    }

    if (segments.empty())
    {
        outReason = "the listing has no code";
        return false;
    }

    for (int segment : segments)
    {
        const PascalCodeSegment  * found = FindSegment (listing, segment, code);



        if (found == nullptr)
        {
            outReason = std::format ("the code file has no segment {} of this program", segment);
            return false;
        }

        if (!CheckSegment (listing, segment, *found, outReason))
        {
            return false;
        }

        outSegments[segment] = found;
    }

    return CheckUses (listing, outSegments, outReason);
}
