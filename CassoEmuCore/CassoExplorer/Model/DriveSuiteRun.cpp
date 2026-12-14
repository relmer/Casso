#include "Pch.h"

#include "CassoExplorer/Model/DriveSuiteRun.h"
#include "CassoExplorer/Model/DriveRunBuilder.h"
#include "CassoExplorer/Model/DriveSuiteSteps.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::DriveSuiteRun
//
////////////////////////////////////////////////////////////////////////////////

DriveSuiteRun::DriveSuiteRun()
{
    m_options.SelectPassIndex (1);
    m_options.SetNeighborCheck (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::SetDrive
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuiteRun::SetDrive (int drive, Byte slot, DriveController controller)
{
    m_drive      = drive;
    m_slot       = slot;
    m_controller = controller;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::SetRange
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuiteRun::SetRange (int firstTrack, int lastTrack)
{
    m_firstTrack = firstTrack;
    m_lastTrack  = lastTrack;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::CanStart
//
////////////////////////////////////////////////////////////////////////////////

bool DriveSuiteRun::CanStart() const
{
    return m_state != State::Running && m_options.IsLeaveValid (DriveTestKind::Verify);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::CanStop
//
////////////////////////////////////////////////////////////////////////////////

bool DriveSuiteRun::CanStop() const
{
    return m_state == State::Running && m_shared != nullptr && !m_shared->isCanceled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::Start
//
//  The plan, a feed and a model for each step, and the shared part the link's
//  thread works from. A model is configured to the options the suite
//  runs with, so its text and its saved report are the single test's.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuiteRun::Start()
{
    DriveSuiteSettings  settings;
    size_t              lastVerify = 0;



    if (!CanStart())
    {
        return;
    }

    settings.passes          = m_options.GetPasses();
    settings.isNeighborCheck = m_options.IsNeighborCheck();
    settings.leave           = m_options.GetLeave (DriveTestKind::Verify);
    settings.firstTrack      = m_firstTrack;
    settings.lastTrack       = m_lastTrack;

    m_settings = settings;
    m_plan     = DriveSuite::BuildPlan (settings);
    m_shared   = std::make_shared<Shared> (settings);

    m_models.assign (m_plan.size(), DriveTestPageModel());
    m_isStarted.assign (m_plan.size(), false);
    m_pending.assign (m_plan.size(), Pending());

    for (size_t index = 0; index < m_plan.size(); index++)
    {
        m_shared->feeds.push_back (std::make_shared<DriveSpeedFeed>());

        lastVerify = (m_plan[index].kind == DriveSuiteStepKind::Verify) ? index : lastVerify;
    }

    for (size_t index = 0; index < m_plan.size(); index++)
    {
        DriveTestPageModel  & model = m_models[index];



        model.SetDriveMap ((Byte) (1 << (m_drive - 1)));
        model.SelectIndex (0);
        model.SetSlot (m_slot);
        model.SetController (m_controller);

        if (m_plan[index].kind == DriveSuiteStepKind::Verify)
        {
            model.SelectPassIndex (m_options.GetPassIndex());
            model.SelectPattern (m_plan[index].pattern);
            model.SetNeighborCheck (settings.isNeighborCheck);
        }

        if (index == lastVerify && settings.leave.leaveFormat != VerifyLeaveFormat::None)
        {
            model.SelectLeaveFormat (DriveTestKind::Verify, (int) settings.leave.leaveFormat);
            model.SetLeaveText (DriveTestKind::Verify, m_options.GetLeaveText (DriveTestKind::Verify));
        }
    }

    m_end   = DriveSuiteEnd::Running;
    m_hr    = S_OK;
    m_state = State::Running;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetWork
//
//  The sequence for the link's thread. The suite reports each change, so
//  the window refreshes; the Stop is the shared flag, and the session's
//  Cancel is sent to the Apple.
//
////////////////////////////////////////////////////////////////////////////////

DriveSuiteRun::WorkFn DriveSuiteRun::GetWork() const
{
    std::shared_ptr<Shared>  shared   = m_shared;
    DriveSuiteSettings       settings = m_settings;
    int                      drive    = m_drive;



    return [shared, settings, drive] (CassoLinkHost & host, const DriveTestRuns::ReportFn & report, const DriveTestRuns::CanceledFn & isCanceled)
    {
        HRESULT                     hr       = S_OK;
        DriveTestRuns::CanceledFn   canceled = [shared, isCanceled] () { return shared->isCanceled.load() || (isCanceled && isCanceled()); };
        DriveSuiteSteps             steps (host, drive, settings, shared->prompt, shared->feeds, report, canceled);



        shared->suite.SetOnChanged ([&report] () { report (0); });

        hr = shared->suite.Run (steps, canceled);

        shared->suite.SetOnChanged (nullptr);
        report (0);

        return hr;
    };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::RunSteps
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveSuiteRun::RunSteps (IDriveSuiteSteps & steps, const DriveTestRuns::CanceledFn & isCanceled)
{
    return (m_shared != nullptr) ? m_shared->suite.Run (steps, isCanceled) : E_UNEXPECTED;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetFeed
//
////////////////////////////////////////////////////////////////////////////////

DriveSpeedFeed * DriveSuiteRun::GetFeed (size_t index) const
{
    bool  isKnown = m_shared != nullptr && index < m_shared->feeds.size();



    return isKnown ? m_shared->feeds[index].get() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::RequestStop
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuiteRun::RequestStop()
{
    if (m_shared != nullptr)
    {
        m_shared->isCanceled = true;
    }

    for (size_t index = 0; index < m_models.size(); index++)
    {
        if (m_models[index].CanStop())
        {
            m_models[index].RequestStop();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::Reset
//
//  Back to the options. The abandoned run's prompt ends unconfirmed.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuiteRun::Reset()
{
    if (m_shared != nullptr)
    {
        m_shared->prompt.Abandon();
    }

    m_shared.reset();
    m_plan.clear();
    m_models.clear();
    m_isStarted.clear();
    m_pending.clear();

    m_end   = DriveSuiteEnd::Running;
    m_state = State::Setup;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetModelIndex
//
//  The leave step's tracks are the last pattern's.
//
////////////////////////////////////////////////////////////////////////////////

size_t DriveSuiteRun::GetModelIndex (size_t step) const
{
    return (m_plan[step].kind == DriveSuiteStepKind::Leave && step > 0) ? step - 1 : step;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::StartModel
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuiteRun::StartModel (size_t model)
{
    if (m_isStarted[model])
    {
        return;
    }

    m_isStarted[model] = true;

    switch (m_plan[model].kind)
    {
        case DriveSuiteStepKind::Speed:   m_models[model].Start();        break;
        case DriveSuiteStepKind::Stepper: m_models[model].StartStepper(); break;
        case DriveSuiteStepKind::Verify:  m_models[model].StartVerify();  break;
        default:                                                          break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::Refresh
//
//  The suite's state is read before the feeds, since the suite ends after
//  every step's feed has, so a suite that has ended has no data left.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveSuiteRun::Refresh()
{
    DriveSuite::Snapshot  snapshot;
    bool                  isEnded = false;



    if (m_state != State::Running)
    {
        return false;
    }

    snapshot = m_shared->suite.GetSnapshot();

    for (size_t step = 0; step < m_plan.size(); step++)
    {
        DrainStep (step);
    }

    if (snapshot.end != DriveSuiteEnd::Running)
    {
        FinishPending();

        m_end   = snapshot.end;
        m_hr    = snapshot.hr;
        m_state = State::Ended;
        isEnded = true;
    }

    return isEnded;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::DrainStep
//
//  A step's feed goes into its model, as the single test's page does. A
//  model starts with its first data, or its end. The last pattern's end
//  waits for the pass that leaves the disk formatted when the plan has
//  one.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuiteRun::DrainStep (size_t step)
{
    DriveSpeedFeed                  & feed      = *m_shared->feeds[step];
    size_t                            index     = GetModelIndex (step);
    DriveTestPageModel              & model     = m_models[index];
    bool                              isModeled = m_plan[step].kind != DriveSuiteStepKind::CheckAndFormat;
    bool                              hasLeave  = m_plan.back().kind == DriveSuiteStepKind::Leave;
    bool                              isLast    = hasLeave && step + 2 == m_plan.size();
    std::vector<VerifyTrack>          tracks    = feed.TakeTracks();
    std::vector<SpeedReading>         readings  = feed.TakeReadings();
    std::vector<std::vector<Byte>>    steps     = feed.TakeSteps();
    HRESULT                           hr        = S_OK;
    CassoLinkStatus                   status;
    bool                              isEnded   = feed.TryTakeEnd (hr, status);
    bool                              hasData   = !tracks.empty() || !readings.empty() || !steps.empty() || isEnded;



    if (!isModeled || !hasData)
    {
        return;
    }

    StartModel (index);

    for (const VerifyTrack & track : tracks)
    {
        if (track.isPhase)
        {
            model.SetTrackPhase (track.track, track.phase);
        }
        else
        {
            model.AddTrackResults (track.pass, track.track, track.results);
        }
    }

    model.AddStepReplies (steps);

    for (const SpeedReading & reading : readings)
    {
        model.AddReading (reading.timeMs, reading.rpm);
    }

    if (!isEnded)
    {
        return;
    }

    if (isLast)
    {
        m_pending[index].isEnded = true;
        m_pending[index].hr      = hr;
        m_pending[index].status  = status;
        m_pending[index].area    = feed.TakeResults();
        return;
    }

    if (m_plan[step].kind == DriveSuiteStepKind::Leave)
    {
        m_pending[index].hr     = hr;
        m_pending[index].status = status;
    }
    else
    {
        m_pending[index].isEnded = true;
        m_pending[index].hr      = hr;
        m_pending[index].status  = status;
        m_pending[index].area    = feed.TakeResults();
    }

    FinishModel (index);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::FinishModel
//
//  A model that is active ends with its pending end and results area.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuiteRun::FinishModel (size_t model)
{
    if (!m_models[model].IsActive() || !m_pending[model].isEnded)
    {
        return;
    }

    m_models[model].Finish (m_pending[model].hr, m_pending[model].status);
    m_models[model].SetResultsArea (m_pending[model].area);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::FinishPending
//
//  The last pattern's model, when the pass that leaves the disk formatted
//  didn't end.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuiteRun::FinishPending()
{
    for (size_t index = 0; index < m_models.size(); index++)
    {
        FinishModel (index);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetStepModel
//
////////////////////////////////////////////////////////////////////////////////

const DriveTestPageModel * DriveSuiteRun::GetStepModel (size_t index) const
{
    return (index < m_models.size()) ? &m_models[index] : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetSteps
//
//  The steps of the plan the options would run before the suite starts.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DriveSuiteRun::StepView> DriveSuiteRun::GetSteps() const
{
    std::vector<StepView>        views;
    DriveSuite::Snapshot         snapshot;
    DriveSuiteSettings           settings = m_settings;
    std::vector<DriveSuiteStep>  plan     = m_plan;



    if (m_shared != nullptr)
    {
        snapshot = m_shared->suite.GetSnapshot();
    }
    else
    {
        settings.leave = m_options.GetLeave (DriveTestKind::Verify);
        plan           = DriveSuite::BuildPlan (settings);
    }

    for (size_t index = 0; index < plan.size(); index++)
    {
        StepView  view;



        view.name      = GetStepName (plan[index], settings);
        view.state     = (index < snapshot.states.size()) ? snapshot.states[index] : DriveSuiteStepState::Waiting;
        view.stateText = GetStepStateText (view.state);

        views.push_back (view);
    }

    return views;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetCurrentStep
//
////////////////////////////////////////////////////////////////////////////////

size_t DriveSuiteRun::GetCurrentStep() const
{
    return (m_shared != nullptr) ? m_shared->suite.GetSnapshot().current : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetProgress
//
//  The steps that ended, as a fraction of the plan.
//
////////////////////////////////////////////////////////////////////////////////

float DriveSuiteRun::GetProgress() const
{
    DriveSuite::Snapshot  snapshot;
    size_t                done = 0;



    if (m_shared == nullptr || m_plan.empty())
    {
        return 0.0f;
    }

    snapshot = m_shared->suite.GetSnapshot();

    for (DriveSuiteStepState state : snapshot.states)
    {
        done += (state != DriveSuiteStepState::Waiting && state != DriveSuiteStepState::Running) ? 1 : 0;
    }

    return (float) done / (float) m_plan.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetStateText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveSuiteRun::GetStateText() const
{
    std::wstring  text;
    size_t        current = GetCurrentStep();



    if (m_state == State::Running && current < m_plan.size())
    {
        text = std::format (L"Step {} of {}: {}", current + 1, m_plan.size(), GetStepName (m_plan[current], m_settings));
    }
    else if (m_state == State::Ended)
    {
        text = GetEndText (m_end);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetSummaryText
//
//  Once the suite has ended, the steps that passed, passed with a warning,
//  failed, and were skipped.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveSuiteRun::GetSummaryText() const
{
    std::array<int, 6>    counts {};
    DriveSuite::Snapshot  snapshot;



    if (m_state != State::Ended || m_shared == nullptr)
    {
        return L"";
    }

    snapshot = m_shared->suite.GetSnapshot();

    for (DriveSuiteStepState state : snapshot.states)
    {
        counts[(size_t) state]++;
    }

    return std::format (L"{} passed, {} with a warning, {} failed, {} skipped.",
                        counts[(size_t) DriveSuiteStepState::Passed],  counts[(size_t) DriveSuiteStepState::Warning],
                        counts[(size_t) DriveSuiteStepState::Failed],  counts[(size_t) DriveSuiteStepState::Skipped]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetPrompt
//
////////////////////////////////////////////////////////////////////////////////

DriveTestPrompt * DriveSuiteRun::GetPrompt() const
{
    return (m_shared != nullptr) ? &m_shared->prompt : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetSettings
//
////////////////////////////////////////////////////////////////////////////////

DriveSuiteSettings DriveSuiteRun::GetSettings() const
{
    return m_settings;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetStepName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveSuiteRun::GetStepName (const DriveSuiteStep & step, const DriveSuiteSettings & settings)
{
    std::wstring  name;



    switch (step.kind)
    {
        case DriveSuiteStepKind::CheckAndFormat: name = L"Disk check and format of track 0";                                                  break;
        case DriveSuiteStepKind::Speed:          name = std::format (L"Speed, {} seconds", DriveSuite::kSpeedSeconds);                         break;
        case DriveSuiteStepKind::Stepper:        name = L"Stepper test";                                                                        break;
        case DriveSuiteStepKind::Verify:         name = L"Format and verify, " + DriveTestPageModel::GetPatternLabels()[step.pattern];          break;
        case DriveSuiteStepKind::Leave:          name = L"Leave the disk formatted as " + DriveTestPageModel::GetLeaveFormatName (settings.leave.leaveFormat); break;
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetStepStateText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveSuiteRun::GetStepStateText (DriveSuiteStepState state)
{
    std::wstring  text;



    switch (state)
    {
        case DriveSuiteStepState::Waiting: text = L"Waiting"; break;
        case DriveSuiteStepState::Running: text = L"Running"; break;
        case DriveSuiteStepState::Passed:  text = L"Passed";  break;
        case DriveSuiteStepState::Warning: text = L"Warning"; break;
        case DriveSuiteStepState::Failed:  text = L"Failed";  break;
        case DriveSuiteStepState::Skipped: text = L"Skipped"; break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetEndText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveSuiteRun::GetEndText (DriveSuiteEnd end)
{
    std::wstring  text;



    switch (end)
    {
        case DriveSuiteEnd::Running:     text = L"Running.";                                                                                                                                  break;
        case DriveSuiteEnd::Complete:    text = L"The suite finished.";                                                                                                                       break;
        case DriveSuiteEnd::Canceled:    text = L"Stopped.";                                                                                                                                  break;
        case DriveSuiteEnd::SpeedRed:    text = L"Stopped after the speed measurement: the drive's speed is outside the range the tests allow. Adjust the drive's speed, then run the suite again."; break;
        case DriveSuiteEnd::DiskStopped: text = L"Stopped at the disk check, so the disk wasn't tested. Use a scratch disk that isn't write-protected.";                                       break;
        case DriveSuiteEnd::DriveError:  text = L"Stopped: no disk or no drive was found.";                                                                                                   break;
        case DriveSuiteEnd::LinkFailed:  text = L"Stopped because the link to the Apple failed.";                                                                                             break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetResultSummary
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveSuiteRun::GetResultSummary (DriveSuiteEnd end)
{
    return TextEncoding::WideToUtf8 (GetEndText (end));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetRunStatus
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticStatus DriveSuiteRun::GetRunStatus() const
{
    DiagnosticStatus  status = DiagnosticStatus::Failed;



    switch (m_end)
    {
        case DriveSuiteEnd::Complete:   status = DiagnosticStatus::Complete; break;
        case DriveSuiteEnd::Canceled:   status = DiagnosticStatus::Canceled; break;
        case DriveSuiteEnd::DriveError: status = DiagnosticStatus::NoDisk;   break;
        default:                                                              break;
    }

    return status;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::BuildCheckReport
//
//  The disk check's section: what the first step did.
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticReport DriveSuiteRun::BuildCheckReport (const std::string & timestamp) const
{
    DiagnosticReport      report;
    DriveSuite::Snapshot  snapshot = m_shared->suite.GetSnapshot();
    DriveSuiteStepState   state    = snapshot.states.empty() ? DriveSuiteStepState::Waiting : snapshot.states[0];
    bool                  isPassed = state == DriveSuiteStepState::Passed || state == DriveSuiteStepState::Warning;



    report.testId           = DriveSuite::kCheckTestId;
    report.timestamp        = timestamp;
    report.drive.slot       = m_slot;
    report.drive.drive      = (Byte) m_drive;
    report.drive.controller = m_controller;
    report.status           = isPassed ? DiagnosticStatus::Complete : GetRunStatus();
    report.summary          = isPassed ? "The disk was checked and track 0 was formatted." : GetResultSummary (m_end);

    return report;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::BuildResultReport
//
//  The suite's section: how it ended, and the steps' totals.
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticReport DriveSuiteRun::BuildResultReport (const std::string & timestamp, DiagnosticStatus status) const
{
    DiagnosticReport  report;



    report.testId           = DriveSuite::kResultTestId;
    report.timestamp        = timestamp;
    report.drive.slot       = m_slot;
    report.drive.drive      = (Byte) m_drive;
    report.drive.controller = m_controller;
    report.status           = status;
    report.summary          = GetResultSummary (m_end) + " " + TextEncoding::WideToUtf8 (GetSummaryText());

    return report;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::BuildRun
//
//  One run of the kind full suite. Its reports are the disk check, each
//  test that ran as the single test saves it, and the suite's result. A
//  step that never ran has no report.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveSuiteRun::BuildRun (const std::string & timestamp, DiagnosticRun & outRun) const
{
    HRESULT        hr       = S_OK;
    DiagnosticRun  built;
    DiagnosticRun  one;
    bool           hasEnded = m_state == State::Ended && m_shared != nullptr;



    outRun = DiagnosticRun {};

    CBREx (hasEnded, HRESULT_FROM_WIN32 (ERROR_BUSY));

    built.kind      = DiagnosticRunKind::Suite;
    built.timestamp = timestamp;
    built.status    = GetRunStatus();

    built.reports.push_back (BuildCheckReport (timestamp));

    for (size_t index = 0; index < m_plan.size(); index++)
    {
        DriveTestKind  kind = (m_plan[index].kind == DriveSuiteStepKind::Speed)   ? DriveTestKind::Speed
                            : (m_plan[index].kind == DriveSuiteStepKind::Stepper) ? DriveTestKind::Stepper
                                                                                  : DriveTestKind::Verify;



        if (m_plan[index].kind == DriveSuiteStepKind::CheckAndFormat || m_plan[index].kind == DriveSuiteStepKind::Leave || !m_isStarted[index])
        {
            continue;
        }

        hr = DriveRunBuilder::Build (m_models[index], kind, timestamp, one);
        CHR (hr);

        built.reports.push_back (std::move (one.reports.front()));
    }

    built.reports.push_back (BuildResultReport (timestamp, built.status));

    outRun = std::move (built);

Error:
    return hr;
}





