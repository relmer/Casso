#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/VolumeComparison.h"
#include "Devices/Disk/Inspector/FileMap/FileMap.h"
#include "Ui/DiskInspector/DiskInspectorPalette.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCellColors
//
//  The colors of block mode's map and its thumbnails while comparing: a
//  block a difference covers has its kind's color, every other block in use
//  is gray, and a free block is a fainter gray. A cell that differs is
//  never drawn smaller than GetMarkPx. Pure.
//
////////////////////////////////////////////////////////////////////////////////

class BlockCellColors
{
public:
    static constexpr float     kMinMarkDip    = 4.0f;          // the smallest a cell that differs is drawn, so it can be seen and clicked
    static constexpr float     kGrayShare     = 0.35f;         // a block in use, the text color's share over the background
    static constexpr float     kFreeShare     = 0.12f;         // a free block, fainter, so the volume's extent can be seen
    static constexpr int8_t    kNoKind        = -1;
    static constexpr uint32_t  kOnlyInAArgb   = 0xFFE08A30;
    static constexpr uint32_t  kOnlyInBArgb   = 0xFF3A9AE0;
    static constexpr uint32_t  kVolumeArgb    = 0xFFD0B030;
    static constexpr uint32_t  kFreeSpaceArgb = 0xFF9070E0;

    //  A block's color for its role and the kind of the difference that
    //  covers it, kNoKind for none.
    static uint32_t  GetCompareColor (const DiskInspectorPalette & palette, SectorRole role, int8_t kind);
    static uint32_t  GetKindColor    (const DiskInspectorPalette & palette, VolumeDifferenceKind kind);
    static int       GetMarkPx       (int cellPx, const DxuiDpiScaler & scaler);

    //  For each of an image's `blockCount` blocks, the kind of the first row
    //  that covers it in that image, or kNoKind.
    static vector<int8_t>  BuildKinds (const vector<VolumeDifferences> & volumes, bool isB, uint32_t blockCount);

private:
    static void  MarkRow (const DifferenceRow & row, uint32_t first, bool isB, vector<int8_t> & ioKinds);
};
