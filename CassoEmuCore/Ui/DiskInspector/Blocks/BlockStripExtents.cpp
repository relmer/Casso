#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockStripExtents.h"
#include "Core/NumberFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripExtents::Build
//
////////////////////////////////////////////////////////////////////////////////

BlockStripExtents::Extents BlockStripExtents::Build (const BlockStripCells::Row & row)
{
    Extents  extents;
    bool     isOpen = false;



    for (const BlockStripSlot & slot : row)
    {
        if (slot.block == BlockStripSlot::kNoBlock)
        {
            isOpen = false;
            continue;
        }

        if (isOpen && slot.block == extents.back().last + 1)
        {
            extents.back().last = slot.block;
            continue;
        }

        extents.push_back ({ slot.block, slot.block, slot.argb });
        isOpen = true;
    }

    return extents;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripExtents::CountBlocks
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BlockStripExtents::CountBlocks (const Extents & extents)
{
    uint32_t  count = 0;



    for (const BlockStripExtent & extent : extents)
    {
        count += extent.GetCount();
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripExtents::FindExtent
//
////////////////////////////////////////////////////////////////////////////////

int BlockStripExtents::FindExtent (const Extents & extents, uint32_t block)
{
    for (size_t i = 0; i < extents.size(); i++)
    {
        if (extents[i].Contains (block))
        {
            return (int) i;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripExtents::FindMarks
//
//  The slots and the extents are both in file order, so the extent for each
//  slot is found by stepping forward from the last one's.
//
////////////////////////////////////////////////////////////////////////////////

vector<BlockStripMark> BlockStripExtents::FindMarks (const BlockStripCells::Row & row, const Extents & extents)
{
    vector<BlockStripMark>  marks;
    size_t                  extent = 0;



    for (const BlockStripSlot & slot : row)
    {
        if (slot.markArgb == 0 || slot.block == BlockStripSlot::kNoBlock)
        {
            continue;
        }

        while (extent < extents.size() && !extents[extent].Contains (slot.block))
        {
            extent++;
        }

        if (extent == extents.size())
        {
            break;
        }

        marks.push_back ({ (int) extent, slot.block, slot.markArgb });
    }

    return marks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripExtents::FormatCaption
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockStripExtents::FormatCaption (const std::wstring & name, const Extents & extents)
{
    uint32_t  blocks = CountBlocks (extents);



    return name + L"\n" +NumberFormat::FormatInteger (extents.size()) + (extents.size() == 1 ? L" extent, " : L" extents, ")
                + NumberFormat::FormatInteger (blocks) + (blocks == 1 ? L" block" : L" blocks");
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripExtents::FormatLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockStripExtents::FormatLabel (size_t index)
{
    return L"Extent " + NumberFormat::FormatInteger (index + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripExtents::FormatTip
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockStripExtents::FormatTip (size_t index, const BlockStripExtent & extent)
{
    std::wstring  tip = FormatLabel (index) + L": ";



    if (extent.GetCount() == 1)
    {
        return tip + L"block " + NumberFormat::FormatInteger (extent.first) + L" (1 block)";
    }

    return tip + L"blocks " + NumberFormat::FormatInteger (extent.first) + L"-" + NumberFormat::FormatInteger (extent.last)
               + L" (" + NumberFormat::FormatInteger (extent.GetCount()) + L" blocks)";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripExtents::Place
//
//  Each extent has the least width, and the room left over is shared in
//  proportion to the blocks, the last rect taking the width rounding left over so
//  the rects end at the area's right. When even the least widths and the
//  links don't fit, each rect has the least width and the rects run past
//  the area's right, for the strip to scroll.
//
////////////////////////////////////////////////////////////////////////////////

vector<RECT> BlockStripExtents::Place (const Extents & extents, const RECT & area, int minPx, int linkPx)
{
    vector<RECT>  rects;
    int           count  = (int) extents.size();
    int64_t       width  = area.right - area.left;
    int           room   = 0;
    int           spare  = 0;
    uint64_t      blocks = CountBlocks (extents);
    int           x      = area.left;
    int           w      = 0;



    if (count == 0 || width <= 0)
    {
        return rects;
    }

    rects.reserve ((size_t) count);

    if ((int64_t) (minPx + linkPx) * count - linkPx > width)
    {
        for (int i = 0; i < count; i++)
        {
            rects.push_back ({ (LONG) (area.left + (int64_t) (minPx + linkPx) * i), area.top, (LONG) (area.left + (int64_t) (minPx + linkPx) * i + minPx), area.bottom });
        }

        return rects;
    }

    room  = (int) width - linkPx * (count - 1);
    spare = std::max (0, room - minPx * count);

    for (int i = 0; i < count; i++)
    {
        w = minPx + (int) ((uint64_t) spare * extents[(size_t) i].GetCount() / std::max<uint64_t> (blocks, 1));

        if (i == count - 1)
        {
            w = std::max (0, (int) area.right - x);
        }

        rects.push_back ({ x, area.top, x + w, area.bottom });
        x += w + linkPx;
    }

    return rects;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripExtents::HitTest
//
////////////////////////////////////////////////////////////////////////////////

int BlockStripExtents::HitTest (const vector<RECT> & rects, POINT point)
{
    for (size_t i = 0; i < rects.size(); i++)
    {
        if (PtInRect (&rects[i], point))
        {
            return (int) i;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripExtents::GetBlockX
//
////////////////////////////////////////////////////////////////////////////////

int BlockStripExtents::GetBlockX (const BlockStripExtent & extent, const RECT & rect, uint32_t block)
{
    constexpr double  kMiddle = 0.5;   // of the block's share
    double            share   = ((double) (std::clamp (block, extent.first, extent.last) - extent.first) + kMiddle) / (double) extent.GetCount();



    return rect.left + (int) std::lround (share * (double) (rect.right - rect.left));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripExtents::GetBlockAt
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BlockStripExtents::GetBlockAt (const BlockStripExtent & extent, const RECT & rect, int x)
{
    int     width = std::max (1, (int) (rect.right - rect.left));
    double  share = (double) (x - rect.left) / (double) width;
    int64_t index = (int64_t) std::floor (share * (double) extent.GetCount());



    return extent.first + (uint32_t) std::clamp<int64_t> (index, 0, (int64_t) extent.GetCount() - 1);
}