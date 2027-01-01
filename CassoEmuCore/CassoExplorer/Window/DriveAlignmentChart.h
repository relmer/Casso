#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/DriveCellTips.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentChart
//
//  The alignment test's result as one chart, with a legend above it. Each
//  row is a test track, and the x axis is the head's position error there in
//  quarter tracks, from -kRangeQuarters to +kRangeQuarters, with 0 centered
//  and positive toward the hub. The bands behind the rows are the limits of
//  the centering finding. The band with the result glows, and the others are
//  dimmed. A row has a dot for the error after the arm moved
//  in, toward the hub, and a ring for the error after it moved out, so the
//  dot is inside the ring where the head lands the same both ways. Each row
//  has a tooltip with its two errors.
//
////////////////////////////////////////////////////////////////////////////////

class DriveAlignmentChart : public IDxuiControl, public IDriveTipCells
{
public:
    static constexpr int    kRows             = (int) AlignmentTest::kTrackCount;
    static constexpr int    kRangeQuarters    = 2;
    static constexpr float  kRowHeightDip     = 18.0f;
    static constexpr float  kLegendHeightDip  = 22.0f;
    static constexpr float  kAxisHeightDip    = 16.0f;
    static constexpr float  kRowLabelWidthDip = 52.0f;
    static constexpr float  kFontDip          = 11.0f;
    static constexpr float  kDotDip           = 3.5f;
    static constexpr float  kRingDip          = 6.0f;
    static constexpr float  kRingLineDip      = 1.5f;
    static constexpr float  kKeyWidthDip      = 160.0f;
    static constexpr float  kGridDip          = 1.0f;
    static constexpr int    kDimPercent       = 10;
    static constexpr int    kLitPercent       = 38;
    static constexpr float  kGlowSpreadDip    = 14.0f;
    static constexpr float  kGlowStrength     = 0.45f;
    static constexpr int    kNoBand           = -1;

    DriveAlignmentChart();

    void  SetRun (const AlignmentRun & run);

    //  The height the chart, its legend, and its axis need, in DIPs.
    static float  GetHeightDip();

    //  The band the head's average error is in, from 0 for the red one at the
    //  left to 4 for the red one at the right. kNoBand for a disk that the test
    //  can't use.
    int  GetLitBand() const;

    //  "-2" to "+2", and "0" with no sign.
    static std::wstring  GetAxisLabel (int quarters);

    //  The head's position error at test track `index`, in quarter tracks,
    //  after the arm moved in or out, and false for a track not read.
    bool  TryGetError (size_t index, bool isMovingIn, double & outQuarters) const;

    void  Layout  (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse (const DxuiMouseEvent & ev) override { m_tips.HandleMouse (ev); return false; }
    bool  OnKey   (const DxuiKeyEvent & ev) override   { return m_tips.HandleKey (ev); }

    void  OnFocusChanged (bool isFocused) override { m_tips.HandleFocus (isFocused, IsFocusCueVisible()); }

    std::wstring  GetAccessibleName () const override { return m_tips.GetSelectedText(); }

    DriveCellTips  & GetTips () { return m_tips; }

    int           GetTipCols () const override { return 1; }
    int           GetTipRows () const override { return kRows; }
    RECT          GetTipRect (int col, int row) const override;
    std::wstring  GetTipText (int col, int row) const override;

private:
    RECT   GetPlotRect () const;
    float  GetErrorX   (const RECT & plot, double quarters) const;

    void  PaintLegend (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) const;
    void  PaintBands  (IDxuiPainter & painter, const IDxuiTheme & theme, const RECT & plot) const;
    void  PaintAxis   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const RECT & plot) const;
    void  PaintRow    (size_t index, IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const RECT & plot) const;
    void  PaintMark   (float x, float y, bool isMovingIn, IDxuiPainter & painter, const IDxuiTheme & theme) const;

    DxuiDpiScaler  m_scaler;
    AlignmentRun   m_run;
    DriveCellTips  m_tips { *this };
};
