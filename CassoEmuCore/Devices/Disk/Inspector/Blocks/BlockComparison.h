#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockFieldList.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifference
//
//  A block whose bytes differ between the two images of a comparison: how
//  many bytes differ and the offset of the first, the side it is only in
//  when it is past the other image's end (0 for A, 1 for B, or -1), and
//  whether every byte that differs is in a catalog entry's date or time.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockDifference
{
    uint32_t  block      = 0;
    uint32_t  byteCount  = 0;
    uint32_t  firstByte  = 0;
    int       onlyIn     = -1;
    bool      isDateOnly = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockComparison
//
//  One block of each image compared byte by byte, and the text of a
//  difference. Pure.
//
////////////////////////////////////////////////////////////////////////////////

class BlockComparison
{
public:
    //  True when the bytes differ, with the difference in `outDifference`.
    //  `fields` are the block's fields in this image, for the dates.
    static bool  TryCompare (uint32_t block, BlockBytes mine, BlockBytes theirs, const vector<BlockField> & fields, BlockDifference & outDifference);

    //  "14 bytes differ, first at +$040", or "1 byte differs, at +$1FF".
    static std::wstring  FormatDetails (const BlockDifference & difference);

    //  "3 differences", or "1 difference".
    static std::wstring  FormatCount (size_t count);

private:
    static bool  IsInDate (uint32_t offset, const vector<BlockField> & fields);
};
