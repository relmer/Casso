#include "Pch.h"

#include "CassoExplorer/Window/RunPage.h"
#include "CassoExplorer/Model/DriveTestHelp.h"
#include "CassoExplorer/Model/DriveTestConnections.h"
#include "CassoExplorer/Window/DiskImageSaver.h"
#include "CassoExplorer/Window/DriveAlignmentChart.h"
#include "CassoExplorer/Window/DriveSpeedGauge.h"
#include "CassoExplorer/Window/DriveTestPage.h"
#include "CassoExplorer/Window/DriveStepperMap.h"
#include "CassoExplorer/Window/DriveSuiteSegments.h"
#include "CassoExplorer/Window/DriveTipCharts.h"
#include "CassoExplorer/Window/DriveVerifyGrid.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "CassoLink/Diagnostics/DiskDiagnosisText.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::RunPage
//
////////////////////////////////////////////////////////////////////////////////

RunPage::RunPage (IDriveTestHost & host, DriveTestServices & services)
    : DriveTestFormPane (host),
      m_services        (services),
      m_choice          (host, DiskChoiceView::Callbacks { [this] (const DxuiLabel & label, int widthPx) { return GetTextHeightPx (label, widthPx); },
                                                     [this] (const std::wstring & label) { return GetButtonWidthPx (label); },
                                                     [this]() { RequestRebuild(); },
                                                     [this]() { Layout (m_content); } })
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::GetGridRect
//
////////////////////////////////////////////////////////////////////////////////

RECT RunPage::GetGridRect() const
{
    RECT  rect = {};



    for (const SectionView & view : m_sections)
    {
        if (view.grid != nullptr)
        {
            rect = view.grid->GetBounds();
            InflateRect (&rect, ToPx (kOutlineGapDip), ToPx (kOutlineGapDip));
            break;
        }
    }

    return ClipToPanel (rect);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::Open
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::Open (const std::string & driveId, const std::string & runId, bool isOfDisk)
{
    m_driveId        = driveId;
    m_runId          = runId;
    m_isOfDisk       = isOfDisk;
    m_isCausePending = false;

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::ApplyPending
//
//  The checklist replaces this page here and not in the button's handler, since
//  the change deletes the button.
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::ApplyPending()
{
    std::optional<CauseTopic>  cause = m_isCausePending ? m_cause : std::nullopt;



    m_isCausePending = false;

    if (cause.has_value() && m_services.openCause)
    {
        m_services.openCause (*cause);
        return;
    }

    DriveTestFormPane::ApplyPending();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::CreateControls
//
//  The run is found among the drive's saved runs. A run that is not there has
//  a note and no header. The header's pencil is hidden and disabled, since a
//  run has no label to rename.
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::CreateControls()
{
    const DriveRunsByDrive  & runs     = m_services.getRuns();
    auto                      found    = runs.find (m_driveId);
    const DiagnosticRun     * run      = nullptr;
    const Drive             * drive    = m_services.store->FindDrive (m_driveId);
    const Computer          * computer = nullptr;



    m_sections.clear();

    m_readTest = nullptr;
    m_missing  = nullptr;
    m_diskView = DiskView();
    m_disk     = RunDiskModel();
    m_cause    = CauseChecklist::FindTopic (runs, m_runId, m_isOfDisk);

    m_choice.Clear();

    if (found != runs.end())
    {
        for (const DiagnosticRun & each : found->second)
        {
            run = (each.id == m_runId) ? &each : run;
        }
    }

    if (run == nullptr)
    {
        m_model.SetMissing();

        m_missing = CreateLabel (RunPageModel::kMissingText, DxuiTextRole::Muted);
        return;
    }

    computer = m_services.store->FindComputer (run->computerId);

    m_model.Set (*run, drive, computer, TextEncoding::Utf8ToWide (DiskDiagnosisText::GetReferenceLabel (m_services.store->GetCatalog())));

    CreateHeader (m_model.GetHeader(), nullptr, [this]() { GoToDrive(); });

    m_header->GetPencil()->SetVisible (false);
    m_header->GetPencil()->SetEnabled (false);

    CreateHelpLink (DriveTestHelp::GetRunSection (*run));

    if (m_helpLink != nullptr)
    {
        AddStop (*m_helpLink);
    }

    m_disk.Set (m_services.store->GetCatalog(), *run, DiskDiagnosis::Build (runs));

    if (!m_disk.IsEmpty() || m_cause.has_value())
    {
        CreateDisk();
    }

    if (m_disk.HasDisk() || std::any_of (run->reports.begin(), run->reports.end(), [] (const DiagnosticReport & report) { return report.status != DiagnosticStatus::NoDisk && report.testId != DriveSpeedTest::kTestId; }))
    {
        m_choice.Create (*m_panel, m_services, m_runId, !m_disk.HasDisk());

        for (IDxuiControl * stop : m_choice.GetStops())
        {
            AddStop (*stop);
        }
    }

    //  The diagnosis and its button are below the choice of the disk.
    for (DxuiButton * button : { m_diskView.rerun, m_diskView.cause })
    {
        if (button != nullptr)
        {
            AddStop (*button);
        }
    }

    for (const RunSection & section : m_model.GetSections())
    {
        CreateSection (section);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::CreateDisk
//
//  The label's field, its Save button, and the check box are made for a disk
//  in the catalog. The diagnosis has a separate heading, since it can be
//  about the drive or another disk, and is made only when there is one. A run
//  that failed has Find the cause, whose steps have the test to run again.
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::CreateDisk()
{
    if (m_disk.HasDisk())
    {
        m_diskView.heading = CreateHeading (RunDiskModel::kHeadingText);
        m_diskView.caption = CreateLabel (RunDiskModel::kLabelText);

        m_diskView.field = m_panel->CreateChild<DxuiTextInput>();
        m_diskView.field->SetTheme        (m_host.GetTheme());
        m_diskView.field->SetHwnd         (m_host.GetHwnd());
        m_diskView.field->SetTextRenderer (m_host.GetTextRenderer());
        m_diskView.field->SetFont         (DxuiTheme::GetUiFace(), kFieldFontDip);
        m_diskView.field->SetMaxLength    (kMaxLabelLength);
        m_diskView.field->SetText         (m_disk.GetLabel());
        m_diskView.field->SetOnChange     ([this] (const std::wstring & text)
        {
            m_diskView.save->SetEnabled (m_disk.CanSaveLabel (text));
            m_host.Invalidate();
        });

        m_diskView.save = m_panel->CreateChild<DxuiButton> (RunDiskModel::kSaveText);
        m_diskView.save->SetEnabled (false);
        m_diskView.save->SetOnClick ([this]() { SaveLabel(); });

        m_diskView.reference = m_panel->CreateChild<DxuiCheckbox> (RunDiskModel::kReferenceText);
        m_diskView.reference->SetChecked  (m_disk.IsReference());
        m_diskView.reference->SetOnChange ([this] (bool isChecked) { SetReference (isChecked); });

        AddStop (*m_diskView.field);
        AddStop (*m_diskView.save);
        AddStop (*m_diskView.reference);
    }

    if (m_disk.HasDiagnosis() || m_cause.has_value())
    {
        m_diskView.diagnosis = CreateHeading (RunDiskModel::kDiagnosisText);
    }

    if (!m_disk.GetVerdictText().empty())
    {
        m_diskView.verdict = CreateLabel (m_disk.GetVerdictText());
    }

    if (!m_disk.GetRequestText().empty())
    {
        m_diskView.request = CreateLabel (m_disk.GetRequestText());
    }

    if (m_cause.has_value())
    {
        m_diskView.cause = m_panel->CreateChild<DxuiButton> (CauseChecklist::GetOpenText (m_services.getRuns(), *m_cause));
        m_diskView.cause->SetVariant (DxuiButton::Variant::Primary);
        m_diskView.cause->SetOnClick ([this]()
        {
            m_isCausePending = true;
            m_host.Invalidate();
        });
    }
    else if (m_disk.HasRerun())
    {
        m_diskView.rerun = m_panel->CreateChild<DxuiButton> (RunDiskModel::kRerunText);
        m_diskView.rerun->SetEnabled (CanRerun());
        m_diskView.rerun->SetOnClick ([this]()
        {
            if (m_services.openVerify)
            {
                m_services.openVerify (m_driveId);
            }
        });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::CanRerun
//
//  The drive is detected on a connected computer, and no test uses it.
//
////////////////////////////////////////////////////////////////////////////////

bool RunPage::CanRerun() const
{
    const Drive  * drive       = m_services.store->FindDrive (m_driveId);
    bool           isConnected = drive != nullptr && drive->isDetected && m_services.connections->GetConnectedComputerIds().contains (drive->computerId);
    DriveRunState  state       = m_services.getRunState (m_driveId);



    return isConnected && (state == DriveRunState::Idle || state == DriveRunState::TestHere);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::UpdateState
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::UpdateState()
{
    if (IsShowing() && m_diskView.rerun != nullptr)
    {
        m_diskView.rerun->SetEnabled (CanRerun());
        m_host.Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::SaveLabel
//
//  The disk's new label, saved in the catalog. The page has the same
//  controls after it, so the focus stays in the field.
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::SaveLabel()
{
    HRESULT       hr      = S_OK;
    std::wstring  text    = m_diskView.field->GetText();
    bool          canSave = m_disk.CanSaveLabel (text);



    BAIL_OUT_IF (!canSave, S_OK);

    hr = m_services.store->RenameDisk (m_disk.GetDiskId(), TextEncoding::WideToUtf8 (text));
    CHR (hr);

    hr = m_services.store->Save();
    CHR (hr);

    UpdateDisk();

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::SetReference
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::SetReference (bool isReference)
{
    HRESULT  hr = S_OK;



    hr = m_services.store->SetReferenceDisk (m_disk.GetDiskId(), isReference);
    CHR (hr);

    hr = m_services.store->Save();
    CHR (hr);

    UpdateDisk();

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::UpdateDisk
//
//  The disk's controls set from the catalog again. The verdicts have the
//  disk's label in them.
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::UpdateDisk()
{
    const DriveRunsByDrive  & runs  = m_services.getRuns();
    auto                      found = runs.find (m_driveId);



    if (found == runs.end())
    {
        return;
    }

    for (const DiagnosticRun & run : found->second)
    {
        if (run.id == m_runId)
        {
            m_disk.Set (m_services.store->GetCatalog(), run, DiskDiagnosis::Build (runs));
        }
    }

    m_diskView.save->SetEnabled      (m_disk.CanSaveLabel (m_diskView.field->GetText()));
    m_diskView.reference->SetChecked (m_disk.IsReference());

    if (m_diskView.verdict != nullptr)
    {
        m_diskView.verdict->SetText (m_disk.GetVerdictText());
    }

    if (m_diskView.request != nullptr)
    {
        m_diskView.request->SetText (m_disk.GetRequestText());
    }

    Layout (m_content);
    m_host.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::CreateSection
//
//  The section's heading and, for a test that judges health, a dot and the
//  health in words. An alignment test has a dot for each finding instead.
//  The controls of the test follow, then the outcome of a
//  test that did not complete.
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::CreateSection (const RunSection & section)
{
    SectionView  view;
    bool         hasLines = std::any_of (section.alignmentLines.begin(), section.alignmentLines.end(), [] (const DriveTestPageModel::AlignmentLine & each) { return each.isShown; });



    view.heading = CreateHeading (section.heading);

    if (section.hasHealth && !hasLines)
    {
        view.dot        = CreateHealthDot (section.health);
        view.healthText = CreateLabel (section.healthText);
    }

    if (!section.outcomeText.empty())
    {
        view.outcome = CreateLabel (section.outcomeText, section.isFailure ? DxuiTextRole::Error : DxuiTextRole::Muted);
    }

    switch (section.kind)
    {
        case RunSectionKind::Speed:
            CreateSpeed (section, view);
            break;

        case RunSectionKind::Verify:
            CreateVerify (section, view);
            break;

        case RunSectionKind::Stepper:
            CreateStepper (section, view);
            break;

        case RunSectionKind::Alignment:
            CreateAlignment (section, view);
            break;

        case RunSectionKind::CrossCheck:
            CreateCrossCheck (section, view);
            break;

        case RunSectionKind::ReadTest:
            CreateReadTest (section, view);
            break;

        case RunSectionKind::RecoveryScan:
            CreateRecovery (section, view);
            break;

        default:
            view.summary  = section.summaryText.empty()  ? nullptr : CreateLabel (section.summaryText);
            view.failures = section.failuresText.empty() ? nullptr : CreateLabel (section.failuresText);
            CreateSteps (section, view);
            break;
    }

    m_sections.push_back (view);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::CreateSteps
//
//  A row for each step of a suite: a dot and the result in the same color, as
//  the live page has them, then the time and the detail.
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::CreateSteps (const RunSection & section, SectionView & view)
{
    for (const DriveSuiteRun::StepView & step : section.steps)
    {
        StepRow  row;



        row.dot    = m_panel->CreateChild<DxuiStatusDot>();
        row.name   = CreateLabel (step.name);
        row.state  = CreateLabel (step.stateText);
        row.detail = CreateLabel (step.detailText.empty() ? step.timeText : step.timeText + L", " + step.detailText, DxuiTextRole::Muted);

        row.dot->SetColorFn   ([state = step.state] (const IDxuiTheme & theme) { return DriveSuiteSegments::GetDotColor  (state, theme); });
        row.state->SetColorFn ([state = step.state] (const IDxuiTheme & theme) { return DriveSuiteSegments::GetTextColor (state, theme); });

        view.steps.push_back (row);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::CreateSpeed
//
//  The gauge and the chart have the live page's ranges and target band. The
//  gauge has the average, and the chart every reading the run saved.
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::CreateSpeed (const RunSection & section, SectionView & view)
{
    view.rpm = CreateLabel (section.rpmText);
    view.rpm->SetFontSizeDip (DriveTestPage::kRpmFontDip);
    view.rpm->SetColorFn     (DriveSpeedGauge::GetSpeedColorFn (!section.readings.empty(), section.meanRpm));

    view.gauge = m_panel->CreateChild<DriveSpeedGauge>();
    view.gauge->SetRange      (DriveTestPageModel::kGaugeLowRpm, DriveTestPageModel::kGaugeHighRpm);
    view.gauge->SetTargetBand (DriveTestPageModel::kTargetLowRpm, DriveTestPageModel::kTargetHighRpm);

    view.chart = m_panel->CreateChild<DriveSpeedChart>();
    view.chart->GetTips().SetHost (m_host.GetPopupHost(), m_panel);
    view.chart->SetWindowMs   (DriveSpeedRun::kWindowMs);
    view.chart->SetValueRange (DriveTestPageModel::kGaugeLowRpm, DriveTestPageModel::kGaugeHighRpm);
    view.chart->SetTargetBand (DriveTestPageModel::kTargetLowRpm, DriveTestPageModel::kTargetHighRpm);
    view.chart->SetReading    (!section.readings.empty(), section.meanRpm);
    view.chart->SetRange      (section.range);

    if (!section.readings.empty())
    {
        view.gauge->SetValue (section.meanRpm);
    }

    for (const SpeedReading & reading : section.readings)
    {
        view.chart->Add (reading.timeMs, reading.rpm);
    }

    if (!section.readings.empty())
    {
        AddStop (*view.chart);
    }

    view.summary = CreateLabel (section.summaryText, DxuiTextRole::Muted);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::CreateVerify
//
//  The failure list is made only when a sector failed.
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::CreateVerify (const RunSection & section, SectionView & view)
{
    view.options = CreateLabel (section.optionsText, DxuiTextRole::Muted);

    view.grid = m_panel->CreateChild<DriveVerifyGrid>();
    view.grid->SetSectors (section.sectors);
    view.grid->GetTips().SetHost (m_host.GetPopupHost(), m_panel);

    AddStop (*view.grid);

    if (section.hasSecondHalf)
    {
        view.halfLabel = CreateLabel (L"With each sector half a sector later", DxuiTextRole::Muted);

        view.halfGrid = m_panel->CreateChild<DriveVerifyGrid>();
        view.halfGrid->SetSectors (section.secondHalf);
        view.halfGrid->GetTips().SetHost (m_host.GetPopupHost(), m_panel);

        AddStop (*view.halfGrid);
    }

    view.summary = CreateLabel (section.summaryText);

    if (!section.failuresText.empty())
    {
        view.failures = CreateLabel (section.failuresText);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::CreateStepper
//
//  The map of the positions, the tracks and positions tested, and the
//  findings, which are made only for a run that tested something.
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::CreateStepper (const RunSection & section, SectionView & view)
{
    view.map = m_panel->CreateChild<DriveStepperMap>();
    view.map->SetRun (section.stepper);
    view.map->GetTips().SetHost (m_host.GetPopupHost(), m_panel);

    AddStop (*view.map);

    view.summary = CreateLabel (section.summaryText);

    if (!section.failuresText.empty())
    {
        view.failures = CreateLabel (section.failuresText);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::CreateAlignment
//
//  A line for each finding, with the dot and the word of its level, and the
//  charts of the reads. A run that didn't end complete has no lines.
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::CreateAlignment (const RunSection & section, SectionView & view)
{
    DriveHealth  health = DriveHealth::Untested;



    for (size_t index = 0; index < section.alignmentLines.size(); index++)
    {
        if (!section.alignmentLines[index].isShown)
        {
            continue;
        }

        health = DriveTestTreeModel::GetLevelHealth (section.alignmentLines[index].level);

        view.lineDots[index]  = CreateHealthDot (health);
        view.lineWords[index] = CreateLabel (DriveTestTreeModel::GetHealthText (health));
        view.lineTexts[index] = CreateLabel (section.alignmentLines[index].text);
    }

    view.alignment = m_panel->CreateChild<DriveAlignmentChart>();
    view.alignment->SetRun (section.alignment);
    view.alignment->GetTips().SetHost (m_host.GetPopupHost(), m_panel);

    AddStop (*view.alignment);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::CreateCrossCheck
//
//  The outcome, then the speeds and the findings of each read.
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::CreateCrossCheck (const RunSection & section, SectionView & view)
{
    std::wstring  details = section.rpmText;



    details += (details.empty() || section.failuresText.empty()) ? L"" : L"\n";
    details += section.failuresText;

    view.summary = CreateLabel (section.summaryText);

    if (!details.empty())
    {
        view.failures = CreateLabel (details);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::CreateReadTest
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::CreateReadTest (const RunSection & section, SectionView & view)
{
    const Drive                        * drive = m_services.store->FindDrive (m_driveId);
    std::optional<ReadTestView::Side>    first;
    HRESULT                              hr    = S_OK;



    for (const auto & [driveId, runs] : m_services.getRuns())
    {
        for (const DiagnosticRun & run : runs)
        {
            bool          isIt = !run.id.empty() && run.id == section.readTest.comparedRunId && !run.reports.empty();
            ReadTestData  data;

            hr = isIt ? ReadTestData::Decode (run.reports.front().results, data) : E_FAIL;

            if (SUCCEEDED (hr))
            {
                first = ReadTestView::Side { data, TextEncoding::Utf8ToWide (section.readTest.comparedLabel) };
            }
        }
    }

    CreateView (view);

    if (first.has_value())
    {
        m_readTest->CreateComparison (*m_panel, *first, ReadTestView::Side { section.readTest, drive != nullptr ? TextEncoding::Utf8ToWide (drive->label) : std::wstring (L"Unknown drive") });
    }
    else
    {
        m_readTest->CreateResult (*m_panel, section.readTest);
    }

    AddViewStops();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::CreateRecovery
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::CreateRecovery (const RunSection & section, SectionView & view)
{
    CreateView (view);

    m_readTest->CreateScan (*m_panel, section.recovery, section.recovery.sectors.empty() ? L"" : RecoveryScanVerdict::kSavedText);

    CreateImageButtons (section.recovery);
    AddViewStops();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::CreateImageButtons
//
//  The button that saves a disk image of the scan's data, and a link to the last
//  one saved. A run saved with no data has no button.
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::CreateImageButtons (const RecoveryScanData & data)
{
    const DiagnosticRun      * run     = DiskAssignment::FindRun (m_services.getRuns(), m_runId);
    ReadTestView::WidthFn      measure = [this] (const std::wstring & label) { return GetButtonWidthPx (label); };
    ReadCounts                 missing = data.GetMissing();
    std::string                path    = (run != nullptr) ? run->imagePath : std::string();



    if (!data.sectors.empty())
    {
        m_readTest->AddButton (*m_panel, DiskImageSaver::kButtonText, DxuiButton::Variant::Default, measure, [this, missing, sectors = data.sectors]()
        {
            m_services.saveImage (m_runId, [&sectors] (DiskFormat format, std::vector<Byte> & outImage) { return DiskRecoveryScan::ToImage (sectors, format, outImage); }, missing);
            RequestRebuild();
        });
    }

    if (!path.empty())
    {
        m_readTest->AddButton (*m_panel, DiskImageSaver::GetLinkText (path), DxuiButton::Variant::Link, measure, [this, path]() { m_services.showImage (path); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::CreateView
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::CreateView (SectionView & view)
{
    m_readTest    = std::make_unique<ReadTestView> (m_host, [this] (const DxuiLabel & label, int widthPx) { return GetTextHeightPx (label, widthPx); });
    view.readTest = m_readTest.get();

    m_readTest->SetOnResized ([this]() { Layout (m_content); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::AddViewStops
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::AddViewStops()
{
    for (IDxuiControl * stop : m_readTest->GetStops())
    {
        AddStop (*stop);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::PlaceControls
//
//  The header, then each section under the last. Nothing is placed until the
//  page has its controls.
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::PlaceControls (int left, int right, int top)
{
    int  gap = ToPx (kSectionGapDip);



    if (m_missing != nullptr)
    {
        m_panel->PlaceChild (*m_missing, RECT { left, top, right, top + ToPx (kRowHeightDip) });
        return;
    }

    if (m_header == nullptr)
    {
        return;
    }

    top = PlaceHeader (left, right, top);

    if (m_helpLink != nullptr)
    {
        top = PlaceHelpLink (left, top + ToPx (kRowGapDip)) - ToPx (kRowGapDip);
    }

    top += gap;

    if (m_diskView.heading != nullptr)
    {
        top = PlaceDisk (left, right, top) + (m_choice.IsShown() ? ToPx (kRowGapDip) : gap);
    }

    if (m_choice.IsShown())
    {
        top = m_choice.Place (*m_panel, left, right, top) + gap;
    }

    if (m_diskView.diagnosis != nullptr)
    {
        top = PlaceDiagnosis (left, right, top) + gap;
    }

    for (const SectionView & view : m_sections)
    {
        top = PlaceSection (view, left, right, top) + gap;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::PlaceDisk
//
//  The label's field and its button on one row, and the check box. Returns
//  the bottom of the section.
//
////////////////////////////////////////////////////////////////////////////////

int RunPage::PlaceDisk (int left, int right, int top)
{
    int  gap     = ToPx (DriveTestPage::kRowGapDip);
    int  rowH    = ToPx (kRowHeightDip);
    int  fieldL  = left + ToPx (kLabelCaptionDip);
    int  buttonW = GetButtonWidthPx (RunDiskModel::kSaveText);
    int  buttonL = (std::max) (fieldL, (std::min) (right - buttonW, fieldL + ToPx (kLabelFieldDip) + gap));



    m_panel->PlaceChild (*m_diskView.heading, RECT { left, top, right, top + ToPx (kHeadingHeightDip) });
    top += ToPx (kHeadingHeightDip) + gap;

    m_panel->PlaceChild (*m_diskView.caption, RECT { left, top, fieldL, top + rowH });
    m_panel->PlaceChild (*m_diskView.field,   RECT { fieldL, top, (std::max) (fieldL, buttonL - gap), top + rowH });
    m_panel->PlaceChild (*m_diskView.save,    RECT { buttonL, top, buttonL + buttonW, top + rowH });
    top += rowH + gap;

    m_panel->PlaceChild (*m_diskView.reference, RECT { left, top, (std::min) (right, left + ToPx (kReferenceWidthDip)), top + rowH });

    return top + rowH;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::PlaceDiagnosis
//
//  The verdicts, the request, and its button. Returns the bottom of the
//  section.
//
////////////////////////////////////////////////////////////////////////////////

int RunPage::PlaceDiagnosis (int left, int right, int top)
{
    int  gap   = ToPx (DriveTestPage::kRowGapDip);
    int  rowH  = ToPx (kRowHeightDip);
    int  textH = 0;



    m_panel->PlaceChild (*m_diskView.diagnosis, RECT { left, top, right, top + ToPx (kHeadingHeightDip) });
    top += ToPx (kHeadingHeightDip) + gap;

    for (DxuiLabel * label : { m_diskView.verdict, m_diskView.request })
    {
        if (label != nullptr)
        {
            textH = GetTextHeightPx (*label, right - left);

            m_panel->PlaceChild (*label, RECT { left, top, right, top + textH });
            top += textH + gap;
        }
    }

    if (m_diskView.rerun != nullptr)
    {
        m_panel->PlaceChild (*m_diskView.rerun, RECT { left, top, left + GetButtonWidthPx (RunDiskModel::kRerunText), top + rowH });
        top += rowH + gap;
    }

    if (m_diskView.cause != nullptr)
    {
        m_panel->PlaceChild (*m_diskView.cause, RECT { left, top, left + GetButtonWidthPx (m_diskView.cause->GetAccessibleName()), top + rowH });
        top += rowH + gap;
    }

    return top - gap;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::PlaceSection
//
//  Returns the bottom of the section. The outcome, the summary, and the
//  failure list are as tall as their text wrapped to the section's width.
//
////////////////////////////////////////////////////////////////////////////////

int RunPage::PlaceSection (const SectionView & view, int left, int right, int top)
{
    int  gap      = ToPx (DriveTestPage::kRowGapDip);
    int  labelH   = ToPx (DriveTestPage::kLabelHeightDip);
    int  dotPx    = (int) std::ceil (DxuiStatusDot::GetDiameterPx (m_host.GetScaler()));
    int  textLeft = left + dotPx + ToPx (kDotGapDip);
    int  textH    = 0;
    int  wordW    = ToPx (DriveTestPage::kWordWidthDip);
    int  rowH     = 0;



    m_panel->PlaceChild (*view.heading, RECT { left, top, right, top + ToPx (kHeadingHeightDip) });
    top += ToPx (kHeadingHeightDip) + gap;

    if (view.dot != nullptr)
    {
        m_panel->PlaceChild (*view.dot,        RECT { left, top + (labelH - dotPx) / 2, left + dotPx, top + (labelH - dotPx) / 2 + dotPx });
        m_panel->PlaceChild (*view.healthText, RECT { textLeft, top, right, top + labelH });
        top += labelH + gap;
    }

    if (view.outcome != nullptr)
    {
        textH = GetTextHeightPx (*view.outcome, right - left);

        m_panel->PlaceChild (*view.outcome, RECT { left, top, right, top + textH });
        top += textH + gap;
    }

    if (view.readTest != nullptr)
    {
        top = view.readTest->Place (*m_panel, left, right, top).bottom + gap;
    }

    if (view.rpm != nullptr)
    {
        m_panel->PlaceChild (*view.rpm,   RECT { left, top, right, top + ToPx (DriveTestPage::kRpmHeightDip) });
        top += ToPx (DriveTestPage::kRpmHeightDip) + gap;

        m_panel->PlaceChild (*view.gauge, RECT { left, top, right, top + ToPx (DriveTestPage::kGaugeHeightDip) });
        top += ToPx (DriveTestPage::kGaugeHeightDip) + gap;

        m_panel->PlaceChild (*view.chart, RECT { left, top, right, top + ToPx (DriveTestPage::kChartHeightDip) });
        top += ToPx (DriveTestPage::kChartHeightDip) + gap;
    }

    if (view.options != nullptr)
    {
        m_panel->PlaceChild (*view.options, RECT { left, top, right, top + labelH });
        top += labelH + gap;

        m_panel->PlaceChild (*view.grid, RECT { left, top, right, top + ToPx (DriveTestPage::kGridHeightDip) });
        top += ToPx (DriveTestPage::kGridHeightDip) + gap;
    }

    if (view.halfGrid != nullptr)
    {
        m_panel->PlaceChild (*view.halfLabel, RECT { left, top, right, top + labelH });
        top += labelH + gap;

        m_panel->PlaceChild (*view.halfGrid, RECT { left, top, right, top + ToPx (DriveTestPage::kGridHeightDip) });
        top += ToPx (DriveTestPage::kGridHeightDip) + gap;
    }

    if (view.map != nullptr)
    {
        m_panel->PlaceChild (*view.map, RECT { left, top, right, top + ToPx (DriveTestPage::kStepperMapHeightDip) });
        top += ToPx (DriveTestPage::kStepperMapHeightDip) + gap;
    }

    for (size_t index = 0; index < view.lineTexts.size(); index++)
    {
        if (view.lineTexts[index] == nullptr)
        {
            continue;
        }

        rowH = (view.lineTexts[index]->GetText().size() > DriveTestPage::kLongLineChars ? 2 : 1) * labelH;

        m_panel->PlaceChild (*view.lineDots[index],  RECT { left, top + (labelH - dotPx) / 2, left + dotPx, top + (labelH - dotPx) / 2 + dotPx });
        m_panel->PlaceChild (*view.lineWords[index], RECT { textLeft, top, textLeft + wordW, top + labelH });
        m_panel->PlaceChild (*view.lineTexts[index], RECT { textLeft + wordW, top, right, top + rowH });
        top += rowH + gap;
    }

    if (view.alignment != nullptr)
    {
        m_panel->PlaceChild (*view.alignment, RECT { left, top, right, top + ToPx ((int) std::ceil (DriveAlignmentChart::GetHeightDip())) });
        top += ToPx ((int) std::ceil (DriveAlignmentChart::GetHeightDip()));
    }

    if (view.summary != nullptr)
    {
        textH = GetTextHeightPx (*view.summary, right - left);

        m_panel->PlaceChild (*view.summary, RECT { left, top, right, top + textH });
        top += textH;
    }

    if (view.failures != nullptr)
    {
        top += gap;

        textH = GetTextHeightPx (*view.failures, right - left);

        m_panel->PlaceChild (*view.failures, RECT { left, top, right, top + textH });
        top += textH;
    }

    return view.steps.empty() ? top : PlaceSteps (view, left, right, top + gap);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::PlaceSteps
//
//  A column each for the dot, the step, the result, and the detail. Returns the
//  bottom of the last row.
//
////////////////////////////////////////////////////////////////////////////////

int RunPage::PlaceSteps (const SectionView & view, int left, int right, int top)
{
    int  gap     = ToPx (DriveTestPage::kRowGapDip);
    int  labelH  = ToPx (DriveTestPage::kLabelHeightDip);
    int  dotPx   = (int) std::ceil (DxuiStatusDot::GetDiameterPx (m_host.GetScaler()));
    int  dotTop  = (labelH - dotPx) / 2;
    int  nameL   = left + dotPx + ToPx (kDotGapDip);
    int  stateL  = nameL + ToPx (kStepNameDip);
    int  detailL = stateL + ToPx (DriveTestPage::kWordWidthDip);



    for (const StepRow & row : view.steps)
    {
        m_panel->PlaceChild (*row.dot,    RECT { left, top + dotTop, left + dotPx, top + dotTop + dotPx });
        m_panel->PlaceChild (*row.name,   RECT { nameL, top, stateL - gap, top + labelH });
        m_panel->PlaceChild (*row.state,  RECT { stateL, top, detailL, top + labelH });
        m_panel->PlaceChild (*row.detail, RECT { detailL, top, (std::max) (detailL, right), top + labelH });
        top += labelH;
    }

    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::HandleKey
//
//  A map or a chart with the focus takes the arrow keys, Home, and End for
//  its cells. The label's field takes every key, and Enter in it saves the
//  label. Otherwise the scrolling keys move the page, and the link that has
//  focus doesn't take them.
//
////////////////////////////////////////////////////////////////////////////////

bool RunPage::HandleKey (const DxuiKeyEvent & ev)
{
    int   lineH     = ToPx (kRowHeightDip);
    int   pageH     = (m_panel != nullptr) ? (int) (m_panel->GetViewportPx().bottom - m_panel->GetViewportPx().top) : 0;
    bool  isDown    = ev.kind == DxuiKeyEventKind::Down && !ev.ctrl && !ev.alt;
    bool  isHandled = isDown && m_isVisible && m_panel != nullptr;
    bool  isCells   = dynamic_cast<IDriveTipCells *> (GetFocusedControl()) != nullptr;
    bool  isField   = m_diskView.field != nullptr && GetFocusedControl() == m_diskView.field;



    if (isField && isHandled && ev.vk == VK_RETURN)
    {
        SaveLabel();
        return true;
    }

    if (isField)
    {
        return DriveTestFormPane::HandleKey (ev);
    }

    if (m_isVisible && m_choice.HandleKey (GetFocusedControl(), ev))
    {
        return true;
    }

    if (isCells && DriveTestFormPane::HandleKey (ev))
    {
        return true;
    }

    if (isHandled)
    {
        switch (ev.vk)
        {
            case VK_UP:    ScrollBy (-lineH);                                      break;
            case VK_DOWN:  ScrollBy (lineH);                                       break;
            case VK_PRIOR: ScrollBy (-pageH);                                      break;
            case VK_NEXT:  ScrollBy (pageH);                                       break;
            case VK_HOME:  m_panel->SetScrollPosPx (0);                            break;
            case VK_END:   m_panel->SetScrollPosPx (m_panel->GetMaxScrollPosPx()); break;
            default:       isHandled = false;                                      break;
        }
    }

    if (isHandled)
    {
        m_host.Invalidate();
        return true;
    }

    return DriveTestFormPane::HandleKey (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::ScrollBy
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::ScrollBy (int deltaPx)
{
    m_panel->SetScrollPosPx (m_panel->GetScrollPosPx() + deltaPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage::GoToDrive
//
//  The window selects the run's drive in its tree, which opens the drive's
//  page.
//
////////////////////////////////////////////////////////////////////////////////

void RunPage::GoToDrive()
{
    m_services.onChanged (DriveTestTreeModel::MakeDriveNodeId (m_driveId));
}





