#include "Pch.h"

#include "CassoLink/Diagnostics/CrossCheck.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "CassoLink/Diagnostics/ResultsBytes.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheck::CrossCheck
//
////////////////////////////////////////////////////////////////////////////////

CrossCheck::CrossCheck (const std::string & labelA, const std::string & labelB)
    : m_plan (BuildPlan())
{
    m_states.assign (m_plan.size(), DriveSuiteStepState::Waiting);

    m_data.labelA = labelA.substr (0, kMaxLabelBytes);
    m_data.labelB = labelB.substr (0, kMaxLabelBytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheck::BuildPlan
//
//  A formats and is measured, the disk moves to B, B reads it and is
//  measured and formats it, and the disk moves back to A, which reads it.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CrossCheckStep> CrossCheck::BuildPlan()
{
    return {
        { CrossCheckStepKind::Format, CrossCheckSide::A },
        { CrossCheckStepKind::Speed,  CrossCheckSide::A },
        { CrossCheckStepKind::Move,   CrossCheckSide::B },
        { CrossCheckStepKind::Read,   CrossCheckSide::B },
        { CrossCheckStepKind::Speed,  CrossCheckSide::B },
        { CrossCheckStepKind::Format, CrossCheckSide::B },
        { CrossCheckStepKind::Move,   CrossCheckSide::A },
        { CrossCheckStepKind::Read,   CrossCheckSide::A }
    };
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheck::Run
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CrossCheck::Run (ICrossCheckSteps & steps, const std::function<bool()> & isCanceled)
{
    HRESULT               hr        = S_OK;
    HRESULT               hrStep    = S_OK;
    DriveSuiteEnd         end       = DriveSuiteEnd::Complete;
    DriveSuiteEnd         judged    = DriveSuiteEnd::Running;
    CrossCheckStepResult  result;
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

        Store (m_plan[index], result);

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
//  CrossCheck::Judge
//
//  The state of a step that was called, and the end it brings: Running when
//  the cross-check goes on. A speed outside the range does not stop it,
//  since the reads are worth making at any speed.
//
////////////////////////////////////////////////////////////////////////////////

DriveSuiteEnd CrossCheck::Judge (const CrossCheckStep & step, HRESULT hr, const CrossCheckStepResult & result, DriveSuiteStepState & outState) const
{
    DriveSuiteEnd  end        = DriveSuiteEnd::Running;
    bool           isCanceled = hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED) || result.end == DriveSuiteStepEnd::Canceled;
    bool           hasFailed  = FAILED (hr) && hr != HRESULT_FROM_WIN32 (ERROR_CANCELLED);
    bool           isSpeed    = step.kind == CrossCheckStepKind::Speed && result.hasSpeed;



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
    else if (isSpeed)
    {
        outState = DriveSuite::ClassifySpeed (result.meanRpm);
    }

    return end;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheck::Store
//
//  What a step that ran to its end measured.
//
////////////////////////////////////////////////////////////////////////////////

void CrossCheck::Store (const CrossCheckStep & step, const CrossCheckStepResult & result)
{
    std::lock_guard<std::mutex>  lock (m_lock);
    bool                         isA = step.side == CrossCheckSide::A;



    if (result.end != DriveSuiteStepEnd::Done)
    {
        return;
    }

    if (step.kind == CrossCheckStepKind::Speed && result.hasSpeed)
    {
        (isA ? m_data.rpmA      : m_data.rpmB)      = result.meanRpm;
        (isA ? m_data.hasSpeedA : m_data.hasSpeedB) = true;
    }
    else if (step.kind == CrossCheckStepKind::Read && result.hasAlignment)
    {
        (isA ? m_data.readOnA    : m_data.readOnB)    = result.alignment;
        (isA ? m_data.hasReadOnA : m_data.hasReadOnB) = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheck::SetState
//
//  A change is reported after the lock is released, so the function it calls
//  may call GetSnapshot.
//
////////////////////////////////////////////////////////////////////////////////

void CrossCheck::SetState (size_t index, DriveSuiteStepState state)
{
    {
        std::lock_guard<std::mutex>  lock (m_lock);



        m_states[index] = state;
        m_current       = index;
    }

    if (m_onChanged)
    {
        m_onChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheck::SetEnd
//
////////////////////////////////////////////////////////////////////////////////

void CrossCheck::SetEnd (DriveSuiteEnd end, HRESULT hr)
{
    {
        std::lock_guard<std::mutex>  lock (m_lock);



        m_end = end;
        m_hr  = hr;
    }

    if (m_onChanged)
    {
        m_onChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheck::GetSnapshot
//
////////////////////////////////////////////////////////////////////////////////

CrossCheck::Snapshot CrossCheck::GetSnapshot() const
{
    std::lock_guard<std::mutex>  lock (m_lock);
    Snapshot                     snapshot;



    snapshot.states  = m_states;
    snapshot.current = m_current;
    snapshot.end     = m_end;
    snapshot.hr      = m_hr;

    return snapshot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheck::GetData
//
////////////////////////////////////////////////////////////////////////////////

CrossCheckData CrossCheck::GetData() const
{
    std::lock_guard<std::mutex>  lock (m_lock);



    return m_data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheck::IsOffCenter
//
//  A read that is not green in every finding. A read that can't be used is
//  not off center; it is handled before this is called.
//
////////////////////////////////////////////////////////////////////////////////

bool CrossCheck::IsOffCenter (const AlignmentResult & result)
{
    return AlignmentTest::GetWorstLevel (result) != AlignLevel::Green;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheck::Evaluate
//
//  Incomplete until both reads and both speeds were made. A disk that
//  neither drive can use for the alignment reads is Unreadable. Reads that
//  are off center on one or both drives are a disagreement, which is yellow
//  since the reads don't indicate which drive is off. A speed in the red band
//  is red, and one in the yellow band yellow.
//
////////////////////////////////////////////////////////////////////////////////

void CrossCheck::Evaluate (const CrossCheckData & data, CrossCheckResult & outResult)
{
    bool  isComplete = data.hasReadOnA && data.hasReadOnB && data.hasSpeedA && data.hasSpeedB;
    bool  isOffB     = false;
    bool  isOffA     = false;



    outResult = CrossCheckResult {};

    if (!isComplete)
    {
        return;
    }

    AlignmentTest::Evaluate (data.readOnB, outResult.onB);
    AlignmentTest::Evaluate (data.readOnA, outResult.onA);

    outResult.speedA = DriveSuite::ClassifySpeed (data.rpmA);
    outResult.speedB = DriveSuite::ClassifySpeed (data.rpmB);

    if (!outResult.onA.isUsable || !outResult.onB.isUsable)
    {
        outResult.outcome = CrossCheckOutcome::Unreadable;
        return;
    }

    isOffB = IsOffCenter (outResult.onB);
    isOffA = IsOffCenter (outResult.onA);

    if (isOffA || isOffB)
    {
        outResult.outcome = (isOffA && isOffB) ? CrossCheckOutcome::OffCenterBoth
                          : isOffB             ? CrossCheckOutcome::OffCenterOnB
                                               : CrossCheckOutcome::OffCenterOnA;
        return;
    }

    if (outResult.speedA == DriveSuiteStepState::Failed || outResult.speedB == DriveSuiteStepState::Failed)
    {
        outResult.outcome = CrossCheckOutcome::SpeedOutOfRange;
        outResult.level   = AlignLevel::Red;
    }
    else if (outResult.speedA == DriveSuiteStepState::Warning || outResult.speedB == DriveSuiteStepState::Warning)
    {
        outResult.outcome = CrossCheckOutcome::SpeedOutOfRange;
    }
    else
    {
        outResult.outcome = CrossCheckOutcome::Agree;
        outResult.level   = AlignLevel::Green;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheck::GetStepName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CrossCheck::GetStepName (const CrossCheckStep & step, const std::wstring & labelA, const std::wstring & labelB)
{
    const std::wstring  & label = (step.side == CrossCheckSide::A) ? labelA : labelB;
    std::wstring          name;



    switch (step.kind)
    {
        case CrossCheckStepKind::Format: name = L"Format a disk in " + label;           break;
        case CrossCheckStepKind::Speed:  name = L"Measure the speed of " + label;       break;
        case CrossCheckStepKind::Move:   name = L"Move the disk to " + label;           break;
        case CrossCheckStepKind::Read:   name = L"Read the disk in " + label;           break;
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheck::GetMoveText
//
//  The prompt of a Move step, for the drive the disk moves to.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CrossCheck::GetMoveText (const CrossCheckStep & step, const std::wstring & labelA, const std::wstring & labelB)
{
    const std::wstring  & from = (step.side == CrossCheckSide::A) ? labelB : labelA;
    const std::wstring  & to   = (step.side == CrossCheckSide::A) ? labelA : labelB;



    return std::format (L"Take the disk out of {} and put it in {}. Then choose Continue.", from, to);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheck::GetOutcomeText
//
//  A disagreement ends with the one thing that identifies the drive that is off.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CrossCheck::GetOutcomeText (const CrossCheckResult & result, const std::wstring & labelA, const std::wstring & labelB)
{
    static constexpr const wchar_t  * kNeedsMore = L"A third drive or a commercial disk is needed to find which is off.";
    std::wstring                      text;



    switch (result.outcome)
    {
        case CrossCheckOutcome::Incomplete:
            text = L"The cross-check ended before every read and speed was measured.";
            break;

        case CrossCheckOutcome::Agree:
            text = L"The drives read each other's disks cleanly, and both speeds are in range.";
            break;

        case CrossCheckOutcome::SpeedOutOfRange:
            text = L"The drives read each other's disks cleanly, but a speed is outside the range. Adjust that drive's speed, then cross-check again.";
            break;

        case CrossCheckOutcome::OffCenterOnB:
            text = std::format (L"{} reads the disk {} wrote off center. {}", labelB, labelA, kNeedsMore);
            break;

        case CrossCheckOutcome::OffCenterOnA:
            text = std::format (L"{} reads the disk {} wrote off center. {}", labelA, labelB, kNeedsMore);
            break;

        case CrossCheckOutcome::OffCenterBoth:
            text = std::format (L"Each drive reads the disk the other wrote off center. {}", kNeedsMore);
            break;

        case CrossCheckOutcome::Unreadable:
            text = std::format (L"A drive couldn't read the disk the other wrote. {}", kNeedsMore);
            break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheck::GetEndText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CrossCheck::GetEndText (DriveSuiteEnd end)
{
    std::wstring  text;



    switch (end)
    {
        case DriveSuiteEnd::Running:     text = L"Running.";                                                                     break;
        case DriveSuiteEnd::Complete:    text = L"The cross-check finished.";                                                     break;
        case DriveSuiteEnd::Canceled:    text = L"Stopped.";                                                                     break;
        case DriveSuiteEnd::SpeedRed:    text = L"Stopped after the speed measurement.";                                         break;
        case DriveSuiteEnd::DiskStopped: text = L"Stopped at the disk check, so the disk wasn't formatted. Use a scratch disk that isn't write-protected."; break;
        case DriveSuiteEnd::DriveError:  text = L"Stopped: no disk or no drive was found.";                                      break;
        case DriveSuiteEnd::LinkFailed:  text = L"Stopped because the link to the Apple failed.";                                break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheck::GetReadText
//
//  The findings of one read, or why the disk couldn't be used.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CrossCheck::GetReadText (const AlignmentResult & result)
{
    return TextEncoding::Utf8ToWide (result.isUsable ? AlignmentTest::GetSummaryText (result) : AlignmentTest::GetUnusableText());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheck::BuildResults
//
//  The area is the header, the two speeds, the two labels, and each read
//  that was made. An outcome that can't be judged is Incomplete.
//
////////////////////////////////////////////////////////////////////////////////

void CrossCheck::BuildResults (const CrossCheckData & data, CrossCheckSide side, Byte status, Byte slot, Byte drive, std::vector<Byte> & outResults)
{
    CrossCheckResult    result;
    std::vector<Byte>   area;
    Byte                flags = 0;



    Evaluate (data, result);

    flags |= data.hasSpeedA  ? kFlagSpeedA  : (Byte) 0;
    flags |= data.hasSpeedB  ? kFlagSpeedB  : (Byte) 0;
    flags |= data.hasReadOnB ? kFlagReadOnB : (Byte) 0;
    flags |= data.hasReadOnA ? kFlagReadOnA : (Byte) 0;

    outResults.assign (kResultsHeaderSize, 0);

    outResults[0]              = kTestId;
    outResults[1]              = status;
    outResults[2]              = slot;
    outResults[3]              = drive;
    outResults[kOffsetSide]    = (Byte) side;
    outResults[kOffsetOutcome] = (Byte) result.outcome;
    outResults[kOffsetFlags]   = flags;

    ResultsBytes::AppendWord (outResults, (uint32_t) std::lround (data.rpmA * kTenthsPerRpm));
    ResultsBytes::AppendWord (outResults, (uint32_t) std::lround (data.rpmB * kTenthsPerRpm));

    for (const std::string & label : { data.labelA, data.labelB })
    {
        outResults.push_back ((Byte) (std::min) (label.size(), kMaxLabelBytes));
        outResults.insert (outResults.end(), label.begin(), label.begin() + (std::min) (label.size(), kMaxLabelBytes));
    }

    if (data.hasReadOnB)
    {
        AlignmentTest::BuildResults (data.readOnB, status, slot, drive, area);
        outResults.insert (outResults.end(), area.begin(), area.end());
    }

    if (data.hasReadOnA)
    {
        AlignmentTest::BuildResults (data.readOnA, status, slot, drive, area);
        outResults.insert (outResults.end(), area.begin(), area.end());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheck::DecodeResults
//
//  ERROR_INVALID_DATA for an area that is too short, has another test's id,
//  a side that is neither, or a read that is cut short.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CrossCheck::DecodeResults (std::span<const Byte> results, CrossCheckData & outData, CrossCheckSide & outSide)
{
    HRESULT  hr      = S_OK;
    size_t   at      = kOffsetLabels;
    size_t   length  = 0;
    size_t   size    = results.size();
    Byte     flags   = 0;
    bool     isValid = results.size() >= kOffsetLabels && results[0] == kTestId && results[kOffsetSide] <= (Byte) CrossCheckSide::B;



    outData = CrossCheckData {};

    CBREx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    flags    = results[kOffsetFlags];
    outSide  = (CrossCheckSide) results[kOffsetSide];

    outData.hasSpeedA  = (flags & kFlagSpeedA)  != 0;
    outData.hasSpeedB  = (flags & kFlagSpeedB)  != 0;
    outData.hasReadOnB = (flags & kFlagReadOnB) != 0;
    outData.hasReadOnA = (flags & kFlagReadOnA) != 0;
    outData.rpmA       = (double) ResultsBytes::ReadWord (results, kOffsetSpeedA) / kTenthsPerRpm;
    outData.rpmB       = (double) ResultsBytes::ReadWord (results, kOffsetSpeedB) / kTenthsPerRpm;

    for (std::string * label : { &outData.labelA, &outData.labelB })
    {
        CBREx (at < size, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        length = results[at++];
        CBREx (at + length <= size, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        label->assign ((const char *) results.data() + at, length);
        at += length;
    }

    if (outData.hasReadOnB)
    {
        CBREx (at + AlignmentTest::kResultsAreaSize <= size, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        hr = AlignmentTest::DecodeResults (results.subspan (at, AlignmentTest::kResultsAreaSize), outData.readOnB);
        CHR (hr);

        at += AlignmentTest::kResultsAreaSize;
    }

    if (outData.hasReadOnA)
    {
        CBREx (at + AlignmentTest::kResultsAreaSize <= size, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        hr = AlignmentTest::DecodeResults (results.subspan (at, AlignmentTest::kResultsAreaSize), outData.readOnA);
        CHR (hr);
    }

Error:
    return hr;
}
