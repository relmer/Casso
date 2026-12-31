#include "Pch.h"

#include "CassoExplorer/Window/DriveTestView.h"
#include "CassoExplorer/Window/AlignmentTestView.h"
#include "CassoExplorer/Window/CaptureTestView.h"
#include "CassoExplorer/Window/SpeedTestView.h"
#include "CassoExplorer/Window/StepperTestView.h"
#include "CassoExplorer/Window/VerifyTestView.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestView::Make
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<DriveTestView> DriveTestView::Make (DriveTestKind kind, DriveTestAreaPane & pane, const Source & source)
{
    std::unique_ptr<DriveTestView>  view;



    switch (kind)
    {
        case DriveTestKind::Speed:     view = std::make_unique<SpeedTestView>     (pane, source); break;
        case DriveTestKind::Verify:    view = std::make_unique<VerifyTestView>    (pane, source); break;
        case DriveTestKind::Stepper:   view = std::make_unique<StepperTestView>   (pane, source); break;
        case DriveTestKind::Alignment: view = std::make_unique<AlignmentTestView> (pane, source); break;
        case DriveTestKind::Capture:   view = std::make_unique<CaptureTestView>   (pane, source); break;
        case DriveTestKind::Scan:                                                                 break;
    }

    return view;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestView::SetText
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestView::SetText (DxuiLabel & label, const std::wstring & text)
{
    bool  isChanged = label.GetText() != text;



    label.SetText (text);

    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestView::SetPick
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestView::SetPick (DxuiSegmentedControl & picker, int selected, bool canChange)
{
    picker.SetSelected (selected);
    picker.SetEnabled  (canChange);
}
