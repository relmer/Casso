#include "Pch.h"

#include "Core/NumberFormat.h"
#include "Devices/Disk/Inspector/Blocks/BlockComparison.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockComparison::TryCompare
//
//  A byte past the end of either run is compared as zero. The block is
//  date-only when at least one byte differs and every byte that differs is
//  in a date field.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockComparison::TryCompare (uint32_t block, BlockBytes mine, BlockBytes theirs, const vector<BlockField> & fields, BlockDifference & outDifference)
{
    size_t           count      = std::max (mine.size(), theirs.size());
    size_t           i          = 0;
    Byte             a          = 0;
    Byte             b          = 0;
    bool             isDateOnly = true;
    BlockDifference  difference;



    difference.block = block;

    for (i = 0; i < count; i++)
    {
        a = i < mine.size()   ? mine[i]   : (Byte) 0;
        b = i < theirs.size() ? theirs[i] : (Byte) 0;

        if (a == b)
        {
            continue;
        }

        if (difference.byteCount == 0)
        {
            difference.firstByte = (uint32_t) i;
        }

        difference.byteCount++;
        isDateOnly = isDateOnly && IsInDate ((uint32_t) i, fields);
    }

    if (difference.byteCount == 0)
    {
        return false;
    }

    difference.isDateOnly = isDateOnly;
    outDifference         = difference;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockComparison::IsInDate
//
////////////////////////////////////////////////////////////////////////////////

bool BlockComparison::IsInDate (uint32_t offset, const vector<BlockField> & fields)
{
    return std::any_of (fields.begin(), fields.end(), [offset] (const BlockField & field) { return field.isDate && field.Contains (offset); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockComparison::FormatDetails
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockComparison::FormatDetails (const BlockDifference & difference)
{
    if (difference.byteCount == 1)
    {
        return std::format (L"1 byte differs, at +${:03X}", difference.firstByte);
    }

    return std::format (L"{} bytes differ, first at +${:03X}", NumberFormat::FormatInteger ((int64_t) difference.byteCount), difference.firstByte);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockComparison::FormatCount
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockComparison::FormatCount (size_t count)
{
    return (count == 1) ? std::wstring (L"1 difference") : std::format (L"{} differences", NumberFormat::FormatInteger ((int64_t) count));
}
