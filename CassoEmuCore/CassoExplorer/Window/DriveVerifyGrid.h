#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/TrackVerifyTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid
//
//  The verify's sectors as a grid: a column for each of the 35 tracks and a
//  row for each of the 16 physical sectors. A passed sector is filled in the
//  accent color, neighbor damage in the warning color, any other failure in
//  the error color, and a sector not tested is left empty. The track a run
//  is writing or reading is outlined, and its untested sectors filled, in
//  Full Send's color for a track written or a track verified. No input and
//  no focus.
//
////////////////////////////////////////////////////////////////////////////////

class DriveVerifyGrid : public IDxuiControl
{
public:
    static constexpr float  kGapDip        = 1.0f;
    static constexpr float  kActiveLineDip = 2.0f;

    DriveVerifyGrid();

    //  The sectors as the page model lists them, track by track; an empty
    //  list is every sector not tested.
    void  SetSectors (const std::vector<VerifySector> & sectors);

    //  The track a run is writing or reading, or -1 for none.
    void  SetActiveTrack (int track, bool isWriting);

    VerifyResult  GetResult (int track, int sector) const;

    void  Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

private:
    void  PaintActiveTrack (IDxuiPainter & painter, const IDxuiTheme & theme, float cellW, float cellH, float gap) const;

    DxuiDpiScaler                                            m_scaler;
    std::array<VerifyResult, TrackVerifyTest::kSectorCount>  m_results {};
    int                                                      m_activeTrack = -1;
    bool                                                     m_isWriting   = false;
};
