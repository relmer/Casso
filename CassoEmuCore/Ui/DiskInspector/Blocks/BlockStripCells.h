#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/FileBlockList.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripSlot
//
//  One place on the file strip: a block, a sparse block the file doesn't
//  have, the gap before a second fork, or an empty place where the other
//  image's row has a block. `block` is the image's, and `argb` the color
//  the strip draws it in.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockStripSlot
{
    static constexpr uint32_t  kNoBlock = BlockMap::kNoBlock;

    uint32_t  block    = kNoBlock;
    bool      isSparse = false;
    bool      isGap    = false;
    uint32_t  argb     = 0;

    bool operator== (const BlockStripSlot & other) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripCells
//
//  The slots of the file strip and where they are drawn. A file's row has
//  its key block, then each fork's index blocks and its data blocks by
//  their number in the fork, a gap between the forks. While comparing, A's
//  row and B's are aligned by each block's place in the file, so a file
//  longer in one image has slots past the other's end. When there are more
//  slots in view than cells fit, each cell covers several slots. Pure.
//
////////////////////////////////////////////////////////////////////////////////

class BlockStripCells
{
public:
    using Row = vector<BlockStripSlot>;

    //  The slots in view: from `first`, `perCell` slots a cell, `cells`
    //  cells each `cellPx` wide.
    struct View
    {
        size_t  first   = 0;
        size_t  perCell = 1;
        size_t  cells   = 0;
        int     cellPx  = 0;
    };

    //  A file's row, or with `b`, A's row and B's, aligned. Blocks are the
    //  volume's, moved to the image's by `firstA` and `firstB`.
    static vector<Row>  BuildFileRows (const FileBlockList & a, uint32_t firstA, const FileBlockList * b, uint32_t firstB);

    //  A row of the image's blocks in order, as a directory's or a system
    //  area's.
    static Row  BuildRun (const vector<uint32_t> & blocks);

    //  The run of blocks without a file or a structure around a block of a
    //  volume's map, in the volume's numbers.
    static vector<uint32_t>  FindLooseRun (const BlockMap & map, uint32_t block);

    //  The view of `slots` slots across `widthPx` from the fraction `start`
    //  for the fraction `span` of them, with no cell narrower than
    //  `minCellPx` or wider than `maxCellPx`.
    static View  Fit (size_t slots, int widthPx, int minCellPx, int maxCellPx, double start, double span);

    //  A cell's rect, `rows` rows down `area`, and the slot under a point,
    //  with its row, or -1.
    static RECT     GetCellRect (const View & view, const RECT & area, size_t rows, size_t row, size_t cell);
    static int64_t  HitTest     (const View & view, const RECT & area, size_t rows, POINT point, size_t & outRow);

    //  Rows built with the active image first, put in A over B order.
    static void  OrderAOverB (vector<Row> & ioRows, bool isActiveB);

    using FitsFn = std::function<bool (const std::wstring & text)>;

    //  A row's caption, as "BRAVO: 24 blocks, 313-320, 400-415": the blocks
    //  it has, then their runs in file order. With a fits function, the
    //  runs that don't fit are cut, and an ellipsis follows the last run
    //  that fits. A slot's tip is "Block 313, 3 of 24", or empty for a slot
    //  with no block.
    static std::wstring  FormatCaption (const std::wstring & name, const Row & row, const FitsFn & fits = nullptr);
    static std::wstring  FormatTip     (const Row & row, size_t slot);

private:
    static void  AddFork (const FileFork & fork, uint32_t first, size_t length, size_t indexes, Row & ioRow);
};
