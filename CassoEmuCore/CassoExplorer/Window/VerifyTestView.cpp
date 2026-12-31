#include "Pch.h"

#include "CassoExplorer/Window/VerifyTestView.h"
#include "CassoExplorer/Model/CauseChecklist.h"
#include "CassoExplorer/Window/DriveTestPage.h"
#include "CassoExplorer/Window/DriveVerifyGrid.h"





////////////////////////////////////////////////////////////////////////////////
//
//  VerifyTestView::VerifyTestView
//
////////////////////////////////////////////////////////////////////////////////

VerifyTestView::VerifyTestView (DriveTestAreaPane & pane, const Source & source)
    : DriveTestView (pane, source),
      m_leave       (pane, DriveTestKind::Verify)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  VerifyTestView::CreateSettings
//
////////////////////////////////////////////////////////////////////////////////

void VerifyTestView::CreateSettings()
{
    DxuiScrollPanel  & panel = m_pane.GetPanel();



    m_passesLabel = m_pane.CreateLabel (L"Passes");

    m_passes = panel.CreateChild<DxuiSegmentedControl>();
    m_passes->SetSegments (DriveTestPageModel::GetPassLabels());
    m_passes->SetOnChange ([this] (int index)
    {
        m_source.getModel().SelectPassIndex (index);
        m_source.onChanged();
    });

    m_patternLabel = m_pane.CreateLabel (L"Pattern");

    m_pattern = panel.CreateChild<DxuiSegmentedControl>();
    m_pattern->SetSegments (DriveTestPageModel::GetPatternLabels());
    m_pattern->SetOnChange ([this] (int index)
    {
        m_source.getModel().SelectPattern (index);
        m_source.onChanged();
    });

    m_neighbor = panel.CreateChild<DxuiCheckbox> (L"Check neighboring tracks for damage");
    m_neighbor->SetOnChange ([this] (bool isChecked)
    {
        m_source.getModel().SetNeighborCheck (isChecked);
        m_source.onChanged();
    });

    m_pane.AddStop (*m_passes);
    m_pane.AddStop (*m_pattern);
    m_pane.AddStop (*m_neighbor);

    m_leave.Create (m_source.getModel, m_source.onChanged);
}





////////////////////////////////////////////////////////////////////////////////
//
//  VerifyTestView::PlaceSettings
//
////////////////////////////////////////////////////////////////////////////////

int VerifyTestView::PlaceSettings (int left, int right, int top)
{
    const DxuiDpiScaler  & scaler = m_pane.GetHost().GetScaler();



    top = m_pane.PlaceSetting (m_passesLabel,  *m_passes,   m_passes->GetMinWidthPx (scaler),  left, top);
    top = m_pane.PlaceSetting (m_patternLabel, *m_pattern,  m_pattern->GetMinWidthPx (scaler), left, top);
    top = m_pane.PlaceSetting (nullptr,        *m_neighbor, m_pane.ToPx (kCheckboxWidthDip),   left, top);

    return m_leave.Place (left, right, top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  VerifyTestView::CreateResults
//
////////////////////////////////////////////////////////////////////////////////

void VerifyTestView::CreateResults()
{
    DxuiScrollPanel  & panel = m_pane.GetPanel();



    m_grid = panel.CreateChild<DriveVerifyGrid>();
    m_grid->GetTips().SetHost (m_pane.GetHost().GetPopupHost(), &panel);

    m_summary  = m_pane.CreateLabel (L"");
    m_failures = m_pane.CreateLabel (L"");

    m_cause = m_pane.AddFollowUp (CauseChecklist::kOpenText, true, m_source.onFindCause);
    m_cause->SetVisible (false);

    m_pane.AddStop (*m_grid);
}





////////////////////////////////////////////////////////////////////////////////
//
//  VerifyTestView::PlaceResults
//
////////////////////////////////////////////////////////////////////////////////

void VerifyTestView::PlaceResults (int left, int right, int top)
{
    m_pane.GetPanel().PlaceChild (*m_grid, RECT { left, top, right, top + m_pane.ToPx (DriveTestPage::kGridHeightDip) });
    top += m_pane.ToPx (DriveTestPage::kGridHeightDip) + m_pane.ToPx (DriveTestPage::kRowGapDip);

    top = m_pane.PlaceText (*m_summary, left, right, top);

    m_pane.PlaceText (*m_failures, left, right, top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  VerifyTestView::Apply
//
////////////////////////////////////////////////////////////////////////////////

bool VerifyTestView::Apply (const DriveTestPageModel & model)
{
    bool  canChange         = model.CanSetOptions();
    bool  isLeaveChanged    = m_leave.Apply (model, canChange);
    bool  isSummaryChanged  = SetText (*m_summary,  model.GetVerifySummaryText());
    bool  isFailuresChanged = SetText (*m_failures, model.GetFailureListText());



    SetPick (*m_passes,  model.GetPassIndex(), canChange);
    SetPick (*m_pattern, model.GetPattern(),   canChange);

    m_neighbor->SetChecked (model.IsNeighborCheck());
    m_neighbor->SetEnabled (canChange);

    m_cause->SetVisible (model.HasCause());

    m_grid->SetSectors     (model.GetSectors());
    m_grid->SetActiveTrack (model.GetActiveTrack(), model.IsActiveTrackWriting(), model.GetWrittenTracks());
    m_grid->SetFocusable   (!DriveTestPageModel::FormatVerifySummary (model.GetSectors()).empty());

    return isLeaveChanged || isSummaryChanged || isFailuresChanged;
}
