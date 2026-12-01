#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockInspectorLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorLayout::Plan
//
//  Each part is cut from what is left of its column, top to bottom or left
//  to right, so no part overlaps another or extends past its column.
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
    int     width     = 0;
    int     mapW      = 0;
    int     tabsH     = 0;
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

    //  The left column: the tabs over the map.
    column         = f.mapColumn;
    f.imageTabs    = TakeTop (column, in.isComparing ? scaler.ToPx (kImageTabsDip) : 0);
    (void) TakeTop (column, in.isComparing ? pad : 0);
    f.notice       = TakeTop (column, in.noticePx);
    (void) TakeTop (column, in.noticePx > 0 ? pad : 0);
    f.tabRow       = TakeTop (column, tabRow);

    row      = f.tabRow;
    f.search = TakeRight (row, std::min (searchW, (int) (row.right - row.left) / 2));
    (void) TakeRight (row, pad);
    f.tabs   = row;

    //  A gap under the tabs, over the tab's contents.
    (void) TakeTop (column, pad);

    room           = std::max (0, (int) (column.bottom - column.top) - splitter);
    tabsH          = std::min (GetShare (column.bottom - column.top, in.tabsShare), room);
    f.tabContent   = TakeTop (column, tabsH);
    f.tabsSplitter = TakeTop (column, splitter);
    f.partitionBar = TakeTop (column, in.isCard ? scaler.ToPx (kPartitionBarDip) : 0);
    (void) TakeTop (column, in.isCard ? pad : 0);
    f.map          = column;

    //  The right column: the header line and the strip over the block area.
    f.header    = TakeTop (right, in.headerPx);
    f.strip     = TakeTop (right, in.stripPx);
    f.blockArea = right;

    PlanBlockArea (in, splitter, f);

    return f;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorLayout::IsFieldsBeside
//
//  A place chosen with the button applies whatever the width. Before the
//  hex view and the fields are measured, both minimums are 0, and the
//  fields go beside the hex view.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorLayout::IsFieldsBeside (const Inputs & in, int widthPx, int splitterPx)
{
    if (in.fieldsPlace != FieldsPlace::Auto)
    {
        return in.fieldsPlace == FieldsPlace::Beside;
    }

    return widthPx >= in.hexMinPx + splitterPx + in.fieldsMinPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorLayout::ToFieldsPlace
//
////////////////////////////////////////////////////////////////////////////////

BlockInspectorLayout::FieldsPlace BlockInspectorLayout::ToFieldsPlace (int value)
{
    if (value == (int) FieldsPlace::Beside || value == (int) FieldsPlace::Below)
    {
        return (FieldsPlace) value;
    }

    return FieldsPlace::Auto;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorLayout::PlanBlockArea
//
//  The hex view and the fields side by side, or the fields under the hex
//  view, with the splitter between them. Collapsed, the fields are empty
//  and the splitter is at the block area's right or bottom edge.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorLayout::PlanBlockArea (const Inputs & in, int splitter, Frames & f)
{
    RECT  block  = f.blockArea;
    int   width  = block.right - block.left;
    int   height = block.bottom - block.top;
    int   hexW   = 0;
    int   hexH   = 0;



    f.isFieldsBeside = IsFieldsBeside (in, width, splitter);

    if (in.isCollapsed)
    {
        f.hexSplitter = f.isFieldsBeside ? TakeRight (block, splitter) : TakeBottom (block, splitter);
        f.hex         = block;
        f.fields      = { block.right, block.bottom, block.right, block.bottom };
        return;
    }

    if (f.isFieldsBeside)
    {
        hexW          = GetShare (width, in.hexShare);
        hexW          = in.hexMaxPx > 0 ? std::min (hexW, in.hexMaxPx) : hexW;
        hexW          = std::max (hexW, std::min (in.hexMinPx, width - splitter - in.fieldsMinPx));
        hexW          = std::clamp (hexW, 0, std::max (0, width - splitter));
        f.hex         = TakeLeft (block, hexW);
        f.hexSplitter = TakeLeft (block, splitter);
        f.fields      = block;
        return;
    }

    hexH          = std::min (GetShare (height, in.hexShare), std::max (0, height - splitter));
    f.hex         = TakeTop (block, hexH);
    f.hexSplitter = TakeTop (block, splitter);
    f.fields      = block;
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
//  BlockInspectorLayout::TakeBottom
//
////////////////////////////////////////////////////////////////////////////////

RECT BlockInspectorLayout::TakeBottom (RECT & area, int size)
{
    int   height = std::clamp (size, 0, std::max (0, (int) (area.bottom - area.top)));
    RECT  part   = { area.left, area.bottom - height, area.right, area.bottom };



    area.bottom -= height;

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
