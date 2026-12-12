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
//  the error color, and a sector not tested is left empty. No input and no
//  focus.
//
////////////////////////////////////////////////////////////////////////////////

class DriveVerifyGrid : public IDxuiControl
{
public:
    static constexpr float  kGapDip = 1.0f;

    DriveVerifyGrid();

    //  The sectors as the page model lists them, track by track; an empty
    //  list is every sector not tested.
    void  SetSectors (const std::vector<VerifySector> & sectors);

    VerifyResult  GetResult (int track, int sector) const;

    void  Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

private:
    DxuiDpiScaler                                            m_scaler;
    std::array<VerifyResult, TrackVerifyTest::kSectorCount>  m_results {};
};
