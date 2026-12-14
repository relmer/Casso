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
//  DriveStepperMap::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DriveStepperMap::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveStepperMap::Paint
//
//  The cells fill the bounds less the labels: each is the width over the
//  tracks and the height over the quarters, less a gap; track 0 on the left
//  and the whole track at the top.
//
////////////////////////////////////////////////////////////////////////////////

void DriveStepperMap::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT         bounds = GetBounds();
    float        gap    = m_scaler.ToPxf (kGapDip);
    float        rowW   = m_scaler.ToPxf (kRowLabelDip);
    float        colH   = m_scaler.ToPxf (kColLabelDip);
    float        font   = m_scaler.ToPxf (kFontDip);
    float        left   = (float) bounds.left + rowW;
    float        top    = (float) bounds.top + colH;
    float        cellW  = ((float) bounds.right - left) / StepperTest::kTrackCount;
    float        cellH  = ((float) bounds.bottom - top) / StepperTest::kPositionsPerTrack;
    float        x      = 0.0f;
    float        y      = 0.0f;
    DriveHealth  health = DriveHealth::Untested;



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

            if (health == DriveHealth::Untested)
            {
                painter.FillRect    (x, y, cellW - gap, cellH - gap, theme.ControlBackground());
                painter.OutlineRect (x, y, cellW - gap, cellH - gap, 1.0f, theme.Border());
                continue;
            }

            painter.FillRect (x, y, cellW - gap, cellH - gap, DriveTestTreeModel::GetHealthColor (health, theme));
        }
    }
}
