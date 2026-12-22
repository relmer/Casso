#include "Pch.h"

#include "CassoExplorer/Window/DriveAlignmentChart.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"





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
        text += isMovingIn ? L"\nAfter moving in: " : L"\nAfter moving out: ";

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

    m_tips.PaintSelection (painter, theme);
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

        text.DrawString (isMovingIn ? L"After moving toward the hub" : L"After moving toward the edge", x + ring * 3.0f, (float) bounds.top, keyW, height,
                         theme.Foreground(), font, DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);

        x += keyW + ring * 3.0f;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentChart::PaintBands
//
//  The red band over the whole plot, the yellow one inside it, and the green
//  one in the middle.
//
////////////////////////////////////////////////////////////////////////////////

void DriveAlignmentChart::PaintBands (IDxuiPainter & painter, const IDxuiTheme & theme, const RECT & plot) const
{
    struct Band
    {
        double       limit;
        DriveHealth  health;
    };

    constexpr Band  kBands[] =
    {
        { (double) kRangeQuarters,           DriveHealth::Bad     },
        { AlignmentTest::kOffCenterRedLimit, DriveHealth::Warning },
        { AlignmentTest::kCenteredLimit,     DriveHealth::Good    },
    };
    float           left  = 0.0f;
    float           right = 0.0f;
    uint32_t        color = 0;



    for (const Band & band : kBands)
    {
        left  = GetErrorX (plot, -band.limit);
        right = GetErrorX (plot, band.limit);
        color = DriveTestTreeModel::Fade (DriveTestTreeModel::GetHealthColor (band.health, theme), theme.ControlBackground(), kBandPercent);

        painter.FillRect (left, (float) plot.top, right - left, (float) (plot.bottom - plot.top), color);
    }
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

    text.DrawString (L"Toward the edge", (float) plot.left, bottom + height, width, height, theme.ForegroundMuted(), font,
                     DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    text.DrawString (L"Head position error, in quarter tracks", (float) plot.left, bottom + height, width, height, theme.Foreground(), font,
                     DxuiTheme::GetUiFace(), DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    text.DrawString (L"Toward the hub", (float) plot.left, bottom + height, width, height, theme.ForegroundMuted(), font,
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
