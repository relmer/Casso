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
    uint32_t  markArgb = 0;   // the tick's color for a block that differs or has a problem, or 0

    bool operator== (const BlockStripSlot & other) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripCells
//
//  The slots of the file strip, which BlockStripExtents cuts into extents.
//  A file's row has its key block, then each fork's index blocks and its
//  data blocks by their number in the fork, a gap between the forks. While
//  comparing, A's row and B's are aligned by each block's place in the
//  file, so a file longer in one image has slots past the other's end.
//  Pure.
//
////////////////////////////////////////////////////////////////////////////////

class BlockStripCells
{
public:
    using Row = vector<BlockStripSlot>;

    //  A file's row, or with `b`, A's row and B's, aligned. Blocks are the
    //  volume's, moved to the image's by `firstA` and `firstB`.
    static vector<Row>  BuildFileRows (const FileBlockList & a, uint32_t firstA, const FileBlockList * b, uint32_t firstB);

    //  A row of the image's blocks in order, as a directory's or a system
    //  area's.
    static Row  BuildRun (const vector<uint32_t> & blocks);

    //  The run of blocks without a file or a structure around a block of a
    //  volume's map, in the volume's numbers. With no file system, the run
    //  is of blocks with the same role.
    static vector<uint32_t>  FindLooseRun (const BlockMap & map, uint32_t block);

    //  Rows built with the active image first, put in A over B order.
    static void  OrderAOverB (vector<Row> & ioRows, bool isActiveB);

private:
    static void  AddFork (const FileFork & fork, uint32_t first, size_t length, size_t indexes, Row & ioRow);
};
