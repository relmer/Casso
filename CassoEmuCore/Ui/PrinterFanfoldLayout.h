#pragma once

#include "Pch.h"

#include "Devices/Printer/PrinterTypes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterFanfoldLayout
//
//  The fanfold paper the printer window draws, in pixels at the 144 dpi
//  preview scale where a pixel row is a native row: continuous-form stock
//  9.5" wide with 0.5" tractor strips down both sides, 5/32" sprocket holes on
//  a 1/2" pitch, dotted tear-off perforations between the strips and the
//  sheet, and a cross perforation at every page boundary. One description
//  for the texture on the 3D sheet and for the flat paper in the 2D themes.
//
//  Also places that flat paper in a view: its width fills the view at zoom 1,
//  the canvas bottom (the live row) is on the view's bottom edge, and a zoom
//  or a horizontal pan moves it about the view's center.
//
////////////////////////////////////////////////////////////////////////////////

class PrinterFanfoldLayout
{
public:
    static constexpr int       kStockWidthPx = (19 * PrinterGrid::kRowsPerInch) / 2;            // 9.5"
    static constexpr int       kStripWidthPx = PrinterGrid::kRowsPerInch / 2;                   // 0.5"
    static constexpr int       kContentXPx   = kStripWidthPx + PrinterGrid::kRowsPerInch / 4;   // 0.75"
    static constexpr int       kHoleRadiusPx = 11;                                              // about 5/32" across
    static constexpr int       kHolePitchPx  = PrinterGrid::kRowsPerInch / 2;                   // 0.5"
    static constexpr uint32_t  kArgbHoleRim  = 0xFFB8B8B8;

    // A perforation is cut in dashes this many pixels long every period.
    static constexpr int       kPerfPeriodPx = 8;
    static constexpr int       kPerfDashPx   = 4;

    // Where the flat paper is drawn in a view, in the view's pixels.
    struct FlatPlacement
    {
        float  x     = 0.0f;
        float  y     = 0.0f;
        float  w     = 0.0f;
        float  h     = 0.0f;
        float  scale = 0.0f;   // view pixels per canvas pixel
    };

    // Floor modulus: the phase stays continuous above the top of the strip,
    // where an absolute row is negative.
    static int   FloorMod           (int a, int m);

    // The perforation darkening of whatever pixel it crosses.
    static void  DarkenPerf         (uint32_t & px);

    // Whether the pixel at this position along a perforation is cut: a row
    // down the tear-off perforations, a column across a page boundary.
    static bool  IsPerfDash         (int pos);
    static bool  IsPageBoundaryRow  (int absRow);
    static bool  IsHoleCenterRow    (int absRow);

    // The center column of the left or right sprocket holes on a canvas this
    // wide.
    static int   GetHoleCenterX     (int canvasW, bool isRight);

    static FlatPlacement  PlaceFlat (const RECT & viewPx,
                                     float        marginPx,
                                     int          canvasW,
                                     int          canvasH,
                                     float        zoom,
                                     float        panXCanvasPx);

    // A premultiplied canvas composited over an opaque backdrop, so the
    // backdrop is visible through the sprocket holes.
    static void  FlattenOnto        (const std::vector<uint32_t> & premul,
                                     uint32_t                      backdropArgb,
                                     std::vector<uint32_t>       & out);
};
