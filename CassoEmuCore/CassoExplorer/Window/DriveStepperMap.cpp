#include "Pch.h"

#include "CassoExplorer/Window/DriveStepperMap.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveStepperMap::DriveStepperMap
//
////////////////////////////////////////////////////////////////////////////////

DriveStepperMap::DriveStepperMap()
{
    StepperTest::InitRun (m_run);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveStepperMap::SetRun
//
////////////////////////////////////////////////////////////////////////////////

void DriveStepperMap::SetRun (const StepperRun & run)
{
    m_run = run;

    m_tips.Update();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveStepperMap::GetCellHealth
//
//  Untested outside the map.
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DriveStepperMap::GetCellHealth (int track, int quarter) const
{
    int          position = track * StepperTest::kPositionsPerTrack + quarter;
    bool         isInMap  = track >= 0 && track < StepperTest::kTrackCount && quarter >= 0 && quarter < StepperTest::kPositionsPerTrack;
    DriveHealth  health   = DriveHealth::Untested;



    if (isInMap && (size_t) position < m_run.positions.size() && m_run.positions[(size_t) position].isTested)
    {
        health = DriveTestTreeModel::GetStepHealth (m_run.positions[(size_t) position]);
    }
    else if (isInMap && quarter == 0 && (size_t) track < m_run.tracks.size())
    {
        health = DriveTestTreeModel::GetStepHealth (m_run.tracks[(size_t) track]);
    }

    return health;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveStepperMap::GetRowLabel
//
//  ".00" for a whole track, and the quarter after it for the rest.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveStepperMap::GetRowLabel (int quarter)
{
    return std::format (L".{:02}", quarter * 100 / StepperTest::kPositionsPerTrack);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveStepperMap::GetTipCols
//
////////////////////////////////////////////////////////////////////////////////

int DriveStepperMap::GetTipCols() const
{
    return StepperTest::kTrackCount;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveStepperMap::GetTipRows
//
////////////////////////////////////////////////////////////////////////////////

int DriveStepperMap::GetTipRows() const
{
    return StepperTest::kPositionsPerTrack;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveStepperMap::GetTipRect
//
//  The cell as Paint draws it, with the gap after it.
//
////////////////////////////////////////////////////////////////////////////////

RECT DriveStepperMap::GetTipRect (int col, int row) const
{
    RECT   bounds = GetBounds();
    float  left   = (float) bounds.left + m_scaler.ToPx ((int) kRowLabelDip);
    float  top    = (float) bounds.top + m_scaler.ToPx ((int) kColLabelDip);
    float  gap    = (float) (std::max) (1, m_scaler.ToPx ((int) kGapDip));
    float  cellW  = floorf (((float) bounds.right - left + gap) / StepperTest::kTrackCount);
    float  cellH  = floorf (((float) bounds.bottom - m_scaler.ToPx ((int) kLegendDip) - top + gap) / StepperTest::kPositionsPerTrack);



    return RECT { (LONG) (left + col * cellW), (LONG) (top + row * cellH), (LONG) (left + (col + 1) * cellW), (LONG) (top + (row + 1) * cellH) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveStepperMap::GetTipText
//
//  The position and its health, then the reads made there.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveStepperMap::GetTipText (int col, int row) const
{
    size_t              position   = (size_t) (col * StepperTest::kPositionsPerTrack + row);
    bool                isPosition = position < m_run.positions.size() && m_run.positions[position].isTested;
    bool                isTrack    = !isPosition && row == 0 && (size_t) col < m_run.tracks.size() && m_run.tracks[(size_t) col].isTested;
    const StepResult  * result     = isPosition ? &m_run.positions[position] : isTrack ? &m_run.tracks[(size_t) col] : nullptr;
    std::wstring        text       = std::format (L"Track {}{}: ", col, GetRowLabel (row));



    if (result == nullptr)
    {
        return text + L"not tested";
    }

    text += DriveTestTreeModel::GetHealthText (GetCellHealth (col, row));
    text += FormatReads (L"After moving outward", result->fromAbove);

    if (isPosition)
    {
        text += FormatReads (L"After moving inward", result->fromBelow);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveStepperMap::FormatReads
//
//  A heading and a line for each read made: the good address fields, and the
//  position most of them were written for.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveStepperMap::FormatReads (const wchar_t * heading, const std::array<StepRead, 3> & reads)
{
    static constexpr std::array<const wchar_t *, 3>  kPlaces = { L"1 quarter track outward", L"On the position", L"1 quarter track inward" };
    std::wstring                                     text;



    for (size_t index = 0; index < reads.size(); index++)
    {
        const StepRead  & read = reads[index];



        if (!read.isMade)
        {
            continue;
        }

        text += std::format (L"\n   {}: {} address {}", kPlaces[index], read.goodFields, read.goodFields == 1 ? L"field" : L"fields");

        if (read.goodFields > 0 && read.position != StepRead::kNoPosition)
        {
            text += std::format (L" from track {}{}", read.position / StepperTest::kPositionsPerTrack, GetRowLabel (read.position % StepperTest::kPositionsPerTrack));
        }
    }

    return text.empty() ? text : std::format (L"\n{}:", heading) + text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveStepperMap::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DriveStepperMap::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_scaler = scaler;

    m_tips.Layout (scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveStepperMap::Paint
//
//  The cells fill the bounds less the labels and the legend, a whole number of pixels from
//  one to the next so every gap is the same; track 0 on the left and the
//  whole track at the top.
//
////////////////////////////////////////////////////////////////////////////////

void DriveStepperMap::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT         bounds = GetBounds();
    float        gap    = (float) (std::max) (1, m_scaler.ToPx ((int) kGapDip));
    float        rowW   = (float) m_scaler.ToPx ((int) kRowLabelDip);
    float        colH   = (float) m_scaler.ToPx ((int) kColLabelDip);
    float        font   = m_scaler.ToPxf (kFontDip);
    float        left   = (float) bounds.left + rowW;
    float        top    = (float) bounds.top + colH;
    float        cellW  = floorf (((float) bounds.right - left + gap) / StepperTest::kTrackCount);
    float        cellH  = floorf (((float) bounds.bottom - m_scaler.ToPx ((int) kLegendDip) - top + gap) / StepperTest::kPositionsPerTrack);
    float        radius = m_scaler.ToPxf (kRadiusDip);
    float        x      = 0.0f;
    float        y      = 0.0f;
    DriveHealth  health = DriveHealth::Untested;
    RECT         cell   = {};
    uint32_t     fill   = 0;
    uint32_t     frame  = 0;
    size_t       at     = 0;



    if (!IsVisible() || cellW <= gap || cellH <= gap)
    {
        return;
    }

    for (int track = 0; track < StepperTest::kTrackCount; track += kLabelEvery)
    {
        text.DrawString (std::format (L"{}", track).c_str(), left + track * cellW, (float) bounds.top, cellW * kLabelEvery, colH, theme.ForegroundMuted(), font,
                         DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Top, DxuiFontWeight::Normal, false);
    }

    for (int quarter = 0; quarter < StepperTest::kPositionsPerTrack; quarter++)
    {
        text.DrawString (GetRowLabel (quarter).c_str(), (float) bounds.left, top + quarter * cellH, rowW, cellH, theme.ForegroundMuted(), font,
                         DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);

        for (int track = 0; track < StepperTest::kTrackCount; track++)
        {
            x      = left + track * cellW;
            y      = top + quarter * cellH;
            health = GetCellHealth (track, quarter);

            at     = (size_t) (track * StepperTest::kPositionsPerTrack + quarter);
            fill   = (health == DriveHealth::Untested) ? theme.ControlBackground() : DriveTestTreeModel::GetHealthColor (health, theme);
            frame  = (health == DriveHealth::Untested) ? theme.Border()            : fill;
            fill   = m_fade.GetColor (2 * at,     fill);
            frame  = m_fade.GetColor (2 * at + 1, frame);
            cell   = RECT { (LONG) x, (LONG) y, (LONG) (x + cellW - gap), (LONG) (y + cellH - gap) };

            DriveCellTips::PaintFramedCell (painter, cell, radius, 1.0f, frame, fill);
        }
    }

    PaintLegend (painter, text, theme);

    m_tips.PaintSelection (painter, theme, IsFocusCueVisible());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveStepperMap::PaintLegend
//
//  A swatch and a word for each color, in a row along the bottom.
//
////////////////////////////////////////////////////////////////////////////////

void DriveStepperMap::PaintLegend (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) const
{
    struct Entry
    {
        const wchar_t  * label;
        uint32_t         color;
    };

    RECT          bounds  = GetBounds();
    float         font    = m_scaler.ToPxf (kFontDip);
    float         swatch  = (float) m_scaler.ToPx ((int) kSwatchDip);
    float         legendH = (float) m_scaler.ToPx ((int) kLegendDip);
    float         spacing = m_scaler.ToPxf (kLegendGapDip);
    float         radius  = m_scaler.ToPxf (kRadiusDip);
    float         x       = (float) bounds.left + (float) m_scaler.ToPx ((int) kRowLabelDip);
    float         y       = (float) bounds.bottom - legendH;
    float         textW   = 0.0f;
    float         textH   = 0.0f;
    const Entry   entries[] =
    {
        { L"Good",       DriveTestTreeModel::GetHealthColor (DriveHealth::Good, theme) },
        { L"Warning",    DriveTestTreeModel::GetHealthColor (DriveHealth::Warning, theme) },
        { L"Bad",        DriveTestTreeModel::GetHealthColor (DriveHealth::Bad, theme) },
        { L"Not tested", theme.ControlBackground() },
    };



    for (const Entry & entry : entries)
    {
        painter.FillRoundedRect    (x, y + (legendH - swatch) / 2.0f, swatch, swatch, radius, entry.color);
        painter.OutlineRoundedRect (x, y + (legendH - swatch) / 2.0f, swatch, swatch, radius, 1.0f, theme.Border());
        x += swatch + spacing / 3.0f;

        HRESULT  hrMeasure = text.MeasureString (entry.label, font, DxuiTheme::GetUiFace(), textW, textH);

        if (FAILED (hrMeasure))
        {
            textW = font * (float) wcslen (entry.label) * 0.5f;
        }

        text.DrawString (entry.label, x, y, textW + 1.0f, legendH, theme.ForegroundMuted(), font, DxuiTheme::GetUiFace(),
                         DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        x += textW + spacing;
    }
}
