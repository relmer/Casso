#include "Pch.h"

#include "CassoExplorer/Model/CrossCheckRun.h"
#include "CassoExplorer/Model/CrossCheckSteps.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckRun::SetDrives
//
////////////////////////////////////////////////////////////////////////////////

void CrossCheckRun::SetDrives (const Drive & driveA, const Drive & driveB, Byte slot, DriveController controller)
{
    m_driveA     = driveA;
    m_driveB     = driveB;
    m_slot       = slot;
    m_controller = controller;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckRun::CanStart
//
////////////////////////////////////////////////////////////////////////////////

bool CrossCheckRun::CanStart() const
{
    return m_state != State::Running && m_driveA.number != m_driveB.number;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckRun::CanStop
//
////////////////////////////////////////////////////////////////////////////////

bool CrossCheckRun::CanStop() const
{
    return m_state == State::Running && m_shared != nullptr && !m_shared->isCanceled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckRun::Start
//
////////////////////////////////////////////////////////////////////////////////

void CrossCheckRun::Start()
{
    if (!CanStart())
    {
        return;
    }

    m_shared = std::make_shared<Shared> (TextEncoding::WideToUtf8 (m_driveA.label), TextEncoding::WideToUtf8 (m_driveB.label));
    m_end     = DriveSuiteEnd::Running;
    m_state   = State::Running;
    m_startMs = GetNow();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckRun::GetWork
//
//  The sequence for the link's thread. The cross-check reports each change,
//  so the window refreshes; the Stop is the shared flag, and the session's
//  Cancel is sent to the Apple.
//
////////////////////////////////////////////////////////////////////////////////

CrossCheckRun::WorkFn CrossCheckRun::GetWork() const
{
    std::shared_ptr<Shared>  shared   = m_shared;
    Drive                    driveA   = m_driveA;
    Drive                    driveB   = m_driveB;
    KnownDisk                lastDisk = m_lastDisk;



    return [shared, driveA, driveB, lastDisk] (CassoLinkHost & host, const DriveTestRuns::ReportFn & report, const DriveTestRuns::CanceledFn & isCanceled)
    {
        HRESULT                     hr       = S_OK;
        DriveTestRuns::CanceledFn   canceled = [shared, isCanceled] () { return shared->isCanceled.load() || (isCanceled && isCanceled()); };
        CrossCheckSteps             steps (host, driveA.number, driveB.number, driveA.label, driveB.label, shared->prompt, report, canceled, lastDisk);



        shared->check.SetOnChanged ([&report, &shared, &steps] ()
        {
            shared->disk.SetDiskId (steps.GetDiskId());
            report (0);
        });

        hr = shared->check.Run (steps, canceled);

        shared->check.SetOnChanged (nullptr);
        report (0);

        return hr;
    };
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckRun::RunSteps
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CrossCheckRun::RunSteps (ICrossCheckSteps & steps, const DriveTestRuns::CanceledFn & isCanceled)
{
    return (m_shared != nullptr) ? m_shared->check.Run (steps, isCanceled) : E_UNEXPECTED;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckRun::RequestStop
//
////////////////////////////////////////////////////////////////////////////////

void CrossCheckRun::RequestStop()
{
    if (m_shared != nullptr)
    {
        m_shared->isCanceled = true;
        m_shared->prompt.Answer (false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckRun::Reset
//
////////////////////////////////////////////////////////////////////////////////

void CrossCheckRun::Reset()
{
    if (m_state == State::Running)
    {
        return;
    }

    m_shared = nullptr;
    m_state  = State::Setup;
    m_end    = DriveSuiteEnd::Running;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckRun::Refresh
//
////////////////////////////////////////////////////////////////////////////////

bool CrossCheckRun::Refresh()
{
    bool  isEnded = false;



    if (m_state == State::Running && m_shared != nullptr)
    {
        m_end   = m_shared->check.GetSnapshot().end;
        isEnded = m_end != DriveSuiteEnd::Running;

        m_state = isEnded ? State::Ended : State::Running;
        m_endMs = GetNow();
    }

    return isEnded;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckRun::GetSteps
//
//  Each step of the plan, with the state it has now. Before the cross-check
//  starts, every step is waiting.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CrossCheckRun::StepView> CrossCheckRun::GetSteps() const
{
    std::vector<StepView>               views;
    std::vector<CrossCheckStep>         plan     = CrossCheck::BuildPlan();
    CrossCheck::Snapshot                snapshot;



    if (m_shared != nullptr)
    {
        snapshot = m_shared->check.GetSnapshot();
    }

    for (size_t index = 0; index < plan.size(); index++)
    {
        StepView  view;



        view.name  = CrossCheck::GetStepName (plan[index], m_driveA.label, m_driveB.label);
        view.state = (index < snapshot.states.size()) ? snapshot.states[index] : DriveSuiteStepState::Waiting;

        view.stateText = DriveSuiteRun::GetStepStateText (view.state);

        views.push_back (std::move (view));
    }

    return views;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckRun::GetStateText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CrossCheckRun::GetStateText() const
{
    CrossCheck::Snapshot  snapshot;
    std::wstring          text;



    if (m_shared == nullptr)
    {
        return L"";
    }

    snapshot = m_shared->check.GetSnapshot();

    if (m_state == State::Ended)
    {
        return CrossCheck::GetEndText (m_end);
    }

    if (snapshot.current < CrossCheck::kStepCount)
    {
        text = std::format (L"Step {} of {}: {}", snapshot.current + 1, CrossCheck::kStepCount,
                            CrossCheck::GetStepName (CrossCheck::BuildPlan()[snapshot.current], m_driveA.label, m_driveB.label));
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckRun::GetTimeText
//
//  The time since the start, or the total once the cross-check ended.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CrossCheckRun::GetTimeText() const
{
    int64_t  now = (m_state == State::Ended) ? m_endMs : GetNow();



    return (m_state == State::Setup) ? std::wstring() : std::format (L"Time {}", DriveSuiteRun::FormatElapsed (now - m_startMs));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckRun::GetResult
//
////////////////////////////////////////////////////////////////////////////////

CrossCheckResult CrossCheckRun::GetResult() const
{
    CrossCheckResult  result;



    CrossCheck::Evaluate (GetData(), result);

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckRun::GetData
//
////////////////////////////////////////////////////////////////////////////////

CrossCheckData CrossCheckRun::GetData() const
{
    return (m_shared != nullptr) ? m_shared->check.GetData() : CrossCheckData();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckRun::GetOutcomeText
//
//  The outcome of a cross-check that ended, which is the end's text when
//  it ended before it had its reads.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CrossCheckRun::GetOutcomeText() const
{
    CrossCheckResult  result = GetResult();



    if (m_state != State::Ended)
    {
        return L"";
    }

    return (result.outcome == CrossCheckOutcome::Incomplete) ? CrossCheck::GetEndText (m_end)
                                                             : CrossCheck::GetOutcomeText (result, m_driveA.label, m_driveB.label);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckRun::GetPrompt
//
////////////////////////////////////////////////////////////////////////////////

DriveTestPrompt * CrossCheckRun::GetPrompt() const
{
    return (m_shared != nullptr) ? &m_shared->prompt : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckRun::GetRunStatus
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticStatus CrossCheckRun::GetRunStatus (DriveSuiteEnd end)
{
    DiagnosticStatus  status = DiagnosticStatus::Failed;



    switch (end)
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
//  CrossCheckRun::BuildRun
//
//  One run of the kind test, with one report: the cross-check's results
//  area for the drive that was `side`.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CrossCheckRun::BuildRun (const std::string & timestamp, CrossCheckSide side, DiagnosticRun & outRun) const
{
    HRESULT           hr       = S_OK;
    DiagnosticReport  report;
    DiagnosticRun     built;
    bool              hasEnded = m_state == State::Ended && m_shared != nullptr;
    int               number   = GetDrive (side).number;



    outRun = DiagnosticRun {};

    CBREx (hasEnded, HRESULT_FROM_WIN32 (ERROR_BUSY));

    report.testId           = CrossCheck::kTestId;
    report.timestamp        = timestamp;
    report.status           = GetRunStatus (m_end);
    report.summary          = TextEncoding::WideToUtf8 (GetOutcomeText());
    report.drive.slot       = m_slot;
    report.drive.drive      = (Byte) number;
    report.drive.controller = m_controller;

    CrossCheck::BuildResults (GetData(), side, (Byte) report.status, report.drive.slot, report.drive.drive, report.results);

    hr = report.Validate();
    CHR (hr);

    built.kind      = DiagnosticRunKind::Test;
    built.timestamp = timestamp;
    built.status    = report.status;
    built.diskId    = m_shared->disk.GetDiskId();
    built.reports.push_back (std::move (report));

    outRun = std::move (built);

Error:
    return hr;
}
