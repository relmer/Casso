#include "Pch.h"

#include "CassoLink/Diagnostics/DriveSuite.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuite::DriveSuite
//
//  The plan is built once, and every step starts Waiting.
//
////////////////////////////////////////////////////////////////////////////////

DriveSuite::DriveSuite (const DriveSuiteSettings & settings)
    : m_settings (settings),
      m_plan     (BuildPlan (settings))
{
    m_states.assign (m_plan.size(), DriveSuiteStepState::Waiting);
    m_spans.assign  (m_plan.size(), Span());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuite::BuildPlan
//
//  The disk check with the format of track 0, the speed, the stepper test, a
//  format and verify for each pattern, and the pass that leaves the disk
//  formatted when the settings have one. The surface test has a second speed
//  measurement in place of the stepper test, after the disk's last write. The
//  quick suite has two of the patterns (GetPatterns). The read/write test has
//  every pattern, with no speed or stepper step. The alignment test is
//  the last step of a full suite whose settings have it.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DriveSuiteStep> DriveSuite::BuildPlan (const DriveSuiteSettings & settings)
{
    std::vector<DriveSuiteStep>  plan;
    bool                         isSurface = settings.kind == DriveSuiteKind::Surface;
    bool                         isVerify  = settings.kind == DriveSuiteKind::ReadWrite;



    plan.push_back (DriveSuiteStep { DriveSuiteStepKind::CheckAndFormat, 0 });

    if (!isVerify)
    {
        plan.push_back (DriveSuiteStep { DriveSuiteStepKind::Speed, 0 });
    }

    if (!isSurface && !isVerify)
    {
        plan.push_back (DriveSuiteStep { DriveSuiteStepKind::Stepper, 0 });
    }

    for (Byte pattern : GetPatterns (settings.kind))
    {
        plan.push_back (DriveSuiteStep { DriveSuiteStepKind::Verify, pattern });
    }

    if (settings.leave.leaveFormat != VerifyLeaveFormat::None)
    {
        plan.push_back (DriveSuiteStep { DriveSuiteStepKind::Leave, 0 });
    }

    if (isSurface)
    {
        plan.push_back (DriveSuiteStep { DriveSuiteStepKind::Speed, 0 });
    }

    if (settings.hasAlignment && settings.kind == DriveSuiteKind::Full)
    {
        plan.push_back (DriveSuiteStep { DriveSuiteStepKind::Alignment, 0 });
    }

    return plan;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuite::GetPatterns
//
//  Every pattern, or Dense and Sparse for the quick suite: the two that find
//  the most with a dirty head or a wrong speed, since they have the shortest
//  and the longest gaps between flux changes.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> DriveSuite::GetPatterns (DriveSuiteKind kind)
{
    std::vector<Byte>  patterns = { TrackVerifyTest::kPatternDense, TrackVerifyTest::kPatternSparse };



    if (kind != DriveSuiteKind::Quick)
    {
        patterns.resize (kPatternCount);
        std::iota (patterns.begin(), patterns.end(), (Byte) 0);
    }

    return patterns;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuite::ClassifySpeed
//
//  The bands of the speed gauge: green from 298.5 to 301.5 RPM, yellow from
//  297.3 to 302.8 outside that, and red beyond.
//
////////////////////////////////////////////////////////////////////////////////

DriveSuiteStepState DriveSuite::ClassifySpeed (double meanRpm)
{
    bool  green  = meanRpm >= kGreenLowRpm  && meanRpm <= kGreenHighRpm;
    bool  yellow = meanRpm >= kYellowLowRpm && meanRpm <= kYellowHighRpm;



    return green  ? DriveSuiteStepState::Passed
         : yellow ? DriveSuiteStepState::Warning
                  : DriveSuiteStepState::Failed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuite::HasStoppedEarly
//
////////////////////////////////////////////////////////////////////////////////

bool DriveSuite::HasStoppedEarly (DriveSuiteEnd end)
{
    return end != DriveSuiteEnd::Complete && end != DriveSuiteEnd::Running;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuite::GetUsualMs
//
////////////////////////////////////////////////////////////////////////////////

int64_t DriveSuite::GetUsualMs (DriveSuiteStepKind kind, const DriveSuiteSettings & settings)
{
    int64_t  usualMs = 0;
    int64_t  passMs  = settings.isNeighborCheck ? kUsualPassMs : kUsualPlainPassMs;



    switch (kind)
    {
        case DriveSuiteStepKind::CheckAndFormat:
            usualMs = kUsualCheckMs;
            break;

        case DriveSuiteStepKind::Speed:
            usualMs = kSpeedMs;
            break;

        case DriveSuiteStepKind::Stepper:
            usualMs = (settings.kind == DriveSuiteKind::Quick) ? kUsualWholeTracksMs : kUsualStepperMs;
            break;

        case DriveSuiteStepKind::Verify:
            usualMs = passMs * settings.passes;
            break;

        case DriveSuiteStepKind::Leave:
            usualMs = kUsualPlainPassMs;
            break;

        case DriveSuiteStepKind::Alignment:
            usualMs = kUsualAlignmentMs;
            break;
    }

    return usualMs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuite::EstimateMsLeft
//
////////////////////////////////////////////////////////////////////////////////

int64_t DriveSuite::EstimateMsLeft (const std::vector<DriveSuiteStep> & plan, const DriveSuiteSettings & settings, const Snapshot & snapshot)
{
    std::map<DriveSuiteStepKind, int64_t>  lengths;
    int64_t                                leftMs = 0;



    for (size_t index = 0; index < plan.size(); index++)
    {
        const Span                & span   = snapshot.spans[index];
        const DriveSuiteStepKind    kind   = plan[index].kind;
        const auto                  length = lengths.try_emplace (kind, GetUsualMs (kind, settings)).first;



        if (span.endMs >= 0)
        {
            length->second = span.endMs - span.startMs;
        }
        else
        {
            leftMs += (std::max) ((int64_t) 0, length->second - span.GetElapsedMs (snapshot.nowMs));
        }
    }

    return leftMs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuite::Run
//
//  Each step is started, judged, and its state set, in order. Once a step
//  stops the suite, the steps after it are set Skipped without being called.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveSuite::Run (IDriveSuiteSteps & steps, const std::function<bool()> & isCanceled)
{
    HRESULT               hr        = S_OK;
    HRESULT               hrStep    = S_OK;
    DriveSuiteEnd         end       = DriveSuiteEnd::Complete;
    DriveSuiteEnd         judged    = DriveSuiteEnd::Running;
    DriveSuiteStepResult  result;
    DriveSuiteStepState   state     = DriveSuiteStepState::Waiting;
    bool                  isStopped = false;
    bool                  isAsked   = false;



    for (size_t index = 0; index < m_plan.size(); index++)
    {
        if (isStopped)
        {
            SetState (index, DriveSuiteStepState::Skipped);
            continue;
        }

        isAsked = isCanceled && isCanceled();

        if (isAsked)
        {
            end       = DriveSuiteEnd::Canceled;
            isStopped = true;

            SetState (index, DriveSuiteStepState::Skipped);
            continue;
        }

        SetState (index, DriveSuiteStepState::Running);

        result = {};
        hrStep = steps.RunStep (index, m_plan[index], result);
        judged = Judge (m_plan[index], hrStep, result, state);

        if (judged != DriveSuiteEnd::Running)
        {
            end       = judged;
            isStopped = true;
            hr        = (judged == DriveSuiteEnd::LinkFailed) ? hrStep : hr;
        }

        SetState (index, state);
    }

    SetEnd (end, hr);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuite::Judge
//
//  The state of a step that was called, and the end it brings: Running when
//  the suite goes on. A step Done with a red speed ends the suite after the
//  speed measurement. A step the user skipped is Skipped, and the suite goes
//  on.
//
////////////////////////////////////////////////////////////////////////////////

DriveSuiteEnd DriveSuite::Judge (const DriveSuiteStep & step, HRESULT hr, const DriveSuiteStepResult & result, DriveSuiteStepState & outState) const
{
    DriveSuiteEnd  end        = DriveSuiteEnd::Running;
    bool           isCanceled = hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED) || result.end == DriveSuiteStepEnd::Canceled;
    bool           hasFailed  = FAILED (hr) && hr != HRESULT_FROM_WIN32 (ERROR_CANCELLED);
    bool           isSpeed    = step.kind == DriveSuiteStepKind::Speed && result.hasSpeed;



    outState = result.state;

    if (hasFailed)
    {
        outState = DriveSuiteStepState::Failed;
        end      = DriveSuiteEnd::LinkFailed;
    }
    else if (isCanceled)
    {
        outState = DriveSuiteStepState::Skipped;
        end      = DriveSuiteEnd::Canceled;
    }
    else if (result.end == DriveSuiteStepEnd::DiskStopped)
    {
        outState = DriveSuiteStepState::Failed;
        end      = DriveSuiteEnd::DiskStopped;
    }
    else if (result.end == DriveSuiteStepEnd::DriveError)
    {
        outState = DriveSuiteStepState::Failed;
        end      = DriveSuiteEnd::DriveError;
    }
    else if (result.end == DriveSuiteStepEnd::Skipped)
    {
        outState = DriveSuiteStepState::Skipped;
    }
    else if (isSpeed)
    {
        outState = ClassifySpeed (result.meanRpm);
        end      = (outState == DriveSuiteStepState::Failed) ? DriveSuiteEnd::SpeedRed : DriveSuiteEnd::Running;
    }

    return end;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuite::SetState
//
//  A step's time starts when it is Running and ends at its next state.
//
//  A change is reported after the lock is released, so the function it calls
//  may call GetSnapshot.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuite::SetState (size_t index, DriveSuiteStepState state)
{
    {
        std::lock_guard<std::mutex>  lock (m_lock);



        m_states[index] = state;
        m_current       = index;

        if (state == DriveSuiteStepState::Running)
        {
            m_spans[index].startMs = GetNowMs();
            m_total.startMs        = (m_total.startMs < 0) ? m_spans[index].startMs : m_total.startMs;
        }
        else if (m_spans[index].startMs >= 0)
        {
            m_spans[index].endMs = GetNowMs();
        }
    }

    if (m_onChanged)
    {
        m_onChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuite::SetEnd
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuite::SetEnd (DriveSuiteEnd end, HRESULT hr)
{
    {
        std::lock_guard<std::mutex>  lock (m_lock);



        m_end         = end;
        m_hr          = hr;
        m_total.endMs = GetNowMs();
    }

    if (m_onChanged)
    {
        m_onChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuite::SetPaused
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuite::SetPaused (bool isPaused)
{
    std::lock_guard<std::mutex>  lock (m_lock);



    if (isPaused && m_pausedAtMs < 0)
    {
        m_pausedAtMs = GetNowMs();
    }
    else if (!isPaused && m_pausedAtMs >= 0)
    {
        m_pausedMs   = GetClock() - m_pausedAtMs;
        m_pausedAtMs = -1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuite::GetNowMs
//
//  The clock without the time of the pauses.
//
////////////////////////////////////////////////////////////////////////////////

int64_t DriveSuite::GetNowMs() const
{
    return m_pausedAtMs >= 0 ? m_pausedAtMs : GetClock() - m_pausedMs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuite::GetSnapshot
//
////////////////////////////////////////////////////////////////////////////////

DriveSuite::Snapshot DriveSuite::GetSnapshot() const
{
    std::lock_guard<std::mutex>  lock (m_lock);
    Snapshot                     snapshot;



    snapshot.states  = m_states;
    snapshot.spans   = m_spans;
    snapshot.total   = m_total;
    snapshot.nowMs   = GetNowMs();
    snapshot.current = m_current;
    snapshot.end     = m_end;
    snapshot.hr      = m_hr;

    return snapshot;
}





