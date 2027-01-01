#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/DriveTestView.h"
#include "CassoExplorer/Window/LeaveFormatView.h"

class DriveVerifyGrid;





////////////////////////////////////////////////////////////////////////////////
//
//  VerifyTestView
//
//  Format and verify: the passes, the pattern, the neighbor-track check, and the
//  format to leave on the disk; then the grid of sectors, the sectors passed, and
//  the list of failures.
//
////////////////////////////////////////////////////////////////////////////////

class VerifyTestView : public DriveTestView
{
public:
    VerifyTestView (DriveTestAreaPane & pane, const Source & source);

    static constexpr int  kCheckboxWidthDip = 320;

    bool  IsErasing      () const override { return true; }
    bool  CanStart       (const DriveTestPageModel & model) const override { return model.CanStartVerify(); }
    void  CreateSettings () override;
    int   PlaceSettings  (int left, int right, int top) override;
    void  CreateResults  () override;
    void  PlaceResults   (int left, int right, int top) override;
    bool  Apply          (const DriveTestPageModel & model) override;

private:
    DxuiLabel             * m_passesLabel  = nullptr;
    DxuiSegmentedControl  * m_passes       = nullptr;
    DxuiLabel             * m_patternLabel = nullptr;
    DxuiSegmentedControl  * m_pattern      = nullptr;
    DxuiCheckbox          * m_neighbor     = nullptr;
    LeaveFormatView         m_leave;
    DriveVerifyGrid       * m_grid         = nullptr;
    DxuiLabel             * m_summary      = nullptr;
    DxuiLabel             * m_failures     = nullptr;
    DxuiButton            * m_cause        = nullptr;
};
