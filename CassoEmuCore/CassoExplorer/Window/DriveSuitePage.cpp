#include "Pch.h"

#include "CassoExplorer/Window/DriveSuitePage.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "CassoExplorer/Window/DriveSpeedGauge.h"
#include "CassoExplorer/Window/DriveStepperMap.h"
#include "CassoExplorer/Window/DriveSuiteSegments.h"
#include "CassoExplorer/Window/DriveVerifyGrid.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoLink/CassoLinkSession.h"
#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::DriveSuitePage
//
////////////////////////////////////////////////////////////////////////////////

DriveSuitePage::DriveSuitePage (ExplorerContext & context, IDriveTestHost & host)
    : DriveTestFormPane (host),
      m_context         (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::~DriveSuitePage
//
//  A disk check's wait ends unconfirmed, so the link's thread isn't left
//  waiting for an answer.
//
////////////////////////////////////////////////////////////////////////////////

DriveSuitePage::~DriveSuitePage()
{
    if (m_suite.GetPrompt() != nullptr)
    {
        m_suite.GetPrompt()->Abandon();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::Open
//
//  The link, slot, and drive number are in the link's root id. A suite
//  that ended is cleared so the page starts at the options.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::Open (const std::wstring & linkId, const std::wstring & driveLabel, DriveSuiteKind kind, const DriveHistory & history)
{
    std::wstring        link;
    int                 slot       = 0;
    int                 drive      = 0;
    CassoLinkSession  * session    = nullptr;
    DriveController     controller = DriveController::DiskII;
    bool                isParsed   = TreeModel::TryParseLinkId (linkId, link, slot, drive);



    m_driveLabel = driveLabel;
    m_failure.clear();

    if (isParsed)
    {
        m_link  = TextEncoding::WideToNarrow (link);
        session = (m_context.app.links != nullptr) ? m_context.app.links->GetSession (m_link) : nullptr;

        if (session != nullptr)
        {
            controller = DriveTestPageModel::GetControllerType (session->GetClient(), (Byte) slot);
        }

        if (!IsRunning())
        {
            m_suite.Reset();
            m_suite.SetDrive        (drive, (Byte) slot, controller);
            m_suite.SetKind         (kind);
            m_suite.SetDriveHistory (history.lastGoodRpm, history.isVerified);
        }
    }

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::Start
//
//  The suite runs on the link's thread, through the session's queue. Its
//  completion has no message: the page's state line has how it ended.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveSuitePage::Start()
{
    HRESULT                hr        = S_OK;
    int                    drive     = m_suite.GetDrive();
    DriveSuiteRun::WorkFn  work;
    bool                   isStarted = false;



    if (!m_suite.CanStart() || m_context.app.links == nullptr)
    {
        return false;
    }

    m_suite.SetLastDisk (m_getLastDisk ? m_getLastDisk (m_link, drive) : KnownDisk());
    m_suite.Start();
    BAIL_OUT_IF (!IsRunning(), S_OK);

    work = m_suite.GetWork();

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
        m_failure = GetKindText (m_suite.GetKind()).startError;

        m_suite.Reset();
    }

    isStarted = SUCCEEDED (hr);

    RequestRebuild();

Error:
    return isStarted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::Stop
//
//  The session's Cancel is sent to the Apple between readings.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::Stop()
{
    CassoLinkSession  * session = nullptr;



    if (!m_suite.CanStop())
    {
        return;
    }

    m_suite.RequestStop();

    session = (m_context.app.links != nullptr) ? m_context.app.links->GetSession (m_link) : nullptr;

    if (session != nullptr)
    {
        session->Cancel();
    }

    ApplyModel();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::Reset
//
//  Back to the options, with the values the user set.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::Reset()
{
    m_suite.Reset();
    RequestRebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::Refresh
//
//  Every suite takes its feeds, shown or not. A disk check's messages are
//  displayed, and the end of a suite is passed to the window once. The
//  controls are rebuilt when the suite's state or its steps changed, and
//  set from the model otherwise.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::Refresh()
{
    bool  isEnded = false;



    if (m_suite.GetPrompt() != nullptr && IsRunning())
    {
        m_presenter.Show (m_context, m_host.GetHwnd(), *m_suite.GetPrompt(), GetKindText (m_suite.GetKind()).title);
    }

    isEnded = m_suite.Refresh();

    if (m_isVisible)
    {
        if (m_suite.GetState() != m_builtState)
        {
            RequestRebuild();
        }
        else
        {
            ApplyModel();
        }
    }

    if (isEnded && m_onRunEnded)
    {
        m_onRunEnded (m_link, m_suite);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::UpdateTimes
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::UpdateTimes()
{
    if (m_isVisible && IsRunning() && m_builtState == DriveSuiteRun::State::Running)
    {
        ApplyModel();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::CreateControls
//
//  The title, the description or the state, the options before the suite
//  starts, a row for each step, the live results, and the button of the
//  state the page is in.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::CreateControls()
{
    std::vector<DriveSuiteRun::StepView>  steps = m_suite.GetSteps();
    DriveSuiteRun::State                  state = m_suite.GetState();



    m_rows.clear();

    m_title = m_description = m_warning = m_stateText = m_summary = m_stepsHeading = nullptr;
    m_passesLabel = m_leaveLabel = m_fieldLabel = m_error = nullptr;
    m_passes      = nullptr;
    m_neighbor    = nullptr;
    m_leave       = nullptr;
    m_field       = nullptr;
    m_segments    = nullptr;
    m_clock       = nullptr;
    m_tileCaptions.fill (nullptr);
    m_tileValues.fill (nullptr);
    m_rpm         = nullptr;
    m_grid        = nullptr;
    m_stepperMap  = nullptr;
    m_start       = m_stop = m_again = nullptr;

    m_builtState = state;
    m_builtSteps = steps.size();

    m_title = CreateHeading (std::wstring (GetKindText (m_suite.GetKind()).title) + L": " + m_driveLabel);

    if (state == DriveSuiteRun::State::Setup)
    {
        m_description = CreateLabel (GetKindText (m_suite.GetKind()).description, DxuiTextRole::Muted);

        if (IsSurface() && !m_suite.IsDriveVerified())
        {
            m_warning = CreateLabel (SurfaceTest::kNotVerifiedText);
        }

        CreateOptions();
    }
    else
    {
        static const wchar_t * const  s_captions[kTileCount] = { L"Speed", L"Current track", L"Failed sectors" };

        m_stateText = CreateLabel (L"");
        m_clock     = CreateLabel (L"", DxuiTextRole::Muted);
        m_clock->SetTextAlign (DxuiTextHAlign::Right, DxuiTextVAlign::Center);

        m_segments = m_panel->CreateChild<DriveSuiteSegments>();
        m_summary  = CreateLabel (L"", DxuiTextRole::Muted);

        for (size_t index = 0; index < kTileCount; index++)
        {
            m_tileCaptions[index] = CreateLabel (s_captions[index], DxuiTextRole::Muted);
            m_tileValues[index]   = CreateLabel (s_kpszEmDash);
            m_tileValues[index]->SetFontSizeDip (kTileFontDip);
        }
    }

    m_stepsHeading = CreateSectionHeading (L"Steps");

    for (const DriveSuiteRun::StepView & step : steps)
    {
        StepRow  row;



        row.name   = CreateLabel (step.name);
        row.detail = CreateLabel (step.detailText, DxuiTextRole::Muted);
        row.time   = CreateLabel (step.timeText, DxuiTextRole::Muted);
        row.state  = CreateLabel (step.stateText, DxuiTextRole::Muted);

        row.detail->SetVisible (state == DriveSuiteRun::State::Setup);
        row.time->SetVisible   (state == DriveSuiteRun::State::Setup);

        m_rows.push_back (row);
    }

    if (state != DriveSuiteRun::State::Setup)
    {
        CreateLive();
    }

    if (state == DriveSuiteRun::State::Setup)
    {
        m_start = m_panel->CreateChild<DxuiButton> (GetKindText (m_suite.GetKind()).startLabel);
        m_start->SetVariant (DxuiButton::Variant::Primary);
        m_start->SetOnClick ([this]() { Start(); });

        AddStop (*m_start);
    }
    else if (state == DriveSuiteRun::State::Running)
    {
        m_stop = m_panel->CreateChild<DxuiButton> (L"Stop");
        m_stop->SetOnClick ([this]() { Stop(); });

        AddStop (*m_stop);
    }
    else
    {
        m_again = m_panel->CreateChild<DxuiButton> (L"Run again");
        m_again->SetVariant (DxuiButton::Variant::Primary);
        m_again->SetOnClick ([this]() { Reset(); });

        AddStop (*m_again);
    }

    if (m_grid != nullptr)
    {
        AddStop (*m_grid);
        AddStop (*m_stepperMap);
    }

    ApplyModel();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::GetKindText
//
////////////////////////////////////////////////////////////////////////////////

const DriveSuitePage::KindText & DriveSuitePage::GetKindText (DriveSuiteKind kind)
{
    static const KindText  s_kFull =
    {
        L"Full suite",
        L"Checks the disk, formats track 0, measures the speed for 10 seconds, runs the stepper test, "
        L"then formats and verifies the disk with every pattern. The suite erases the disk, so use a scratch disk.",
        L"Run full suite",
        L"The suite couldn't be started."
    };
    static const KindText  s_kSurface =
    {
        L"Surface test",
        L"Finds bad spots on a disk. Formats the disk with every pattern, reads each write several times, "
        L"and measures the speed before and after. The surface test erases the disk.",
        L"Run surface test",
        L"The surface test couldn't be started."
    };
    static const KindText  s_kQuick =
    {
        L"Quick suite",
        L"A shorter check for after you clean the head or adjust the speed. Measures the speed for 10 seconds, runs the stepper test "
        L"on whole tracks only, then formats and verifies the disk once each with Dense and Sparse. "
        L"It doesn't count toward verifying the drive. The suite erases the disk, so use a scratch disk.",
        L"Run quick suite",
        L"The suite couldn't be started."
    };



    return (kind == DriveSuiteKind::Surface) ? s_kSurface
         : (kind == DriveSuiteKind::Quick)   ? s_kQuick
                                             : s_kFull;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::CreateOptions
//
//  The passes of each pattern, the neighbor-track check, and "Leave the
//  disk formatted as", which is the verify's of the options model. Only the
//  full suite has a choice of passes, and the quick suite has no neighbor-track
//  check.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::CreateOptions()
{
    DriveTestPageModel  & options = m_suite.GetOptions();



    m_passesLabel = CreateLabel (L"Passes of each pattern");

    m_passes = m_panel->CreateChild<DxuiSegmentedControl>();
    m_passes->SetSegments (DriveTestPageModel::GetPassLabels());
    m_passes->SetOnChange ([this] (int index)
    {
        m_suite.GetOptions().SelectPassIndex (index);
        ApplyModel();
    });

    m_passesLabel->SetVisible (HasPasses());
    m_passes->SetVisible      (HasPasses());

    if (HasPasses())
    {
        AddStop (*m_passes);
    }

    m_neighbor = m_panel->CreateChild<DxuiCheckbox> (L"Check neighboring tracks for damage");
    m_neighbor->SetOnChange ([this] (bool isChecked)
    {
        m_suite.GetOptions().SetNeighborCheck (isChecked);
        ApplyModel();
    });

    m_neighbor->SetVisible (HasNeighborCheck());

    if (HasNeighborCheck())
    {
        AddStop (*m_neighbor);
    }

    m_leaveLabel = CreateLabel (L"Leave the disk formatted as");

    m_leave = m_panel->CreateChild<DxuiComboBox>();
    m_leave->SetPopupHost (m_host.GetPopupHost());
    m_leave->SetItems     (DriveTestPageModel::GetLeaveLabels());
    m_leave->SetSelect    ([this] (int index)
    {
        m_suite.GetOptions().SelectLeaveFormat (DriveTestKind::Verify, index);
        RequestRebuild();
    });

    AddStop (*m_leave);

    m_fieldLabel = CreateLabel (options.GetLeaveFieldLabel (DriveTestKind::Verify));

    m_field = m_panel->CreateChild<DxuiTextInput>();
    m_field->SetTheme        (m_host.GetTheme());
    m_field->SetHwnd         (m_host.GetHwnd());
    m_field->SetTextRenderer (m_host.GetTextRenderer());
    m_field->SetFont         (DxuiTheme::GetUiFace(), kFieldFontDip);
    m_field->SetOnChange     ([this] (const std::wstring & text)
    {
        m_suite.GetOptions().SetLeaveText (DriveTestKind::Verify, text);
        ApplyModel();
    });

    AddStop (*m_field);

    m_error = CreateLabel (L"", DxuiTextRole::Error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::CreateLive
//
//  The controls of the live results: the speed's reading, the verify's
//  grid, and the stepper test's map. Only the running step's is shown.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::CreateLive()
{
    m_rpm = m_panel->CreateChild<DxuiLabel>();
    m_rpm->SetTextRole    (DxuiTextRole::Body);
    m_rpm->SetFontSizeDip (kRpmFontDip);

    m_grid       = m_panel->CreateChild<DriveVerifyGrid>();
    m_stepperMap = m_panel->CreateChild<DriveStepperMap>();

    m_grid->GetTips().SetHost       (m_host.GetPopupHost(), m_panel);
    m_stepperMap->GetTips().SetHost (m_host.GetPopupHost(), m_panel);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::ApplyModel
//
//  The controls set from the model. A step list that changed length, which
//  a leave format does before the suite starts, is built again.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::ApplyModel()
{
    std::vector<DriveSuiteRun::StepView>  steps  = m_suite.GetSteps();
    DriveSuiteRun::State                  state  = m_suite.GetState();
    std::vector<DriveSuiteStepState>      states;



    if (m_title == nullptr)
    {
        return;
    }

    if (steps.size() != m_rows.size())
    {
        RequestRebuild();
        return;
    }

    for (size_t index = 0; index < steps.size(); index++)
    {
        m_rows[index].detail->SetText (steps[index].detailText);
        m_rows[index].time->SetText (steps[index].timeText);
        m_rows[index].state->SetText (steps[index].stateText);
        states.push_back (steps[index].state);
        m_rows[index].state->SetTextRole ((steps[index].state == DriveSuiteStepState::Failed)  ? DxuiTextRole::Error
                                        : (steps[index].state == DriveSuiteStepState::Waiting ||
                                           steps[index].state == DriveSuiteStepState::Skipped) ? DxuiTextRole::Muted : DxuiTextRole::Body);
    }

    if (state == DriveSuiteRun::State::Setup)
    {
        ApplyOptions();
    }
    else
    {
        m_stateText->SetText (m_failure.empty() ? m_suite.GetStateText() : m_failure);

        m_clock->SetText       (m_suite.GetClockText());
        m_segments->SetStates  (states);

        if (m_summary != nullptr)
        {
            m_summary->SetText (m_suite.GetSummaryText());
        }

        ApplyLive();
        ApplyTiles();
    }

    m_host.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::ApplyOptions
//
//  The field is shown for a format, and its text set only when it doesn't
//  have the focus, so typing keeps its caret. The button is enabled for
//  options a suite can run with.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::ApplyOptions()
{
    const DriveTestPageModel  & options  = m_suite.GetOptions();
    bool                        hasField = options.HasLeaveField (DriveTestKind::Verify);
    std::wstring                error    = hasField ? options.GetLeaveError (DriveTestKind::Verify) : std::wstring();
    bool                        isFocus  = GetFocusedControl() == m_field;



    m_passes->SetSelected   (options.GetPassIndex());
    m_neighbor->SetChecked  (options.IsNeighborCheck());
    m_leave->SetSelected    ((int) options.GetLeaveOptions (DriveTestKind::Verify).format);

    m_fieldLabel->SetText    (options.GetLeaveFieldLabel (DriveTestKind::Verify));
    m_fieldLabel->SetVisible (hasField);

    m_field->SetMaxLength (options.GetLeaveOptions (DriveTestKind::Verify).format == VerifyLeaveFormat::Dos33 ? DriveTestPageModel::kVolumeDigits : TrackVerifyTest::kVolumeNameMax);
    m_field->SetVisible   (hasField);

    if (!isFocus && m_field->GetText() != options.GetLeaveText (DriveTestKind::Verify))
    {
        m_field->SetText (options.GetLeaveText (DriveTestKind::Verify));
    }

    m_error->SetText    (error);
    m_error->SetVisible (!error.empty());

    m_start->SetEnabled (m_suite.CanStart());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::ApplyLive
//
//  The running step's results: the speed's latest reading, the verify's
//  sectors, or the stepper test's reads. After the suite ends, none is
//  displayed, since the saved run has them.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::ApplyLive()
{
    size_t                      current   = m_suite.GetCurrentStep();
    bool                        isRunning = IsRunning() && current < m_suite.GetPlan().size();
    DriveSuiteStepKind          kind      = isRunning ? m_suite.GetPlan()[current].kind : DriveSuiteStepKind::CheckAndFormat;
    const DriveTestPageModel  * model     = isRunning ? m_suite.GetStepModel ((kind == DriveSuiteStepKind::Leave && current > 0) ? current - 1 : current) : nullptr;
    bool                        isSpeed   = model != nullptr && kind == DriveSuiteStepKind::Speed;
    bool                        isVerify  = model != nullptr && (kind == DriveSuiteStepKind::Verify || kind == DriveSuiteStepKind::Leave);
    bool                        isStep    = model != nullptr && kind == DriveSuiteStepKind::Stepper;
    bool                        isChanged = m_rpm->IsVisible() != isSpeed || m_grid->IsVisible() != isVerify || m_stepperMap->IsVisible() != isStep;



    m_rpm->SetVisible         (isSpeed);
    m_grid->SetVisible        (isVerify);
    m_stepperMap->SetVisible  (isStep);

    if (isChanged)
    {
        Layout (m_content);
    }

    if (!isVerify)
    {
        m_grid->GetTips().Hide();
    }

    if (!isStep)
    {
        m_stepperMap->GetTips().Hide();
    }

    if (isSpeed)
    {
        m_rpm->SetText    (model->GetRpmText());
        m_rpm->SetColorFn (DriveSpeedGauge::GetSpeedColorFn (model->HasReading(), model->GetLatest()));
    }

    if (isVerify)
    {
        m_grid->SetSectors     (model->GetSectors());
        m_grid->SetActiveTrack (model->GetActiveTrack(), model->IsActiveTrackWriting(), model->GetWrittenTracks());
    }

    if (isStep)
    {
        m_stepperMap->SetRun (model->GetStepperRun());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::ApplyTiles
//
//  The speed step's latest reading, the track the running verify is on, and
//  the sectors that failed in the running verify, or the last one to run.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::ApplyTiles()
{
    const std::vector<DriveSuiteStep>  & plan     = m_suite.GetPlan();
    size_t                               current  = m_suite.GetCurrentStep();
    const DriveTestPageModel           * model    = nullptr;
    std::wstring                         speed    = s_kpszEmDash;
    std::wstring                         track    = s_kpszEmDash;
    std::wstring                         failed   = s_kpszEmDash;
    int                                  failures = 0;
    DxuiLabel::ColorFn                   colorFn;



    if (m_tileValues[0] == nullptr)
    {
        return;
    }

    for (size_t index = 0; index < plan.size(); index++)
    {
        model = m_suite.GetStepModel (index);

        if (model == nullptr || index > current)
        {
            continue;
        }

        if (plan[index].kind == DriveSuiteStepKind::Speed && !model->GetRpmText().empty())
        {
            speed   = model->GetRpmText();
            colorFn = DriveSpeedGauge::GetSpeedColorFn (model->HasReading(), model->GetLatest());
        }

        if (plan[index].kind == DriveSuiteStepKind::Verify || plan[index].kind == DriveSuiteStepKind::Leave)
        {
            failures = 0;

            for (const VerifySector & sector : model->GetSectors())
            {
                failures += (sector.failures > 0) ? 1 : 0;
            }

            failed = std::format (L"{}", failures);
            track  = (model->GetActiveTrack() >= 0) ? std::format (L"{}", model->GetActiveTrack()) : std::wstring (s_kpszEmDash);
        }
    }

    m_tileValues[0]->SetText    (speed);
    m_tileValues[0]->SetColorFn (colorFn);
    m_tileValues[1]->SetText    (track);
    m_tileValues[2]->SetText    (failed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::PlaceControls
//
//  Before the suite starts: the title, the description, the options, the
//  steps in a column with the result, the time, and the state at the right,
//  and the button. Once it starts: the title, the header, the tiles, and the
//  steps beside the live results.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::PlaceControls (int left, int right, int top)
{
    int  gap     = ToPx (kRowGapDip);
    int  rowH    = ToPx (kRowHeightDip);
    int  stateL  = right - ToPx (kStateWidthDip);
    int  timeL   = stateL - gap - ToPx (kTimeWidthDip);
    int  detailL = timeL - gap - ToPx (kDetailWidthDip);
    int  textH   = 0;



    if (m_title == nullptr)
    {
        return;
    }

    m_panel->PlaceChild (*m_title, RECT { left, top, right, top + ToPx (kHeadingHeightDip) });
    top += ToPx (kHeadingHeightDip) + gap;

    if (m_description != nullptr)
    {
        textH = GetTextHeightPx (*m_description, right - left);

        m_panel->PlaceChild (*m_description, RECT { left, top, right, top + textH });
        top += textH + ToPx (kSectionGapDip);

        if (m_warning != nullptr)
        {
            textH = GetTextHeightPx (*m_warning, right - left);

            m_panel->PlaceChild (*m_warning, RECT { left, top, right, top + textH });
            top += textH + ToPx (kSectionGapDip);
        }

        top = PlaceOptions (left, right, top);
    }

    if (m_stateText != nullptr)
    {
        top = PlaceHeader (left, right, top);
        top = PlaceTiles  (left, right, top);

        PlaceLive (left, right, top);
        return;
    }

    m_panel->PlaceChild (*m_stepsHeading, RECT { left, top, right, top + ToPx (kHeadingHeightDip) });
    top += ToPx (kHeadingHeightDip) + gap;

    for (const StepRow & row : m_rows)
    {
        m_panel->PlaceChild (*row.name,   RECT { left, top, detailL - gap, top + rowH });
        m_panel->PlaceChild (*row.detail, RECT { detailL, top, timeL - gap, top + rowH });
        m_panel->PlaceChild (*row.time,   RECT { timeL, top, stateL - gap, top + rowH });
        m_panel->PlaceChild (*row.state,  RECT { stateL, top, right, top + rowH });
        top += rowH;
    }

    top += ToPx (kSectionGapDip) - gap;

    if (m_start != nullptr)
    {
        m_panel->PlaceChild (*m_start, RECT { left, top, left + GetButtonWidthPx (GetKindText (m_suite.GetKind()).startLabel), top + rowH });
    }

}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::PlaceOptions
//
//  The passes, the check box, and the format with its field and message,
//  each under its label. Returns where the next row goes.
//
////////////////////////////////////////////////////////////////////////////////

int DriveSuitePage::PlaceOptions (int left, int right, int top)
{
    int  gap     = ToPx (kRowGapDip);
    int  rowH    = ToPx (kRowHeightDip);
    int  comboW  = ToPx (kComboWidthDip);
    int  fieldL  = left + comboW + gap;
    int  labelW  = ToPx (kFieldLabelDip);



    if (HasPasses())
    {
        m_panel->PlaceChild (*m_passesLabel, RECT { left, top, right, top + rowH });
        top += rowH;

        m_panel->PlaceChild (*m_passes, RECT { left, top, (std::min) (right, left + m_passes->GetMinWidthPx (m_host.GetScaler())), top + rowH });
        top += rowH + gap;
    }

    if (HasNeighborCheck())
    {
        m_panel->PlaceChild (*m_neighbor, RECT { left, top, (std::min) (right, left + ToPx (kCheckboxWidthDip)), top + rowH });
        top += rowH + gap;
    }

    m_panel->PlaceChild (*m_leaveLabel, RECT { left, top, right, top + rowH });
    top += rowH;

    m_panel->PlaceChild (*m_leave,      RECT { left, top, left + comboW, top + rowH });
    m_panel->PlaceChild (*m_fieldLabel, RECT { fieldL, top, fieldL + labelW, top + rowH });
    m_panel->PlaceChild (*m_field,      RECT { fieldL + labelW, top, fieldL + labelW + ToPx (kFieldWidthDip), top + rowH });
    top += rowH + gap;

    if (!m_error->GetText().empty())
    {
        m_panel->PlaceChild (*m_error, RECT { left, top, right, top + rowH });
        top += rowH + gap;
    }

    return top + ToPx (kSectionGapDip) - gap;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::PlaceHeader
//
//  The step and the button on one row, with the times between them, then the
//  segments and the summary. Returns where the next row goes.
//
////////////////////////////////////////////////////////////////////////////////

int DriveSuitePage::PlaceHeader (int left, int right, int top)
{
    int            gap     = ToPx (kRowGapDip);
    int            rowH    = ToPx (kRowHeightDip);
    DxuiButton   * button  = (m_stop != nullptr) ? m_stop : m_again;
    int            buttonW = (button != nullptr) ? GetButtonWidthPx (button == m_stop ? L"Stop" : L"Run again") : 0;
    int            buttonL = right - buttonW;
    int            clockL  = buttonL - gap - ToPx (kClockWidthDip);



    m_panel->PlaceChild (*m_stateText, RECT { left, top, (std::max) (left, clockL - gap), top + rowH });
    m_panel->PlaceChild (*m_clock,     RECT { clockL, top, buttonL - gap, top + rowH });

    if (button != nullptr)
    {
        m_panel->PlaceChild (*button, RECT { buttonL, top, right, top + rowH });
    }

    top += rowH + gap;

    m_panel->PlaceChild (*m_segments, RECT { left, top, right, top + ToPx (kProgressHeightDip) });
    top += ToPx (kProgressHeightDip) + gap;

    m_panel->PlaceChild (*m_summary, RECT { left, top, right, top + rowH });

    return top + rowH + gap;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::PlaceTiles
//
//  The tiles side by side, each a caption over its value. Returns where the
//  next row goes.
//
////////////////////////////////////////////////////////////////////////////////

int DriveSuitePage::PlaceTiles (int left, int right, int top)
{
    int  gap      = ToPx (kRowGapDip);
    int  captionH = ToPx (kTileCaptionDip);
    int  tileH    = ToPx (kTileHeightDip);
    int  tileW    = (right - left - gap * (kTileCount - 1)) / kTileCount;
    int  x        = left;



    for (size_t index = 0; index < kTileCount; index++)
    {
        m_panel->PlaceChild (*m_tileCaptions[index], RECT { x, top, x + tileW, top + captionH });
        m_panel->PlaceChild (*m_tileValues[index],   RECT { x, top + captionH, x + tileW, top + tileH });
        x += tileW + gap;
    }

    return top + tileH + ToPx (kSectionGapDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuitePage::PlaceLive
//
//  The steps in a column at the left, and beside them the live controls at
//  `top`, all in the same place, since only the running step's is shown.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuitePage::PlaceLive (int left, int right, int top)
{
    int  gap    = ToPx (kRowGapDip);
    int  rowH   = ToPx (kRowHeightDip);
    int  stepsR = (std::min) (right, left + ToPx (kStepsWidthDip));
    int  stateL = stepsR - ToPx (kStepStateDip);
    int  liveL  = (std::min) (right, stepsR + ToPx (kSectionGapDip));
    int  y      = top;



    m_panel->PlaceChild (*m_stepsHeading, RECT { left, y, stepsR, y + ToPx (kHeadingHeightDip) });
    y += ToPx (kHeadingHeightDip) + gap;

    for (const StepRow & row : m_rows)
    {
        m_panel->PlaceChild (*row.name,  RECT { left, y, stateL - gap, y + rowH });
        m_panel->PlaceChild (*row.state, RECT { stateL, y, stepsR, y + rowH });
        y += rowH;
    }

    m_panel->PlaceChild (*m_rpm,        RECT { liveL, top, right, top + ToPx (kRpmHeightDip) });
    m_panel->PlaceChild (*m_grid,       RECT { liveL, top, right, top + ToPx (kGridHeightDip) });
    m_panel->PlaceChild (*m_stepperMap, RECT { liveL, top, right, top + ToPx (kMapHeightDip) });
}
