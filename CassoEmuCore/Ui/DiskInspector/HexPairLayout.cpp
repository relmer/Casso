#include "Pch.h"

#include "Ui/DiskInspector/HexPairLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HexPairLayout::Place
//
//  While comparing, each image's title is over its view. Stacked, B's title
//  goes in the gap over B's view.
//
////////////////////////////////////////////////////////////////////////////////

HexPairLayout::Frames HexPairLayout::Place (const Inputs & in, const DxuiDpiScaler & scaler)
{
    Frames  f;
    float   rowDip = scaler.ToPxf ((float) in.rowDip);
    float   gap    = scaler.ToPxf (kViewGapDip);
    float   title  = in.isPair ? rowDip * kTitleRows : 0.0f;
    float   top    = (float) in.area.top;
    float   room   = std::max (0.0f, (float) (in.area.bottom - in.area.top));
    float   width  = (float) (in.area.right - in.area.left);
    float   each   = width;
    float   height = 0.0f;
    LONG    left   = in.area.left;
    LONG    y      = 0;



    f.isSide = in.isPair && (in.arrangement == Arrangement::SideBySide ||
                             (in.arrangement == Arrangement::Auto && in.pickBytes && in.pickBytes ((width - gap) / 2.0f) >= kMinSidePerRow &&
                              CountShown (in, scaler, true, room) >= CountShown (in, scaler, false, room)));

    each = f.isSide ? (width - gap) / 2.0f : width;

    if (in.isPair && !f.isSide)
    {
        gap = std::max (gap, title);
    }

    f.titleA = { left, (LONG) top, left + (LONG) each, (LONG) (top + title) };

    top   += title;
    room   = std::max (0.0f, room - title);
    height = std::max (0.0f, (in.isPair && !f.isSide) ? (room - gap) / 2.0f : room);
    y      = (LONG) top;

    f.a = { left, y, left + (LONG) each, y + (LONG) height };

    if (!in.isPair)
    {
        return f;
    }

    if (f.isSide)
    {
        f.b      = { in.area.right - (LONG) each, y, in.area.right, y + (LONG) height };
        f.titleB = { f.b.left, f.titleA.top, f.b.right, f.titleA.bottom };
    }
    else
    {
        y       += (LONG) (height + gap);
        f.b      = { left, y, left + (LONG) each, y + (LONG) height };
        f.titleB = { left, (LONG) ((float) y - title), f.b.right, y };
    }

    return f;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HexPairLayout::GetViewWidthPx
//
////////////////////////////////////////////////////////////////////////////////

int HexPairLayout::GetViewWidthPx (const DxuiDpiScaler & scaler, int bytesPerRow)
{
    float  cells = kByteCells * (float) bytesPerRow + kRowCells;



    return (int) std::ceil (scaler.ToPxf (cells * kCellDip + 2.0f * DxuiHexHostEdit::kEditFrameDip + kScrollbarDip));
}





////////////////////////////////////////////////////////////////////////////////
//
//  HexPairLayout::FitBytesPerRow
//
////////////////////////////////////////////////////////////////////////////////

int HexPairLayout::FitBytesPerRow (const DxuiDpiScaler & scaler, float widthPx, int most)
{
    int  count = most;



    while (count > 1 && (float) GetViewWidthPx (scaler, count) > widthPx)
    {
        count--;
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HexPairLayout::CountShown
//
//  A tie goes to side by side, so the views stay side by side as they widen
//  while a whole unit fits. Side by side also requires at least
//  kMinSidePerRow bytes across each view, so a narrow, tall area stacks the
//  views rather than splitting them into narrow rows.
//
////////////////////////////////////////////////////////////////////////////////

int HexPairLayout::CountShown (const Inputs & in, const DxuiDpiScaler & scaler, bool isSide, float roomPx)
{
    float  rowDip = scaler.ToPxf ((float) in.rowDip);
    float  rowPx  = (in.rowPx > 0.0f) ? in.rowPx : rowDip;
    float  gap    = scaler.ToPxf (kViewGapDip);
    float  width  = (float) (in.area.right - in.area.left);
    float  each   = isSide ? (width - gap) / 2.0f : width;
    float  tall   = isSide ? roomPx : (roomPx - gap) / 2.0f;
    int    perRow = in.pickBytes ? in.pickBytes (each) : FitBytesPerRow (scaler, each, in.unitBytes);
    int    rows   = std::max (0, (int) ((tall - 2.0f * rowDip) / rowPx));



    if ((float) GetViewWidthPx (scaler, perRow) > each)
    {
        return 0;
    }

    return std::min (perRow * rows, in.unitBytes);
}
