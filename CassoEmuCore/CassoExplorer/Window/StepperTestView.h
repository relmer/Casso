#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/DriveTestView.h"
#include "CassoExplorer/Window/LeaveFormatView.h"

class DriveStepperMap;





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTestView
//
//  The stepper test: the format to leave on the disk, the map of the positions,
//  and the findings once it ends.
//
////////////////////////////////////////////////////////////////////////////////

class StepperTestView : public DriveTestView
{
public:
    StepperTestView (DriveTestAreaPane & pane, const Source & source);

    bool  IsErasing      () const override { return true; }
    bool  CanStart       (const DriveTestPageModel & model) const override { return model.CanStartStepper(); }
    void  CreateSettings () override;
    int   PlaceSettings  (int left, int right, int top) override;
    void  CreateResults  () override;
    void  PlaceResults   (int left, int right, int top) override;
    bool  Apply          (const DriveTestPageModel & model) override;

private:
    LeaveFormatView    m_leave;
    DriveStepperMap  * m_map      = nullptr;
    DxuiLabel        * m_findings = nullptr;
};
