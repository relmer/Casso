#include "Pch.h"

#include "CassoExplorer/Window/DriveAlignmentCharts.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentCharts::DriveAlignmentCharts
//
////////////////////////////////////////////////////////////////////////////////

DriveAlignmentCharts::DriveAlignmentCharts()
{
    AlignmentTest::InitRun (m_run);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentCharts::SetRun
//
////////////////////////////////////////////////////////////////////////////////

void DriveAlignmentCharts::SetRun (const AlignmentRun & run)
{
    m_run = run;

    m_tips.Update();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentCharts::GetHeightDip
//
////////////////////////////////////////////////////////////////////////////////

float DriveAlignmentCharts::GetHeightDip()
{
    return kLegendHeightDip + kRows * (kCellHeightDip + kCellGapDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentCharts::GetPositionLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveAlignmentCharts::GetPositionLabel (size_t offset)
{
    static const std::array<const wchar_t *, AlignTrack::kOffsetCount>  kLabels = { L"-1/2", L"-1/4", L"0", L"+1/4", L"+1/2" };



    return offset < kLabels.size() ? kLabels[offset] : L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentCharts::TryGetStrength
//
////////////////////////////////////////////////////////////////////////////////

bool DriveAlignmentCharts::TryGetStrength (size_t index, size_t offset, bool isFromAbove, float & outStrength) const
{
    bool  isMade = false;



    outStrength = 0.0f;

    if (index < m_run.tracks.size() && offset < AlignTrack::kOffsetCount)
    {
        const AlignRead  & read = isFromAbove ? m_run.tracks[index].fromAbove[offset] : m_run.tracks[index].fromBelow[offset];



        isMade = read.isMade;

        if (isMade)
        {
            outStrength = AlignmentTest::GetStrength (read);
        }
    }

    return isMade;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentCharts::GetTipCols
//
//  A cell is a position of a chart, so a row of charts is a row of cells.
//
////////////////////////////////////////////////////////////////////////////////

int DriveAlignmentCharts::GetTipCols() const
{
    return kColumns * (int) AlignTrack::kOffsetCount;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentCharts::GetTipRows
//
////////////////////////////////////////////////////////////////////////////////

int DriveAlignmentCharts::GetTipRows() const
{
    return kRows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentCharts::GetTipRect
//
//  The plot's height, and half a step to each side of the position, less what
//  is outside the plot.
//
////////////////////////////////////////////////////////////////////////////////

RECT DriveAlignmentCharts::GetTipRect (int col, int row) const
{
    constexpr int  kOffsets = (int) AlignTrack::kOffsetCount;
    RECT           bounds   = GetBounds();
    float          gap      = m_scaler.ToPxf (kCellGapDip);
    float          chartW   = ((float) (bounds.right - bounds.left) - gap * (kColumns - 1)) / kColumns;
    float          plotX    = (float) bounds.left + (float) (col / kOffsets) * (chartW + gap) + m_scaler.ToPxf (kYLabelWidthDip);
    float          plotW    = chartW - m_scaler.ToPxf (kYLabelWidthDip + kXLabelEdgeDip);
    float          titleH   = m_scaler.ToPxf (kTitleHeightDip);
    float          chartH   = m_scaler.ToPxf (kCellHeightDip);
    float          top      = (float) bounds.top + m_scaler.ToPxf (kLegendHeightDip) + (float) row * (chartH + gap) + titleH;
    float          height   = chartH - titleH - m_scaler.ToPxf (kXLabelHeightDip);
    float          stepW    = plotW / (float) (kOffsets - 1);
    float          center   = plotX + (float) (col % kOffsets) * stepW;



    return RECT { (LONG) (std::max) (plotX, center - stepW / 2.0f), (LONG) top, (LONG) (std::min) (plotX + plotW, center + stepW / 2.0f), (LONG) (top + height) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentCharts::GetTipText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveAlignmentCharts::GetTipText (int col, int row) const
{
    size_t        offset   = (size_t) col % AlignTrack::kOffsetCount;
    size_t        index    = (size_t) row * kColumns + (size_t) col / AlignTrack::kOffsetCount;
    std::wstring  text     = std::format (L"Track {}, position {}", AlignmentTest::kTestTracks[index], GetPositionLabel (offset));
    float         strength = 0.0f;



    for (bool isFromAbove : { false, true })
    {
        text += isFromAbove ? L"\nFrom above: " : L"\nFrom below: ";
        text += TryGetStrength (index, offset, isFromAbove, strength) ? std::format (L"{:.2f}", strength) : L"not read";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentCharts::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DriveAlignmentCharts::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_scaler = scaler;

    m_tips.Layout (scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentCharts::Paint
//
//  The legend, then a chart in each cell: the cells fill the bounds under
//  the legend, a track to a cell in the order of AlignmentTest::kTestTracks,
//  across and then down.
//
////////////////////////////////////////////////////////////////////////////////

void DriveAlignmentCharts::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT   bounds  = GetBounds();
    float  gap     = m_scaler.ToPxf (kCellGapDip);
    float  legendH = m_scaler.ToPxf (kLegendHeightDip);
    float  cellW   = ((float) (bounds.right - bounds.left) - gap * (kColumns - 1)) / kColumns;
    float  cellH   = m_scaler.ToPxf (kCellHeightDip);
    RECT   cell    = {};



    if (!IsVisible() || cellW <= 0.0f)
    {
        return;
    }

    PaintLegend (painter, text, theme);

    for (size_t index = 0; index < AlignmentTest::kTrackCount; index++)
    {
        cell.left   = bounds.left + (LONG) (((float) (index % kColumns)) * (cellW + gap));
        cell.top    = bounds.top + (LONG) (legendH + ((float) (index / kColumns)) * (cellH + gap));
        cell.right  = cell.left + (LONG) cellW;
        cell.bottom = cell.top + (LONG) cellH;

        PaintChart (index, cell, painter, text, theme);
    }

    m_tips.PaintSelection (painter, theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentCharts::PaintLegend
//
//  A sample of each line with its name, and what the axes are.
//
////////////////////////////////////////////////////////////////////////////////

void DriveAlignmentCharts::PaintLegend (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT   bounds  = GetBounds();
    float  font    = m_scaler.ToPxf (kFontDip);
    float  height  = m_scaler.ToPxf (kLegendHeightDip);
    float  keyLen  = m_scaler.ToPxf (kKeyLengthDip);
    float  keyW    = m_scaler.ToPxf (kKeyWidthDip);
    float  line    = m_scaler.ToPxf (kLineDip);
    float  x       = (float) bounds.left;
    float  midY    = (float) bounds.top + height / 2.0f;



    painter.DrawLine (x, midY, x + keyLen, midY, line, theme.Accent());
    text.DrawString (L"From below", x + keyLen + 4.0f, (float) bounds.top, keyW, height, theme.Foreground(), font,
                     DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);

    x += keyLen + keyW;

    painter.DrawLine (x, midY, x + keyLen, midY, line, theme.WarningAccent());
    text.DrawString (L"From above", x + keyLen + 4.0f, (float) bounds.top, keyW, height, theme.Foreground(), font,
                     DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);

    x += keyLen + keyW;

    text.DrawString (L"Read strength, 0 to 1, by position in tracks", x, (float) bounds.top, (float) bounds.right - x, height, theme.ForegroundMuted(), font,
                     DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentCharts::PaintChart
//
//  The track's title, a box for the plot with a line at the middle of the
//  strength, the position labels under it and the ends of the strength
//  beside it, and the two lines. The last position label is centered on the
//  plot's right edge, so the plot ends kXLabelEdgeDip inside the cell.
//
////////////////////////////////////////////////////////////////////////////////

void DriveAlignmentCharts::PaintChart (size_t index, const RECT & cell, IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    float  font     = m_scaler.ToPxf (kFontDip);
    float  titleH   = m_scaler.ToPxf (kTitleHeightDip);
    float  xLabelH  = m_scaler.ToPxf (kXLabelHeightDip);
    float  yLabelW  = m_scaler.ToPxf (kYLabelWidthDip);
    float  grid     = m_scaler.ToPxf (kGridDip);
    float  plotX    = (float) cell.left + yLabelW;
    float  plotY    = (float) cell.top + titleH;
    float  plotW    = (float) (cell.right - cell.left) - yLabelW - m_scaler.ToPxf (kXLabelEdgeDip);
    float  plotH    = (float) (cell.bottom - cell.top) - titleH - xLabelH;
    float  stepW    = plotW / (float) (AlignTrack::kOffsetCount - 1);
    int    track    = AlignmentTest::kTestTracks[index];



    text.DrawString (std::format (L"Track {}", track).c_str(), (float) cell.left, (float) cell.top, plotW, titleH, theme.Foreground(), font,
                     DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::SemiBold, false);

    painter.FillRect    (plotX, plotY, plotW, plotH, theme.ControlBackground());
    painter.OutlineRect (plotX, plotY, plotW, plotH, grid, theme.Border());
    painter.DrawLine    (plotX, plotY + plotH / 2.0f, plotX + plotW, plotY + plotH / 2.0f, grid, theme.Border());

    text.DrawString (L"1", (float) cell.left, plotY, yLabelW, font * 1.5f, theme.ForegroundMuted(), font,
                     DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Top, DxuiFontWeight::Normal, false);
    text.DrawString (L"0", (float) cell.left, plotY + plotH - font * 1.5f, yLabelW, font * 1.5f, theme.ForegroundMuted(), font,
                     DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Bottom, DxuiFontWeight::Normal, false);

    for (size_t offset = 0; offset < AlignTrack::kOffsetCount; offset++)
    {
        text.DrawString (GetPositionLabel (offset).c_str(), plotX + (float) offset * stepW - stepW / 2.0f, plotY + plotH, stepW, xLabelH, theme.ForegroundMuted(), font,
                         DxuiTheme::GetUiFace(), DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    }

    PaintSeries (index, false, plotX, plotY, plotW, plotH, theme.Accent(),        painter);
    PaintSeries (index, true,  plotX, plotY, plotW, plotH, theme.WarningAccent(), painter);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAlignmentCharts::PaintSeries
//
//  A point for each read made, and a line to the previous read when that was
//  made too.
//
////////////////////////////////////////////////////////////////////////////////

void DriveAlignmentCharts::PaintSeries (size_t index, bool isFromAbove, float x, float y, float width, float height, uint32_t color, IDxuiPainter & painter)
{
    float  stepW      = width / (float) (AlignTrack::kOffsetCount - 1);
    float  line       = m_scaler.ToPxf (kLineDip);
    float  radius     = m_scaler.ToPxf (kPointDip);
    float  strength   = 0.0f;
    float  px         = 0.0f;
    float  py         = 0.0f;
    float  prevX      = 0.0f;
    float  prevY      = 0.0f;
    bool   hasPrev    = false;



    for (size_t offset = 0; offset < AlignTrack::kOffsetCount; offset++)
    {
        if (!TryGetStrength (index, offset, isFromAbove, strength))
        {
            hasPrev = false;
            continue;
        }

        px = x + (float) offset * stepW;
        py = y + height - strength * height;

        if (hasPrev)
        {
            painter.DrawLine (prevX, prevY, px, py, line, color);
        }

        painter.FillCircle (px, py, radius, color);

        prevX   = px;
        prevY   = py;
        hasPrev = true;
    }
}
