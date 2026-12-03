#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockStripCells.h"
#include "Ui/DiskInspector/DiskInspectorPalette.h"

class BlockContentsTree;
class BlockInspectorModel;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripRows
//
//  The file strip's rows for the current Contents row: a file's blocks
//  in file order, with the other image's file of the same path under them
//  while comparing; a directory's or a system area's blocks in order; or
//  for the card's or a volume's row, the run of free or unowned
//  blocks the current block is in. Each slot has its block's color, as the
//  map colors it, and a mark color for a block of A with a finding or, with
//  the Differences overlay on, a block that differs.
//
////////////////////////////////////////////////////////////////////////////////

class BlockStripRows
{
public:
    struct Inputs
    {
        const BlockContentsTree             & tree;
        int                                   item;
        const BlockInspectorModel           & active;   // the image Contents is built from
        const BlockInspectorModel           * other;   // the other image while comparing, or null
        uint32_t                              block;
        const vector<int8_t>                & kindsActive;
        const vector<int8_t>                & kindsOther;
        const DiskInspectorPalette          & palette;
        bool                                  isCompareColored;
        bool                                  isActiveB;
        const std::unordered_set<uint32_t>  * problemsA        = nullptr;   // image A's blocks that the file system check has findings for
    };

    //  outName is what the rows are of: the file's or the row's name, or
    //  "Free space" for a run no item covers.
    static vector<BlockStripCells::Row>  Build (const Inputs & in, std::wstring & outName);

private:
    static void  Color (BlockStripCells::Row & ioRow, const BlockInspectorModel & image, const vector<int8_t> & kinds, bool isA, const Inputs & in);
};
