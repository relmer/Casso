#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/DriveCellTips.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedChart
//
//  The chart of the speed's readings over the speed gauge's bands, with a
//  tooltip for each reading: the speed, and the time from the start of the
//  test.
//
////////////////////////////////////////////////////////////////////////////////

class DriveSpeedChart : public DxuiStripChart, public IDriveTipCells
{
public:
    static constexpr int  kDimPercent = 10;
    static constexpr int  kLitPercent = 38;

    DriveSpeedChart();

    //  Lights the band the speed is in, the latest reading or a saved run's
    //  average, or no band with no reading.
    void  SetReading (bool hasReading, double rpm);

    //  Marks the lowest and highest speeds of the run, or nothing for an
    //  empty range.
    void  SetRange   (const SpeedRange & range);

    void  Layout         (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint          (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse        (const DxuiMouseEvent & ev) override { m_tips.HandleMouse (ev); return false; }
    bool  OnKey          (const DxuiKeyEvent & ev) override   { return m_tips.HandleKey (ev); }
    void  OnFocusChanged (bool isFocused) override            { m_tips.HandleFocus (isFocused, IsFocusCueVisible()); }

    std::wstring  GetAccessibleName () const override { return m_tips.GetSelectedText(); }

    DriveCellTips  & GetTips () { return m_tips; }

    int           GetTipCols () const override;
    int           GetTipRows () const override { return 1; }
    RECT          GetTipRect (int col, int row) const override;
    std::wstring  GetTipText (int col, int row) const override;

private:
    void  ApplyBands();

    DxuiDpiScaler  m_tipScaler;
    DriveCellTips  m_tips    { *this };
    int            m_litBand = -1;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveScanMap
//
//  The heat map of the quarter-track scan, with a tooltip for the position
//  under the pointer. The keyboard moves the heat map's selection, whose text
//  is in the label under it.
//
////////////////////////////////////////////////////////////////////////////////

class DriveScanMap : public DxuiHeatMap, public IDriveTipCells
{
public:
    using TextFn = std::function<std::wstring (int row, int col)>;

    void  SetTextFn (TextFn fn) { m_textFn = std::move (fn); }

    void  Layout  (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse (const DxuiMouseEvent & ev) override;

    DriveCellTips  & GetTips () { return m_tips; }

    int           GetTipCols () const override { return GetCols(); }
    int           GetTipRows () const override { return GetRows(); }
    RECT          GetTipRect (int col, int row) const override { return GetCellRect (row, col); }
    std::wstring  GetTipText (int col, int row) const override { return m_textFn ? m_textFn (row, col) : GetCellText (row, col); }

private:
    TextFn         m_textFn;
    DriveCellTips  m_tips { *this };
};
