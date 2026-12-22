#include "Pch.h"

#include "Ui/PrinterFanfoldLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterFanfoldLayout::FloorMod
//
////////////////////////////////////////////////////////////////////////////////

int PrinterFanfoldLayout::FloorMod (int a, int m)
{
    return ((a % m) + m) % m;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterFanfoldLayout::DarkenPerf
//
//  A slight darkening of whatever the perforation crosses -- light gray on
//  paper white, a shade darker on ink -- like a real perforation cut, rather
//  than gray stamped over the printed content.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterFanfoldLayout::DarkenPerf (uint32_t & px)
{
    constexpr uint32_t  kKeep = 210;
    constexpr uint32_t  kFull = 255;



    uint32_t  a = px & 0xFF000000u;
    uint32_t  r = ((px >> 16) & 0xFF) * kKeep / kFull;
    uint32_t  g = ((px >>  8) & 0xFF) * kKeep / kFull;
    uint32_t  b = ( px        & 0xFF) * kKeep / kFull;



    px = a | (r << 16) | (g << 8) | b;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterFanfoldLayout::IsPerfDash
//
////////////////////////////////////////////////////////////////////////////////

bool PrinterFanfoldLayout::IsPerfDash (int pos)
{
    return FloorMod (pos, kPerfPeriodPx) < kPerfDashPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterFanfoldLayout::IsPageBoundaryRow
//
////////////////////////////////////////////////////////////////////////////////

bool PrinterFanfoldLayout::IsPageBoundaryRow (int absRow)
{
    return FloorMod (absRow, PrinterGrid::kPageRows) == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterFanfoldLayout::IsHoleCenterRow
//
//  Holes sit half a pitch off the page boundary, so a perforation never runs
//  through one.
//
////////////////////////////////////////////////////////////////////////////////

bool PrinterFanfoldLayout::IsHoleCenterRow (int absRow)
{
    return FloorMod (absRow, kHolePitchPx) == kHolePitchPx / 2;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterFanfoldLayout::GetHoleCenterX
//
////////////////////////////////////////////////////////////////////////////////

int PrinterFanfoldLayout::GetHoleCenterX (int canvasW, bool isRight)
{
    return isRight ? canvasW - kStripWidthPx / 2 : kStripWidthPx / 2;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterFanfoldLayout::PlaceFlat
//
//  At zoom 1 the paper fills the view's width inside the margin. The canvas
//  bottom is the view's bottom edge, so the live row sits where the printer
//  would be and earlier rows run up off the top. A horizontal pan, in canvas
//  pixels, moves that point of the paper to the view's center.
//
////////////////////////////////////////////////////////////////////////////////

PrinterFanfoldLayout::FlatPlacement PrinterFanfoldLayout::PlaceFlat (
    const RECT  & viewPx,
    float         marginPx,
    int           canvasW,
    int           canvasH,
    float         zoom,
    float         panXCanvasPx)
{
    FlatPlacement  place;
    float          viewW   = (float) (viewPx.right - viewPx.left);
    float          viewH   = (float) (viewPx.bottom - viewPx.top);
    float          availW  = viewW - 2.0f * marginPx;
    float          centerX = (float) viewPx.left + viewW * 0.5f;



    if (availW <= 0.0f || viewH <= 0.0f || canvasW <= 0 || canvasH <= 0 || zoom <= 0.0f)
    {
        return place;
    }

    place.scale = availW / (float) canvasW * zoom;
    place.w     = (float) canvasW * place.scale;
    place.h     = (float) canvasH * place.scale;
    place.x     = centerX - place.w * 0.5f - panXCanvasPx * place.scale;
    place.y     = (float) viewPx.bottom - place.h;

    return place;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterFanfoldLayout::FlattenOnto
//
//  out = src + backdrop * (1 - src alpha), per channel, fully opaque.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterFanfoldLayout::FlattenOnto (
    const std::vector<uint32_t> & premul,
    uint32_t                      backdropArgb,
    std::vector<uint32_t>       & out)
{
    constexpr uint32_t  kFull   = 255;
    constexpr uint32_t  kOpaque = 0xFF000000u;



    uint32_t  backR = (backdropArgb >> 16) & 0xFF;
    uint32_t  backG = (backdropArgb >>  8) & 0xFF;
    uint32_t  backB =  backdropArgb        & 0xFF;



    out.resize (premul.size());

    for (size_t i = 0; i < premul.size(); i++)
    {
        uint32_t  px   = premul[i];
        uint32_t  rest = kFull - (px >> 24);
        uint32_t  r    = ((px >> 16) & 0xFF) + backR * rest / kFull;
        uint32_t  g    = ((px >>  8) & 0xFF) + backG * rest / kFull;
        uint32_t  b    = ( px        & 0xFF) + backB * rest / kFull;

        out[i] = kOpaque | ((std::min) (r, kFull) << 16) | ((std::min) (g, kFull) << 8) | (std::min) (b, kFull);
    }
}





