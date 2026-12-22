#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/DriveCellTips.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentCharts
//
//  The alignment test's reads as a chart for each test track, in two
//  columns, with a legend above them. A chart has the read positions along
//  its x axis, five from half a track below the track to half a track above
//  it, and the strength of the read up its y axis, from 0 to 1. One line is
//  the reads after the arm came up to each position, and the other the reads
//  after it came down. A read not made is a gap. Each position of a chart has
//  a tooltip with the strength of its two reads.
//
////////////////////////////////////////////////////////////////////////////////

class DriveAlignmentCharts : public IDxuiControl, public IDriveTipCells
{
public:
    static constexpr int    kColumns          = 2;
    static constexpr int    kRows             = (int) AlignmentTest::kTrackCount / kColumns;
    static constexpr float  kCellHeightDip    = 104.0f;
    static constexpr float  kCellGapDip       = 12.0f;
    static constexpr float  kLegendHeightDip  = 22.0f;
    static constexpr float  kTitleHeightDip   = 16.0f;
    static constexpr float  kXLabelHeightDip  = 14.0f;
    static constexpr float  kYLabelWidthDip   = 14.0f;
    static constexpr float  kXLabelEdgeDip    = 14.0f;
    static constexpr float  kFontDip          = 11.0f;
    static constexpr float  kLineDip          = 1.5f;
    static constexpr float  kPointDip         = 3.0f;
    static constexpr float  kKeyLengthDip     = 20.0f;
    static constexpr float  kKeyWidthDip      = 96.0f;
    static constexpr float  kGridDip          = 1.0f;

    DriveAlignmentCharts();

    void  SetRun (const AlignmentRun & run);

    //  The height the charts and the legend need, in DIPs.
    static float  GetHeightDip();

    //  The label of the x axis position at `offset`, 0 to 4: "-1/2", "-1/4",
    //  "0", "+1/4", and "+1/2".
    static std::wstring  GetPositionLabel (size_t offset);

    //  The strength of the read of the chart for test track `index` at
    //  `offset`, from below or from above, and false for a read not made.
    bool  TryGetStrength (size_t index, size_t offset, bool isFromAbove, float & outStrength) const;

    void  Layout  (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse (const DxuiMouseEvent & ev) override { m_tips.HandleMouse (ev); return false; }
    bool  OnKey   (const DxuiKeyEvent & ev) override   { return m_tips.HandleKey (ev); }

    void  OnFocusChanged (bool isFocused) override { m_tips.HandleFocus (isFocused); }

    std::wstring  GetAccessibleName () const override { return m_tips.GetSelectedText(); }

    DriveCellTips  & GetTips () { return m_tips; }

    int           GetTipCols () const override;
    int           GetTipRows () const override;
    RECT          GetTipRect (int col, int row) const override;
    std::wstring  GetTipText (int col, int row) const override;

private:
    void  PaintLegend (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme);
    void  PaintChart  (size_t index, const RECT & cell, IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme);
    void  PaintSeries (size_t index, bool isFromAbove, float x, float y, float width, float height, uint32_t color, IDxuiPainter & painter);

    DxuiDpiScaler  m_scaler;
    AlignmentRun   m_run;
    DriveCellTips  m_tips { *this };
};
