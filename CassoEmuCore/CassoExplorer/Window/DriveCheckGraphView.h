#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveCheckGraph.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckGraphView
//
//  The graph on a check's tile. A bar has the value over its marker, the bands
//  with the one at the value lit, as on the speed gauge, and the limits under
//  them. A strip has a cell for each track, and the first and last track under
//  it. No input and no focus.
//
////////////////////////////////////////////////////////////////////////////////

class DriveCheckGraphView : public IDxuiControl
{
public:
    static constexpr int    kBarHeightDip    = 64;
    static constexpr int    kStripHeightDip  = 36;
    static constexpr float  kValueHeightDip  = 18.0f;
    static constexpr float  kValueGapDip     = 4.0f;
    static constexpr float  kValueFontDip    = 13.0f;
    static constexpr float  kLabelHeightDip  = 16.0f;
    static constexpr float  kLabelFontDip    = 11.0f;
    static constexpr float  kTrackHeightDip  = 10.0f;
    static constexpr float  kMarkerWidthDip  = 3.0f;
    static constexpr float  kMarkerDip       = 20.0f;
    static constexpr float  kCellHeightDip   = 16.0f;
    static constexpr float  kCellGapDip      = 1.0f;
    static constexpr float  kCellRadiusDip   = 1.0f;

    void  Set (const DriveCheckGraph & graph) { m_graph = graph; }

    //  The height of a kind of graph, or 0 for none.
    static int  GetHeightDip (DriveGraphKind kind);

    //  Where a value is on the bar, `width` pixels wide, clamped to its ends.
    float  GetValueX (double value, float left, float width) const;

    void  Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

    std::wstring        GetAccessibleName () const override { return m_graph.valueText; }
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Label; }

private:
    void  PaintBar   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme);
    void  PaintStrip (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme);
    void  DrawLabel  (IDxuiTextRenderer & text, const std::wstring & label, float centerX, float top, float height, float fontPx, uint32_t color);

    DxuiDpiScaler    m_scaler;
    DriveCheckGraph  m_graph;
};
