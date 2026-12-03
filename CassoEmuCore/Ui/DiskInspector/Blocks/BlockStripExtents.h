#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockStripCells.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripExtent
//
//  A run of consecutive blocks on the file strip, in file order, with the
//  color of its first block.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockStripExtent
{
    uint32_t  first = 0;
    uint32_t  last  = 0;
    uint32_t  argb  = 0;

    uint32_t  GetCount () const { return last - first + 1; }
    bool      Contains (uint32_t block) const { return block >= first && block <= last; }

    bool operator== (const BlockStripExtent & other) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripMark
//
//  A tick on an extent for one of its blocks that differs or has a problem.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockStripMark
{
    int       extent = -1;
    uint32_t  block  = 0;
    uint32_t  argb   = 0;

    bool operator== (const BlockStripMark & other) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripExtents
//
//  The file strip as extents: a row's blocks cut into runs of consecutive
//  block numbers, drawn left to right in file order as rounded rects
//  joined by short lines. Each rect's width is in proportion to its
//  blocks, with a least width that fits its block numbers; one extent
//  fills the row. The caption before them is "<name>" over "N extents, M
//  blocks".
//  Pure.
//
////////////////////////////////////////////////////////////////////////////////

class BlockStripExtents
{
public:
    using Extents = vector<BlockStripExtent>;

    //  The extents of a row: a slot with no block, as a sparse block or the
    //  gap between forks, ends an extent.
    static Extents   Build       (const BlockStripCells::Row & row);
    static uint32_t  CountBlocks (const Extents & extents);

    //  The extent with a block, or -1.
    static int  FindExtent (const Extents & extents, uint32_t block);

    //  A tick for each slot of the row with a mark color, on the extent
    //  that has its block.
    static vector<BlockStripMark>  FindMarks (const BlockStripCells::Row & row, const Extents & extents);

    //  "SEED" over "1 extent, 3 blocks"; an extent's label, "Extent 2"; and its
    //  tip, "Extent 2: blocks 313-320 (8 blocks)" or "Extent 1: block 9
    //  (1 block)".
    static std::wstring  FormatCaption (const std::wstring & name, const Extents & extents);
    static std::wstring  FormatLabel   (size_t index);
    static std::wstring  FormatTip     (size_t index, const BlockStripExtent & extent);

    //  Each extent's rect across `area`, with `linkPx` between rects and
    //  none narrower than `minPx`. Rects that don't fit run past the area's
    //  right. HitTest returns the extent under a point, or -1.
    static vector<RECT>  Place   (const Extents & extents, const RECT & area, int minPx, int linkPx);
    static int           HitTest (const vector<RECT> & rects, POINT point);

    //  Where a block of an extent is across its rect: the middle of its
    //  share of the rect.
    static int  GetBlockX (const BlockStripExtent & extent, const RECT & rect, uint32_t block);

    //  The block of an extent whose share of its rect has `x`, clamped to
    //  the extent.
    static uint32_t  GetBlockAt (const BlockStripExtent & extent, const RECT & rect, int x);
};
