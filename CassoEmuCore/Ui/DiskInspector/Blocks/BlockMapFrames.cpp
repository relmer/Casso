#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockMapFrames.h"
#include "Ui/DiskInspector/Blocks/BlockMapGrid.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapFrames::GetOutlines
//
//  One outline for a run in one row, or for a run whose rows don't share a
//  column; otherwise one outline stepped at the first and last rows. A line
//  at block column `c` runs through the gap pixel left of the column's
//  first pixel, and a line at block row `r` through the one above it. The
//  grid has no gap before its first column and row, so a line there runs
//  through their first pixel.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapFrames::GetOutlines (
    const BlockMapGrid            & grid,
    uint32_t                        first,
    uint32_t                        last,
    vector<vector<DxuiPointF>>    & outOutlines,
    vector<Edge>                  & outEdges)
{
    static constexpr float  kHalfPx = 0.5f;



    uint32_t  columns = (uint32_t) std::max (1, grid.GetBlockColumns());
    double    px      = grid.GetBlockPx();
    float     rs      = (float) (first / columns);
    float     re      = (float) (last / columns);
    float     cs      = (float) (first % columns);
    float     ce      = (float) (last % columns) + 1.0f;
    float     cn      = (float) columns;



    auto  x = [px] (float column) { return std::max ((float) std::floor (column * px) - kHalfPx, kHalfPx); };
    auto  y = [px] (float row)    { return std::max ((float) std::floor (row * px) - kHalfPx, kHalfPx); };

    outOutlines.clear();
    outEdges.clear();

    if (last < first)
    {
        return;
    }

    if (rs == re)
    {
        outOutlines.push_back ({ { x (cs), y (rs) }, { x (ce), y (rs) }, { x (ce), y (re + 1) }, { x (cs), y (re + 1) } });
        outEdges.push_back ({ x (cs), x (ce), y (rs) });
        return;
    }

    if (re == rs + 1 && ce <= cs)
    {
        outOutlines.push_back ({ { x (cs), y (rs) }, { x (cn), y (rs) }, { x (cn), y (re) }, { x (cs), y (re) } });
        outOutlines.push_back ({ { x (0), y (re) }, { x (ce), y (re) }, { x (ce), y (re + 1) }, { x (0), y (re + 1) } });
        outEdges.push_back ({ x (cs), x (cn), y (rs) });
        outEdges.push_back ({ x (0), x (ce), y (re) });
        return;
    }

    outOutlines.emplace_back();

    vector<DxuiPointF>  & points = outOutlines.back();

    points.push_back ({ x (cs), y (rs) });
    points.push_back ({ x (cn), y (rs) });

    if (ce == cn)
    {
        points.push_back ({ x (cn), y (re + 1) });
    }
    else
    {
        points.push_back ({ x (cn), y (re) });
        points.push_back ({ x (ce), y (re) });
        points.push_back ({ x (ce), y (re + 1) });
    }

    points.push_back ({ x (0), y (re + 1) });

    if (cs > 0)
    {
        points.push_back ({ x (0),  y (rs + 1) });
        points.push_back ({ x (cs), y (rs + 1) });
    }

    outEdges.push_back ({ x (cs), x (cn), y (rs) });

    if (cs > 0)
    {
        outEdges.push_back ({ x (0), x (cs), y (rs + 1) });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapFrames::GetLabelAlpha
//
////////////////////////////////////////////////////////////////////////////////

float BlockMapFrames::GetLabelAlpha (const Box & label, POINT pointerPx, float nearPx)
{
    double  dx       = std::max ({ (double) label.left - pointerPx.x, 0.0, (double) pointerPx.x - label.right });
    double  dy       = std::max ({ (double) label.top - pointerPx.y, 0.0, (double) pointerPx.y - label.bottom });
    double  distance = std::hypot (dx, dy);
    float   share    = nearPx > 0.0f ? (float) std::clamp (distance / nearPx, 0.0, 1.0) : 1.0f;



    return kFadedAlpha + (1.0f - kFadedAlpha) * share;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapFrames::Paint
//
//  Each label is placed first, so that no outline crosses a label: a
//  volume's bottom edge can run along the gap that the next volume's
//  label is on.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapFrames::Paint (
    IDxuiPainter         & painter,
    IDxuiTextRenderer    & text,
    const IDxuiTheme     & theme,
    const DxuiDpiScaler  & scaler,
    const BlockMapGrid   & grid,
    float                  left,
    float                  top,
    POINT                  pointerPx) const
{
    static constexpr float     kStrokeMix  = 0.6f;
    static constexpr float     kOpaque     = 255.0f;
    static constexpr int       kAlphaShift = 24;
    static constexpr uint32_t  kRgbMask    = 0x00FFFFFFu;



    uint32_t                     stroke    = DxuiColor::Mix (theme.Background(), theme.Foreground(), kStrokeMix);
    float                        thickness = scaler.ToPxf (1.0f);
    float                        radius    = scaler.ToPxf (kCornerDip);
    float                        fontPx    = scaler.ToPxf (kFontDip);
    vector<vector<DxuiPointF>>   outlines;
    vector<Edge>                 edges;
    Box                          box;
    vector<int>                  labelOf;   // each frame's index in m_labelRects, or -1
    uint32_t                     fade      = 0;
    HRESULT                      hr        = S_OK;



    m_labelRects.clear();

    for (const Frame & frame : m_frames)
    {
        labelOf.push_back (-1);

        if (frame.count == 0)
        {
            continue;
        }

        GetOutlines (grid, frame.first, frame.first + frame.count - 1, outlines, edges);

        if (TryPlaceLabel (text, scaler, frame, edges, left, top, box))
        {
            labelOf.back() = (int) m_labelRects.size();
            m_labelRects.push_back (box);
        }
    }

    for (const Frame & frame : m_frames)
    {
        if (frame.count == 0)
        {
            continue;
        }

        GetOutlines (grid, frame.first, frame.first + frame.count - 1, outlines, edges);

        for (vector<DxuiPointF> & points : outlines)
        {
            for (DxuiPointF & point : points)
            {
                point.x += left;
                point.y += top;
            }

            for (const DxuiRoundedOutline::Segment & segment : DxuiRoundedOutline::GetSegments (points, radius))
            {
                DrawBrokenLine (painter, segment.from, segment.to, m_labelRects, thickness, stroke);
            }
        }
    }

    for (size_t i = 0; i < m_frames.size(); i++)
    {
        if (labelOf[i] < 0)
        {
            continue;
        }

        const Frame  & frame = m_frames[i];

        box  = m_labelRects[(size_t) labelOf[i]];
        fade = (uint32_t) std::lround (GetLabelAlpha (box, pointerPx, scaler.ToPxf (kNearDip)) * kOpaque) << kAlphaShift;

        hr = text.DrawString (frame.label.c_str(), box.left, box.top, box.right - box.left, box.bottom - box.top, (theme.Foreground() & kRgbMask) | fade,
                              fontPx, DxuiTheme::kBodyFace, DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapFrames::TryPlaceLabel
//
//  On the first top edge long enough for it, centered. False where no edge
//  is long enough.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockMapFrames::TryPlaceLabel (
    IDxuiTextRenderer    & text,
    const DxuiDpiScaler  & scaler,
    const Frame          & frame,
    const vector<Edge>   & edges,
    float                  left,
    float                  top,
    Box                  & outBox)
{
    static constexpr float  kBothSides = 2.0f;



    float          fontPx  = scaler.ToPxf (kFontDip);
    float          pad     = scaler.ToPxf (kLabelPadDip);
    float          radius  = scaler.ToPxf (kCornerDip);
    float          width   = 0.0f;
    float          height  = 0.0f;
    float          center  = 0.0f;
    const Edge   * edge    = nullptr;
    HRESULT        hr      = S_OK;



    hr = text.MeasureString (frame.label.c_str(), fontPx, DxuiTheme::kBodyFace, width, height);

    if (FAILED (hr) || frame.label.empty())
    {
        return false;
    }

    for (const Edge & candidate : edges)
    {
        if (candidate.right - candidate.left >= width + kBothSides * (pad + radius))
        {
            edge = &candidate;
            break;
        }
    }

    if (edge == nullptr)
    {
        return false;
    }

    height        = fontPx * kLineHeight;
    center        = left + (edge->left + edge->right) / kBothSides;
    outBox.left   = std::floor (center - width / kBothSides - pad);
    outBox.right  = std::ceil  (center + width / kBothSides + pad);
    outBox.top    = std::floor (top + edge->y - height / kBothSides);
    outBox.bottom = outBox.top + std::ceil (height);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapFrames::DrawBrokenLine
//
//  A line, less the parts of a level line that cross the labels.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapFrames::DrawBrokenLine (IDxuiPainter & painter, DxuiPointF from, DxuiPointF to, const vector<Box> & labels, float thickness, uint32_t argb)
{
    float  x0 = std::min (from.x, to.x);
    float  x1 = std::max (from.x, to.x);



    if (from.y != to.y)
    {
        painter.DrawLine (from.x, from.y, to.x, to.y, thickness, argb);
        return;
    }

    for (const Box & label : labels)
    {
        if (from.y < label.top || from.y > label.bottom || x1 <= label.left || x0 >= label.right)
        {
            continue;
        }

        if (x0 < label.left)
        {
            DrawBrokenLine (painter, { x0, from.y }, { label.left, from.y }, labels, thickness, argb);
        }

        if (x1 > label.right)
        {
            DrawBrokenLine (painter, { label.right, from.y }, { x1, from.y }, labels, thickness, argb);
        }

        return;
    }

    painter.DrawLine (from.x, from.y, to.x, to.y, thickness, argb);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapFrames::IsFadeChanged
//
////////////////////////////////////////////////////////////////////////////////

bool BlockMapFrames::IsFadeChanged (POINT fromPx, POINT toPx, const DxuiDpiScaler & scaler) const
{
    static constexpr float  kLeastChange = 0.02f;



    float  nearPx = scaler.ToPxf (kNearDip);



    for (const Box & box : m_labelRects)
    {
        if (std::abs (GetLabelAlpha (box, fromPx, nearPx) - GetLabelAlpha (box, toPx, nearPx)) >= kLeastChange)
        {
            return true;
        }
    }

    return false;
}
