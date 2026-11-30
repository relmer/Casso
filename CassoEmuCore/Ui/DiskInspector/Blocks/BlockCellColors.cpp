#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockCellColors.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCellColors::GetCompareColor
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BlockCellColors::GetCompareColor (const DiskInspectorPalette & palette, SectorRole role, bool isDifferent)
{
    if (isDifferent)
    {
        return palette.colors.difference;
    }

    if (role == SectorRole::Free)
    {
        return palette.background;
    }

    return DxuiColor::Mix (palette.background, palette.text, kGrayShare);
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
