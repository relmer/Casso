#include "Pch.h"

#include "CassoExplorer/Window/DriveCheckGraphView.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoExplorer/Window/DriveSpeedGauge.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckGraphView::GetHeightDip
//
////////////////////////////////////////////////////////////////////////////////

int DriveCheckGraphView::GetHeightDip (DriveGraphKind kind)
{
    return (kind == DriveGraphKind::Bar) ? kBarHeightDip : (kind == DriveGraphKind::Tracks) ? kStripHeightDip : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckGraphView::GetValueX
//
////////////////////////////////////////////////////////////////////////////////

float DriveCheckGraphView::GetValueX (double value, float left, float width) const
{
    double  low  = m_graph.bands.empty() ? 0.0 : m_graph.bands.front().low;
    double  high = m_graph.bands.empty() ? 0.0 : m_graph.bands.back().high;



    return (high > low) ? left + (float) std::clamp ((value - low) / (high - low), 0.0, 1.0) * width : left;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckGraphView::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DriveCheckGraphView::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckGraphView::Paint
//
////////////////////////////////////////////////////////////////////////////////

void DriveCheckGraphView::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT  bounds = GetBounds();



    if (!IsVisible() || bounds.right <= bounds.left || bounds.bottom <= bounds.top)
    {
        return;
    }

    if (m_graph.kind == DriveGraphKind::Bar)
    {
        PaintBar (painter, text, theme);
    }
    else if (m_graph.kind == DriveGraphKind::Tracks)
    {
        PaintStrip (painter, text, theme);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckGraphView::PaintBar
//
//  Every band, then the light of the one with the value, and the marker over
//  them. A value on a limit is in the band nearer the center, as its health
//  is.
//
////////////////////////////////////////////////////////////////////////////////

void DriveCheckGraphView::PaintBar (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    constexpr float          kHalf    = 0.5f;
    RECT                     bounds   = GetBounds();
    float                    left     = (float) bounds.left;
    float                    width    = (float) (bounds.right - bounds.left);
    float                    top      = (float) bounds.top;
    float                    valueH   = m_scaler.ToPxf (kValueHeightDip);
    float                    trackH   = m_scaler.ToPxf (kTrackHeightDip);
    float                    markerW  = m_scaler.ToPxf (kMarkerWidthDip);
    float                    markerH  = m_scaler.ToPxf (kMarkerDip);
    float                    labelH   = m_scaler.ToPxf (kLabelHeightDip);
    float                    markerY  = top + valueH + m_scaler.ToPxf (kValueGapDip);
    float                    trackY   = markerY + (markerH - trackH) * kHalf;
    float                    labelY   = (float) bounds.bottom - labelH;
    float                    valueX   = GetValueX (m_graph.value, left, width);
    float                    x        = 0.0f;
    float                    w        = 0.0f;
    uint32_t                 color    = 0;
    const DriveGraphBand   * lit      = nullptr;
    HRESULT                  hr       = S_OK;



    for (const DriveGraphBand & band : m_graph.bands)
    {
        bool  isIn     = m_graph.value >= band.low && m_graph.value <= band.high;
        bool  isBetter = lit == nullptr || DriveTestTreeModel::GetWorstHealth ({ lit->health, band.health }) == lit->health;

        lit = (isIn && isBetter) ? &band : lit;

        x     = GetValueX (band.low,  left, width);
        w     = GetValueX (band.high, left, width) - x;
        color = DriveTestTreeModel::GetHealthColor (band.health, theme);

        painter.FillRect (x, trackY, w, trackH, DriveTestTreeModel::Fade (color, theme.ControlBackground(), DriveSpeedGauge::kDimPercent));
    }

    //  A value past an end of the scale is in the band there.
    if (lit == nullptr && !m_graph.bands.empty())
    {
        lit = (m_graph.value < m_graph.bands.front().low) ? &m_graph.bands.front() : &m_graph.bands.back();
    }

    painter.OutlineRect (left, trackY, width, trackH, 1.0f, theme.Border());

    if (lit != nullptr)
    {
        x     = GetValueX (lit->low,  left, width);
        w     = GetValueX (lit->high, left, width) - x;
        color = DriveSpeedGauge::GetGlowColor (lit->health, theme);

        DxuiGlow::DrawHalo (painter, x, trackY, w, trackH, 0.0f, m_scaler.ToPxf (DriveSpeedGauge::kGlowSpreadDip), color, DriveSpeedGauge::kGlowStrength);
        painter.FillRect   (x, trackY, w, trackH, color);
        DxuiGlow::DrawBeam (painter, x, trackY, w, trackH, 0.0f, DriveSpeedGauge::kCoreArgb, DriveSpeedGauge::kCoreStrength);
    }

    x = std::clamp (valueX - markerW * kHalf, left, left + width - markerW);

    DxuiGlow::DrawHalo (painter, x, markerY, markerW, markerH, 0.0f, m_scaler.ToPxf (DriveSpeedGauge::kNeedleGlowDip), theme.Foreground(), DriveSpeedGauge::kNeedleStrength);
    painter.FillRect   (x, markerY, markerW, markerH, theme.Foreground());

    DrawLabel (text, m_graph.valueText, valueX, top, valueH, m_scaler.ToPxf (kValueFontDip), theme.Foreground());

    for (const DriveGraphTick & tick : m_graph.ticks)
    {
        DrawLabel (text, tick.text, GetValueX (tick.value, left, width), labelY, labelH, m_scaler.ToPxf (kLabelFontDip), theme.ForegroundMuted());
    }

    hr = text.DrawString (m_graph.lowText.c_str(), left, labelY, width, labelH, theme.ForegroundMuted(), m_scaler.ToPxf (kLabelFontDip), DxuiTheme::GetUiFace(),
                          DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = text.DrawString (m_graph.highText.c_str(), left, labelY, width, labelH, theme.ForegroundMuted(), m_scaler.ToPxf (kLabelFontDip), DxuiTheme::GetUiFace(),
                          DxuiTextHAlign::Right, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckGraphView::PaintStrip
//
////////////////////////////////////////////////////////////////////////////////

void DriveCheckGraphView::PaintStrip (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT          bounds = GetBounds();
    float         left   = (float) bounds.left;
    float         width  = (float) (bounds.right - bounds.left);
    float         gap    = m_scaler.ToPxf (kCellGapDip);
    float         cellH  = m_scaler.ToPxf (kCellHeightDip);
    float         radius = m_scaler.ToPxf (kCellRadiusDip);
    float         labelH = m_scaler.ToPxf (kLabelHeightDip);
    float         labelY = (float) bounds.bottom - labelH;
    float         count  = (float) m_graph.tracks.size();
    float         x      = 0.0f;
    float         end    = 0.0f;
    std::wstring  last;
    HRESULT       hr     = S_OK;



    if (m_graph.tracks.empty())
    {
        return;
    }

    last = std::to_wstring (m_graph.tracks.size() - 1);

    //  Cell edges are on whole pixels, so the gaps are all the same width.
    for (size_t track = 0; track < m_graph.tracks.size(); track++)
    {
        x   = std::round (left + (width + gap) * (float) track / count);
        end = std::round (left + (width + gap) * (float) (track + 1) / count) - gap;

        painter.FillRoundedRect (x, (float) bounds.top, end - x, cellH, radius, DriveTestTreeModel::GetHealthColor (m_graph.tracks[track], theme));
    }

    hr = text.DrawString (L"Track 0", left, labelY, width, labelH, theme.ForegroundMuted(), m_scaler.ToPxf (kLabelFontDip), DxuiTheme::GetUiFace(),
                          DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = text.DrawString (last.c_str(), left, labelY, width, labelH, theme.ForegroundMuted(), m_scaler.ToPxf (kLabelFontDip), DxuiTheme::GetUiFace(),
                          DxuiTextHAlign::Right, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckGraphView::DrawLabel
//
//  Text centered at a position on the bar, moved in when it would pass an end
//  of the graph.
//
////////////////////////////////////////////////////////////////////////////////

void DriveCheckGraphView::DrawLabel (IDxuiTextRenderer & text, const std::wstring & label, float centerX, float top, float height, float fontPx, uint32_t color)
{
    constexpr float  kHalf  = 0.5f;
    RECT             bounds = GetBounds();
    float            left   = (float) bounds.left;
    float            width  = (float) (bounds.right - bounds.left);
    float            labelW = 0.0f;
    float            labelH = 0.0f;
    float            x      = 0.0f;
    HRESULT          hr     = text.MeasureString (label.c_str(), fontPx, DxuiTheme::GetUiFace(), labelW, labelH);



    labelW = SUCCEEDED (hr) ? (std::min) (std::ceil (labelW) + 1.0f, width) : width;
    x      = std::clamp (centerX - labelW * kHalf, left, left + width - labelW);

    hr = text.DrawString (label.c_str(), x, top, labelW, height, color, fontPx, DxuiTheme::GetUiFace(),
                          DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);
}
