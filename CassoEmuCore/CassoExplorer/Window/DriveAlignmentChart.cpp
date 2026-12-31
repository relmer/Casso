#include "Pch.h"

#include "CassoExplorer/Window/DriveAlignmentChart.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoExplorer/Window/DriveSpeedGauge.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentChart::DriveAlignmentChart
//
////////////////////////////////////////////////////////////////////////////////

DriveAlignmentChart::DriveAlignmentChart()
{
    AlignmentTest::InitRun (m_run);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentChart::SetRun
//
////////////////////////////////////////////////////////////////////////////////

void DriveAlignmentChart::SetRun (const AlignmentRun & run)
{
    m_run = run;

    m_tips.Update();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentChart::GetHeightDip
//
//  Two lines under the rows: the axis labels, and what the axis is.
//
////////////////////////////////////////////////////////////////////////////////

float DriveAlignmentChart::GetHeightDip()
{
    constexpr float  kAxisLines = 2.0f;



    return kLegendHeightDip + kRows * kRowHeightDip + kAxisLines * kAxisHeightDip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentChart::GetAxisLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveAlignmentChart::GetAxisLabel (int quarters)
{
    return quarters == 0 ? L"0" : std::format (L"{:+}", quarters);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentChart::TryGetError
//
////////////////////////////////////////////////////////////////////////////////

bool DriveAlignmentChart::TryGetError (size_t index, bool isMovingIn, double & outQuarters) const
{
    outQuarters = 0.0;

    return index < m_run.tracks.size() && AlignmentTest::TryGetTrackOffset (m_run.tracks[index], isMovingIn, outQuarters);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentChart::GetPlotRect
//
//  The rows, right of their labels.
//
////////////////////////////////////////////////////////////////////////////////

RECT DriveAlignmentChart::GetPlotRect() const
{
    RECT  plot = GetBounds();



    plot.left  += (LONG) m_scaler.ToPxf (kRowLabelWidthDip);
    plot.top   += (LONG) m_scaler.ToPxf (kLegendHeightDip);
    plot.bottom = plot.top + (LONG) m_scaler.ToPxf (kRows * kRowHeightDip);

    return plot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentChart::GetErrorX
//
//  An error past the range is at the plot's edge.
//
////////////////////////////////////////////////////////////////////////////////

float DriveAlignmentChart::GetErrorX (const RECT & plot, double quarters) const
{
    double  inRange = std::clamp (quarters, (double) -kRangeQuarters, (double) kRangeQuarters);
    double  share   = (inRange + kRangeQuarters) / (2.0 * kRangeQuarters);



    return (float) plot.left + (float) share * (float) (plot.right - plot.left);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentChart::GetTipRect
//
//  A row of the plot.
//
////////////////////////////////////////////////////////////////////////////////

RECT DriveAlignmentChart::GetTipRect (int col, int row) const
{
    RECT   plot = GetPlotRect();
    float  rowH = m_scaler.ToPxf (kRowHeightDip);
    float  top  = (float) plot.top + (float) row * rowH;



    UNREFERENCED_PARAMETER (col);

    return RECT { plot.left, (LONG) top, plot.right, (LONG) (top + rowH) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentChart::GetTipText
//
//  The arm moves a quarter track at a time, so an error between two quarter
//  tracks is an estimate, given to a tenth.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveAlignmentChart::GetTipText (int col, int row) const
{
    constexpr double  kLeastShown = 0.05;
    std::wstring      text        = std::format (L"Track {}", AlignmentTest::kTestTracks[(size_t) row]);
    double            quarters    = 0.0;



    UNREFERENCED_PARAMETER (col);

    for (bool isMovingIn : { true, false })
    {
        text += isMovingIn ? L"\nAfter moving inward: " : L"\nAfter moving outward: ";

        if (!TryGetError ((size_t) row, isMovingIn, quarters))
        {
            text += L"not read";
        }
        else if (std::fabs (quarters) < kLeastShown)
        {
            text += L"centered";
        }
        else
        {
            text += std::format (L"about {:+.1f} quarter tracks", quarters);
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentChart::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DriveAlignmentChart::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_scaler = scaler;

    m_tips.Layout (scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentChart::Paint
//
//  Track 0 at the top, in the order of AlignmentTest::kTestTracks.
//
////////////////////////////////////////////////////////////////////////////////

void DriveAlignmentChart::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT  plot = GetPlotRect();



    if (!IsVisible() || plot.right <= plot.left)
    {
        return;
    }

    PaintLegend (painter, text, theme);
    PaintBands  (painter, theme, plot);
    PaintAxis   (painter, text, theme, plot);

    for (size_t index = 0; index < AlignmentTest::kTrackCount; index++)
    {
        PaintRow (index, painter, text, theme, plot);
    }

    m_tips.PaintSelection (painter, theme, IsFocusCueVisible());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentChart::PaintLegend
//
//  The two marks, each with its direction.
//
////////////////////////////////////////////////////////////////////////////////

void DriveAlignmentChart::PaintLegend (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) const
{
    RECT   bounds = GetBounds();
    float  font   = m_scaler.ToPxf (kFontDip);
    float  height = m_scaler.ToPxf (kLegendHeightDip);
    float  keyW   = m_scaler.ToPxf (kKeyWidthDip);
    float  ring   = m_scaler.ToPxf (kRingDip);
    float  x      = (float) bounds.left + m_scaler.ToPxf (kRowLabelWidthDip);



    for (bool isMovingIn : { true, false })
    {
        PaintMark (x + ring, (float) bounds.top + height / 2.0f, isMovingIn, painter, theme);

        text.DrawString (isMovingIn ? L"After moving inward" : L"After moving outward", x + ring * 3.0f, (float) bounds.top, keyW, height,
                         theme.Foreground(), font, DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);

        x += keyW + ring * 3.0f;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentChart::GetLitBand
//
////////////////////////////////////////////////////////////////////////////////

int DriveAlignmentChart::GetLitBand() const
{
    constexpr int    kCenterBand = 2;
    AlignmentResult  result;
    int              steps       = 0;



    AlignmentTest::Evaluate (m_run, result);

    const AlignFinding  & centering = result.findings[(size_t) AlignFindingKind::Centering];

    if (!result.isUsable || !centering.isMeasured)
    {
        return kNoBand;
    }

    steps = centering.level == AlignLevel::Green ? 0 : centering.level == AlignLevel::Yellow ? 1 : 2;

    return centering.quarterSteps < 0.0 ? kCenterBand - steps : kCenterBand + steps;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentChart::PaintBands
//
//  Green in the middle, yellow at each side of it, and red outside. The light of
//  the band with the result is over the edges of the ones beside it.
//
////////////////////////////////////////////////////////////////////////////////

void DriveAlignmentChart::PaintBands (IDxuiPainter & painter, const IDxuiTheme & theme, const RECT & plot) const
{
    struct Band
    {
        double       low;
        double       high;
        DriveHealth  health;
    };

    constexpr Band  kBands[] =
    {
        { (double) -kRangeQuarters,           -AlignmentTest::kOffCenterRedLimit, DriveHealth::Bad     },
        { -AlignmentTest::kOffCenterRedLimit, -AlignmentTest::kCenteredLimit,     DriveHealth::Warning },
        { -AlignmentTest::kCenteredLimit,     AlignmentTest::kCenteredLimit,      DriveHealth::Good    },
        { AlignmentTest::kCenteredLimit,      AlignmentTest::kOffCenterRedLimit,  DriveHealth::Warning },
        { AlignmentTest::kOffCenterRedLimit,  (double) kRangeQuarters,            DriveHealth::Bad     },
    };
    int             lit    = GetLitBand();
    float           top    = (float) plot.top;
    float           height = (float) (plot.bottom - plot.top);
    float           left   = 0.0f;
    float           width  = 0.0f;
    uint32_t        color  = 0;



    for (const Band & band : kBands)
    {
        left  = GetErrorX (plot, band.low);
        width = GetErrorX (plot, band.high) - left;
        color = DriveTestTreeModel::Fade (DriveTestTreeModel::GetHealthColor (band.health, theme), theme.ControlBackground(), kDimPercent);

        painter.FillRect (left, top, width, height, color);
    }

    if (lit == kNoBand)
    {
        return;
    }

    left  = GetErrorX (plot, kBands[lit].low);
    width = GetErrorX (plot, kBands[lit].high) - left;
    color = DriveSpeedGauge::GetGlowColor (kBands[lit].health, theme);

    painter.PushClipRect ((float) plot.left, top, (float) (plot.right - plot.left), height);

    DxuiGlow::DrawHalo (painter, left, top, width, height, 0.0f, m_scaler.ToPxf (kGlowSpreadDip), color, kGlowStrength);
    painter.FillRect   (left, top, width, height, DriveTestTreeModel::Fade (color, theme.ControlBackground(), kLitPercent));

    painter.PopClipRect();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentChart::PaintAxis
//
//  A line and a label at each quarter track, and what the axis is under them.
//
////////////////////////////////////////////////////////////////////////////////

void DriveAlignmentChart::PaintAxis (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const RECT & plot) const
{
    float  font   = m_scaler.ToPxf (kFontDip);
    float  height = m_scaler.ToPxf (kAxisHeightDip);
    float  line   = m_scaler.ToPxf (kGridDip);
    float  width  = (float) (plot.right - plot.left);
    float  labelW = width / (2.0f * kRangeQuarters);
    float  bottom = (float) plot.bottom;



    for (int quarters = -kRangeQuarters; quarters <= kRangeQuarters; quarters++)
    {
        float           x      = GetErrorX (plot, quarters);
        bool            isLow  = quarters == -kRangeQuarters;
        bool            isHigh = quarters == kRangeQuarters;
        DxuiTextHAlign  align  = isLow ? DxuiTextHAlign::Left : isHigh ? DxuiTextHAlign::Right : DxuiTextHAlign::Center;
        float           labelX = isLow ? x : isHigh ? x - labelW : x - labelW / 2.0f;



        painter.DrawLine (x, (float) plot.top, x, bottom, line, quarters == 0 ? theme.Foreground() : theme.Border());

        text.DrawString (GetAxisLabel (quarters).c_str(), labelX, bottom, labelW, height, theme.ForegroundMuted(), font,
                         DxuiTheme::GetUiFace(), align, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    }

    text.DrawString (L"Outward", (float) plot.left, bottom + height, width, height, theme.ForegroundMuted(), font,
                     DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    text.DrawString (L"Head position error, in quarter tracks", (float) plot.left, bottom + height, width, height, theme.Foreground(), font,
                     DxuiTheme::GetUiFace(), DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    text.DrawString (L"Inward", (float) plot.left, bottom + height, width, height, theme.ForegroundMuted(), font,
                     DxuiTheme::GetUiFace(), DxuiTextHAlign::Right, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentChart::PaintRow
//
//  The track's label, and a mark for each direction it was read in.
//
////////////////////////////////////////////////////////////////////////////////

void DriveAlignmentChart::PaintRow (size_t index, IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const RECT & plot) const
{
    RECT    bounds   = GetBounds();
    float   rowH     = m_scaler.ToPxf (kRowHeightDip);
    float   top      = (float) plot.top + (float) index * rowH;
    double  quarters = 0.0;



    text.DrawString (std::format (L"Track {}", AlignmentTest::kTestTracks[index]).c_str(), (float) bounds.left, top, (float) (plot.left - bounds.left), rowH,
                     theme.ForegroundMuted(), m_scaler.ToPxf (kFontDip), DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);

    for (bool isMovingIn : { true, false })
    {
        if (TryGetError (index, isMovingIn, quarters))
        {
            PaintMark (GetErrorX (plot, quarters), top + rowH / 2.0f, isMovingIn, painter, theme);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentChart::PaintMark
//
//  A dot for moving in, and a ring for moving out.
//
////////////////////////////////////////////////////////////////////////////////

void DriveAlignmentChart::PaintMark (float x, float y, bool isMovingIn, IDxuiPainter & painter, const IDxuiTheme & theme) const
{
    float  ring = m_scaler.ToPxf (kRingDip);



    if (isMovingIn)
    {
        painter.FillCircle (x, y, m_scaler.ToPxf (kDotDip), theme.Foreground());
    }
    else
    {
        painter.OutlineRoundedRect (x - ring, y - ring, ring * 2.0f, ring * 2.0f, ring, m_scaler.ToPxf (kRingLineDip), theme.Foreground());
    }
}
