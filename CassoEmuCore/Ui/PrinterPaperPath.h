#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPaperPath
//
//  The path fanfold paper takes through the printer, seen from the side, and
//  the lit strip of paper laid along it. The path is a run of pieces of
//  constant curvature, so arc length is exact along all of it and the
//  content texture lies on the sheet without stretching:
//
//    1. wrapped on the platen from the print line at its front, up over it,
//    2. a straight run toward the rear, under the cover,
//    3. a bend that turns the sheet upright behind the cover,
//    4. a straight rise leaning back over the rear housing,
//    5. a curl backward, out of view.
//
//  Model space (X right, Y back, Z up, millimeters). The sheet's lean is its
//  angle back from vertical: 0 rises straight up, pi/2 runs straight back.
//
////////////////////////////////////////////////////////////////////////////////

class PrinterPaperPath
{
public:
    struct Layout
    {
        float  printLineY  = 0.0f;   // where the sheet crosses the print line,
        float  printLineZ  = 0.0f;   // at the front of the platen, rising
        float  wrapRadius  = 0.0f;   // the platen's radius plus the sheet's gap
        float  peelLean    = 0.0f;   // where the sheet comes off the platen
        float  runMm       = 0.0f;
        float  bendRadius  = 0.0f;
        float  riseLean    = 0.0f;   // the lean the bend ends at
        float  riseMm      = 0.0f;
        float  curlRadius  = 0.0f;
        float  curlSweep   = 0.0f;   // how far the curl turns before the sheet ends
    };

    struct Point
    {
        float  y    = 0.0f;
        float  z    = 0.0f;
        float  lean = 0.0f;
    };

    // The point at arc length `s` from the print line. Negative `s` wraps
    // down the platen's front, below the print line.
    static Point  GetPoint (const Layout & layout, float s);

    // The arc length from the print line to the end of the curl.
    static float  GetLength (const Layout & layout);

    // The sheet from `underMm` below the print line to the end of the path,
    // `minX` to `maxX` wide, as lit, textured triangles. The content texture
    // runs from the print line up to `feedMm` (no farther than GetLength),
    // and `lengthMm` is the arc length the whole texture covers, with its
    // bottom row at the print line. Below the print line and above `feedMm`
    // the sheet samples `blankU`, a column of the texture that is always
    // unprinted.
    static void  Build (const Layout                        & layout,
                        float                                 minX,
                        float                                 maxX,
                        float                                 underMm,
                        float                                 feedMm,
                        float                                 lengthMm,
                        float                                 blankU,
                        std::vector<Dxui3DRenderer::Vertex> & out);

    // The arc length each slice of the strip covers at most.
    static constexpr float  kSliceMm = 3.0f;

private:
    static Point  Advance    (const Point & start, float curvature, float distance);

    static void   AppendRung (const Point                         & from,
                              float                                 vFrom,
                              const Point                         & to,
                              float                                 vTo,
                              float                                 minX,
                              float                                 maxX,
                              float                                 u0,
                              float                                 u1,
                              std::vector<Dxui3DRenderer::Vertex> & out);
};
