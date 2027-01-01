#include "Pch.h"

#include "CassoExplorer/Model/DriveSuiteRun.h"
#include "CassoExplorer/Model/DriveRunBuilder.h"
#include "CassoExplorer/Model/DriveSuiteSteps.h"
#include "CassoLink/Diagnostics/StepperTest.h"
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

    m_settings.hasAlignment = true;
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
//  DriveSuiteRun::GetPassIndex
//
////////////////////////////////////////////////////////////////////////////////

int DriveSuiteRun::GetPassIndex() const
{
    int  index = m_options.GetPassIndex();



    switch (m_settings.kind)
    {
        case DriveSuiteKind::Full:                               break;
        case DriveSuiteKind::Surface:   index = kSurfacePassIndex;   break;
        case DriveSuiteKind::Quick:     index = kQuickPassIndex;     break;
        case DriveSuiteKind::ReadWrite: index = kReadWritePassIndex; break;
    }

    return index;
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

    settings.kind            = m_settings.kind;
    settings.reads           = (settings.kind == DriveSuiteKind::Surface) ? SurfaceTest::kReads : 1;
    settings.passes          = DriveTestPageModel::kPassChoices[(size_t) GetPassIndex()];
    settings.isNeighborCheck = settings.kind == DriveSuiteKind::ReadWrite || (settings.kind != DriveSuiteKind::Quick && m_options.IsNeighborCheck());
    settings.hasAlignment    = m_settings.hasAlignment;
    settings.leave           = m_options.GetLeave (DriveTestKind::Verify);
    settings.firstTrack      = m_firstTrack;
    settings.lastTrack       = m_lastTrack;

    m_settings = settings;
    m_plan     = DriveSuite::BuildPlan (settings);
    m_shared   = std::make_shared<Shared> (settings);

    m_shared->suite.SetNow     (m_now);
    m_shared->prompt.SetOnWait ([&suite = m_shared->suite] (bool isWaiting) { suite.SetPaused (isWaiting); });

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
            model.SelectPassIndex (GetPassIndex());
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



        shared->suite.SetOnChanged ([&report, &shared, &steps] ()
        {
            shared->disk.SetDiskId (steps.GetDiskId());
            report (0);
        });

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
//  DriveSuiteRun::HasLeaveAfter
//
//  Whether the step after `step` is the pass that writes an empty volume.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveSuiteRun::HasLeaveAfter (size_t step) const
{
    return step + 1 < m_plan.size() && m_plan[step + 1].kind == DriveSuiteStepKind::Leave;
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
        case DriveSuiteStepKind::Speed:     m_models[model].Start();          break;
        case DriveSuiteStepKind::Stepper:   m_models[model].StartStepper();   break;
        case DriveSuiteStepKind::Verify:    m_models[model].StartVerify();    break;
        case DriveSuiteStepKind::Alignment: m_models[model].StartAlignment(); break;
        default:                                                              break;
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
    bool                              isLast    = HasLeaveAfter (step);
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
        else if (track.isReread)
        {
            model.AddTrackReread (track.pass, track.track, track.results);
        }
        else
        {
            model.AddTrackResults (track.pass, track.track, track.results);
        }

        if (track.hasOtherTrack)
        {
            model.AddOtherTrack (track.track);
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
//  The steps of the plan the options would run before the suite starts. Once
//  a step starts, it has the time so far or its total, and its result.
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

        if (index < snapshot.spans.size() && snapshot.spans[index].startMs >= 0)
        {
            view.timeText   = FormatElapsed (snapshot.spans[index].GetElapsedMs (snapshot.nowMs));
            view.detailText = GetDetailText (index);
        }

        views.push_back (view);
    }

    return views;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetDetailText
//
//  A step's result in a few words: the mean speed, the stepper test's
//  findings once it ends, the sectors of a pattern that failed on any pass, or
//  the alignment test's difference between the two directions. A step with no
//  data yet, the disk check, and the leave step have none.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveSuiteRun::GetDetailText (size_t step) const
{
    const DriveTestPageModel  & model   = m_models[step];
    DriveSpeedRun::Summary      speed;
    VerifyTotals                totals;
    std::vector<StepFinding>    findings;
    std::wstring                text;
    double                      apart   = 0.0;



    switch (m_plan[step].kind)
    {
        case DriveSuiteStepKind::Speed:
            if (model.GetRun().TryGetSummary (speed))
            {
                text = DriveTestPageModel::FormatRpm (speed.mean);
            }

            break;

        case DriveSuiteStepKind::Stepper:
            if (!model.IsActive() && StepperTest::HasTested (model.GetStepperRun()))
            {
                StepperTest::FindFindings (model.GetStepperRun(), findings);

                text = std::format (L"{} {}", findings.size(), findings.size() == 1 ? L"problem" : L"problems");
            }

            break;

        case DriveSuiteStepKind::Verify:
            TrackVerifyTest::ComputeTotals (model.GetSectors(), totals);

            if (totals.sectorsTested > 0)
            {
                text = std::format (L"{} {} failed", totals.sectorsFailed, totals.sectorsFailed == 1 ? L"sector" : L"sectors");
            }

            break;

        case DriveSuiteStepKind::Alignment:
            if (!model.IsActive() && AlignmentTest::IsUsable (model.GetAlignmentRun()) && AlignmentTest::TryGetRepeatability (model.GetAlignmentRun(), apart))
            {
                text = std::format (L"head stops {:.2f} quarter tracks apart", apart);
            }

            break;

        default:
            break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::FormatElapsed
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveSuiteRun::FormatElapsed (int64_t elapsedMs)
{
    int64_t  seconds = (std::max) (elapsedMs, (int64_t) 0) / 1000;
    int64_t  minutes = seconds / 60;
    int64_t  hours   = minutes / 60;



    return (hours > 0) ? std::format (L"{}:{:02}:{:02}", hours, minutes % 60, seconds % 60)
                       : std::format (L"{}:{:02}", minutes, seconds % 60);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetTimesText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveSuiteRun::GetTimesText() const
{
    std::wstring  text;



    for (const StepView & step : GetSteps())
    {
        if (step.timeText.empty())
        {
            continue;
        }

        text += text.empty() ? L"" : L"\n";
        text += std::format (L"{}: {}, {}", step.name, step.stateText, step.timeText);
        text += step.detailText.empty() ? L"" : L", " + step.detailText;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::TryParseStepLine
//
//  "Stepper test: Passed, 5:12, 0 problems": the name, the state, the time,
//  and for a step that has one, the detail.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveSuiteRun::TryParseStepLine (const std::wstring & line, StepView & outStep)
{
    constexpr std::wstring_view  kNameEnd  = L": ";
    constexpr std::wstring_view  kFieldEnd = L", ";
    std::wstring                 rest;
    size_t                       at        = std::wstring::npos;
    bool                         isFound   = false;



    for (DriveSuiteStepState state : { DriveSuiteStepState::Running, DriveSuiteStepState::Passed, DriveSuiteStepState::Warning, DriveSuiteStepState::Failed, DriveSuiteStepState::Skipped })
    {
        std::wstring  mark = std::wstring (kNameEnd) + GetStepStateText (state) + std::wstring (kFieldEnd);



        at = line.find (mark);

        if (at == std::wstring::npos)
        {
            continue;
        }

        isFound           = true;
        outStep           = StepView();
        outStep.name      = line.substr (0, at);
        outStep.state     = state;
        outStep.stateText = GetStepStateText (state);
        rest              = line.substr (at + mark.size());
        break;
    }

    if (isFound)
    {
        at                 = rest.find (kFieldEnd);
        outStep.timeText   = rest.substr (0, at);
        outStep.detailText = (at == std::wstring::npos) ? std::wstring() : rest.substr (at + kFieldEnd.size());
    }

    return isFound;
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
//  DriveSuiteRun::GetClockText
//
//  The time so far, and while the suite runs, an estimate of the time left.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveSuiteRun::GetClockText() const
{
    DriveSuite::Snapshot  snapshot;
    int64_t               elapsedMs = 0;



    if (m_state == State::Setup || m_shared == nullptr)
    {
        return L"";
    }

    snapshot  = m_shared->suite.GetSnapshot();
    elapsedMs = snapshot.total.GetElapsedMs (snapshot.nowMs);

    if (m_state != State::Running)
    {
        return std::format (L"Took {}", FormatElapsed (elapsedMs));
    }

    return std::format (L"Elapsed {}, about {} left", FormatElapsed (elapsedMs), FormatElapsed (DriveSuite::EstimateMsLeft (m_plan, m_shared->suite.GetSettings(), snapshot)));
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
        text = GetEndText (m_end, m_settings.kind);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetSummaryText
//
//  The steps that passed, passed with a warning, and failed. Once the suite has
//  ended, the steps that were skipped, too.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveSuiteRun::GetSummaryText() const
{
    std::array<int, 6>    counts {};
    DriveSuite::Snapshot  snapshot;
    std::wstring          text;



    if (m_state == State::Setup || m_shared == nullptr)
    {
        return text;
    }

    snapshot = m_shared->suite.GetSnapshot();

    for (DriveSuiteStepState state : snapshot.states)
    {
        counts[(size_t) state]++;
    }

    text = std::format (L"{} passed, {} with a warning, {} failed",
                        counts[(size_t) DriveSuiteStepState::Passed], counts[(size_t) DriveSuiteStepState::Warning],
                        counts[(size_t) DriveSuiteStepState::Failed]);

    if (m_state == State::Ended)
    {
        text += std::format (L", {} skipped", counts[(size_t) DriveSuiteStepState::Skipped]);
    }

    return text;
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
        case DriveSuiteStepKind::Stepper:        name = (settings.kind == DriveSuiteKind::Quick) ? L"Stepper test, whole tracks" : L"Stepper test";      break;
        case DriveSuiteStepKind::Verify:         name = L"Read/write test, " + DriveTestPageModel::GetPatternLabels()[step.pattern];          break;
        case DriveSuiteStepKind::Leave:          name = L"Leave the disk formatted as " + DriveTestPageModel::GetLeaveFormatName (settings.leave.leaveFormat); break;
        case DriveSuiteStepKind::Alignment:      name = L"Alignment test, commercial disk";                                                    break;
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

std::wstring DriveSuiteRun::GetEndText (DriveSuiteEnd end, DriveSuiteKind kind)
{
    std::wstring  text;
    std::wstring  finished = (kind == DriveSuiteKind::Surface)   ? L"The surface test finished."
                           : (kind == DriveSuiteKind::ReadWrite) ? L"The read/write test finished."
                                                                 : L"The suite finished.";



    switch (end)
    {
        case DriveSuiteEnd::Running:     text = L"Running.";                                                                                                                                  break;
        case DriveSuiteEnd::Complete:    text = finished;                                                                                                                                       break;
        case DriveSuiteEnd::Canceled:    text = L"Stopped.";                                                                                                                                  break;
        case DriveSuiteEnd::SpeedRed:    text = L"Stopped after the speed measurement: the drive's speed is outside the range the tests allow. Adjust the drive's speed, then run the test again."; break;
        case DriveSuiteEnd::DiskStopped: text = L"Stopped at the disk check, so the disk wasn't tested. Use a scratch disk that isn't write-protected.";                                       break;
        case DriveSuiteEnd::DriveError:  text = L"Stopped because no disk or drive was found.";                                                                                              break;
        case DriveSuiteEnd::LinkFailed:  text = L"Stopped because the connection was lost.";                                                                                             break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetResultSummary
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveSuiteRun::GetResultSummary (DriveSuiteEnd end, DriveSuiteKind kind)
{
    return TextEncoding::WideToUtf8 (GetEndText (end, kind));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetRunKind
//
//  A surface test and a read/write test are each saved as one test.
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticRunKind DriveSuiteRun::GetRunKind (DriveSuiteKind kind)
{
    DiagnosticRunKind  runKind = DiagnosticRunKind::Suite;



    switch (kind)
    {
        case DriveSuiteKind::Full:                                          break;
        case DriveSuiteKind::Surface:
        case DriveSuiteKind::ReadWrite: runKind = DiagnosticRunKind::Test;  break;
        case DriveSuiteKind::Quick:   runKind = DiagnosticRunKind::Quick;   break;
    }

    return runKind;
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
    report.summary          = isPassed ? "The disk was checked and track 0 was formatted." : GetResultSummary (m_end, m_settings.kind);

    return report;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::GetSurfaceData
//
//  The first speed step is before the patterns, and the last one after them.
//
////////////////////////////////////////////////////////////////////////////////

SurfaceData DriveSuiteRun::GetSurfaceData() const
{
    SurfaceInput            input;
    DriveSpeedRun::Summary  speed;



    input.passes          = m_settings.passes;
    input.lastGoodRpm     = m_lastGoodRpm;
    input.isFinished      = m_end == DriveSuiteEnd::Complete;
    input.isSpeedOutside  = m_end == DriveSuiteEnd::SpeedRed;
    input.isDriveVerified = m_isVerified;

    for (size_t index = 0; index < m_plan.size(); index++)
    {
        const DriveTestPageModel  & model = m_models[index];



        if (!m_isStarted[index])
        {
            continue;
        }

        if (m_plan[index].kind == DriveSuiteStepKind::Speed && model.GetRun().TryGetSummary (speed))
        {
            input.startRpm = (input.startRpm == 0.0) ? speed.mean : input.startRpm;
            input.endRpm   = speed.mean;
        }

        if (m_plan[index].kind == DriveSuiteStepKind::Verify)
        {
            input.patterns.push_back (model.GetPassResults());
            input.otherTracks |= model.GetOtherTracks();
        }
    }

    return SurfaceTest::Evaluate (input);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::BuildSurfaceReport
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticReport DriveSuiteRun::BuildSurfaceReport (const std::string & timestamp) const
{
    DiagnosticReport  report;
    SurfaceData       data = GetSurfaceData();



    report.testId           = SurfaceTest::kTestId;
    report.timestamp        = timestamp;
    report.drive.slot       = m_slot;
    report.drive.drive      = (Byte) m_drive;
    report.drive.controller = m_controller;
    report.status           = GetRunStatus();
    report.summary          = TextEncoding::WideToUtf8 (SurfaceTest::GetHeading (data) + L".");

    SurfaceTest::Encode (data, report.results);

    return report;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::BuildResultReport
//
//  The suite's section: how it ended, the steps' totals, and a line for each
//  step that ran.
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
    report.summary          = GetResultSummary (m_end, m_settings.kind) + " " + TextEncoding::WideToUtf8 (GetSummaryText() + L". " + GetClockText() + L".\n" + GetTimesText());

    return report;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRun::BuildRun
//
//  One run of the kind full suite, or a test for a surface test or a read/write
//  test. Its reports are the disk check, each test that ran as the single test
//  saves it, and the suite's result. A step that never ran has no report. The
//  title of a run of one test is from its first report, so a surface test's
//  first report is its result, and a read/write test's disk check comes after
//  its patterns.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveSuiteRun::BuildRun (const std::string & timestamp, DiagnosticRun & outRun) const
{
    HRESULT        hr        = S_OK;
    DiagnosticRun  built;
    DiagnosticRun  one;
    bool           hasEnded  = m_state == State::Ended && m_shared != nullptr;
    bool           isSurface = m_settings.kind == DriveSuiteKind::Surface;
    bool           isVerify  = m_settings.kind == DriveSuiteKind::ReadWrite;



    outRun = DiagnosticRun {};

    CBREx (hasEnded, HRESULT_FROM_WIN32 (ERROR_BUSY));

    built.kind      = GetRunKind (m_settings.kind);
    built.timestamp = timestamp;
    built.status    = GetRunStatus();
    built.diskId    = m_shared->disk.GetDiskId();

    if (isSurface)
    {
        built.reports.push_back (BuildSurfaceReport (timestamp));
    }

    if (!isVerify)
    {
        built.reports.push_back (BuildCheckReport (timestamp));
    }

    for (size_t index = 0; index < m_plan.size(); index++)
    {
        DriveTestKind  kind = (m_plan[index].kind == DriveSuiteStepKind::Speed)     ? DriveTestKind::Speed
                            : (m_plan[index].kind == DriveSuiteStepKind::Stepper)   ? DriveTestKind::Stepper
                            : (m_plan[index].kind == DriveSuiteStepKind::Alignment) ? DriveTestKind::Alignment
                                                                                    : DriveTestKind::Verify;



        if (m_plan[index].kind == DriveSuiteStepKind::CheckAndFormat || m_plan[index].kind == DriveSuiteStepKind::Leave || !m_isStarted[index])
        {
            continue;
        }

        hr = DriveRunBuilder::Build (m_models[index], kind, timestamp, one);
        CHR (hr);

        built.reports.push_back (std::move (one.reports.front()));
    }

    if (isVerify)
    {
        built.reports.push_back (BuildCheckReport (timestamp));
    }

    built.reports.push_back (BuildResultReport (timestamp, built.status));

    outRun = std::move (built);

Error:
    return hr;
}





