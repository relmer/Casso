#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockInspectorLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorLayout::Plan
//
//  Each part is cut from what is left of its column, top to bottom or left
//  to right, so no part overlaps another or extends past its column. The tab
//  content is made shorter before the header line is, so the block area
//  stays on screen.
//
////////////////////////////////////////////////////////////////////////////////

BlockInspectorLayout::Frames BlockInspectorLayout::Plan (const Inputs & in, const DxuiDpiScaler & scaler)
{
    int     pad       = scaler.ToPx ((int) kPadDip);
    int     splitter  = scaler.ToPx ((int) kSplitterDip);
    int     tabRow    = scaler.ToPx (kTabRowDip);
    int     searchW   = scaler.ToPx (kSearchDip);
    RECT    content   = in.bounds;
    RECT    column    = {};
    RECT    right     = {};
    RECT    row       = {};
    RECT    block     = {};
    int     width     = 0;
    int     mapW      = 0;
    int     tabsH     = 0;
    int     hexW      = 0;
    int     room      = 0;
    Frames  f;



    content.right  = std::max (content.left, content.right);
    content.bottom = std::max (content.top, content.bottom);

    (void) TakeTop   (content, pad);
    (void) TakeLeft  (content, pad);
    (void) TakeRight (content, pad);

    content.bottom = std::max ((int) content.top, (int) content.bottom - pad);
    f.toolbar      = TakeTop (content, in.toolbarPx);
    (void) TakeTop (content, in.toolbarPx > 0 ? pad : 0);

    width = content.right - content.left;
    mapW  = std::min (GetShare (width, in.mapShare), std::max (0, width - splitter));
    right = content;

    f.mapColumn      = TakeLeft (right, mapW);
    f.columnSplitter = TakeLeft (right, splitter);
    (void) TakeLeft (right, pad);
    f.rightColumn    = right;

    //  The map column.
    column         = f.mapColumn;
    f.imageTabs    = TakeTop (column, in.isComparing ? scaler.ToPx (kImageTabsDip) : 0);
    (void) TakeTop (column, in.isComparing ? pad : 0);
    f.partitionBar = TakeTop (column, in.isCard ? scaler.ToPx (kPartitionBarDip) : 0);
    (void) TakeTop (column, in.isCard ? pad : 0);
    f.map          = column;

    //  The tabs, with the search box at the right end of their row.
    f.notice = TakeTop (right, in.noticePx);
    (void) TakeTop (right, in.noticePx > 0 ? pad : 0);
    f.tabRow = TakeTop (right, tabRow);

    row      = f.tabRow;
    f.search = TakeRight (row, std::min (searchW, (int) (row.right - row.left) / 2));
    (void) TakeRight (row, pad);
    f.tabs   = row;

    //  The tab content, then the block area under its splitter.
    room           = std::max (0, (int) (right.bottom - right.top) - splitter - in.stripPx - in.headerPx);
    tabsH          = std::min (GetShare (right.bottom - right.top, in.tabsShare), room);
    f.tabContent   = TakeTop (right, tabsH);
    f.tabsSplitter = TakeTop (right, splitter);
    f.strip        = TakeTop (right, in.stripPx);
    f.header       = TakeTop (right, in.headerPx);
    f.blockArea    = right;

    block         = right;
    width         = block.right - block.left;
    hexW          = GetShare (width, in.hexShare);
    hexW          = in.hexMaxPx > 0 ? std::min (hexW, in.hexMaxPx) : hexW;
    hexW          = std::min (hexW, std::max (0, width - splitter));
    f.hex         = TakeLeft (block, hexW);
    f.hexSplitter = TakeLeft (block, splitter);
    f.fields      = block;

    return f;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorLayout::TakeTop
//
////////////////////////////////////////////////////////////////////////////////

RECT BlockInspectorLayout::TakeTop (RECT & area, int size)
{
    int   height = std::clamp (size, 0, std::max (0, (int) (area.bottom - area.top)));
    RECT  part   = { area.left, area.top, area.right, area.top + height };



    area.top += height;

    return part;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorLayout::TakeLeft
//
////////////////////////////////////////////////////////////////////////////////

RECT BlockInspectorLayout::TakeLeft (RECT & area, int size)
{
    int   width = std::clamp (size, 0, std::max (0, (int) (area.right - area.left)));
    RECT  part  = { area.left, area.top, area.left + width, area.bottom };



    area.left += width;

    return part;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorLayout::TakeRight
//
////////////////////////////////////////////////////////////////////////////////

RECT BlockInspectorLayout::TakeRight (RECT & area, int size)
{
    int   width = std::clamp (size, 0, std::max (0, (int) (area.right - area.left)));
    RECT  part  = { area.right - width, area.top, area.right, area.bottom };



    area.right -= width;

    return part;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorLayout::GetShare
//
////////////////////////////////////////////////////////////////////////////////

int BlockInspectorLayout::GetShare (int length, float share)
{
    return (int) ((float) std::max (0, length) * std::clamp (share, 0.0f, 1.0f));
}
