#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoLink/Diagnostics/StepperTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveStepperMap
//
//  The stepper test's positions as a map: a column for each of the 35 tracks
//  and a row for each quarter, with the quarters labeled on the left and
//  every fifth track across the top. A position stage 1 tested is filled in
//  the color of its health, and a whole track only stage 0 tested in the
//  color of the track's. A position not tested is an outline. No input and
//  no focus.
//
////////////////////////////////////////////////////////////////////////////////

class DriveStepperMap : public IDxuiControl
{
public:
    static constexpr float  kGapDip         = 1.0f;
    static constexpr float  kRowLabelDip    = 32.0f;
    static constexpr float  kColLabelDip    = 16.0f;
    static constexpr float  kFontDip        = 11.0f;
    static constexpr int    kLabelEvery     = 5;

    DriveStepperMap();

    void  SetRun (const StepperRun & run);

    //  The health of the cell for `quarter` of `track`, as Paint fills it.
    DriveHealth  GetCellHealth (int track, int quarter) const;

    static std::wstring  GetRowLabel (int quarter);

    void  Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

private:
    DxuiDpiScaler  m_scaler;
    StepperRun     m_run;
};
