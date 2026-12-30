#include "Pch.h"

#include "CassoExplorer/Window/DriveTipCharts.h"
#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoExplorer/Window/DriveSpeedGauge.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedChart::DriveSpeedChart
//
////////////////////////////////////////////////////////////////////////////////

DriveSpeedChart::DriveSpeedChart()
{
    ApplyBands();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedChart::SetReading
//
//  A reading in the same band doesn't repaint the chart.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSpeedChart::SetReading (bool hasReading, double rpm)
{
    int  band = hasReading ? DriveSpeedGauge::GetSpeedBand (rpm) : DriveSpeedGauge::kNoBand;



    if (band != m_litBand)
    {
        m_litBand = band;
        ApplyBands();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedChart::SetRange
//
////////////////////////////////////////////////////////////////////////////////

void DriveSpeedChart::SetRange (const SpeedRange & range)
{
    std::vector<Mark>  marks;



    if (range.IsRecorded())
    {
        marks.push_back (Mark { range.highest, std::format (L"High {:.1f}", range.highest), true  });
        marks.push_back (Mark { range.lowest,  std::format (L"Low {:.1f}",  range.lowest),  false });
    }

    SetMarks (std::move (marks));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedChart::ApplyBands
//
////////////////////////////////////////////////////////////////////////////////

void DriveSpeedChart::ApplyBands()
{
    SetBands (DriveSpeedGauge::GetSpeedBands (DriveTestPageModel::kGaugeLowRpm, DriveTestPageModel::kGaugeHighRpm, m_litBand, kDimPercent, kLitPercent));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedChart::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DriveSpeedChart::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    DxuiStripChart::Layout (boundsPx, scaler);

    m_tipScaler = scaler;

    m_tips.Layout (scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedChart::Paint
//
////////////////////////////////////////////////////////////////////////////////

void DriveSpeedChart::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    DxuiStripChart::Paint (painter, text, theme);

    if (IsVisible())
    {
        m_tips.PaintSelection (painter, theme, IsFocusCueVisible());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedChart::GetTipCols
//
////////////////////////////////////////////////////////////////////////////////

int DriveSpeedChart::GetTipCols() const
{
    return (int) GetSamples().size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedChart::GetTipRect
//
//  The chart's height, from halfway to the reading before to halfway to the
//  one after, so the pointer is always on the nearest reading.
//
////////////////////////////////////////////////////////////////////////////////

RECT DriveSpeedChart::GetTipRect (int col, int) const
{
    const std::deque<Sample>  & samples = GetSamples();
    RECT                        bounds  = GetBounds();
    float                       inset   = m_tipScaler.ToPxf (kInsetDip);
    float                       left    = (float) bounds.left + inset;
    float                       width   = (float) (bounds.right - bounds.left) - 2.0f * inset;
    size_t                      at      = (size_t) col;
    size_t                      before  = (at > 0) ? at - 1 : at;
    size_t                      after   = (std::min) (at + 1, samples.size() - 1);
    float                       x       = GetTimeX (samples[at].timeMs,     samples.back().timeMs, left, width);
    float                       prevX   = GetTimeX (samples[before].timeMs, samples.back().timeMs, left, width);
    float                       nextX   = GetTimeX (samples[after].timeMs,  samples.back().timeMs, left, width);



    return RECT { (LONG) ((prevX + x) / 2.0f), bounds.top, (LONG) std::ceil ((x + nextX) / 2.0f), bounds.bottom };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedChart::GetTipText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveSpeedChart::GetTipText (int col, int) const
{
    const Sample  & sample = GetSamples()[(size_t) col];



    return std::format (L"{}\n{:.1f} seconds", DriveTestPageModel::FormatRpm (sample.value), (double) sample.timeMs / 1000.0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveScanMap::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DriveScanMap::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    DxuiHeatMap::Layout (boundsPx, scaler);

    m_tips.Layout (scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveScanMap::Paint
//
//  The heat map draws its selection. PaintSelection sets the tip's colors.
//
////////////////////////////////////////////////////////////////////////////////

void DriveScanMap::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    DxuiHeatMap::Paint (painter, text, theme);

    m_tips.PaintSelection (painter, theme, IsFocusCueVisible());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveScanMap::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool DriveScanMap::OnMouse (const DxuiMouseEvent & ev)
{
    m_tips.HandleMouse (ev);

    return DxuiHeatMap::OnMouse (ev);
}
