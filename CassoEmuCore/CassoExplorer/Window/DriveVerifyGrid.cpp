#include "Pch.h"

#include "CassoExplorer/Window/DriveVerifyGrid.h"
#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid::DriveVerifyGrid
//
////////////////////////////////////////////////////////////////////////////////

DriveVerifyGrid::DriveVerifyGrid()
{
    m_results.fill (VerifyResult::NotTested);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid::SetSectors
//
////////////////////////////////////////////////////////////////////////////////

void DriveVerifyGrid::SetSectors (const std::vector<VerifySector> & sectors)
{
    int  index = 0;



    m_results.fill (VerifyResult::NotTested);
    m_failures.fill (0);

    for (const VerifySector & sector : sectors)
    {
        index = sector.track * TrackVerifyTest::kSectorsPerTrack + sector.sector;

        if (index >= 0 && index < TrackVerifyTest::kSectorCount)
        {
            m_results[(size_t) index]  = sector.result;
            m_failures[(size_t) index] = sector.failures;
        }
    }

    m_tips.Update();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid::SetActiveTrack
//
////////////////////////////////////////////////////////////////////////////////

void DriveVerifyGrid::SetActiveTrack (int track, bool isWriting, uint64_t writtenTracks)
{
    m_activeTrack = (track >= 0 && track < TrackVerifyTest::kTrackCount) ? track : -1;
    m_isWriting   = isWriting;
    m_written     = writtenTracks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid::GetResult
//
////////////////////////////////////////////////////////////////////////////////

VerifyResult DriveVerifyGrid::GetResult (int track, int sector) const
{
    int  index = track * TrackVerifyTest::kSectorsPerTrack + sector;



    return (track >= 0 && sector >= 0 && sector < TrackVerifyTest::kSectorsPerTrack && index < TrackVerifyTest::kSectorCount)
         ? m_results[(size_t) index]
         : VerifyResult::NotTested;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid::GetTipCols
//
////////////////////////////////////////////////////////////////////////////////

int DriveVerifyGrid::GetTipCols() const
{
    return TrackVerifyTest::kTrackCount;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid::GetTipRows
//
////////////////////////////////////////////////////////////////////////////////

int DriveVerifyGrid::GetTipRows() const
{
    return TrackVerifyTest::kSectorsPerTrack;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid::GetTipRect
//
//  The cell as Paint draws it.
//
////////////////////////////////////////////////////////////////////////////////

RECT DriveVerifyGrid::GetTipRect (int col, int row) const
{
    return GetCellRect (GetPitch(), col, row);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid::GetPitch
//
//  A whole number of pixels from one cell to the next, so every gap is the
//  same; the pixels left over are split between the margins.
//
////////////////////////////////////////////////////////////////////////////////

DriveVerifyGrid::Pitch DriveVerifyGrid::GetPitch() const
{
    RECT   bounds = GetBounds();
    Pitch  pitch;
    int    rowW   = m_scaler.ToPx ((int) kRowLabelDip);
    int    colH   = m_scaler.ToPx ((int) kColLabelDip);
    int    width  = (std::max) (0, (int) (bounds.right - bounds.left) - rowW);
    int    height = (std::max) (0, (int) (bounds.bottom - bounds.top) - colH - m_scaler.ToPx ((int) kLegendRowDip) * kLegendRows);



    pitch.gap    = (std::max) (1, m_scaler.ToPx ((int) kGapDip));
    pitch.pitchX = (width  + pitch.gap) / TrackVerifyTest::kTrackCount;
    pitch.pitchY = (height + pitch.gap) / TrackVerifyTest::kSectorsPerTrack;
    pitch.left   = bounds.left + rowW + (width  - (pitch.pitchX * TrackVerifyTest::kTrackCount      - pitch.gap)) / 2;
    pitch.top    = bounds.top  + colH + (height - (pitch.pitchY * TrackVerifyTest::kSectorsPerTrack - pitch.gap)) / 2;

    return pitch;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid::GetCellRect
//
////////////////////////////////////////////////////////////////////////////////

RECT DriveVerifyGrid::GetCellRect (const Pitch & pitch, int track, int sector) const
{
    LONG  x = pitch.left + track  * pitch.pitchX;
    LONG  y = pitch.top  + sector * pitch.pitchY;



    return RECT { x, y, x + pitch.pitchX - pitch.gap, y + pitch.pitchY - pitch.gap };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid::IsEarlierPass
//
//  While a run is active, a track after the one it is on was last tested in
//  an earlier pass.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveVerifyGrid::IsEarlierPass (int track) const
{
    return m_activeTrack >= 0 && track > m_activeTrack;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid::GetFill
//
//  The color of a cell, as DriveVerifyGrid's comment lists them, or false
//  for an empty cell. A sector that failed in any pass is drawn in the error
//  color after it passes again.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveVerifyGrid::GetFill (int track, int sector, const IDxuiTheme & theme, uint32_t & outFill) const
{
    VerifyResult  result   = GetResult (track, sector);
    int           failures = m_failures[(size_t) (track * TrackVerifyTest::kSectorsPerTrack + sector)];



    if (TrackVerifyTest::IsFailure (result) || failures > 0)
    {
        outFill = theme.ErrorForeground();
    }
    else if (result == VerifyResult::NeighborDamage)
    {
        outFill = theme.WarningAccent();
    }
    else if (track == m_activeTrack)
    {
        outFill = m_isWriting ? DriveTestTreeModel::GetWriteColor (theme) : DriveTestTreeModel::GetReadColor (theme);
    }
    else if ((m_written & (1ull << track)) != 0)
    {
        outFill = DriveTestTreeModel::GetWrittenColor (theme);
    }
    else if (result == VerifyResult::NotTested)
    {
        return false;
    }
    else
    {
        outFill = IsEarlierPass (track) ? DriveTestTreeModel::GetEarlierColor (theme) : DriveTestTreeModel::GetHealthColor (DriveHealth::Good, theme);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid::GetTipText
//
//  The sector, its latest result, and the passes it failed in, if any.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveVerifyGrid::GetTipText (int col, int row) const
{
    int           failures = m_failures[(size_t) (col * TrackVerifyTest::kSectorsPerTrack + row)];
    std::wstring  text     = std::format (L"Track {}, sector {}: {}", col, row, DriveTestPageModel::GetResultText (GetResult (col, row)));



    if (failures > 0)
    {
        text += std::format (L"\nFailed {} {}", failures, failures == 1 ? L"time" : L"times");
    }

    if (col == m_activeTrack)
    {
        text += m_isWriting ? L"\nThis track is being written." : L"\nThis track is being read.";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DriveVerifyGrid::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_scaler = scaler;

    m_tips.Layout (scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid::Paint
//
//  Track 0 on the left and sector 0 at the top.
//
////////////////////////////////////////////////////////////////////////////////

void DriveVerifyGrid::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    Pitch     pitch  = GetPitch();
    RECT      cell   = {};
    float     radius = m_scaler.ToPxf (kRadiusDip);
    uint32_t  fill   = 0;



    if (!IsVisible() || pitch.pitchX <= pitch.gap || pitch.pitchY <= pitch.gap)
    {
        return;
    }

    for (int track = 0; track < TrackVerifyTest::kTrackCount; track++)
    {
        for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
        {
            cell = GetCellRect (pitch, track, sector);

            if (!GetFill (track, sector, theme, fill))
            {
                painter.FillRect    ((float) cell.left, (float) cell.top, (float) (cell.right - cell.left), (float) (cell.bottom - cell.top), theme.ControlBackground());
                painter.OutlineRect ((float) cell.left, (float) cell.top, (float) (cell.right - cell.left), (float) (cell.bottom - cell.top), 1.0f, theme.Border());
                continue;
            }

            painter.FillRoundedRect ((float) cell.left, (float) cell.top, (float) (cell.right - cell.left), (float) (cell.bottom - cell.top), radius, fill);
        }
    }

    PaintLabels      (text, theme, pitch);
    PaintLegend      (painter, text, theme);
    PaintActiveTrack (painter, theme, pitch);
    m_tips.PaintSelection (painter, theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid::PaintLabels
//
//  Every kTrackLabelEvery track's number over its column, and every
//  kSectorLabelEvery sector's number left of its row.
//
////////////////////////////////////////////////////////////////////////////////

void DriveVerifyGrid::PaintLabels (IDxuiTextRenderer & text, const IDxuiTheme & theme, const Pitch & pitch) const
{
    RECT   bounds = GetBounds();
    float  font   = m_scaler.ToPxf (kFontDip);
    float  colH   = (float) m_scaler.ToPx ((int) kColLabelDip);
    float  rowW   = (float) m_scaler.ToPx ((int) kRowLabelDip);



    for (int track = 0; track < TrackVerifyTest::kTrackCount; track += kTrackLabelEvery)
    {
        text.DrawString (std::format (L"{}", track).c_str(), (float) (pitch.left + track * pitch.pitchX), (float) bounds.top, (float) (pitch.pitchX * kTrackLabelEvery), colH,
                         theme.ForegroundMuted(), font, DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Top, DxuiFontWeight::Normal, false);
    }

    for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector += kSectorLabelEvery)
    {
        text.DrawString (std::format (L"{}", sector).c_str(), (float) bounds.left, (float) (pitch.top + sector * pitch.pitchY), rowW, (float) pitch.pitchY,
                         theme.ForegroundMuted(), font, DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid::PaintLegend
//
//  A swatch and a word for each color, in rows along the bottom.
//
////////////////////////////////////////////////////////////////////////////////

void DriveVerifyGrid::PaintLegend (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) const
{
    struct Entry
    {
        const wchar_t  * label;
        uint32_t         color;
    };

    RECT          bounds  = GetBounds();
    float         font    = m_scaler.ToPxf (kFontDip);
    float         swatch  = (float) m_scaler.ToPx ((int) kSwatchDip);
    float         legendH = (float) m_scaler.ToPx ((int) kLegendRowDip);
    float         left    = (float) bounds.left + (float) m_scaler.ToPx ((int) kRowLabelDip);
    float         spacing = m_scaler.ToPxf (kLegendGapDip);
    float         x       = left;
    float         y       = (float) bounds.bottom - legendH * kLegendRows;
    float         textW   = 0.0f;
    float         textH   = 0.0f;
    const Entry   entries[] =
    {
        { L"Writing",         DriveTestTreeModel::GetWriteColor (theme) },
        { L"Written",         DriveTestTreeModel::GetWrittenColor (theme) },
        { L"Reading",         DriveTestTreeModel::GetReadColor (theme) },
        { L"Passed",          DriveTestTreeModel::GetHealthColor (DriveHealth::Good, theme) },
        { L"Earlier pass",    DriveTestTreeModel::GetEarlierColor (theme) },
        { L"Neighbor damage", theme.WarningAccent() },
        { L"Failed",          theme.ErrorForeground() },
        { L"Not tested",      theme.ControlBackground() },
    };



    for (const Entry & entry : entries)
    {
        HRESULT  hrMeasure = text.MeasureString (entry.label, font, DxuiTheme::GetUiFace(), textW, textH);

        if (FAILED (hrMeasure))
        {
            textW = font * (float) wcslen (entry.label) * 0.5f;
        }

        if (x > left && x + swatch + spacing / 3.0f + textW > (float) bounds.right)
        {
            x  = left;
            y += legendH;
        }

        painter.FillRoundedRect (x, y + (legendH - swatch) / 2.0f, swatch, swatch, m_scaler.ToPxf (kRadiusDip), entry.color);
        painter.OutlineRoundedRect (x, y + (legendH - swatch) / 2.0f, swatch, swatch, m_scaler.ToPxf (kRadiusDip), 1.0f, theme.Border());
        x += swatch + spacing / 3.0f;

        text.DrawString (entry.label, x, y, textW + 1.0f, legendH, theme.ForegroundMuted(), font, DxuiTheme::GetUiFace(),
                         DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        x += textW + spacing;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid::PaintActiveTrack
//
//  The column outlined over its cells.
//
////////////////////////////////////////////////////////////////////////////////

void DriveVerifyGrid::PaintActiveTrack (IDxuiPainter & painter, const IDxuiTheme & theme, const Pitch & pitch) const
{
    float     line   = m_scaler.ToPxf (kActiveLineDip);
    uint32_t  color  = m_isWriting ? DriveTestTreeModel::GetWriteColor (theme) : DriveTestTreeModel::GetReadColor (theme);
    RECT      first  = {};
    RECT      last   = {};



    if (m_activeTrack < 0)
    {
        return;
    }

    first = GetCellRect (pitch, m_activeTrack, 0);
    last  = GetCellRect (pitch, m_activeTrack, TrackVerifyTest::kSectorsPerTrack - 1);
    painter.OutlineRect ((float) first.left, (float) first.top, (float) (first.right - first.left), (float) (last.bottom - first.top), line, color);
}
