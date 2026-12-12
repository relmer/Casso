#include "Pch.h"

#include "CassoExplorer/Window/DriveTestPage.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/DiskOperations.h"
#include "CassoExplorer/Model/DriveSpeedFeed.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "CassoExplorer/Window/DriveSpeedGauge.h"
#include "CassoExplorer/Window/DriveVerifyGrid.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IExplorerWindow.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/Diagnostics/QuarterTrackScan.h"
#include "CassoLink/Diagnostics/TrackCaptureTest.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Seams/IHostDialogs.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::DriveTestPage
//
////////////////////////////////////////////////////////////////////////////////

DriveTestPage::DriveTestPage (ExplorerPreviewManager & manager, ExplorerContext & context)
    : PreviewView (manager, context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::~DriveTestPage
//
////////////////////////////////////////////////////////////////////////////////

DriveTestPage::~DriveTestPage() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::Create
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::Create()
{
    m_driveLabel = m_context.window.CreateChild<DxuiLabel>();
    m_driveLabel->SetText     (L"Drive");
    m_driveLabel->SetTextRole (DxuiTextRole::Body);

    m_drives = m_context.window.CreateChild<DxuiSegmentedControl>();
    m_drives->SetOnChange ([this] (int index)
    {
        GetRun().model.SelectIndex (index);
        ApplyModel();
    });

    m_speedHeading = m_context.window.CreateChild<DxuiLabel>();
    m_speedHeading->SetText        (L"Speed");
    m_speedHeading->SetTextRole    (DxuiTextRole::Heading);
    m_speedHeading->SetFontSizeDip (kHeadingFontDip);
    m_speedHeading->SetFontWeight  (DxuiFontWeight::SemiBold);

    m_rpm = m_context.window.CreateChild<DxuiLabel>();
    m_rpm->SetTextRole    (DxuiTextRole::Body);
    m_rpm->SetFontSizeDip (kRpmFontDip);

    m_gauge = m_context.window.CreateChild<DriveSpeedGauge>();
    m_gauge->SetRange      (DriveTestPageModel::kGaugeLowRpm, DriveTestPageModel::kGaugeHighRpm);
    m_gauge->SetTargetBand (DriveTestPageModel::kTargetLowRpm, DriveTestPageModel::kTargetHighRpm);

    m_chart = m_context.window.CreateChild<DxuiStripChart>();
    m_chart->SetWindowMs   (DriveSpeedRun::kWindowMs);
    m_chart->SetValueRange (DriveTestPageModel::kGaugeLowRpm, DriveTestPageModel::kGaugeHighRpm);
    m_chart->SetTargetBand (DriveTestPageModel::kTargetLowRpm, DriveTestPageModel::kTargetHighRpm);

    m_start = m_context.window.CreateChild<DxuiButton> (L"Start");
    m_start->SetVariant (DxuiButton::Variant::Primary);
    m_start->SetOnClick ([this]() { Start(); });

    m_stop = m_context.window.CreateChild<DxuiButton> (L"Stop");
    m_stop->SetOnClick ([this]() { StopTest(); });

    m_state = m_context.window.CreateChild<DxuiLabel>();
    m_state->SetTextRole (DxuiTextRole::Body);

    m_summary = m_context.window.CreateChild<DxuiLabel>();
    m_summary->SetTextRole (DxuiTextRole::Muted);

    m_verifyHeading = m_context.window.CreateChild<DxuiLabel>();
    m_verifyHeading->SetText        (L"Format and verify");
    m_verifyHeading->SetTextRole    (DxuiTextRole::Heading);
    m_verifyHeading->SetFontSizeDip (kHeadingFontDip);
    m_verifyHeading->SetFontWeight  (DxuiFontWeight::SemiBold);

    m_passesLabel = m_context.window.CreateChild<DxuiLabel>();
    m_passesLabel->SetText     (L"Passes");
    m_passesLabel->SetTextRole (DxuiTextRole::Body);

    m_passes = m_context.window.CreateChild<DxuiSegmentedControl>();
    m_passes->SetSegments (DriveTestPageModel::GetPassLabels());
    m_passes->SetOnChange ([this] (int index)
    {
        GetRun().model.SelectPassIndex (index);
        ApplyModel();
    });

    m_patternLabel = m_context.window.CreateChild<DxuiLabel>();
    m_patternLabel->SetText     (L"Pattern");
    m_patternLabel->SetTextRole (DxuiTextRole::Body);

    m_pattern = m_context.window.CreateChild<DxuiSegmentedControl>();
    m_pattern->SetSegments (DriveTestPageModel::GetPatternLabels());
    m_pattern->SetOnChange ([this] (int index)
    {
        GetRun().model.SelectPattern (index);
        ApplyModel();
    });

    m_neighbor = m_context.window.CreateChild<DxuiCheckbox> (L"Check neighboring tracks for damage");
    m_neighbor->SetOnChange ([this] (bool checked)
    {
        GetRun().model.SetNeighborCheck (checked);
        ApplyModel();
    });

    m_grid = m_context.window.CreateChild<DriveVerifyGrid>();

    m_verifySummary = m_context.window.CreateChild<DxuiLabel>();
    m_verifySummary->SetTextRole (DxuiTextRole::Body);

    m_verify = m_context.window.CreateChild<DxuiButton> (L"Verify");
    m_verify->SetVariant (DxuiButton::Variant::Primary);
    m_verify->SetOnClick ([this]() { StartVerify(); });

    m_verifyStop = m_context.window.CreateChild<DxuiButton> (L"Stop");
    m_verifyStop->SetOnClick ([this]() { StopTest(); });

    m_verifyState = m_context.window.CreateChild<DxuiLabel>();
    m_verifyState->SetTextRole (DxuiTextRole::Body);

    m_failures = m_context.window.CreateChild<DxuiLabel>();
    m_failures->SetTextRole (DxuiTextRole::Body);

    CreateScanAndCapture();

    SetVisible (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::CreateScanAndCapture
//
//  The scan's and the capture's controls. A cell picked in the heat map
//  sets the readout.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::CreateScanAndCapture()
{
    m_scanHeading = m_context.window.CreateChild<DxuiLabel>();
    m_scanHeading->SetText        (L"Quarter-track scan");
    m_scanHeading->SetTextRole    (DxuiTextRole::Heading);
    m_scanHeading->SetFontSizeDip (kHeadingFontDip);
    m_scanHeading->SetFontWeight  (DxuiFontWeight::SemiBold);

    m_scan = m_context.window.CreateChild<DxuiButton> (L"Scan");
    m_scan->SetVariant (DxuiButton::Variant::Primary);
    m_scan->SetOnClick ([this]() { StartScan(); });

    m_scanStop = m_context.window.CreateChild<DxuiButton> (L"Stop");
    m_scanStop->SetOnClick ([this]() { StopTest(); });

    m_scanState = m_context.window.CreateChild<DxuiLabel>();
    m_scanState->SetTextRole (DxuiTextRole::Body);

    m_heatMap = m_context.window.CreateChild<DxuiHeatMap>();
    m_heatMap->SetGrid (QuarterTrackScan::kPositionsPerTrack, QuarterTrackScan::kTrackCount);
    m_heatMap->SetOnSelect ([this] (int row, int col)
    {
        GetRun().model.SelectPosition (DriveTestPageModel::GetPosition (row, col));
        m_readout->SetText (GetRun().model.GetReadoutText());
        m_context.window.Invalidate();
    });

    m_readout = m_context.window.CreateChild<DxuiLabel>();
    m_readout->SetTextRole (DxuiTextRole::Body);

    m_findings = m_context.window.CreateChild<DxuiLabel>();
    m_findings->SetTextRole (DxuiTextRole::Body);

    m_captureHeading = m_context.window.CreateChild<DxuiLabel>();
    m_captureHeading->SetText        (L"Raw track capture");
    m_captureHeading->SetTextRole    (DxuiTextRole::Heading);
    m_captureHeading->SetFontSizeDip (kHeadingFontDip);
    m_captureHeading->SetFontWeight  (DxuiFontWeight::SemiBold);

    m_trackLabel = m_context.window.CreateChild<DxuiLabel>();
    m_trackLabel->SetText     (L"Position");
    m_trackLabel->SetTextRole (DxuiTextRole::Body);

    m_captureTrack = m_context.window.CreateChild<DxuiComboBox>();
    m_captureTrack->SetPopupHost (m_context.window.GetPopupHost());
    m_captureTrack->SetItems     (DriveTestPageModel::GetTrackLabels());
    m_captureTrack->SetSelect    ([this] (int index)
    {
        GetRun().model.SelectCaptureTrack (index);
        ApplyModel();
    });

    m_captureQuarter = m_context.window.CreateChild<DxuiSegmentedControl>();
    m_captureQuarter->SetSegments (DriveTestPageModel::GetQuarterLabels());
    m_captureQuarter->SetOnChange ([this] (int index)
    {
        GetRun().model.SelectCaptureQuarter (index);
        ApplyModel();
    });

    m_capture = m_context.window.CreateChild<DxuiButton> (L"Capture");
    m_capture->SetVariant (DxuiButton::Variant::Primary);
    m_capture->SetOnClick ([this]() { StartCapture(); });

    m_captureSave = m_context.window.CreateChild<DxuiButton> (L"Save...");
    m_captureSave->SetOnClick ([this]() { SaveCapture(); });

    m_captureState = m_context.window.CreateChild<DxuiLabel>();
    m_captureState->SetTextRole (DxuiTextRole::Body);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::Layout
//
//  One column, no wider than kPageWidthDip: the drive picker, then each
//  test's section under the last.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::Layout (const RECT & content)
{
    const DxuiDpiScaler  & scaler  = m_context.scaler;
    int                    pad     = scaler.ToPx (kPaddingDip);
    int                    left    = content.left + pad;
    int                    right   = (std::max) (left, (std::min) ((int) content.right - pad, left + scaler.ToPx (kPageWidthDip)));
    int                    top     = content.top + pad;
    int                    labelW  = scaler.ToPx (kDriveLabelWidthDip);
    int                    pickerH = scaler.ToPx (kButtonHeightDip);



    m_content = content;

    m_driveLabel->Layout (RECT { left, top, left + labelW, top + pickerH }, scaler);
    m_drives->Layout     (RECT { left + labelW, top, left + labelW + scaler.ToPx (kPickerWidthDip), top + pickerH }, scaler);
    top += pickerH + scaler.ToPx (kSectionGapDip);

    top = LayoutSpeed   (left, right, top);
    top = LayoutVerify  (left, right, top);
    top = LayoutScan    (left, right, top);
    top = LayoutCapture (left, right, top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::LayoutSpeed
//
//  The speed section from `top` down; returns where the next section goes.
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestPage::LayoutSpeed (int left, int right, int top)
{
    const DxuiDpiScaler  & scaler  = m_context.scaler;
    int                    gap     = scaler.ToPx (kRowGapDip);
    int                    labelH  = scaler.ToPx (kLabelHeightDip);
    int                    buttonW = scaler.ToPx (kButtonWidthDip);
    int                    buttonH = scaler.ToPx (kButtonHeightDip);



    m_speedHeading->Layout (RECT { left, top, right, top + scaler.ToPx (kHeadingHeightDip) }, scaler);
    top += scaler.ToPx (kHeadingHeightDip) + gap;

    m_rpm->Layout (RECT { left, top, right, top + scaler.ToPx (kRpmHeightDip) }, scaler);
    top += scaler.ToPx (kRpmHeightDip) + gap;

    m_gauge->Layout (RECT { left, top, right, top + scaler.ToPx (kGaugeHeightDip) }, scaler);
    top += scaler.ToPx (kGaugeHeightDip) + gap;

    m_chart->Layout (RECT { left, top, right, top + scaler.ToPx (kChartHeightDip) }, scaler);
    top += scaler.ToPx (kChartHeightDip) + gap;

    m_summary->Layout (RECT { left, top, right, top + labelH }, scaler);
    top += labelH + gap;

    m_start->Layout (RECT { left, top, left + buttonW, top + buttonH }, scaler);
    m_stop->Layout  (RECT { left + buttonW + gap, top, left + 2 * buttonW + gap, top + buttonH }, scaler);
    top += buttonH + gap;

    m_state->Layout (RECT { left, top, right, top + labelH }, scaler);
    top += labelH + scaler.ToPx (kSectionGapDip);

    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::LayoutVerify
//
//  The verify section from `top` down; returns where the next section goes.
//  The failure list has room for its longest text, kMaxFailureLines lines
//  and the count of the rest.
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestPage::LayoutVerify (int left, int right, int top)
{
    const DxuiDpiScaler  & scaler  = m_context.scaler;
    int                    gap     = scaler.ToPx (kRowGapDip);
    int                    labelH  = scaler.ToPx (kLabelHeightDip);
    int                    labelW  = scaler.ToPx (kOptionLabelWidthDip);
    int                    buttonW = scaler.ToPx (kButtonWidthDip);
    int                    buttonH = scaler.ToPx (kButtonHeightDip);



    m_verifyHeading->Layout (RECT { left, top, right, top + scaler.ToPx (kHeadingHeightDip) }, scaler);
    top += scaler.ToPx (kHeadingHeightDip) + gap;

    m_passesLabel->Layout (RECT { left, top, left + labelW, top + buttonH }, scaler);
    m_passes->Layout      (RECT { left + labelW, top, left + labelW + scaler.ToPx (kPassPickerWidthDip), top + buttonH }, scaler);
    top += buttonH + gap;

    m_patternLabel->Layout (RECT { left, top, left + labelW, top + buttonH }, scaler);
    m_pattern->Layout      (RECT { left + labelW, top, left + labelW + scaler.ToPx (kPatternWidthDip), top + buttonH }, scaler);
    top += buttonH + gap;

    m_neighbor->Layout (RECT { left, top, left + scaler.ToPx (kCheckboxWidthDip), top + buttonH }, scaler);
    top += buttonH + gap;

    m_verify->Layout     (RECT { left, top, left + buttonW, top + buttonH }, scaler);
    m_verifyStop->Layout (RECT { left + buttonW + gap, top, left + 2 * buttonW + gap, top + buttonH }, scaler);
    top += buttonH + gap;

    m_verifyState->Layout (RECT { left, top, right, top + labelH }, scaler);
    top += labelH + gap;

    m_grid->Layout (RECT { left, top, right, top + scaler.ToPx (kGridHeightDip) }, scaler);
    top += scaler.ToPx (kGridHeightDip) + gap;

    m_verifySummary->Layout (RECT { left, top, right, top + labelH }, scaler);
    top += labelH + gap;

    m_failures->Layout (RECT { left, top, right, top + (DriveTestPageModel::kMaxFailureLines + 1) * labelH }, scaler);
    top += (DriveTestPageModel::kMaxFailureLines + 1) * labelH + scaler.ToPx (kSectionGapDip);

    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::LayoutScan
//
//  The scan section from `top` down; returns where the next section goes.
//  The findings have room for kMaxFindingLines lines and the count of the
//  rest.
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestPage::LayoutScan (int left, int right, int top)
{
    const DxuiDpiScaler  & scaler   = m_context.scaler;
    int                    gap      = scaler.ToPx (kRowGapDip);
    int                    labelH   = scaler.ToPx (kLabelHeightDip);
    int                    buttonW  = scaler.ToPx (kButtonWidthDip);
    int                    buttonH  = scaler.ToPx (kButtonHeightDip);
    int                    findingH = (DriveTestPageModel::kMaxFindingLines + 1) * labelH;



    m_scanHeading->Layout (RECT { left, top, right, top + scaler.ToPx (kHeadingHeightDip) }, scaler);
    top += scaler.ToPx (kHeadingHeightDip) + gap;

    m_scan->Layout     (RECT { left, top, left + buttonW, top + buttonH }, scaler);
    m_scanStop->Layout (RECT { left + buttonW + gap, top, left + 2 * buttonW + gap, top + buttonH }, scaler);
    top += buttonH + gap;

    m_scanState->Layout (RECT { left, top, right, top + labelH }, scaler);
    top += labelH + gap;

    m_heatMap->Layout (RECT { left, top, right, top + scaler.ToPx (kHeatMapHeightDip) }, scaler);
    top += scaler.ToPx (kHeatMapHeightDip) + gap;

    m_readout->Layout (RECT { left, top, right, top + labelH }, scaler);
    top += labelH + gap;

    m_findings->Layout (RECT { left, top, right, top + findingH }, scaler);
    top += findingH + scaler.ToPx (kSectionGapDip);

    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::LayoutCapture
//
//  The capture section from `top` down; returns where it ends.
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestPage::LayoutCapture (int left, int right, int top)
{
    const DxuiDpiScaler  & scaler  = m_context.scaler;
    int                    gap     = scaler.ToPx (kRowGapDip);
    int                    labelH  = scaler.ToPx (kLabelHeightDip);
    int                    labelW  = scaler.ToPx (kOptionLabelWidthDip);
    int                    buttonW = scaler.ToPx (kButtonWidthDip);
    int                    buttonH = scaler.ToPx (kButtonHeightDip);
    int                    trackW  = scaler.ToPx (kTrackPickerWidthDip);



    m_captureHeading->Layout (RECT { left, top, right, top + scaler.ToPx (kHeadingHeightDip) }, scaler);
    top += scaler.ToPx (kHeadingHeightDip) + gap;

    m_trackLabel->Layout     (RECT { left, top, left + labelW, top + buttonH }, scaler);
    m_captureTrack->Layout   (RECT { left + labelW, top, left + labelW + trackW, top + buttonH }, scaler);
    m_captureQuarter->Layout (RECT { left + labelW + trackW + gap, top, left + labelW + trackW + gap + scaler.ToPx (kQuarterWidthDip), top + buttonH }, scaler);
    top += buttonH + gap;

    m_capture->Layout     (RECT { left, top, left + buttonW, top + buttonH }, scaler);
    m_captureSave->Layout (RECT { left + buttonW + gap, top, left + 2 * buttonW + gap, top + buttonH }, scaler);
    top += buttonH + gap;

    m_captureState->Layout (RECT { left, top, right, top + labelH }, scaler);
    top += labelH + scaler.ToPx (kSectionGapDip);

    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::Hide
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::Hide()
{
    SetVisible (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::Update
//
//  The drive map is read again each time, so a drive that appears or goes
//  away while the page is visible is picked up.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::Update (const std::wstring & linkId, bool visible)
{
    std::wstring         link;
    int                  slot    = 0;
    int                  drive   = 0;
    CassoLinkSession   * session = nullptr;
    std::string          name;



    if (visible && TreeModel::TryParseLinkId (linkId, link, slot, drive))
    {
        name = TextEncoding::WideToNarrow (link);

        if (name != m_link)
        {
            m_link = name;
            m_chart->Clear();

            for (const SpeedReading & reading : GetRun().model.GetRun().GetReadings())
            {
                m_chart->Add (reading.timeMs, reading.rpm);
            }
        }

        session = (m_context.app.links != nullptr) ? m_context.app.links->GetSession (m_link) : nullptr;
        GetRun().model.SetDriveMap (session != nullptr ? session->GetDriveMap() : (Byte) 0);
    }

    SetVisible (visible && !m_link.empty());
    Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::Refresh
//
//  Every Apple's run takes its feed, so a run ends while another Apple's
//  page is shown; the shown Apple's readings go on the chart as well, and
//  its verified tracks on the grid.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::Refresh()
{
    HRESULT          hr = S_OK;
    CassoLinkStatus  status;



    for (auto & [name, run] : m_runs)
    {
        if (run.feed == nullptr)
        {
            continue;
        }

        for (const VerifyTrack & track : run.feed->TakeTracks())
        {
            run.model.AddTrackResults (track.pass, track.track, track.results);
        }

        run.model.AddScanSamples (run.feed->TakeSamples());

        for (const SpeedReading & reading : run.feed->TakeReadings())
        {
            run.model.AddReading (reading.timeMs, reading.rpm);

            if (name == m_link)
            {
                m_chart->Add (reading.timeMs, reading.rpm);
            }
        }

        if (!run.feed->TryTakeEnd (hr, status))
        {
            continue;
        }

        if (run.model.GetKind() == DriveTestKind::Capture)
        {
            run.model.FinishCapture (hr, run.feed->TakeCapture());
        }
        else
        {
            run.model.Finish (hr, status);
        }

        run.feed.reset();
    }

    ApplyModel();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::GetRun
//
////////////////////////////////////////////////////////////////////////////////

DriveTestPage::Run & DriveTestPage::GetRun()
{
    return m_runs[m_link];
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::SetVisible
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::SetVisible (bool visible)
{
    IDxuiControl  * controls[] = { m_driveLabel, m_drives, m_speedHeading, m_rpm, m_gauge, m_chart, m_start, m_stop, m_state, m_summary,
                                   m_verifyHeading, m_passesLabel, m_passes, m_patternLabel, m_pattern, m_neighbor, m_verify, m_verifyStop,
                                   m_verifyState, m_grid, m_verifySummary, m_failures, m_scanHeading, m_scan, m_scanStop, m_scanState,
                                   m_heatMap, m_readout, m_findings, m_captureHeading, m_trackLabel, m_captureTrack, m_captureQuarter,
                                   m_capture, m_captureSave, m_captureState };



    m_isVisible = visible;

    if (!visible)
    {
        FocusStop (Stop::Count);
    }

    for (IDxuiControl * control : controls)
    {
        control->SetVisible (visible);
    }

    if (visible)
    {
        Layout (m_content);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::ApplyModel
//
//  The controls set from the shown Apple's model. A focused control that is
//  hidden or disabled passes focus to the next stop, or the one before it.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::ApplyModel()
{
    const DriveTestPageModel  & model = GetRun().model;
    std::vector<std::wstring>   labels;
    Stop                        next  = Stop::Count;



    for (int drive : model.GetDrives())
    {
        labels.push_back (std::format (L"Drive {}", drive));
    }

    if (labels != m_drives->GetSegments())
    {
        m_drives->SetSegments (labels);
    }

    m_drives->SetSelected    (model.GetSelectedIndex());
    m_drives->SetVisible     (m_isVisible && !labels.empty());
    m_driveLabel->SetVisible (m_isVisible && !labels.empty());

    for (int index = 0; index < (int) labels.size(); index++)
    {
        m_drives->SetSegmentEnabled (index, !model.IsActive() || index == model.GetSelectedIndex());
    }

    m_rpm->SetText       (model.GetRpmText());
    m_summary->SetText   (model.GetSummaryText());
    m_state->SetText     (model.GetStateText());
    m_state->SetTextRole (model.GetKind() == DriveTestKind::Speed && model.GetState() == DriveTestState::Failed ? DxuiTextRole::Error : DxuiTextRole::Body);

    if (model.HasReading())
    {
        m_gauge->SetValue (model.GetLatest());
    }
    else
    {
        m_gauge->ClearValue();
    }

    m_start->SetEnabled (model.CanStart());
    m_stop->SetEnabled  (model.CanStopSpeed());

    m_passes->SetSelected  (model.GetPassIndex());
    m_pattern->SetSelected (model.GetPattern());

    for (int index = 0; index < (int) DriveTestPageModel::kPassChoices.size(); index++)
    {
        m_passes->SetSegmentEnabled (index, model.CanSetOptions() || index == model.GetPassIndex());
    }

    for (int index = 0; index < DriveTestPageModel::kPatternCount; index++)
    {
        m_pattern->SetSegmentEnabled (index, model.CanSetOptions() || index == model.GetPattern());
    }

    m_neighbor->SetChecked (model.IsNeighborCheck());
    m_neighbor->SetEnabled (model.CanSetOptions());

    m_verify->SetEnabled     (model.CanStart());
    m_verifyStop->SetEnabled (model.CanStopVerify());

    m_grid->SetSectors (model.GetSectors());

    m_verifyState->SetText     (model.GetVerifyStateText());
    m_verifyState->SetTextRole (model.GetKind() == DriveTestKind::Verify && model.GetState() == DriveTestState::Failed ? DxuiTextRole::Error : DxuiTextRole::Body);
    m_verifySummary->SetText   (model.GetVerifySummaryText());
    m_failures->SetText        (model.GetFailureListText());

    ApplyScan();

    if (m_focused != Stop::Count && !model.IsStopAvailable (m_focused))
    {
        next = model.GetTabStop (m_focused, false);
        FocusStop (next != Stop::Count ? next : model.GetTabStop (m_focused, true));
    }

    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::ApplyScan
//
//  The scan's and the capture's controls set from the page's Apple's model:
//  each scanned position's strength in the heat map, and no value for one
//  not scanned.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::ApplyScan()
{
    const DriveTestPageModel  & model    = GetRun().model;
    int                         selected = model.GetSelectedPosition();



    for (const QuarterTrackSample & sample : model.GetScanSamples())
    {
        if (sample.isScanned)
        {
            m_heatMap->SetValue (DriveTestPageModel::GetPositionRow (sample.position), DriveTestPageModel::GetPositionColumn (sample.position), sample.strength);
        }
        else
        {
            m_heatMap->ClearValue (DriveTestPageModel::GetPositionRow (sample.position), DriveTestPageModel::GetPositionColumn (sample.position));
        }
    }

    m_heatMap->SetSelectedCell (DriveTestPageModel::GetPositionRow (selected), DriveTestPageModel::GetPositionColumn (selected));

    m_scan->SetEnabled     (model.CanStart());
    m_scanStop->SetEnabled (model.CanStopScan());

    m_scanState->SetText     (model.GetScanStateText());
    m_scanState->SetTextRole (model.GetKind() == DriveTestKind::Scan && model.GetState() == DriveTestState::Failed ? DxuiTextRole::Error : DxuiTextRole::Body);
    m_readout->SetText       (model.GetReadoutText());
    m_findings->SetText      (model.GetFindingsText());

    m_captureTrack->SetSelected (model.GetCaptureTrack());
    m_captureTrack->SetEnabled  (model.CanSetOptions());

    m_captureQuarter->SetSelected (model.GetCaptureQuarter());

    for (int index = 0; index < QuarterTrackScan::kPositionsPerTrack; index++)
    {
        m_captureQuarter->SetSegmentEnabled (index, model.CanSetOptions() || index == model.GetCaptureQuarter());
    }

    m_capture->SetEnabled     (model.CanStart());
    m_captureSave->SetEnabled (model.CanSave());

    m_captureState->SetText     (model.GetCaptureStateText());
    m_captureState->SetTextRole (model.GetKind() == DriveTestKind::Capture && model.GetState() == DriveTestState::Failed ? DxuiTextRole::Error : DxuiTextRole::Body);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::Start
//
//  The test runs on the link's thread, through the session's queue. Its
//  completion has no message: the page's state line has how the run ended.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::Start()
{
    HRESULT                          hr    = S_OK;
    Run                            & run   = GetRun();
    int                              drive = run.model.GetSelectedDrive();
    std::shared_ptr<DriveSpeedFeed>  feed  = std::make_shared<DriveSpeedFeed>();



    BAIL_OUT_IF (!run.model.CanStart() || m_context.app.links == nullptr, S_OK);

    run.model.Start();
    run.feed = feed;
    m_chart->Clear();

    hr = m_context.app.links->Submit (m_link, [drive, feed] (CassoLinkSession & session)
    {
        return session.RunDriveTest (drive, [drive, feed] (CassoLinkHost & host, LinkOperation &, const std::function<void (int)> & report, const std::function<bool()> &)
        {
            return RunSpeedTest (host, drive, *feed, report);
        });
    },
    m_guard.Guard ([] (const LinkOperation &) { return std::wstring(); }));

    if (FAILED (hr))
    {
        run.model.Fail (L"The drive test couldn't be started.");
        run.feed.reset();
    }

Error:
    ApplyModel();
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::StartVerify
//
//  The verify erases the disk, so a confirmation opens first, with Cancel as
//  the default button, and nothing goes to the Apple unless the user confirms. Then it
//  runs as Start runs the speed test.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::StartVerify()
{
    HRESULT                          hr      = S_OK;
    Run                            & run     = GetRun();
    int                              drive   = run.model.GetSelectedDrive();
    int                              passes  = run.model.GetPasses();
    Byte                             pattern = run.model.GetPatternByte();
    std::wstring                     text    = run.model.GetConfirmText();
    std::shared_ptr<DriveSpeedFeed>  feed    = std::make_shared<DriveSpeedFeed>();
    int                              answer  = IDCANCEL;



    BAIL_OUT_IF (!run.model.CanStart() || m_context.app.links == nullptr, S_OK);

    answer = DxuiMessageBox (m_context.window.GetHwnd(), m_context.theme, text.c_str(), L"Format and verify",
                             MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2, { L"Erase and test", L"Cancel" }, 0);
    BAIL_OUT_IF (answer != IDOK || !run.model.CanStart(), S_OK);

    run.model.StartVerify();
    run.feed = feed;

    hr = m_context.app.links->Submit (m_link, [drive, passes, pattern, feed] (CassoLinkSession & session)
    {
        return session.RunDriveTest (drive, [drive, passes, pattern, feed] (CassoLinkHost & host, LinkOperation &, const std::function<void (int)> & report, const std::function<bool()> & isCanceled)
        {
            return RunVerifyTest (host, drive, passes, pattern, *feed, report, isCanceled);
        });
    },
    m_guard.Guard ([] (const LinkOperation &) { return std::wstring(); }));

    if (FAILED (hr))
    {
        run.model.Fail (L"The drive test couldn't be started.");
        run.feed.reset();
    }

Error:
    ApplyModel();
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::StartScan
//
//  The scan writes nothing, so it starts with no confirmation.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::StartScan()
{
    Run                            & run   = GetRun();
    int                              drive = run.model.GetSelectedDrive();
    std::shared_ptr<DriveSpeedFeed>  feed  = std::make_shared<DriveSpeedFeed>();



    if (!run.model.CanStart() || m_context.app.links == nullptr)
    {
        return;
    }

    run.model.StartScan();
    run.feed = feed;

    SubmitRun ([drive, feed] (CassoLinkHost & host, const std::function<void (int)> & report, const std::function<bool()> &)
    {
        return RunScanTest (host, drive, *feed, report);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::StartCapture
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::StartCapture()
{
    Run                            & run      = GetRun();
    int                              drive    = run.model.GetSelectedDrive();
    int                              position = run.model.GetCapturePosition();
    std::shared_ptr<DriveSpeedFeed>  feed     = std::make_shared<DriveSpeedFeed>();



    if (!run.model.CanStart() || m_context.app.links == nullptr)
    {
        return;
    }

    run.model.StartCapture();
    run.feed = feed;

    SubmitRun ([drive, position, feed] (CassoLinkHost & host, const std::function<void (int)> & report, const std::function<bool()> &)
    {
        return RunCaptureTest (host, drive, position, *feed, report);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::SubmitRun
//
//  The run's work goes to the link's thread through the session's queue, for
//  the drive picked. Its completion has no message: the section's state line
//  has how the run ended.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::SubmitRun (const std::function<HRESULT (CassoLinkHost & host, const std::function<void (int)> & report, const std::function<bool()> & isCanceled)> & work)
{
    HRESULT   hr    = S_OK;
    Run     & run   = GetRun();
    int       drive = run.model.GetSelectedDrive();



    hr = m_context.app.links->Submit (m_link, [drive, work] (CassoLinkSession & session)
    {
        return session.RunDriveTest (drive, [work] (CassoLinkHost & host, LinkOperation &, const std::function<void (int)> & report, const std::function<bool()> & isCanceled)
        {
            return work (host, report, isCanceled);
        });
    },
    m_guard.Guard ([] (const LinkOperation &) { return std::wstring(); }));

    if (FAILED (hr))
    {
        run.model.Fail (L"The drive test couldn't be started.");
        run.feed.reset();
    }

    ApplyModel();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::SaveCapture
//
//  The image goes where the user picks, through the image picker, as the
//  link's disk images do.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::SaveCapture()
{
    HRESULT                  hr     = S_OK;
    Run                    & run    = GetRun();
    FileDialogSpec           spec;
    std::filesystem::path    picked;
    bool                     chosen = false;



    BAIL_OUT_IF (!run.model.CanSave(), S_OK);

    spec.filters          = { FileDialogFilter { L"WOZ disk images", L"*.woz" } };
    spec.defaultExtension = L"woz";
    spec.defaultFileName  = run.model.GetCaptureFileName();
    spec.title            = L"Save captured track";
    spec.content          = FileDialogContent::Images;

    hr = m_context.dialogs.PickFileToSave (m_context.window.GetHwnd(), spec, picked, chosen);
    CHR (hr);
    BAIL_OUT_IF (!chosen, S_OK);

    hr = m_context.browser.GetOperations().GetFileIo().WriteAllBytes (TextEncoding::WideToNarrow (picked.wstring()), run.model.GetCapture().woz);
    CHR (hr);

Error:
    if (FAILED (hr))
    {
        DxuiMessageBox (m_context.window.GetHwnd(), m_context.theme, L"The captured track couldn't be saved.", L"Save captured track", MB_OK | MB_ICONERROR);
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::StopTest
//
//  The session's Cancel reaches the Apple between readings.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::StopTest()
{
    CassoLinkSession  * session = nullptr;



    if (!GetRun().model.CanStop())
    {
        return;
    }

    GetRun().model.RequestStop();
    session = (m_context.app.links != nullptr) ? m_context.app.links->GetSession (m_link) : nullptr;

    if (session != nullptr)
    {
        session->Cancel();
    }

    ApplyModel();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::RunSpeedTest
//
//  A reading's time is the PC's clock as it arrives. Each report posts a
//  message to the window, which refreshes the page.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestPage::RunSpeedTest (CassoLinkHost & host, int drive, DriveSpeedFeed & feed, const std::function<void (int percent)> & report)
{
    HRESULT          hr        = S_OK;
    CassoLinkStatus  status;
    const Byte       request[] = { (Byte) drive };



    hr = host.RunDriveTest (CassoLinkCodec::kDriveTestSpeed, request, [&feed, &report] (const CassoLinkPacket & packet)
    {
        HRESULT  hrReading = S_OK;
        double   rpm       = 0.0;



        if (packet.command != CassoLinkCodec::kDriveTestSpeedReading)
        {
            return;
        }

        hrReading = DriveSpeedTest::DecodeReading (packet.payload, rpm);

        if (SUCCEEDED (hrReading))
        {
            feed.AddReading ((int64_t) GetTickCount64(), rpm);
            report (0);
        }
    }, status);

    feed.Finish (hr, status);
    report (0);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::RunVerifyTest
//
//  Each pass is a CMDDTVERIFY of every track, with the pass's number, so the
//  Apple writes a different pattern each pass and adds to its failure counts.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestPage::RunVerifyTest (CassoLinkHost & host, int drive, int passes, Byte pattern, DriveSpeedFeed & feed, const std::function<void (int percent)> & report, const std::function<bool()> & isCanceled)
{
    HRESULT          hr     = S_OK;
    CassoLinkStatus  status;
    bool             isDone = false;



    for (int pass = 1; pass <= passes && !isDone; pass++)
    {
        const Byte  request[] = { (Byte) drive, (Byte) DriveTestPageModel::kFirstTrack, (Byte) DriveTestPageModel::kLastTrack, (Byte) pass, pattern };



        hr = host.RunDriveTest (CassoLinkCodec::kDriveTestVerify, request, [&feed, &report, pass] (const CassoLinkPacket & packet)
        {
            HRESULT      hrTrack = S_OK;
            VerifyTrack  track;



            if (packet.command != CassoLinkCodec::kDriveTestTrack)
            {
                return;
            }

            hrTrack = TrackVerifyTest::DecodeTrack (packet.payload, track.track, track.results);

            if (SUCCEEDED (hrTrack))
            {
                track.pass = pass;
                feed.AddTrack (track);
                report (0);
            }
        }, status);

        isDone = FAILED (hr) || status.error != CassoLinkHost::kErrorNone || (isCanceled && isCanceled());
    }

    feed.Finish (hr, status);
    report (0);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::RunScanTest
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestPage::RunScanTest (CassoLinkHost & host, int drive, DriveSpeedFeed & feed, const std::function<void (int percent)> & report)
{
    HRESULT          hr        = S_OK;
    CassoLinkStatus  status;
    const Byte       request[] = { (Byte) drive, 0, (Byte) (QuarterTrackScan::kPositionCount - 1) };



    hr = host.RunDriveTest (CassoLinkCodec::kDriveTestScan, request, [&feed, &report] (const CassoLinkPacket & packet)
    {
        HRESULT                          hrGroup = S_OK;
        int                              first   = 0;
        std::vector<QuarterTrackSample>  samples;



        if (packet.command != CassoLinkCodec::kDriveTestScanReading)
        {
            return;
        }

        hrGroup = QuarterTrackScan::DecodePositions (packet.payload, first, samples);

        if (SUCCEEDED (hrGroup))
        {
            feed.AddSamples (samples);
            report (0);
        }
    }, status);

    feed.Finish (hr, status);
    report (0);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::RunCaptureTest
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestPage::RunCaptureTest (CassoLinkHost & host, int drive, int position, DriveSpeedFeed & feed, const std::function<void (int percent)> & report)
{
    HRESULT             hr     = S_OK;
    TrackCaptureResult  result;
    CassoLinkStatus     status;



    hr = TrackCaptureTest::Capture (host, (Byte) drive, position, result);

    feed.SetCapture (result);
    feed.Finish (hr, status);
    report (0);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::HandleFocusEntered
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::HandleFocusEntered (bool forward)
{
    if (m_isVisible)
    {
        FocusStop (GetRun().model.GetEntryStop (forward));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::HandleTabKey
//
//  False once the walk passes the first or last stop, so the walk moves on
//  to the next pane.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPage::HandleTabKey (const DxuiKeyEvent & ev)
{
    if (!m_isVisible || m_focused == Stop::Count)
    {
        return false;
    }

    FocusStop (GetRun().model.GetTabStop (m_focused, ev.shift));

    return m_focused != Stop::Count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::HandleKey
//
//  Enter and Space click the focused button or toggle the check box. On a
//  picker, the arrow keys pick the choice before or after; on a button, they
//  move to the next button of its section when it is enabled.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPage::HandleKey (const DxuiKeyEvent & ev)
{
    DriveTestPageModel  & model     = GetRun().model;
    bool                  isBack    = ev.vk == VK_LEFT || ev.vk == VK_UP;
    bool                  isArrow   = isBack || ev.vk == VK_RIGHT || ev.vk == VK_DOWN;
    bool                  isPicker  = m_focused == Stop::DrivePicker || m_focused == Stop::Passes || m_focused == Stop::Pattern || m_focused == Stop::CaptureQuarter;
    bool                  isButton  = m_focused == Stop::Start || m_focused == Stop::Stop || m_focused == Stop::Verify || m_focused == Stop::VerifyStop ||
                                      m_focused == Stop::Scan || m_focused == Stop::ScanStop || m_focused == Stop::Capture || m_focused == Stop::CaptureSave;
    bool                  isHandled = false;
    Stop                  next      = Stop::Count;



    if (!m_isVisible || m_focused == Stop::Count)
    {
        return false;
    }

    //  The heat map takes Ctrl+Home and Ctrl+End, and the track list its
    //  keys whether up or down.
    if (m_focused == Stop::HeatMap)
    {
        return m_heatMap->OnKey (ev);
    }

    if (m_focused == Stop::CaptureTrack)
    {
        return m_captureTrack->OnKey (ev);
    }

    if (ev.kind != DxuiKeyEventKind::Down || ev.ctrl || ev.alt)
    {
        return false;
    }

    if (ev.vk == VK_RETURN || ev.vk == VK_SPACE)
    {
        ClickStop (m_focused);
        isHandled = true;
    }
    else if (isArrow && isPicker)
    {
        isHandled = MovePick (isBack);
    }
    else if (isArrow && isButton)
    {
        next = model.GetTabStop (m_focused, isBack);

        if ((m_focused == Stop::Start   || m_focused == Stop::Stop)        && (next == Stop::Start   || next == Stop::Stop) ||
            (m_focused == Stop::Verify  || m_focused == Stop::VerifyStop)  && (next == Stop::Verify  || next == Stop::VerifyStop) ||
            (m_focused == Stop::Scan    || m_focused == Stop::ScanStop)    && (next == Stop::Scan    || next == Stop::ScanStop) ||
            (m_focused == Stop::Capture || m_focused == Stop::CaptureSave) && (next == Stop::Capture || next == Stop::CaptureSave))
        {
            FocusStop (next);
        }

        isHandled = true;
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::MovePick
//
//  The focused picker's choice before or after the one picked.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPage::MovePick (bool isBack)
{
    DriveTestPageModel  & model = GetRun().model;
    int                   step  = isBack ? -1 : 1;



    switch (m_focused)
    {
        case Stop::DrivePicker:    model.SelectIndex          (model.GetSelectedIndex() + step);  break;
        case Stop::Passes:         model.SelectPassIndex      (model.GetPassIndex() + step);      break;
        case Stop::Pattern:        model.SelectPattern        (model.GetPattern() + step);        break;
        case Stop::CaptureQuarter: model.SelectCaptureQuarter (model.GetCaptureQuarter() + step); break;
        default:                   return false;
    }

    ApplyModel();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::GetFocusedControl
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * DriveTestPage::GetFocusedControl() const
{
    IDxuiControl  * control = m_start;



    switch (m_focused)
    {
        case Stop::DrivePicker:    control = m_drives;         break;
        case Stop::Stop:           control = m_stop;           break;
        case Stop::Passes:         control = m_passes;         break;
        case Stop::Pattern:        control = m_pattern;        break;
        case Stop::NeighborCheck:  control = m_neighbor;       break;
        case Stop::Verify:         control = m_verify;         break;
        case Stop::VerifyStop:     control = m_verifyStop;     break;
        case Stop::Scan:           control = m_scan;           break;
        case Stop::ScanStop:       control = m_scanStop;       break;
        case Stop::HeatMap:        control = m_heatMap;        break;
        case Stop::CaptureTrack:   control = m_captureTrack;   break;
        case Stop::CaptureQuarter: control = m_captureQuarter; break;
        case Stop::Capture:        control = m_capture;        break;
        case Stop::CaptureSave:    control = m_captureSave;    break;
        default:                   control = m_start;          break;
    }

    return control;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::FocusStop
//
//  Stop::Count takes focus off every control.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::FocusStop (Stop stop)
{
    m_focused = stop;

    for (DxuiButton * button : { m_start, m_stop, m_verify, m_verifyStop, m_scan, m_scanStop, m_capture, m_captureSave })
    {
        button->SetFocusCueVisible (true);
    }

    m_drives->SetFocused         (stop == Stop::DrivePicker);
    m_start->SetFocused          (stop == Stop::Start);
    m_stop->SetFocused           (stop == Stop::Stop);
    m_passes->SetFocused         (stop == Stop::Passes);
    m_pattern->SetFocused        (stop == Stop::Pattern);
    m_neighbor->SetFocused       (stop == Stop::NeighborCheck);
    m_verify->SetFocused         (stop == Stop::Verify);
    m_verifyStop->SetFocused     (stop == Stop::VerifyStop);
    m_scan->SetFocused           (stop == Stop::Scan);
    m_scanStop->SetFocused       (stop == Stop::ScanStop);
    m_heatMap->OnFocusChanged    (stop == Stop::HeatMap);
    m_captureTrack->SetFocused   (stop == Stop::CaptureTrack);
    m_captureQuarter->SetFocused (stop == Stop::CaptureQuarter);
    m_capture->SetFocused        (stop == Stop::Capture);
    m_captureSave->SetFocused    (stop == Stop::CaptureSave);

    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::ClickStop
//
//  A button is clicked; the check box is toggled.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::ClickStop (Stop stop)
{
    DriveTestPageModel  & model = GetRun().model;



    switch (stop)
    {
        case Stop::Start:       m_start->Click();       break;
        case Stop::Stop:        m_stop->Click();        break;
        case Stop::Verify:      m_verify->Click();      break;
        case Stop::VerifyStop:  m_verifyStop->Click();  break;
        case Stop::Scan:        m_scan->Click();        break;
        case Stop::ScanStop:    m_scanStop->Click();    break;
        case Stop::Capture:     m_capture->Click();     break;
        case Stop::CaptureSave: m_captureSave->Click(); break;

        case Stop::NeighborCheck:
            model.SetNeighborCheck (!model.IsNeighborCheck());
            ApplyModel();
            break;

        default:
            break;
    }
}




