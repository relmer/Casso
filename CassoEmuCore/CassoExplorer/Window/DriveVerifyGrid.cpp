#include "Pch.h"

#include "CassoExplorer/Window/DriveVerifyGrid.h"
#include "CassoExplorer/FullSendDialog.h"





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

    for (const VerifySector & sector : sectors)
    {
        index = sector.track * TrackVerifyTest::kSectorsPerTrack + sector.sector;

        if (index >= 0 && index < TrackVerifyTest::kSectorCount)
        {
            m_results[(size_t) index] = sector.result;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid::SetActiveTrack
//
////////////////////////////////////////////////////////////////////////////////

void DriveVerifyGrid::SetActiveTrack (int track, bool isWriting)
{
    m_activeTrack = (track >= 0 && track < TrackVerifyTest::kTrackCount) ? track : -1;
    m_isWriting   = isWriting;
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
//  DriveVerifyGrid::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DriveVerifyGrid::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid::Paint
//
//  Each cell is the bounds' width over the tracks and height over the
//  sectors, less a gap; track 0 on the left and sector 0 at the top.
//
////////////////////////////////////////////////////////////////////////////////

void DriveVerifyGrid::Paint (IDxuiPainter & painter, IDxuiTextRenderer & /*text*/, const IDxuiTheme & theme)
{
    RECT          bounds = GetBounds();
    float         gap    = m_scaler.ToPxf (kGapDip);
    float         cellW  = (float) (bounds.right - bounds.left) / TrackVerifyTest::kTrackCount;
    float         cellH  = (float) (bounds.bottom - bounds.top) / TrackVerifyTest::kSectorsPerTrack;
    float         x      = 0.0f;
    float         y      = 0.0f;
    VerifyResult  result = VerifyResult::NotTested;
    uint32_t      fill   = 0;



    if (!IsVisible() || cellW <= gap || cellH <= gap)
    {
        return;
    }

    for (int track = 0; track < TrackVerifyTest::kTrackCount; track++)
    {
        for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
        {
            x      = (float) bounds.left + track * cellW;
            y      = (float) bounds.top + sector * cellH;
            result = GetResult (track, sector);

            if (result == VerifyResult::NotTested)
            {
                painter.FillRect    (x, y, cellW - gap, cellH - gap, theme.ControlBackground());
                painter.OutlineRect (x, y, cellW - gap, cellH - gap, 1.0f, theme.Border());
                continue;
            }

            fill = result == VerifyResult::Pass           ? theme.Accent()
                 : result == VerifyResult::NeighborDamage ? theme.WarningAccent()
                                                          : theme.ErrorForeground();

            painter.FillRect (x, y, cellW - gap, cellH - gap, fill);
        }
    }

    PaintActiveTrack (painter, theme, cellW, cellH, gap);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid::PaintActiveTrack
//
//  Over the column painted for the results: the untested sectors filled
//  and the column outlined.
//
////////////////////////////////////////////////////////////////////////////////

void DriveVerifyGrid::PaintActiveTrack (IDxuiPainter & painter, const IDxuiTheme & theme, float cellW, float cellH, float gap) const
{
    RECT      bounds = GetBounds();
    float     x      = (float) bounds.left + m_activeTrack * cellW;
    float     line   = m_scaler.ToPxf (kActiveLineDip);
    uint32_t  color  = FullSendPanel::GetColor (m_isWriting ? FullSendTrackMark::Read : FullSendTrackMark::Verified, theme);



    if (m_activeTrack < 0)
    {
        return;
    }

    for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
    {
        if (GetResult (m_activeTrack, sector) == VerifyResult::NotTested)
        {
            painter.FillRect (x, (float) bounds.top + sector * cellH, cellW - gap, cellH - gap, color);
        }
    }

    painter.OutlineRect (x, (float) bounds.top, cellW - gap, (float) (bounds.bottom - bounds.top) - gap, line, color);
}
