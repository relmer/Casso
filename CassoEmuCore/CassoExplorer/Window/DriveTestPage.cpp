#include "Pch.h"

#include "CassoExplorer/Window/DriveTestPage.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/DiskOperations.h"
#include "CassoExplorer/Model/DriveSpeedFeed.h"
#include "CassoExplorer/Model/DriveTestPrompt.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "CassoExplorer/Window/DriveSpeedGauge.h"
#include "CassoExplorer/Window/DriveStepperMap.h"
#include "CassoExplorer/Window/DriveVerifyGrid.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/Diagnostics/DiskCheckGate.h"
#include "CassoLink/Diagnostics/QuarterTrackScan.h"
#include "CassoLink/Diagnostics/StepperTest.h"
#include "CassoLink/Diagnostics/TrackCaptureTest.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Seams/IHostDialogs.h"
#include "Seams/IMessageBoxes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::DriveTestPage
//
////////////////////////////////////////////////////////////////////////////////

DriveTestPage::DriveTestPage (ExplorerContext & context, IDriveTestHost & host)
    : m_context (context),
      m_host    (host)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::~DriveTestPage
//
//  Any wait for the user's answer to a disk check ends unconfirmed, so
//  nothing is written once the page is gone.
//
////////////////////////////////////////////////////////////////////////////////

DriveTestPage::~DriveTestPage()
{
    for (auto & [name, run] : m_runs)
    {
        if (run.prompt != nullptr)
        {
            run.prompt->Abandon();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::Create
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::Create()
{
    m_panel = m_host.GetChildPanel().CreateChild<DxuiScrollPanel>();
    m_panel->SetLineStepPx (m_host.GetScaler().ToPx (kLabelHeightDip));

    m_driveLabel = m_panel->CreateChild<DxuiLabel>();
    m_driveLabel->SetText     (L"Drive");
    m_driveLabel->SetTextRole (DxuiTextRole::Body);

    m_drives = m_panel->CreateChild<DxuiSegmentedControl>();
    m_drives->SetOnChange ([this] (int index)
    {
        GetRun().model.SelectIndex (index);
        ApplyModel();
    });

    m_speedHeading = m_panel->CreateChild<DxuiLabel>();
    m_speedHeading->SetText        (L"Speed");
    m_speedHeading->SetTextRole    (DxuiTextRole::Heading);
    m_speedHeading->SetFontSizeDip (kHeadingFontDip);
    m_speedHeading->SetFontWeight  (DxuiFontWeight::SemiBold);

    m_rpm = m_panel->CreateChild<DxuiLabel>();
    m_rpm->SetTextRole    (DxuiTextRole::Body);
    m_rpm->SetFontSizeDip (kRpmFontDip);

    m_gauge = m_panel->CreateChild<DriveSpeedGauge>();
    m_gauge->SetRange      (DriveTestPageModel::kGaugeLowRpm, DriveTestPageModel::kGaugeHighRpm);
    m_gauge->SetTargetBand (DriveTestPageModel::kTargetLowRpm, DriveTestPageModel::kTargetHighRpm);

    m_chart = m_panel->CreateChild<DxuiStripChart>();
    m_chart->SetWindowMs   (DriveSpeedRun::kWindowMs);
    m_chart->SetValueRange (DriveTestPageModel::kGaugeLowRpm, DriveTestPageModel::kGaugeHighRpm);
    m_chart->SetTargetBand (DriveTestPageModel::kTargetLowRpm, DriveTestPageModel::kTargetHighRpm);

    m_start = m_panel->CreateChild<DxuiButton> (L"Start");
    m_start->SetVariant (DxuiButton::Variant::Primary);
    m_start->SetOnClick ([this]() { Start(); });

    m_stop = m_panel->CreateChild<DxuiButton> (L"Stop");
    m_stop->SetOnClick ([this]() { StopTest(); });

    m_state = m_panel->CreateChild<DxuiLabel>();
    m_state->SetTextRole (DxuiTextRole::Body);

    m_summary = m_panel->CreateChild<DxuiLabel>();
    m_summary->SetTextRole (DxuiTextRole::Muted);

    m_verifyHeading = m_panel->CreateChild<DxuiLabel>();
    m_verifyHeading->SetText        (L"Format and verify");
    m_verifyHeading->SetTextRole    (DxuiTextRole::Heading);
    m_verifyHeading->SetFontSizeDip (kHeadingFontDip);
    m_verifyHeading->SetFontWeight  (DxuiFontWeight::SemiBold);

    m_passesLabel = m_panel->CreateChild<DxuiLabel>();
    m_passesLabel->SetText     (L"Passes");
    m_passesLabel->SetTextRole (DxuiTextRole::Body);

    m_passes = m_panel->CreateChild<DxuiSegmentedControl>();
    m_passes->SetSegments (DriveTestPageModel::GetPassLabels());
    m_passes->SetOnChange ([this] (int index)
    {
        GetRun().model.SelectPassIndex (index);
        ApplyModel();
    });

    m_patternLabel = m_panel->CreateChild<DxuiLabel>();
    m_patternLabel->SetText     (L"Pattern");
    m_patternLabel->SetTextRole (DxuiTextRole::Body);

    m_pattern = m_panel->CreateChild<DxuiSegmentedControl>();
    m_pattern->SetSegments (DriveTestPageModel::GetPatternLabels());
    m_pattern->SetOnChange ([this] (int index)
    {
        GetRun().model.SelectPattern (index);
        ApplyModel();
    });

    m_neighbor = m_panel->CreateChild<DxuiCheckbox> (L"Check neighboring tracks for damage");
    m_neighbor->SetOnChange ([this] (bool checked)
    {
        GetRun().model.SetNeighborCheck (checked);
        ApplyModel();
    });

    CreateLeave (DriveTestKind::Verify, m_verifyLeave);

    m_grid = m_panel->CreateChild<DriveVerifyGrid>();

    m_verifySummary = m_panel->CreateChild<DxuiLabel>();
    m_verifySummary->SetTextRole (DxuiTextRole::Body);

    m_verify = m_panel->CreateChild<DxuiButton> (L"Verify");
    m_verify->SetVariant (DxuiButton::Variant::Primary);
    m_verify->SetOnClick ([this]() { StartVerify(); });

    m_verifyStop = m_panel->CreateChild<DxuiButton> (L"Stop");
    m_verifyStop->SetOnClick ([this]() { StopTest(); });

    m_verifyState = m_panel->CreateChild<DxuiLabel>();
    m_verifyState->SetTextRole (DxuiTextRole::Body);

    m_failures = m_panel->CreateChild<DxuiLabel>();
    m_failures->SetTextRole (DxuiTextRole::Body);

    CreateStepper();
    CreateScanAndCapture();

    SetVisible (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::CreateStepper
//
//  The stepper test's controls. The health dot's color is the health of the
//  last stepper test ApplyStepper set.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::CreateStepper()
{
    m_stepperHeading = m_panel->CreateChild<DxuiLabel>();
    m_stepperHeading->SetText        (L"Stepper test");
    m_stepperHeading->SetTextRole    (DxuiTextRole::Heading);
    m_stepperHeading->SetFontSizeDip (kHeadingFontDip);
    m_stepperHeading->SetFontWeight  (DxuiFontWeight::SemiBold);

    CreateLeave (DriveTestKind::Stepper, m_stepperLeave);

    m_stepperStart = m_panel->CreateChild<DxuiButton> (L"Start");
    m_stepperStart->SetVariant (DxuiButton::Variant::Primary);
    m_stepperStart->SetOnClick ([this]() { StartStepper(); });

    m_stepperStop = m_panel->CreateChild<DxuiButton> (L"Stop");
    m_stepperStop->SetOnClick ([this]() { StopTest(); });

    m_stepperState = m_panel->CreateChild<DxuiLabel>();
    m_stepperState->SetTextRole (DxuiTextRole::Body);

    m_stepperMap = m_panel->CreateChild<DriveStepperMap>();

    m_stepperDot = m_panel->CreateChild<DxuiStatusDot>();
    m_stepperDot->SetColorFn ([this] (const IDxuiTheme & theme) { return DriveTestTreeModel::GetHealthColor (m_stepHealth, theme); });

    m_stepperWord = m_panel->CreateChild<DxuiLabel>();
    m_stepperWord->SetTextRole (DxuiTextRole::Body);

    m_stepFindings = m_panel->CreateChild<DxuiLabel>();
    m_stepFindings->SetTextRole (DxuiTextRole::Body);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::CreateLeave
//
//  "Leave the disk formatted as" of the verify or the stepper test: its
//  label, the format, and the volume name or number field with the message
//  under it for a value a run can't use.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::CreateLeave (DriveTestKind kind, LeaveControls & outControls)
{
    outControls.label = m_panel->CreateChild<DxuiLabel>();
    outControls.label->SetText     (L"Leave the disk formatted as");
    outControls.label->SetTextRole (DxuiTextRole::Body);

    outControls.format = m_panel->CreateChild<DxuiComboBox>();
    outControls.format->SetPopupHost (m_host.GetPopupHost());
    outControls.format->SetItems     (DriveTestPageModel::GetLeaveLabels());
    outControls.format->SetSelect    ([this, kind] (int index)
    {
        GetRun().model.SelectLeaveFormat (kind, index);
        ApplyModel();
    });

    outControls.fieldLabel = m_panel->CreateChild<DxuiLabel>();
    outControls.fieldLabel->SetTextRole (DxuiTextRole::Body);

    outControls.field = m_panel->CreateChild<DxuiTextInput>();
    outControls.field->SetTheme        (m_host.GetTheme());
    outControls.field->SetHwnd         (m_host.GetHwnd());
    outControls.field->SetTextRenderer (m_host.GetTextRenderer());
    outControls.field->SetFont         (DxuiTheme::GetUiFace(), kFieldFontDip);
    outControls.field->SetOnChange     ([this, kind] (const std::wstring & text)
    {
        GetRun().model.SetLeaveText (kind, text);
        ApplyModel();
    });

    outControls.error = m_panel->CreateChild<DxuiLabel>();
    outControls.error->SetTextRole (DxuiTextRole::Error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::LayoutLeave
//
//  The label's row, then the format with the field to its right, then the
//  message, which takes no room without one. Returns where the next row
//  goes; controls not yet made take no room.
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestPage::LayoutLeave (const LeaveControls & controls, int left, int right, int top)
{
    const DxuiDpiScaler  & scaler  = m_host.GetScaler();
    int                    gap     = scaler.ToPx (kRowGapDip);
    int                    labelH  = scaler.ToPx (kLabelHeightDip);
    int                    buttonH = scaler.ToPx (kButtonHeightDip);
    int                    comboW  = scaler.ToPx (kLeaveComboWidthDip);
    int                    fieldL  = left + comboW + gap;
    int                    fieldW  = scaler.ToPx (kLeaveLabelWidthDip);



    if (controls.label == nullptr)
    {
        return top;
    }

    m_panel->PlaceChild (*controls.label, RECT { left, top, right, top + labelH });
    top += labelH + gap;

    m_panel->PlaceChild (*controls.format,     RECT { left, top, left + comboW, top + buttonH });
    m_panel->PlaceChild (*controls.fieldLabel, RECT { fieldL, top, fieldL + fieldW, top + buttonH });
    m_panel->PlaceChild (*controls.field,      RECT { fieldL + fieldW, top, fieldL + fieldW + scaler.ToPx (kLeaveFieldWidthDip), top + buttonH });
    top += buttonH + gap;

    if (!controls.error->GetText().empty())
    {
        m_panel->PlaceChild (*controls.error, RECT { left, top, right, top + labelH });
        top += labelH + gap;
    }

    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::ApplyLeave
//
//  The controls set from the model. The field is shown for a format, and
//  its text set only when it doesn't have the focus, so typing keeps its
//  caret. Returns whether the rows changed, so the page lays out again.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPage::ApplyLeave (const LeaveControls & controls, DriveTestKind kind, bool isFieldFocused)
{
    const DriveTestPageModel  & model     = GetRun().model;
    bool                        hasField  = m_isVisible && model.GetLeaveOptions (kind).format != VerifyLeaveFormat::None;
    std::wstring                error     = hasField ? model.GetLeaveError (kind) : std::wstring();
    bool                        isChanged = hasField != controls.field->IsVisible() || error != controls.error->GetText();



    controls.format->SetSelected ((int) model.GetLeaveOptions (kind).format);
    controls.format->SetEnabled  (model.CanSetOptions());

    controls.fieldLabel->SetText    (model.GetLeaveFieldLabel (kind));
    controls.fieldLabel->SetVisible (hasField);

    controls.field->SetMaxLength (model.GetLeaveOptions (kind).format == VerifyLeaveFormat::Dos33 ? DriveTestPageModel::kVolumeDigits : TrackVerifyTest::kVolumeNameMax);
    controls.field->SetVisible   (hasField);
    controls.field->SetEnabled   (model.CanSetOptions());

    if (!isFieldFocused && controls.field->GetText() != model.GetLeaveText (kind))
    {
        controls.field->SetText (model.GetLeaveText (kind));
    }

    controls.error->SetText    (error);
    controls.error->SetVisible (!error.empty());

    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::SelectLeaveFormat
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::SelectLeaveFormat (DriveTestKind kind, VerifyLeaveFormat format)
{
    GetRun().model.SelectLeaveFormat (kind, (int) format);
    ApplyModel();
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
    m_scanHeading = m_panel->CreateChild<DxuiLabel>();
    m_scanHeading->SetText        (L"Quarter-track scan");
    m_scanHeading->SetTextRole    (DxuiTextRole::Heading);
    m_scanHeading->SetFontSizeDip (kHeadingFontDip);
    m_scanHeading->SetFontWeight  (DxuiFontWeight::SemiBold);

    m_scan = m_panel->CreateChild<DxuiButton> (L"Scan");
    m_scan->SetVariant (DxuiButton::Variant::Primary);
    m_scan->SetOnClick ([this]() { StartScan(); });

    m_scanStop = m_panel->CreateChild<DxuiButton> (L"Stop");
    m_scanStop->SetOnClick ([this]() { StopTest(); });

    m_scanState = m_panel->CreateChild<DxuiLabel>();
    m_scanState->SetTextRole (DxuiTextRole::Body);

    m_heatMap = m_panel->CreateChild<DxuiHeatMap>();
    m_heatMap->SetGrid (QuarterTrackScan::kPositionsPerTrack, QuarterTrackScan::kTrackCount);
    m_heatMap->SetOnSelect ([this] (int row, int col)
    {
        GetRun().model.SelectPosition (DriveTestPageModel::GetPosition (row, col));
        m_readout->SetText (GetRun().model.GetReadoutText());
        m_host.Invalidate();
    });

    m_readout = m_panel->CreateChild<DxuiLabel>();
    m_readout->SetTextRole (DxuiTextRole::Body);

    m_findings = m_panel->CreateChild<DxuiLabel>();
    m_findings->SetTextRole (DxuiTextRole::Body);

    m_captureHeading = m_panel->CreateChild<DxuiLabel>();
    m_captureHeading->SetText        (L"Raw track capture");
    m_captureHeading->SetTextRole    (DxuiTextRole::Heading);
    m_captureHeading->SetFontSizeDip (kHeadingFontDip);
    m_captureHeading->SetFontWeight  (DxuiFontWeight::SemiBold);

    m_trackLabel = m_panel->CreateChild<DxuiLabel>();
    m_trackLabel->SetText     (L"Position");
    m_trackLabel->SetTextRole (DxuiTextRole::Body);

    m_captureTrack = m_panel->CreateChild<DxuiComboBox>();
    m_captureTrack->SetPopupHost (m_host.GetPopupHost());
    m_captureTrack->SetItems     (DriveTestPageModel::GetTrackLabels());
    m_captureTrack->SetSelect    ([this] (int index)
    {
        GetRun().model.SelectCaptureTrack (index);
        ApplyModel();
    });

    m_captureQuarter = m_panel->CreateChild<DxuiSegmentedControl>();
    m_captureQuarter->SetSegments (DriveTestPageModel::GetQuarterLabels());
    m_captureQuarter->SetOnChange ([this] (int index)
    {
        GetRun().model.SelectCaptureQuarter (index);
        ApplyModel();
    });

    m_capture = m_panel->CreateChild<DxuiButton> (L"Capture");
    m_capture->SetVariant (DxuiButton::Variant::Primary);
    m_capture->SetOnClick ([this]() { StartCapture(); });

    m_captureSave = m_panel->CreateChild<DxuiButton> (L"Save...");
    m_captureSave->SetOnClick ([this]() { SaveCapture(); });

    m_captureState = m_panel->CreateChild<DxuiLabel>();
    m_captureState->SetTextRole (DxuiTextRole::Body);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::Layout
//
//  One column, no wider than kPageWidthDip: the drive picker, then each
//  test's section under the last, placed in the scroll panel as they sit
//  scrolled to the top. The panel scrolls them when they run past the
//  pane, with its scrollbar in the strip at the pane's right edge. A page
//  that has no controls yet places nothing.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::Layout (const RECT & content)
{
    const DxuiDpiScaler  & scaler  = m_host.GetScaler();
    int                    pad     = scaler.ToPx (kPaddingDip);
    int                    left    = content.left + pad;
    int                    barW    = scaler.ToPx (DxuiScrollPanel::kScrollbarWidthDip);
    int                    right   = (std::max) (left, (std::min) ((int) content.right - pad - barW, left + scaler.ToPx (kPageWidthDip)));
    int                    top     = content.top + pad;
    int                    labelW  = scaler.ToPx (kDriveLabelWidthDip);
    int                    pickerH = scaler.ToPx (kButtonHeightDip);



    m_content = content;

    if (m_panel == nullptr)
    {
        return;
    }

    if (m_isPickerShown)
    {
        m_panel->PlaceChild (*m_driveLabel, RECT { left, top, left + labelW, top + pickerH });
        m_panel->PlaceChild (*m_drives,     RECT { left + labelW, top, left + labelW + scaler.ToPx (kPickerWidthDip), top + pickerH });
        top += pickerH + scaler.ToPx (kSectionGapDip);
    }

    m_sectionTops[(size_t) Section::Speed] = top - content.top - pad;
    top = LayoutSpeed   (left, right, top);

    m_sectionTops[(size_t) Section::Verify] = top - content.top - pad;
    top = LayoutVerify  (left, right, top);

    m_sectionTops[(size_t) Section::Stepper] = top - content.top - pad;
    top = LayoutStepper (left, right, top);

    m_sectionTops[(size_t) Section::Capture] = top - content.top - pad;
    top = LayoutCapture (left, right, top);

    m_panel->Layout (content, scaler);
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
    const DxuiDpiScaler  & scaler  = m_host.GetScaler();
    int                    gap     = scaler.ToPx (kRowGapDip);
    int                    labelH  = scaler.ToPx (kLabelHeightDip);
    int                    buttonW = scaler.ToPx (kButtonWidthDip);
    int                    buttonH = scaler.ToPx (kButtonHeightDip);



    m_panel->PlaceChild (*m_speedHeading, RECT { left, top, right, top + scaler.ToPx (kHeadingHeightDip) });
    top += scaler.ToPx (kHeadingHeightDip) + gap;

    m_panel->PlaceChild (*m_rpm, RECT { left, top, right, top + scaler.ToPx (kRpmHeightDip) });
    top += scaler.ToPx (kRpmHeightDip) + gap;

    m_panel->PlaceChild (*m_gauge, RECT { left, top, right, top + scaler.ToPx (kGaugeHeightDip) });
    top += scaler.ToPx (kGaugeHeightDip) + gap;

    m_panel->PlaceChild (*m_chart, RECT { left, top, right, top + scaler.ToPx (kChartHeightDip) });
    top += scaler.ToPx (kChartHeightDip) + gap;

    m_panel->PlaceChild (*m_summary, RECT { left, top, right, top + labelH });
    top += labelH + gap;

    m_panel->PlaceChild (*m_start, RECT { left, top, left + buttonW, top + buttonH });
    m_panel->PlaceChild (*m_stop,  RECT { left + buttonW + gap, top, left + 2 * buttonW + gap, top + buttonH });
    top += buttonH + gap;

    m_panel->PlaceChild (*m_state, RECT { left, top, right, top + labelH });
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
    const DxuiDpiScaler  & scaler  = m_host.GetScaler();
    int                    gap     = scaler.ToPx (kRowGapDip);
    int                    labelH  = scaler.ToPx (kLabelHeightDip);
    int                    labelW  = scaler.ToPx (kOptionLabelWidthDip);
    int                    buttonW = scaler.ToPx (kButtonWidthDip);
    int                    buttonH = scaler.ToPx (kButtonHeightDip);



    m_panel->PlaceChild (*m_verifyHeading, RECT { left, top, right, top + scaler.ToPx (kHeadingHeightDip) });
    top += scaler.ToPx (kHeadingHeightDip) + gap;

    m_panel->PlaceChild (*m_passesLabel, RECT { left, top, left + labelW, top + buttonH });
    m_panel->PlaceChild (*m_passes,      RECT { left + labelW, top, left + labelW + scaler.ToPx (kPassPickerWidthDip), top + buttonH });
    top += buttonH + gap;

    m_panel->PlaceChild (*m_patternLabel, RECT { left, top, left + labelW, top + buttonH });
    m_panel->PlaceChild (*m_pattern,      RECT { left + labelW, top, left + labelW + scaler.ToPx (kPatternWidthDip), top + buttonH });
    top += buttonH + gap;

    m_panel->PlaceChild (*m_neighbor, RECT { left, top, left + scaler.ToPx (kCheckboxWidthDip), top + buttonH });
    top += buttonH + gap;

    top = LayoutLeave (m_verifyLeave, left, right, top);

    m_panel->PlaceChild (*m_verify,     RECT { left, top, left + buttonW, top + buttonH });
    m_panel->PlaceChild (*m_verifyStop, RECT { left + buttonW + gap, top, left + 2 * buttonW + gap, top + buttonH });
    top += buttonH + gap;

    m_panel->PlaceChild (*m_verifyState, RECT { left, top, right, top + labelH });
    top += labelH + gap;

    m_panel->PlaceChild (*m_grid, RECT { left, top, right, top + scaler.ToPx (kGridHeightDip) });
    top += scaler.ToPx (kGridHeightDip) + gap;

    m_panel->PlaceChild (*m_verifySummary, RECT { left, top, right, top + GetLineCount (*m_verifySummary) * labelH });
    top += GetLineCount (*m_verifySummary) * labelH + gap;

    m_panel->PlaceChild (*m_failures, RECT { left, top, right, top + GetLineCount (*m_failures) * labelH });
    top += GetLineCount (*m_failures) * labelH + scaler.ToPx (kSectionGapDip);

    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::LayoutStepper
//
//  The stepper section from `top` down; returns where the next section goes.
//  The health line and the findings take no room until the test ends, and
//  the findings are as tall as their text.
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestPage::LayoutStepper (int left, int right, int top)
{
    const DxuiDpiScaler  & scaler  = m_host.GetScaler();
    int                    gap     = scaler.ToPx (kRowGapDip);
    int                    labelH  = scaler.ToPx (kLabelHeightDip);
    int                    buttonW = scaler.ToPx (kButtonWidthDip);
    int                    buttonH = scaler.ToPx (kButtonHeightDip);
    int                    dotPx   = (int) std::ceil (DxuiStatusDot::GetDiameterPx (scaler));
    int                    lines   = GetLineCount (*m_stepFindings);



    m_panel->PlaceChild (*m_stepperHeading, RECT { left, top, right, top + scaler.ToPx (kHeadingHeightDip) });
    top += scaler.ToPx (kHeadingHeightDip) + gap;

    top = LayoutLeave (m_stepperLeave, left, right, top);

    m_panel->PlaceChild (*m_stepperStart, RECT { left, top, left + buttonW, top + buttonH });
    m_panel->PlaceChild (*m_stepperStop,  RECT { left + buttonW + gap, top, left + 2 * buttonW + gap, top + buttonH });
    top += buttonH + gap;

    m_panel->PlaceChild (*m_stepperState, RECT { left, top, right, top + labelH });
    top += labelH + gap;

    m_panel->PlaceChild (*m_stepperMap, RECT { left, top, right, top + scaler.ToPx (kStepperMapHeightDip) });
    top += scaler.ToPx (kStepperMapHeightDip) + gap;

    if (lines > 0)
    {
        m_panel->PlaceChild (*m_stepperDot,  RECT { left, top + (labelH - dotPx) / 2, left + dotPx, top + (labelH - dotPx) / 2 + dotPx });
        m_panel->PlaceChild (*m_stepperWord, RECT { left + dotPx + scaler.ToPx (kDotGapDip), top, right, top + labelH });
        top += labelH + gap;
    }

    m_panel->PlaceChild (*m_stepFindings, RECT { left, top, right, top + lines * labelH });
    top += lines * labelH + scaler.ToPx (kSectionGapDip);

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
    const DxuiDpiScaler  & scaler  = m_host.GetScaler();
    int                    gap     = scaler.ToPx (kRowGapDip);
    int                    labelH  = scaler.ToPx (kLabelHeightDip);
    int                    labelW  = scaler.ToPx (kOptionLabelWidthDip);
    int                    buttonW = scaler.ToPx (kButtonWidthDip);
    int                    buttonH = scaler.ToPx (kButtonHeightDip);
    int                    trackW  = scaler.ToPx (kTrackPickerWidthDip);



    m_panel->PlaceChild (*m_captureHeading, RECT { left, top, right, top + scaler.ToPx (kHeadingHeightDip) });
    top += scaler.ToPx (kHeadingHeightDip) + gap;

    m_panel->PlaceChild (*m_trackLabel,     RECT { left, top, left + labelW, top + buttonH });
    m_panel->PlaceChild (*m_captureTrack,   RECT { left + labelW, top, left + labelW + trackW, top + buttonH });
    m_panel->PlaceChild (*m_captureQuarter, RECT { left + labelW + trackW + gap, top, left + labelW + trackW + gap + scaler.ToPx (kQuarterWidthDip), top + buttonH });
    top += buttonH + gap;

    m_panel->PlaceChild (*m_capture,     RECT { left, top, left + buttonW, top + buttonH });
    m_panel->PlaceChild (*m_captureSave, RECT { left + buttonW + gap, top, left + 2 * buttonW + gap, top + buttonH });
    top += buttonH + gap;

    m_panel->PlaceChild (*m_captureState, RECT { left, top, right, top + labelH });
    top += labelH + scaler.ToPx (kSectionGapDip);

    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::GetLineCount
//
//  The lines of a label's text; 0 for no text.
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestPage::GetLineCount (const DxuiLabel & label)
{
    const std::wstring  & text = label.GetText();



    return text.empty() ? 0 : 1 + (int) std::count (text.begin(), text.end(), L'\n');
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
        GetRun().model.SetScanShown   (false);
        GetRun().model.SetPickerShown (m_isPickerShown);

        GetRun().model.SetSlot ((Byte) slot);

        if (session != nullptr)
        {
            GetRun().model.SetController (DriveTestPageModel::GetControllerType (session->GetClient(), (Byte) slot));
        }
    }

    SetVisible (visible && !m_link.empty());
    Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::SelectDrive
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::SelectDrive (int drive)
{
    DriveTestPageModel        & model  = GetRun().model;
    const std::vector<int>    & drives = model.GetDrives();
    auto                        found  = std::find (drives.begin(), drives.end(), drive);



    if (found != drives.end() && !model.IsActive())
    {
        model.SelectIndex ((int) (found - drives.begin()));
        ApplyModel();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::SetPickerShown
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::SetPickerShown (bool isShown)
{
    m_isPickerShown = isShown;

    if (!m_link.empty())
    {
        GetRun().model.SetPickerShown (isShown);
    }

    if (m_isVisible)
    {
        Layout (m_content);
        ApplyModel();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::ShowSection
//
//  The panel is scrolled to where Layout put the section's heading, and the
//  focus goes to the first stop at or after the section, so the keys that
//  follow reach it.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::ShowSection (Section section)
{
    Stop  entry = Stop::Count;



    if (!m_isVisible || (size_t) section >= m_sectionTops.size())
    {
        return;
    }

    m_panel->SetScrollPosPx (m_sectionTops[(size_t) section]);

    switch (section)
    {
        case Section::Speed:   entry = Stop::Start;        break;
        case Section::Verify:  entry = Stop::Passes;       break;
        case Section::Stepper: entry = Stop::StepperStart; break;
        case Section::Capture: entry = Stop::CaptureTrack; break;
        default:               break;
    }

    if (entry != Stop::Count && GetRun().model.IsStopAvailable (entry))
    {
        FocusStop (entry);
    }
    else
    {
        FocusStop (GetRun().model.GetEntryStop (true));
    }

    m_panel->SetScrollPosPx (m_sectionTops[(size_t) section]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::ClearFocus
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::ClearFocus()
{
    FocusStop (Stop::Count);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::Tick
//
//  Each picker's selection slides toward its choice.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::Tick (int64_t nowMs)
{
    for (DxuiSegmentedControl * picker : { m_drives, m_passes, m_pattern, m_captureQuarter })
    {
        if (picker != nullptr)
        {
            picker->Tick (nowMs);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::Refresh
//
//  Every Apple's run takes its feed, so a run ends while another Apple's
//  page is shown; the shown Apple's readings go on the chart as well, and
//  its verified tracks on the grid. The results the session read on connect
//  go to each run with no feed, so the page displays a verify or a scan the
//  Apple finished while the link was down, as it ended.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::Refresh()
{
    HRESULT             hr      = S_OK;
    CassoLinkStatus     status;
    CassoLinkSession  * session = nullptr;
    std::vector<Byte>   stored;



    for (auto & [name, run] : m_runs)
    {
        session = (m_context.app.links != nullptr) ? m_context.app.links->GetSession (name) : nullptr;

        if (run.feed == nullptr && session != nullptr && session->TryGetDriveTestResults (stored))
        {
            run.model.ApplyStoredResults (stored);
        }

        if (run.prompt != nullptr)
        {
            ShowPrompts (*run.prompt, run.model.GetPromptTitle());
        }

        if (run.feed == nullptr)
        {
            continue;
        }

        for (const VerifyTrack & track : run.feed->TakeTracks())
        {
            if (track.isPhase)
            {
                run.model.SetTrackPhase (track.track, track.phase);
            }
            else
            {
                run.model.AddTrackResults (track.pass, track.track, track.results);
            }
        }

        run.model.AddScanSamples (run.feed->TakeSamples());
        run.model.AddStepReplies (run.feed->TakeSteps());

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
            run.model.SetResultsArea (run.feed->TakeResults());
        }

        run.feed.reset();

        SaveEndedRun (name, run);
    }

    ApplyModel();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::SaveEndedRun
//
//  A run that ended is passed to the window's function once, for the link it
//  ran on. A page with no function passes nothing.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::SaveEndedRun (const std::string & link, Run & run)
{
    DriveTestKind  kind = DriveTestKind::Speed;



    if (m_onRunEnded && run.model.TryTakeEndedRun (kind))
    {
        m_onRunEnded (link, kind, run.model);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::ShowPrompts
//
//  A disk check's messages and confirmation, owned by the drive test window,
//  so each is modal and topmost within the app, and is used from the
//  keyboard with Tab, the arrow keys, Enter, Space, and Escape. The confirmation's default
//  button is Cancel, and only Erase and test confirms; Cancel, Escape, and
//  closing it are no, and the run then sends Cancel, which turns the
//  Apple's motor off. A Refresh while a message is open returns at once,
//  and requests queued then open after the open message closes.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::ShowPrompts (DriveTestPrompt & prompt, const std::wstring & title)
{
    DriveTestPrompt::Request  request;
    std::wstring              text;
    int                       answer = IDCANCEL;
    UINT                      icon   = MB_ICONWARNING;



    if (m_isPrompting)
    {
        return;
    }

    m_isPrompting = true;

    while (prompt.TryTakeRequest (request))
    {
        text = TextEncoding::NarrowToWide (request.text);

        if (request.kind == DriveTestPrompt::Kind::Confirm)
        {
            answer = m_context.messageBoxes.Show (m_host.GetHwnd(), m_context.theme, text, title,
                                                  MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2, { L"Erase and test", L"Cancel" }, 0);
            prompt.Answer (answer == IDOK);
            continue;
        }

        icon = (request.kind == DriveTestPrompt::Kind::Blocked) ? MB_ICONERROR : MB_ICONWARNING;
        m_context.messageBoxes.Show (m_host.GetHwnd(), m_context.theme, text, title, MB_OK | icon, {}, -1);
    }

    m_isPrompting = false;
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
    IDxuiControl  * controls[] = { m_panel, m_driveLabel, m_drives, m_speedHeading, m_rpm, m_gauge, m_chart, m_start, m_stop,
                                   m_state, m_summary, m_verifyHeading, m_passesLabel, m_passes, m_patternLabel, m_pattern, m_neighbor,
                                   m_verify, m_verifyStop, m_verifyState, m_grid, m_verifySummary, m_failures,
                                   m_stepperHeading, m_stepperStart, m_stepperStop, m_stepperState, m_stepperMap,
                                   m_verifyLeave.label, m_verifyLeave.format, m_stepperLeave.label, m_stepperLeave.format, m_captureHeading,
                                   m_trackLabel, m_captureTrack, m_captureQuarter, m_capture, m_captureSave, m_captureState };
    IDxuiControl  * scanControls[] = { m_scanHeading, m_scan, m_scanStop, m_scanState, m_heatMap, m_readout, m_findings };



    m_isVisible = visible;

    if (!visible)
    {
        FocusStop (Stop::Count);
    }

    for (IDxuiControl * control : controls)
    {
        control->SetVisible (visible);
    }

    for (IDxuiControl * control : scanControls)
    {
        control->SetVisible (false);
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
    const DriveTestPageModel  & model        = GetRun().model;
    std::vector<std::wstring>   labels;
    Stop                        next         = Stop::Count;
    int                         failureLines = GetLineCount (*m_failures);
    int                         findingLines = GetLineCount (*m_findings);
    int                         stepperLines = GetLineCount (*m_stepFindings);
    int                         summaryLines = GetLineCount (*m_verifySummary);
    bool                        isLeaveMoved = false;



    for (int drive : model.GetDrives())
    {
        labels.push_back (std::format (L"Drive {}", drive));
    }

    if (labels != m_drives->GetSegments())
    {
        m_drives->SetSegments (labels);
    }

    m_drives->SetSelected    (model.GetSelectedIndex());
    m_drives->SetVisible     (m_isVisible && m_isPickerShown && !labels.empty());
    m_driveLabel->SetVisible (m_isVisible && m_isPickerShown && !labels.empty());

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

    m_verify->SetEnabled     (model.CanStartVerify());
    m_verifyStop->SetEnabled (model.CanStopVerify());

    m_grid->SetSectors     (model.GetSectors());
    m_grid->SetActiveTrack (model.GetActiveTrack(), model.IsActiveTrackWriting());

    m_verifyState->SetText     (model.GetVerifyStateText());
    m_verifyState->SetTextRole (model.GetKind() == DriveTestKind::Verify && model.GetState() == DriveTestState::Failed ? DxuiTextRole::Error : DxuiTextRole::Body);
    m_verifySummary->SetText   (model.GetVerifySummaryText());
    m_failures->SetText        (model.GetFailureListText());

    ApplyStepper();
    ApplyScan();

    isLeaveMoved = ApplyLeave (m_verifyLeave, DriveTestKind::Verify, m_focused == Stop::VerifyVolume);
    isLeaveMoved = ApplyLeave (m_stepperLeave, DriveTestKind::Stepper, m_focused == Stop::StepperVolume) || isLeaveMoved;

    //  The failure list, the summary, and the findings are as tall as their
    //  text, and the leave rows as their field and message.
    if (failureLines != GetLineCount (*m_failures) || findingLines != GetLineCount (*m_findings) || stepperLines != GetLineCount (*m_stepFindings) ||
        summaryLines != GetLineCount (*m_verifySummary) || isLeaveMoved)
    {
        Layout (m_content);
    }

    if (m_focused != Stop::Count && !model.IsStopAvailable (m_focused))
    {
        next = model.GetTabStop (m_focused, false);
        FocusStop (next != Stop::Count ? next : model.GetTabStop (m_focused, true));
    }

    m_host.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::ApplyStepper
//
//  The stepper test's controls set from the page's Apple's model. The health
//  dot and word are shown with the findings, once a stepper test ends.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::ApplyStepper()
{
    const DriveTestPageModel  & model    = GetRun().model;
    std::wstring                findings = model.GetStepperFindingsText();
    bool                        isShown  = m_isVisible && !findings.empty();



    m_stepHealth = DriveTestTreeModel::GetStepperHealth (model.GetStepperRun());

    m_stepperStart->SetEnabled (model.CanStartStepper());
    m_stepperStop->SetEnabled  (model.CanStopStepper());

    m_stepperState->SetText     (model.GetStepperStateText());
    m_stepperState->SetTextRole (model.GetKind() == DriveTestKind::Stepper && model.GetState() == DriveTestState::Failed ? DxuiTextRole::Error : DxuiTextRole::Body);

    m_stepperMap->SetRun (model.GetStepperRun());

    m_stepperWord->SetText    (DriveTestTreeModel::GetHealthText (m_stepHealth));
    m_stepperWord->SetVisible (isShown);
    m_stepperDot->SetVisible  (isShown);
    m_stepFindings->SetText   (findings);
    m_stepFindings->SetVisible (m_isVisible);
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
        run.model.FailStart (L"The drive test couldn't be started.");
        run.feed.reset();

        SaveEndedRun (m_link, run);
    }

Error:
    ApplyModel();
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::StartVerify
//
//  The verify erases the disk, so each pass starts with the disk check on
//  the Apple: a blocked or write-protected disk ends the run with a message,
//  and a disk with data ends it unless the user confirms, with Cancel as the
//  default button (ShowPrompts). The run's work is on the link's thread, as
//  Start runs the speed test.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::StartVerify()
{
    HRESULT                           hr      = S_OK;
    Run                             & run     = GetRun();
    int                               drive   = run.model.GetSelectedDrive();
    int                               passes  = run.model.GetPasses();
    Byte                              pattern = run.model.GetPatternByte();
    VerifyFindings                    leave   = run.model.GetLeave (DriveTestKind::Verify);
    std::shared_ptr<DriveSpeedFeed>   feed    = std::make_shared<DriveSpeedFeed>();
    std::shared_ptr<DriveTestPrompt>  prompt  = std::make_shared<DriveTestPrompt>();



    BAIL_OUT_IF (!run.model.CanStartVerify() || m_context.app.links == nullptr, S_OK);

    if (run.prompt != nullptr)
    {
        run.prompt->Abandon();
    }

    run.model.StartVerify();
    run.feed   = feed;
    run.prompt = prompt;

    hr = m_context.app.links->Submit (m_link, [drive, passes, pattern, leave, feed, prompt] (CassoLinkSession & session)
    {
        return session.RunDriveTest (drive, [drive, passes, pattern, leave, feed, prompt] (CassoLinkHost & host, LinkOperation &, const std::function<void (int)> & report, const std::function<bool()> & isCanceled)
        {
            return RunVerifyTest (host, drive, passes, pattern, leave, *prompt, *feed, report, isCanceled);
        });
    },
    m_guard.Guard ([] (const LinkOperation &) { return std::wstring(); }));

    if (FAILED (hr))
    {
        run.model.FailStart (L"The drive test couldn't be started.");
        run.feed.reset();

        SaveEndedRun (m_link, run);
    }

Error:
    ApplyModel();
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::StartStepper
//
//  The stepper test writes to the disk, so it starts with the disk check, as
//  the verify does (ShowPrompts).
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::StartStepper()
{
    Run                             & run    = GetRun();
    std::shared_ptr<DriveSpeedFeed>   feed   = std::make_shared<DriveSpeedFeed>();
    std::shared_ptr<DriveTestPrompt>  prompt = std::make_shared<DriveTestPrompt>();
    int                               drive  = run.model.GetSelectedDrive();
    VerifyFindings                    leave  = run.model.GetLeave (DriveTestKind::Stepper);



    if (!run.model.CanStartStepper() || m_context.app.links == nullptr)
    {
        return;
    }

    if (run.prompt != nullptr)
    {
        run.prompt->Abandon();
    }

    run.model.StartStepper();
    run.feed   = feed;
    run.prompt = prompt;

    SubmitRun ([drive, leave, feed, prompt] (CassoLinkHost & host, const std::function<void (int)> & report, const std::function<bool()> & isCanceled)
    {
        return RunStepperTest (host, drive, leave, *prompt, *feed, report, isCanceled);
    });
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
        run.model.FailStart (L"The drive test couldn't be started.");
        run.feed.reset();

        SaveEndedRun (m_link, run);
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

    hr = m_context.dialogs.PickFileToSave (m_host.GetHwnd(), spec, picked, chosen);
    CHR (hr);
    BAIL_OUT_IF (!chosen, S_OK);

    hr = m_context.browser.GetOperations().GetFileIo().WriteAllBytes (TextEncoding::WideToNarrow (picked.wstring()), run.model.GetCapture().woz);
    CHR (hr);

Error:
    if (FAILED (hr))
    {
        m_context.messageBoxes.Show (m_host.GetHwnd(), m_context.theme, L"The captured track couldn't be saved.", L"Save captured track", MB_OK | MB_ICONERROR, {}, -1);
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

    ReadResults (host, hr, feed);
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
//  Every request has the run's disk ID, which the first pass writes to the
//  disk; RunVerifyPass runs the first pass through the disk check and the
//  rest without one. After the last pass, a run that leaves the disk
//  formatted writes the empty volume as one more pass (RunLeavePass). The
//  results area is read before that pass, so it has the pattern passes'
//  results.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestPage::RunVerifyTest (
    CassoLinkHost                              & host,
    int                                          drive,
    int                                          passes,
    Byte                                         pattern,
    const VerifyFindings                       & leave,
    DriveTestPrompt                            & prompt,
    DriveSpeedFeed                             & feed,
    const std::function<void (int percent)>    & report,
    const std::function<bool()>                & isCanceled)
{
    HRESULT                                        hr      = S_OK;
    CassoLinkStatus                                status;
    DiskCheckOutcome                               outcome = DiskCheckOutcome::CheckFailed;
    bool                                           isDone  = false;
    DiskId                                         diskId  = MakeDiskId();
    std::vector<Byte>                              request;
    std::function<void (const CassoLinkPacket &)>  onReply;



    prompt.SetOnRequest ([&report] () { report (0); });

    for (int pass = 1; pass <= passes && !isDone; pass++)
    {
        TrackVerifyTest::BuildRequest ((Byte) drive, DriveTestPageModel::kFirstTrack, DriveTestPageModel::kLastTrack, pass, pattern,
                                       TrackVerifyTest::GetPassFlags (pass, passes), diskId, request);

        onReply = [&feed, &report, pass] (const CassoLinkPacket & packet)
        {
            AddVerifyReply (packet, pass, feed);
            report (0);
        };

        hr     = RunVerifyPass (host, drive, request, pass > 1, prompt, onReply, status, outcome);
        isDone = IsRunDone (hr, status, outcome, isCanceled);
    }

    ReadResults (host, hr, feed);

    if (!isDone && leave.leaveFormat != VerifyLeaveFormat::None)
    {
        hr = RunLeavePass (host, drive, (std::max) (passes + 1, kFirstLaterPass), false, diskId, leave, prompt, feed, report, status, outcome);
    }

    prompt.SetOnRequest (nullptr);

    feed.Finish (hr, status);
    report (0);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::AddVerifyReply
//
//  A CMDDTPHASE is added as the track's phase, and a CMDDTTRACK as the
//  pass's results for its track. Any other packet is dropped.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::AddVerifyReply (const CassoLinkPacket & packet, int pass, DriveSpeedFeed & feed)
{
    HRESULT      hr = S_OK;
    VerifyTrack  track;



    if (packet.command == CassoLinkCodec::kDriveTestPhase && packet.payload.size() >= TrackVerifyTest::kPhasePayloadSize)
    {
        track.isPhase = true;
        track.track   = packet.payload[0];
        track.phase   = packet.payload[1];
        feed.AddTrack (track);
        return;
    }

    if (packet.command != CassoLinkCodec::kDriveTestTrack)
    {
        return;
    }

    hr = TrackVerifyTest::DecodeTrack (packet.payload, track.track, track.results);

    if (SUCCEEDED (hr))
    {
        track.pass = pass;
        feed.AddTrack (track);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::RunVerifyPass
//
//  One CMDDTVERIFY. A pass that isDirect goes straight to the Apple, which
//  runs it only when the disk's ID sector matches the request's disk ID,
//  and otherwise ends with a write-protect error and writes nothing. That
//  error, or a pass that isn't direct, runs the pass through the disk check
//  (CassoLinkHost::RunCheckedDriveTest); the check tells a write-protected
//  disk from another disk, and for a direct pass the confirmation opens
//  again only for a disk that isn't the run's pattern.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestPage::RunVerifyPass (
    CassoLinkHost                                        & host,
    int                                                    drive,
    std::span<const Byte>                                  request,
    bool                                                   isDirect,
    DriveTestPrompt                                      & prompt,
    const std::function<void (const CassoLinkPacket &)>  & onReply,
    CassoLinkStatus                                      & outStatus,
    DiskCheckOutcome                                     & outOutcome)
{
    HRESULT  hr = S_OK;



    outOutcome = DiskCheckOutcome::Go;

    if (isDirect)
    {
        hr = host.RunDriveTest (CassoLinkCodec::kDriveTestVerify, request, onReply, outStatus);
        CHR (hr);
        BAIL_OUT_IF (outStatus.error != CassoLinkHost::kErrorWriteProtected, S_OK);
    }

    hr = host.RunCheckedDriveTest ((Byte) drive, CassoLinkCodec::kDriveTestVerify, request, prompt, isDirect, onReply, outStatus, outOutcome);
    CHR (hr);

    if (outOutcome == DiskCheckOutcome::WriteProtected)
    {
        outStatus.error = CassoLinkHost::kErrorWriteProtected;
    }
    else if (outOutcome != DiskCheckOutcome::Go && outStatus.error == CassoLinkHost::kErrorNone)
    {
        hr = HRESULT_FROM_WIN32 (ERROR_CANCELLED);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::IsRunDone
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPage::IsRunDone (HRESULT hr, const CassoLinkStatus & status, DiskCheckOutcome outcome, const std::function<bool()> & isCanceled)
{
    return FAILED (hr) || outcome != DiskCheckOutcome::Go || status.error != CassoLinkHost::kErrorNone || (isCanceled && isCanceled());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::MakeDiskId
//
//  A random ID. Its first byte is never 0, so the ID is never all zeros,
//  which the Apple doesn't take as an ID.
//
////////////////////////////////////////////////////////////////////////////////

DiskId DriveTestPage::MakeDiskId()
{
    DiskId              diskId;
    std::random_device  source;



    for (Byte & value : diskId)
    {
        value = (Byte) source();
    }

    diskId[0] |= 1;

    return diskId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::RunLeavePass
//
//  The empty volume `leave` specifies, written as a CMDDTVERIFY pass whose
//  data comes from the PC: the Apple asks for each sector's data with a
//  CMDDTPHASE, rewrites the sector in place, and reads it back. The pass
//  needs every sector formatted, so isFormatFirst formats the disk with the
//  run's disk ID first, through the disk check. The data pass is pass
//  `pass`, at least 2, so the Apple keeps the results of the passes before
//  it. Each track it reports is added to the feed as pass kLeavePass.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestPage::RunLeavePass (
    CassoLinkHost                              & host,
    int                                          drive,
    int                                          pass,
    bool                                         isFormatFirst,
    const DiskId                               & diskId,
    const VerifyFindings                       & leave,
    DriveTestPrompt                            & prompt,
    DriveSpeedFeed                             & feed,
    const std::function<void (int percent)>    & report,
    CassoLinkStatus                            & outStatus,
    DiskCheckOutcome                           & outOutcome)
{
    HRESULT            hr     = S_OK;
    std::vector<Byte>  image;
    std::vector<Byte>  request;



    hr = TrackVerifyTest::BuildEmptyVolume (leave.leaveFormat, leave.volumeName, leave.volumeNumber, diskId, image);
    CHR (hr);

    if (isFormatFirst)
    {
        TrackVerifyTest::BuildRequest ((Byte) drive, DriveTestPageModel::kFirstTrack, DriveTestPageModel::kLastTrack, 1, TrackVerifyTest::kPatternIdentity, 0, diskId, request);

        hr = RunVerifyPass (host, drive, request, false, prompt, [&report] (const CassoLinkPacket &) { report (0); }, outStatus, outOutcome);
        CHR (hr);
        BAIL_OUT_IF (IsRunDone (hr, outStatus, outOutcome, nullptr), S_OK);
    }

    host.SetDriveTestData ([&image] (int track, int sector, std::array<Byte, CassoLinkCodec::kSectorSize> & outData)
    {
        TrackVerifyTest::GetImageSector (image, track, sector, outData);
        return S_OK;
    });

    TrackVerifyTest::BuildRequest ((Byte) drive, DriveTestPageModel::kFirstTrack, DriveTestPageModel::kLastTrack, pass, TrackVerifyTest::kPatternIdentity,
                                   TrackVerifyTest::kFlagDataFromPc | TrackVerifyTest::kFlagInPlace, diskId, request);

    hr = RunVerifyPass (host, drive, request, true, prompt, [&feed, &report] (const CassoLinkPacket & packet)
    {
        AddVerifyReply (packet, kLeavePass, feed);
        report (0);
    }, outStatus, outOutcome);

    host.SetDriveTestData (nullptr);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::RunStepperTest
//
//  Stage 0, the whole tracks, then stage 1, the quarter tracks, each a
//  CMDSTSTEP through the disk check (CassoLinkHost::RunCheckedDriveTest),
//  since the Apple turns its motor off at each stage's end. Stage 1's check
//  doesn't confirm again for the disk stage 0 wrote. A check that stops the
//  run ends it canceled, or write-protected. A run that leaves the disk
//  formatted then formats it and writes the empty volume (RunLeavePass),
//  after the stepper test's results are read.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestPage::RunStepperTest (
    CassoLinkHost                              & host,
    int                                          drive,
    const VerifyFindings                       & leave,
    DriveTestPrompt                            & prompt,
    DriveSpeedFeed                             & feed,
    const std::function<void (int percent)>    & report,
    const std::function<bool()>                & isCanceled)
{
    HRESULT           hr      = S_OK;
    CassoLinkStatus   status;
    DiskCheckOutcome  outcome = DiskCheckOutcome::CheckFailed;
    bool              isDone  = false;



    prompt.SetOnRequest ([&report] () { report (0); });

    for (Byte stage : { StepperTest::kStageTracks, StepperTest::kStageQuarters })
    {
        const Byte  last      = (stage == StepperTest::kStageTracks) ? (Byte) (StepperTest::kTrackCount - 1) : (Byte) (StepperTest::kPositionCount - 1);
        const Byte  request[] = { (Byte) drive, stage, 0, last };



        if (isDone)
        {
            break;
        }

        hr = host.RunCheckedDriveTest ((Byte) drive, CassoLinkCodec::kStepTestStep, request, prompt, stage != StepperTest::kStageTracks, [&feed, &report] (const CassoLinkPacket & packet)
        {
            if (packet.command == CassoLinkCodec::kStepTestStepReading)
            {
                feed.AddStep (packet.payload);
                report (0);
            }
        }, status, outcome);

        if (SUCCEEDED (hr) && outcome == DiskCheckOutcome::WriteProtected)
        {
            status.error = CassoLinkHost::kErrorWriteProtected;
        }
        else if (SUCCEEDED (hr) && outcome != DiskCheckOutcome::Go && status.error == CassoLinkHost::kErrorNone)
        {
            hr = HRESULT_FROM_WIN32 (ERROR_CANCELLED);
        }

        isDone = IsRunDone (hr, status, outcome, isCanceled);
    }

    ReadResults (host, hr, feed);

    if (!isDone && leave.leaveFormat != VerifyLeaveFormat::None)
    {
        hr = RunLeavePass (host, drive, kFirstLaterPass, true, MakeDiskId(), leave, prompt, feed, report, status, outcome);
    }

    prompt.SetOnRequest (nullptr);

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

    ReadResults (host, hr, feed);
    feed.Finish (hr, status);
    report (0);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::ReadResults
//
//  The results area of a run that ended with a Status, for its report. A
//  run that ended with the link has no area, and a failed read doesn't set
//  one, so Save report stays disabled.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::ReadResults (CassoLinkHost & host, HRESULT hrRun, DriveSpeedFeed & feed)
{
    HRESULT            hr       = S_OK;
    std::vector<Byte>  area;
    CassoLinkStatus    status;
    bool               hasEnded = SUCCEEDED (hrRun) || hrRun == HRESULT_FROM_WIN32 (ERROR_CANCELLED);



    BAIL_OUT_IF (!hasEnded, S_OK);

    hr = host.ReadDriveTestResults (area, status);
    CHR (hr);

    feed.SetResults (area);

Error:
    return;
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
    bool                  isButton  = m_focused == Stop::Start || m_focused == Stop::Stop || m_focused == Stop::Verify ||
                                      m_focused == Stop::VerifyStop || m_focused == Stop::StepperStart || m_focused == Stop::StepperStop ||
                                      m_focused == Stop::Scan || m_focused == Stop::ScanStop ||
                                      m_focused == Stop::Capture || m_focused == Stop::CaptureSave;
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

    if (m_focused == Stop::VerifyLeave || m_focused == Stop::StepperLeave)
    {
        return GetLeaveControls (m_focused).format->OnKey (ev);
    }

    if (m_focused == Stop::VerifyVolume || m_focused == Stop::StepperVolume)
    {
        return GetLeaveControls (m_focused).field->OnKey (ev);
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

        if (next != Stop::Count && GetButtonRow (m_focused) == GetButtonRow (next))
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
//  Null when no control has the focus.
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * DriveTestPage::GetFocusedControl() const
{
    IDxuiControl  * control = nullptr;



    switch (m_focused)
    {
        case Stop::Start:          control = m_start;          break;
        case Stop::DrivePicker:    control = m_drives;         break;
        case Stop::Stop:           control = m_stop;           break;
        case Stop::Passes:         control = m_passes;         break;
        case Stop::Pattern:        control = m_pattern;        break;
        case Stop::NeighborCheck:  control = m_neighbor;       break;
        case Stop::Verify:         control = m_verify;         break;
        case Stop::VerifyStop:     control = m_verifyStop;     break;
        case Stop::StepperStart:   control = m_stepperStart;   break;
        case Stop::StepperStop:    control = m_stepperStop;    break;
        case Stop::Scan:           control = m_scan;           break;
        case Stop::ScanStop:       control = m_scanStop;       break;
        case Stop::HeatMap:        control = m_heatMap;        break;
        case Stop::VerifyLeave:    control = m_verifyLeave.format;  break;
        case Stop::VerifyVolume:   control = m_verifyLeave.field;   break;
        case Stop::StepperLeave:   control = m_stepperLeave.format; break;
        case Stop::StepperVolume:  control = m_stepperLeave.field;  break;
        case Stop::CaptureTrack:   control = m_captureTrack;   break;
        case Stop::CaptureQuarter: control = m_captureQuarter; break;
        case Stop::Capture:        control = m_capture;        break;
        case Stop::CaptureSave:    control = m_captureSave;    break;
        default:                   control = nullptr;          break;
    }

    return control;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::FocusStop
//
//  Stop::Count takes focus off every control. The focused control is
//  scrolled into view.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPage::FocusStop (Stop stop)
{
    m_focused = stop;

    for (DxuiButton * button : { m_start, m_stop, m_verify, m_verifyStop, m_stepperStart, m_stepperStop, m_scan, m_scanStop, m_capture, m_captureSave })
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
    m_stepperStart->SetFocused   (stop == Stop::StepperStart);
    m_stepperStop->SetFocused    (stop == Stop::StepperStop);
    m_scan->SetFocused           (stop == Stop::Scan);
    m_scanStop->SetFocused       (stop == Stop::ScanStop);
    m_heatMap->OnFocusChanged    (stop == Stop::HeatMap);
    m_captureTrack->SetFocused   (stop == Stop::CaptureTrack);
    m_captureQuarter->SetFocused (stop == Stop::CaptureQuarter);
    m_capture->SetFocused        (stop == Stop::Capture);
    m_captureSave->SetFocused    (stop == Stop::CaptureSave);

    m_verifyLeave.format->SetFocused  (stop == Stop::VerifyLeave);
    m_verifyLeave.field->SetFocused   (stop == Stop::VerifyVolume);
    m_stepperLeave.format->SetFocused (stop == Stop::StepperLeave);
    m_stepperLeave.field->SetFocused  (stop == Stop::StepperVolume);

    if (stop == Stop::VerifyVolume || stop == Stop::StepperVolume)
    {
        GetLeaveControls (stop).field->SelectAll();
    }

    if (stop != Stop::Count)
    {
        m_panel->RevealDescendant (*GetFocusedControl());
    }

    m_host.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::GetLeaveControls
//
//  The stepper test's for its stops, and the verify's for any other.
//
////////////////////////////////////////////////////////////////////////////////

const DriveTestPage::LeaveControls & DriveTestPage::GetLeaveControls (Stop stop) const
{
    return (stop == Stop::StepperLeave || stop == Stop::StepperVolume) ? m_stepperLeave : m_verifyLeave;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPage::GetButtonRow
//
//  The row of buttons a stop is in, for the arrow keys, as the row's first
//  button; Stop::Count for a stop that isn't a button.
//
////////////////////////////////////////////////////////////////////////////////

DriveTestPage::Stop DriveTestPage::GetButtonRow (Stop stop)
{
    Stop  row = Stop::Count;



    switch (stop)
    {
        case Stop::Start:
        case Stop::Stop:
            row = Stop::Start;
            break;

        case Stop::Verify:
        case Stop::VerifyStop:
            row = Stop::Verify;
            break;

        case Stop::StepperStart:
        case Stop::StepperStop:
            row = Stop::StepperStart;
            break;

        case Stop::Scan:
        case Stop::ScanStop:
            row = Stop::Scan;
            break;

        case Stop::Capture:
        case Stop::CaptureSave:
            row = Stop::Capture;
            break;

        default:
            row = Stop::Count;
            break;
    }

    return row;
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
        case Stop::Start:        m_start->Click();        break;
        case Stop::Stop:         m_stop->Click();         break;
        case Stop::Verify:       m_verify->Click();       break;
        case Stop::VerifyStop:   m_verifyStop->Click();   break;
        case Stop::StepperStart: m_stepperStart->Click(); break;
        case Stop::StepperStop:  m_stepperStop->Click();  break;
        case Stop::Scan:         m_scan->Click();         break;
        case Stop::ScanStop:     m_scanStop->Click();     break;
        case Stop::Capture:      m_capture->Click();      break;
        case Stop::CaptureSave:  m_captureSave->Click();  break;

        case Stop::NeighborCheck:
            model.SetNeighborCheck (!model.IsNeighborCheck());
            ApplyModel();
            break;

        default:
            break;
    }
}




