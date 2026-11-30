#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/FileMap/FileMap.h"
#include "Ui/DiskInspector/DiskInspectorPalette.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCellColors
//
//  The colors of block mode's map and its thumbnails while comparing: a
//  block that differs has the difference color, every other block in use
//  is gray, and a free block is the background. A cell that differs is
//  never drawn smaller than GetMarkPx. Pure.
//
////////////////////////////////////////////////////////////////////////////////

class BlockCellColors
{
public:
    static constexpr float  kMinMarkDip = 4.0f;     // the smallest a cell that differs is drawn, so it can be seen and clicked
    static constexpr float  kGrayShare  = 0.35f;    // a block in use, the text color's share over the background

    static uint32_t  GetCompareColor (const DiskInspectorPalette & palette, SectorRole role, bool isDifferent);
    static int       GetMarkPx       (int cellPx, const DxuiDpiScaler & scaler);
};
