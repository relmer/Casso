#include "Pch.h"

#include "CassoExplorer/Window/StepperTestView.h"
#include "CassoExplorer/Window/DriveStepperMap.h"
#include "CassoExplorer/Window/DriveTestPage.h"
#include "CassoLink/Diagnostics/StepperTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTestView::StepperTestView
//
////////////////////////////////////////////////////////////////////////////////

StepperTestView::StepperTestView (DriveTestAreaPane & pane, const Source & source)
    : DriveTestView (pane, source),
      m_leave       (pane, DriveTestKind::Stepper)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTestView::CreateSettings
//
////////////////////////////////////////////////////////////////////////////////

void StepperTestView::CreateSettings()
{
    m_leave.Create (m_source.getModel, m_source.onChanged);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTestView::PlaceSettings
//
////////////////////////////////////////////////////////////////////////////////

int StepperTestView::PlaceSettings (int left, int right, int top)
{
    return m_leave.Place (left, right, top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTestView::CreateResults
//
////////////////////////////////////////////////////////////////////////////////

void StepperTestView::CreateResults()
{
    DxuiScrollPanel  & panel = m_pane.GetPanel();



    m_map = panel.CreateChild<DriveStepperMap>();
    m_map->GetTips().SetHost (m_pane.GetHost().GetPopupHost(), &panel);

    m_findings = m_pane.CreateLabel (L"");

    m_pane.AddStop (*m_map);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTestView::PlaceResults
//
////////////////////////////////////////////////////////////////////////////////

void StepperTestView::PlaceResults (int left, int right, int top)
{
    m_pane.GetPanel().PlaceChild (*m_map, RECT { left, top, right, top + m_pane.ToPx (DriveTestPage::kStepperMapHeightDip) });
    top += m_pane.ToPx (DriveTestPage::kStepperMapHeightDip) + m_pane.ToPx (DriveTestPage::kRowGapDip);

    m_pane.PlaceText (*m_findings, left, right, top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTestView::Apply
//
////////////////////////////////////////////////////////////////////////////////

bool StepperTestView::Apply (const DriveTestPageModel & model)
{
    bool  isLeaveChanged    = m_leave.Apply (model, model.CanSetOptions());
    bool  isFindingsChanged = SetText (*m_findings, model.GetStepperFindingsText());



    m_map->SetRun       (model.GetStepperRun());
    m_map->SetFocusable (StepperTest::HasTested (model.GetStepperRun()));

    return isLeaveChanged || isFindingsChanged;
}
