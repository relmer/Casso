#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareRow
//
//  A row of block mode's hex view while comparing: `count` bytes of the
//  block from `first`, from image A or image B. A row whose bytes match is
//  drawn once, as A's; a row that differs is drawn twice, A's then B's,
//  and each of the two is a pair's row.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockCompareRow
{
    uint32_t  first  = 0;
    uint32_t  count  = 0;
    bool      isB    = false;
    bool      isPair = false;

    bool operator== (const BlockCompareRow & other) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareRows
//
//  The hex view's rows while comparing, and where a byte of the view is in
//  the block and in which image, and back. The view's bytes run row after
//  row, each row `bytesPerRow` wide. Pure.
//
////////////////////////////////////////////////////////////////////////////////

class BlockCompareRows
{
public:
    //  The rows for a block of `isMatch.size()` bytes, where each entry
    //  is whether the byte matches the other image's.
    void  Build (const vector<bool> & isMatch, uint32_t bytesPerRow);

    size_t                    GetRowCount    () const           { return m_rows.size(); }
    const BlockCompareRow  &  GetRow         (size_t row) const { return m_rows[row]; }
    uint32_t                  GetBytesPerRow () const           { return m_bytesPerRow; }

    //  The block's offset and image of a byte of the view. False past the
    //  rows or in a row's padding.
    bool  ToBlock (uint64_t viewOffset, bool & outIsB, uint32_t & outOffset) const;

    //  The byte of the view with a byte of the block; B's byte in a row that
    //  matches is A's.
    uint64_t  ToView (uint32_t blockOffset, bool isB) const;

    //  The offset column's text for a row: the block offset in hex, after
    //  "A" or "B" for a pair's row.
    std::wstring  GetRowLabel (size_t row) const;

private:
    vector<BlockCompareRow>  m_rows;
    uint32_t                 m_bytesPerRow = 1;
};
