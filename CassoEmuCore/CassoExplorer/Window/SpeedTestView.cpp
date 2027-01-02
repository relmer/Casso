#include "Pch.h"

#include "CassoExplorer/Window/SpeedTestView.h"
#include "CassoExplorer/Window/DriveSpeedGauge.h"
#include "CassoExplorer/Window/DriveTestPage.h"
#include "CassoExplorer/Window/DriveTipCharts.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SpeedTestView::CreateResults
//
////////////////////////////////////////////////////////////////////////////////

void SpeedTestView::CreateResults()
{
    DxuiScrollPanel  & panel = m_pane.GetPanel();



    m_rpm = m_pane.CreateLabel (L"");
    m_rpm->SetFontSizeDip (DriveTestPage::kRpmFontDip);

    m_gauge = panel.CreateChild<DriveSpeedGauge>();
    m_gauge->SetRange      (DriveTestPageModel::kGaugeLowRpm,  DriveTestPageModel::kGaugeHighRpm);
    m_gauge->SetTargetBand (DriveTestPageModel::kTargetLowRpm, DriveTestPageModel::kTargetHighRpm);

    m_chart = panel.CreateChild<DriveSpeedChart>();
    m_chart->GetTips().SetHost (m_pane.GetHost().GetPopupHost(), &panel);
    m_chart->SetWindowMs   (DriveSpeedRun::kWindowMs);
    m_chart->SetValueRange (DriveTestPageModel::kGaugeLowRpm,  DriveTestPageModel::kGaugeHighRpm);
    m_chart->SetTargetBand (DriveTestPageModel::kTargetLowRpm, DriveTestPageModel::kTargetHighRpm);

    m_summary = m_pane.CreateLabel (L"", DxuiTextRole::Muted);
    m_notice  = m_pane.CreateLabel (L"");

    m_lastMs = -1;

    m_pane.AddStop (*m_chart);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SpeedTestView::PlaceResults
//
////////////////////////////////////////////////////////////////////////////////

void SpeedTestView::PlaceResults (int left, int right, int top)
{
    DxuiScrollPanel  & panel = m_pane.GetPanel();
    int                gap   = m_pane.ToPx (DriveTestPage::kRowGapDip);



    panel.PlaceChild (*m_rpm, RECT { left, top, right, top + m_pane.ToPx (DriveTestPage::kRpmHeightDip) });
    top += m_pane.ToPx (DriveTestPage::kRpmHeightDip) + gap;

    panel.PlaceChild (*m_gauge, RECT { left, top, right, top + m_pane.ToPx (DriveTestPage::kGaugeHeightDip) });
    top += m_pane.ToPx (DriveTestPage::kGaugeHeightDip) + gap;

    panel.PlaceChild (*m_chart, RECT { left, top, right, top + m_pane.ToPx (DriveTestPage::kChartHeightDip) });
    top += m_pane.ToPx (DriveTestPage::kChartHeightDip) + gap;

    top = m_pane.PlaceText (*m_summary, left, right, top);

    m_pane.PlaceText (*m_notice, left, right, top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SpeedTestView::AddReadings
//
//  The chart has the readings of the model's last minute. A test that starts
//  clears them.
//
////////////////////////////////////////////////////////////////////////////////

void SpeedTestView::AddReadings (const DriveTestPageModel & model)
{
    if (!model.HasReading())
    {
        m_chart->Clear();
        m_lastMs = -1;
    }

    for (const SpeedReading & reading : model.GetRun().GetReadings())
    {
        if (reading.timeMs > m_lastMs)
        {
            m_chart->Add (reading.timeMs, reading.rpm);
            m_lastMs = reading.timeMs;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SpeedTestView::Apply
//
////////////////////////////////////////////////////////////////////////////////

bool SpeedTestView::Apply (const DriveTestPageModel & model)
{
    bool  isSummaryChanged = false;
    bool  isNoticeChanged  = false;



    AddReadings (model);

    m_rpm->SetText      (model.GetRpmText());
    m_rpm->SetColorFn   (DriveSpeedGauge::GetSpeedColorFn (model.HasReading(), model.GetLatest()));
    m_chart->SetReading (model.HasReading(), model.GetLatest());
    m_chart->SetRange   (model.GetRun().GetRange());

    if (model.HasReading())
    {
        m_gauge->SetValue (model.GetLatest());
    }
    else
    {
        m_gauge->ClearValue();
    }

    //  A chart is a Tab stop once it has results.
    m_chart->SetFocusable (model.HasReading());

    isSummaryChanged = SetText (*m_summary, model.GetSummaryText());
    isNoticeChanged  = SetText (*m_notice,  model.GetSpeedNotice());

    return isSummaryChanged || isNoticeChanged;
}
