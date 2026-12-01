#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockCellColors.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCellColors::GetCompareColor
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BlockCellColors::GetCompareColor (const DiskInspectorPalette & palette, SectorRole role, int8_t kind)
{
    if (kind != kNoKind)
    {
        return GetKindColor (palette, (VolumeDifferenceKind) kind);
    }

    if (role == SectorRole::Free)
    {
        return DxuiColor::Mix (palette.background, palette.text, kFreeShare);
    }

    return DxuiColor::Mix (palette.background, palette.text, kGrayShare);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCellColors::GetKindColor
//
//  A block that differs in both images, whether changed, in the volume's
//  structures or free, has the difference color the disk inspector draws.
//  A block in only one image has that image's color.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BlockCellColors::GetKindColor (const DiskInspectorPalette & palette, VolumeDifferenceKind kind)
{
    switch (kind)
    {
        case VolumeDifferenceKind::OnlyInA:   return kOnlyInAArgb;
        case VolumeDifferenceKind::OnlyInB:   return kOnlyInBArgb;
        case VolumeDifferenceKind::FreeSpace: break;
        case VolumeDifferenceKind::Volume:    break;
        case VolumeDifferenceKind::Changed:   break;
    }

    return palette.colors.difference;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCellColors::GetMarkPx
//
////////////////////////////////////////////////////////////////////////////////

int BlockCellColors::GetMarkPx (int cellPx, const DxuiDpiScaler & scaler)
{
    return std::max (cellPx, (int) std::ceil (scaler.ToPxf (kMinMarkDip)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCellColors::BuildKinds
//
////////////////////////////////////////////////////////////////////////////////

vector<int8_t> BlockCellColors::BuildKinds (const vector<VolumeDifferences> & volumes, bool isB, uint32_t blockCount)
{
    vector<int8_t>  kinds (blockCount, kNoKind);



    for (const VolumeDifferences & volume : volumes)
    {
        for (const DifferenceRow & row : volume.rows)
        {
            MarkRow (row, isB ? volume.firstB : volume.firstA, isB, kinds);
        }
    }

    return kinds;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCellColors::MarkRow
//
//  A row's blocks, then its children's. A row without a path, as the
//  bitmap's, free space's or a volume compared by position, is for the
//  same blocks in both volumes, so either image's blocks are marked on
//  both maps. A block marked already is left with the first kind marked.
//
////////////////////////////////////////////////////////////////////////////////

void BlockCellColors::MarkRow (const DifferenceRow & row, uint32_t first, bool isB, vector<int8_t> & ioKinds)
{
    bool  isBoth = row.path.empty();



    for (const vector<uint32_t> * blocks : { &row.blocksA, &row.blocksB })
    {
        if (!isBoth && blocks != (isB ? &row.blocksB : &row.blocksA))
        {
            continue;
        }

        for (uint32_t block : *blocks)
        {
            if (block != BlockMap::kNoBlock && first + block < ioKinds.size() && ioKinds[first + block] == kNoKind)
            {
                ioKinds[first + block] = (int8_t) row.kind;
            }
        }
    }

    for (const DifferenceRow & child : row.children)
    {
        MarkRow (child, first, isB, ioKinds);
    }
}
