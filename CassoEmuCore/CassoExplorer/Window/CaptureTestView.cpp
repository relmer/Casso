#include "Pch.h"

#include "CassoExplorer/Window/CaptureTestView.h"
#include "CassoExplorer/Window/DriveTestPage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureTestView::CreateSettings
//
////////////////////////////////////////////////////////////////////////////////

void CaptureTestView::CreateSettings()
{
    DxuiScrollPanel  & panel = m_pane.GetPanel();



    m_label = m_pane.CreateLabel (L"Position");

    m_track = panel.CreateChild<DxuiComboBox>();
    m_track->SetPopupHost (m_pane.GetHost().GetPopupHost());
    m_track->SetItems     (DriveTestPageModel::GetTrackLabels());
    m_track->SetSelect    ([this] (int index)
    {
        m_source.getModel().SelectCaptureTrack (index);
        m_source.onChanged();
    });

    m_quarter = panel.CreateChild<DxuiSegmentedControl>();
    m_quarter->SetSegments (DriveTestPageModel::GetQuarterLabels());
    m_quarter->SetOnChange ([this] (int index)
    {
        m_source.getModel().SelectCaptureQuarter (index);
        m_source.onChanged();
    });

    m_pane.AddStop (*m_track);
    m_pane.AddStop (*m_quarter);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureTestView::PlaceSettings
//
////////////////////////////////////////////////////////////////////////////////

int CaptureTestView::PlaceSettings (int left, int right, int top)
{
    int  trackW   = m_pane.ToPx (kTrackWidthDip);
    int  quarterL = left + m_pane.ToPx (DriveTestAreaPane::kSettingLabelDip) + trackW + m_pane.ToPx (DriveTestPage::kRowGapDip);
    int  bottom   = m_pane.PlaceSetting (m_label, *m_track, trackW, left, top);



    m_pane.GetPanel().PlaceChild (*m_quarter, RECT { quarterL, top, (std::min) (right, quarterL + m_quarter->GetMinWidthPx (m_pane.GetHost().GetScaler())), top + m_pane.ToPx (DriveTestPage::kRowHeightDip) });

    return bottom;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureTestView::CreateResults
//
////////////////////////////////////////////////////////////////////////////////

void CaptureTestView::CreateResults()
{
    m_detail = m_pane.CreateLabel (L"");
    m_save   = m_pane.AddFollowUp (L"Save track image...", false, m_source.onSaveCapture);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureTestView::PlaceResults
//
////////////////////////////////////////////////////////////////////////////////

void CaptureTestView::PlaceResults (int left, int right, int top)
{
    m_pane.PlaceText (*m_detail, left, right, top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureTestView::Apply
//
////////////////////////////////////////////////////////////////////////////////

bool CaptureTestView::Apply (const DriveTestPageModel & model)
{
    bool  canChange = model.CanSetOptions();



    m_track->SetSelected (model.GetCaptureTrack());
    m_track->SetEnabled  (canChange);

    SetPick (*m_quarter, model.GetCaptureQuarter(), canChange);

    m_save->SetEnabled (model.CanSave());

    return SetText (*m_detail, model.CanSave() ? DriveTestPageModel::FormatCaptureDetail (model.GetCapture()) : std::wstring());
}
