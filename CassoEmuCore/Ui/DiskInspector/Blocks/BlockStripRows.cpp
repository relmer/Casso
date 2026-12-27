#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Ui/DiskInspector/Blocks/BlockCellColors.h"
#include "Ui/DiskInspector/Blocks/BlockContentsTree.h"
#include "Ui/DiskInspector/Blocks/BlockCounterpart.h"
#include "Ui/DiskInspector/Blocks/BlockStripRows.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripRows::Build
//
//  For a part of a file or a fork, the rows are its file's. For the card's
//  row or a volume's, the row is the run of the current block.
//
////////////////////////////////////////////////////////////////////////////////

vector<BlockStripCells::Row> BlockStripRows::Build (const Inputs & in, std::wstring & outName)
{
    const BlockContentsTree       & tree   = in.tree;
    const BlockInspectorModel     & active = in.active;
    int                             file   = in.item;
    int                             volume = active.FindVolume (in.block);
    vector<BlockStripCells::Row>    rows;
    FileBlockList                   a;
    FileBlockList                   b;
    int                             fileB  = -1;



    outName.clear();

    while (tree.IsItem (file) && (tree.GetItem (file).kind == BlockContentsItem::Kind::Part || tree.GetItem (file).kind == BlockContentsItem::Kind::Fork))
    {
        file = tree.GetItem (file).parent;
    }

    if (tree.IsItem (file) && tree.GetItem (file).kind == BlockContentsItem::Kind::File)
    {
        volume  = tree.GetItem (file).volume;
        outName = tree.GetItem (file).name;
        a       = active.GetFileBlockList (volume, tree.GetItem (file).entry);
        fileB   = in.other != nullptr && volume < in.other->GetVolumeCount() ? BlockCounterpart::FindFile (active.GetVolumeMap (volume), tree.GetItem (file).entry, in.other->GetVolumeMap (volume)) : -1;

        if (fileB >= 0)
        {
            b = in.other->GetFileBlockList (volume, fileB);
        }

        rows = BlockStripCells::BuildFileRows (a, active.GetVolumeFirst (volume), fileB >= 0 ? &b : nullptr, fileB >= 0 ? in.other->GetVolumeFirst (volume) : 0);
    }
    else if (tree.IsItem (in.item) && tree.GetItem (in.item).kind != BlockContentsItem::Kind::Volume && tree.GetItem (in.item).kind != BlockContentsItem::Kind::Card)
    {
        rows    = { BlockStripCells::BuildRun (tree.GetBlocks (in.item)) };
        outName = tree.GetItem (in.item).name;
    }
    else if (volume >= 0)
    {
        rows    = { BlockStripCells::BuildRun (BlockStripCells::FindLooseRun (active.GetVolumeMap (volume), in.block - active.GetVolumeFirst (volume))) };
        outName = active.HasNoFileSystem() ? active.GetMapLabel (in.block) : L"Free space";

        for (BlockStripSlot & slot : rows[0])
        {
            slot.block += active.GetVolumeFirst (volume);
        }
    }

    for (size_t row = 0; row < rows.size(); row++)
    {
        Color (rows[row], row == 0 ? active : *in.other, row == 0 ? in.kindsActive : in.kindsOther, (row == 0) != in.isActiveB, in);
    }

    BlockStripCells::OrderAOverB (rows, in.isActiveB);

    std::erase_if (rows, [] (const BlockStripCells::Row & row) { return row.empty(); });

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripRows::Color
//
//  By the kind of each block's difference while the Differences overlay is
//  on, and by its role otherwise. A block of A with a finding is marked in
//  the cross-linked color, and a block that differs in its kind's color.
//
////////////////////////////////////////////////////////////////////////////////

void BlockStripRows::Color (BlockStripCells::Row & ioRow, const BlockInspectorModel & image, const vector<int8_t> & kinds, bool isA, const Inputs & in)
{
    SectorRole  role = SectorRole::Free;
    int8_t      kind = BlockCellColors::kNoKind;



    for (BlockStripSlot & slot : ioRow)
    {
        if (slot.block == BlockStripSlot::kNoBlock || slot.block >= image.GetBlockCount())
        {
            continue;
        }

        role      = image.GetRole (slot.block);
        kind      = slot.block < kinds.size() ? kinds[slot.block] : BlockCellColors::kNoKind;
        slot.argb = in.isCompareColored ? BlockCellColors::GetCompareColor (in.palette, role, kind) : in.palette.GetRoleColor (static_cast<MapRole> (role));

        if (isA && in.problemsA != nullptr && in.problemsA->contains (slot.block))
        {
            slot.markArgb = in.palette.GetRoleColor (MapRole::CrossLinked);
        }
        else if (in.isCompareColored && kind != BlockCellColors::kNoKind)
        {
            slot.markArgb = BlockCellColors::GetKindColor (in.palette, static_cast<VolumeDifferenceKind> (kind));
        }
    }
}
