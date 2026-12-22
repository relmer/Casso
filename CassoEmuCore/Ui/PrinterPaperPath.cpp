#include "Pch.h"

#include "Ui/PrinterPaperPath.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPaperPath::Advance
//
//  Moves `distance` along a piece of constant `curvature` (radians per
//  millimeter; positive leans the sheet further back). The position is the
//  integral of the direction (sin lean, cos lean) in (y, z), which has a
//  closed form for a circle and for a line.
//
////////////////////////////////////////////////////////////////////////////////

PrinterPaperPath::Point PrinterPaperPath::Advance (const Point & start, float curvature, float distance)
{
    Point  p;



    if (curvature == 0.0f)
    {
        p.y    = start.y + distance * std::sin (start.lean);
        p.z    = start.z + distance * std::cos (start.lean);
        p.lean = start.lean;
    }
    else
    {
        p.lean = start.lean + curvature * distance;
        p.y    = start.y + (std::cos (start.lean) - std::cos (p.lean)) / curvature;
        p.z    = start.z + (std::sin (p.lean) - std::sin (start.lean)) / curvature;
    }

    return p;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPaperPath::GetPoint
//
//  Walks the pieces in order, each starting where the last ended. Past the
//  curl the sheet goes on straight.
//
////////////////////////////////////////////////////////////////////////////////

PrinterPaperPath::Point PrinterPaperPath::GetPoint (const Layout & layout, float s)
{
    Point   p;
    float   wrapK      = (layout.wrapRadius > 0.0f) ? 1.0f / layout.wrapRadius : 0.0f;
    float   bendK      = (layout.bendRadius > 0.0f) ? -1.0f / layout.bendRadius : 0.0f;
    float   curlK      = (layout.curlRadius > 0.0f) ? 1.0f / layout.curlRadius : 0.0f;
    float   wrapLen    = layout.wrapRadius * layout.peelLean;
    float   bendLen    = layout.bendRadius * (layout.peelLean - layout.riseLean);
    float   pieces[4][2] =
    {
        { wrapK, wrapLen       },
        { 0.0f,  layout.runMm  },
        { bendK, bendLen       },
        { 0.0f,  layout.riseMm },
    };



    p.y    = layout.printLineY;
    p.z    = layout.printLineZ;
    p.lean = 0.0f;

    // Below the print line the sheet wraps the platen.
    if (s <= 0.0f)
    {
        return Advance (p, wrapK, s);
    }

    for (const float * piece : pieces)
    {
        if (s <= piece[1])
        {
            return Advance (p, piece[0], s);
        }

        p  = Advance (p, piece[0], piece[1]);
        s -= piece[1];
    }

    return Advance (p, curlK, s);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPaperPath::GetLength
//
////////////////////////////////////////////////////////////////////////////////

float PrinterPaperPath::GetLength (const Layout & layout)
{
    return layout.wrapRadius * layout.peelLean
         + layout.runMm
         + layout.bendRadius * (layout.peelLean - layout.riseLean)
         + layout.riseMm
         + layout.curlRadius * layout.curlSweep;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPaperPath::AppendRung
//
//  One slice of the strip between two points on the path, across the sheet's
//  width. The normal faces the printed side, toward the viewer where the
//  sheet rises: (0, -cos lean, sin lean).
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPaperPath::AppendRung (
    const Point                         & from,
    float                                 vFrom,
    const Point                         & to,
    float                                 vTo,
    float                                 minX,
    float                                 maxX,
    float                                 u0,
    float                                 u1,
    std::vector<Dxui3DRenderer::Vertex> & out)
{
    auto  vertexAt = [] (float x, const Point & p, float u, float v) -> Dxui3DRenderer::Vertex
    {
        Dxui3DRenderer::Vertex  vert;



        vert.x  = x;
        vert.y  = p.y;
        vert.z  = p.z;
        vert.u  = u;
        vert.v  = v;
        vert.r  = 1.0f;
        vert.g  = 1.0f;
        vert.b  = 1.0f;
        vert.a  = 1.0f;
        vert.nx = 0.0f;
        vert.ny = -std::cos (p.lean);
        vert.nz = std::sin (p.lean);

        return vert;
    };



    Dxui3DRenderer::Vertex  a = vertexAt (minX, from, u0, vFrom);
    Dxui3DRenderer::Vertex  b = vertexAt (maxX, from, u1, vFrom);
    Dxui3DRenderer::Vertex  c = vertexAt (minX, to,   u0, vTo);
    Dxui3DRenderer::Vertex  d = vertexAt (maxX, to,   u1, vTo);

    out.push_back (a);
    out.push_back (b);
    out.push_back (c);

    out.push_back (b);
    out.push_back (d);
    out.push_back (c);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPaperPath::Build
//
//  The texture's bottom row (v = 1) sits at the print line and v falls by one
//  over `lengthMm` of path, so a printed row stays at one place on the sheet
//  as the sheet feeds. Above the printed rows, blank paper runs to the end
//  of the path.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPaperPath::Build (
    const Layout                        & layout,
    float                                 minX,
    float                                 maxX,
    float                                 underMm,
    float                                 feedMm,
    float                                 lengthMm,
    float                                 blankU,
    std::vector<Dxui3DRenderer::Vertex> & out)
{
    int     underSlices = (std::max) (1, (int) std::ceil (underMm / kSliceMm));
    float   feedEnd     = std::clamp (feedMm, 0.0f, GetLength (layout));
    int     feedSlices  = (int) std::ceil (feedEnd / kSliceMm);
    float   pathEnd     = GetLength (layout);
    int     blankSlices = (int) std::ceil ((pathEnd - feedEnd) / kSliceMm);
    Point   prev        = GetPoint (layout, -underMm);



    out.clear();

    if (maxX <= minX || lengthMm <= 0.0f)
    {
        return;
    }

    for (int i = 1; i <= underSlices; i++)
    {
        Point  next = GetPoint (layout, -underMm + underMm * (float) i / (float) underSlices);

        AppendRung (prev, 1.0f, next, 1.0f, minX, maxX, blankU, blankU, out);
        prev = next;
    }

    for (int i = 1; i <= feedSlices; i++)
    {
        float  s0   = feedEnd * (float) (i - 1) / (float) feedSlices;
        float  s1   = feedEnd * (float) i       / (float) feedSlices;
        Point  next = GetPoint (layout, s1);

        AppendRung (prev, 1.0f - s0 / lengthMm, next, 1.0f - s1 / lengthMm, minX, maxX, 0.0f, 1.0f, out);
        prev = next;
    }

    // Continuous form: blank paper fills the rest of the path above the page.
    for (int i = 1; i <= blankSlices; i++)
    {
        Point  next = GetPoint (layout, feedEnd + (pathEnd - feedEnd) * (float) i / (float) blankSlices);

        AppendRung (prev, 1.0f, next, 1.0f, minX, maxX, blankU, blankU, out);
        prev = next;
    }
}





