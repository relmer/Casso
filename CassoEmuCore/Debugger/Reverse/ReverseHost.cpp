#include "Pch.h"

#include "Debugger/Reverse/ReverseHost.h"

#include "Debugger/Reply.h"
#include "Debugger/Reverse/IReverseStopTest.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Shell/MachineHost.h"
#include "Debugger/Reverse/HistoryStatus.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseHost::ReverseHost
//
////////////////////////////////////////////////////////////////////////////////

ReverseHost::ReverseHost (MachineHost & machine) :
    m_machine    (machine),
    m_controller (machine)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartRecording
//
//  Begins history where the machine stands, which is right after a machine
//  is built and power cycled; a recording already running is dropped first,
//  since a machine switch replaces every device it was taken from.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseHost::StartRecording (const ReverseSettings & settings)
{
    HRESULT  hr = S_OK;



    StopRecording();

    hr = m_controller.Start (settings);
    CHR (hr);

Error:
    if (FAILED (hr))
    {
        m_controller.Stop();
    }

    SyncInputGate();

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartRecordingFromSaved
//
//  As StartRecording, from history a state file saved; when it cannot be
//  taken up, nothing is recording, and the caller starts afresh.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseHost::StartRecordingFromSaved (
    const ReverseSettings  & settings,
    const SavedKeyframes   & saved)
{
    HRESULT  hr = S_OK;



    StopRecording();

    hr = m_controller.StartFromSaved (settings, saved);
    CHR (hr);

Error:
    if (FAILED (hr))
    {
        m_controller.Stop();
    }

    SyncInputGate();

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StopRecording
//
//  Drops history and lets the host's input through again. Call it before a
//  machine is torn down, and at exit, so the disks' held writes are flushed
//  by the paths that flush them.
//
////////////////////////////////////////////////////////////////////////////////

void ReverseHost::StopRecording()
{
    m_controller.Stop();

    SyncInputGate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnFrame
//
//  Once per CPU-thread frame, before the machine runs. Recording continues
//  at every speed. A frame that runs the machine from the past makes it live
//  again, which the gate follows.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseHost::OnFrame()
{
    SyncInputGate();

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncInputGate
//
//  Holds the host input gate while the machine is behind live and releases
//  it once it is not, calling the live callback on the release.
//
////////////////////////////////////////////////////////////////////////////////

void ReverseHost::SyncInputGate()
{
    HostInputGate  & gate     = m_machine.GetHostInput().GetGate();
    bool             isBehind = m_controller.GetSpan().IsInHistory();
    bool             isHeld   = gate.IsHeld();



    if (isBehind && !isHeld)
    {
        gate.Hold();
    }
    else if (!isBehind && isHeld)
    {
        gate.Release();

        if (m_onLive)
        {
            m_onLive();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Execute
//
//  Runs one reverse command. The host input gate is held before the machine
//  moves, so no host write lands in the replay, and it stays held for as
//  long as the command leaves the machine behind live. ReverseContinue
//  needs a stop test; Seek takes its position as argument. Behind live, the
//  instructions that led to where the machine landed are made ready for the
//  trace pane.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseHost::Execute (
    ReverseCommand       command,
    uint64_t             argument,
    IReverseStopTest   * stopTest,
    ReverseResult      & result)
{
    HRESULT  hr          = S_OK;
    bool     isRecording = m_controller.GetSpan().IsRecording();



    CBREx (isRecording, HRESULT_FROM_WIN32 (ERROR_INVALID_STATE));

    m_machine.GetHostInput().GetGate().Hold();

    hr = Move (command, argument, stopTest, result);
    CHR (hr);

    //  A rewind moves every frame, and the trace pane is made ready once it
    //  stops.
    BAIL_OUT_IF (command == ReverseCommand::RewindFrame, S_OK);

    hr = m_controller.GetStepper().PrepareRecentSteps (result);
    CHR (hr);

Error:
    SyncInputGate();

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseHost::MoveToLive
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseHost::MoveToLive()
{
    HRESULT  hr          = S_OK;
    bool     isRecording = m_controller.GetSpan().IsRecording();



    CBREx (isRecording, HRESULT_FROM_WIN32 (ERROR_INVALID_STATE));

    m_machine.GetHostInput().GetGate().Hold();

    hr = m_controller.GetSeeker().MoveToLive();
    CHR (hr);

Error:
    SyncInputGate();

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Fork
//
//  A change is made behind live: the recorded future becomes a branch left
//  behind, and the machine is live where it is. Live, there is no recorded
//  future.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseHost::Fork()
{
    HRESULT  hr = S_OK;



    BAIL_OUT_IF (!m_controller.GetSpan().IsInHistory(), S_OK);

    hr = m_controller.GetSeeker().OnMachineChanged();
    CHR (hr);

Error:
    SyncInputGate();

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Move
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseHost::Move (
    ReverseCommand       command,
    uint64_t             argument,
    IReverseStopTest   * stopTest,
    ReverseResult      & result)
{
    HRESULT  hr = S_OK;



    switch (command)
    {
        case ReverseCommand::StepBack:
            hr = m_controller.GetStepper().StepBack (result);
            break;

        case ReverseCommand::StepBackOver:
            hr = m_controller.GetStepper().StepBackOver (result);
            break;

        case ReverseCommand::StepBackOut:
            hr = m_controller.GetStepper().StepBackOut (result);
            break;

        case ReverseCommand::ReverseContinue:
            CBREx (stopTest != nullptr, E_INVALIDARG);
            hr = m_controller.GetSeeker().ReverseContinue (*stopTest, result);
            break;

        case ReverseCommand::StepForward:
            hr = m_controller.GetSeeker().StepForward (result);
            break;

        case ReverseCommand::Seek:
            hr = m_controller.GetSeeker().SeekToPosition (argument, result);
            break;

        case ReverseCommand::SeekCycle:
        case ReverseCommand::ScrubCycle:
            hr = m_controller.GetSeeker().SeekToCycle (argument, result);
            break;

        case ReverseCommand::GoLive:
            hr = m_controller.GetSeeker().GoLive (result);
            break;

        case ReverseCommand::SeekBack:
            hr = m_controller.GetSeeker().SeekToCycle (GetCycleBack (m_controller.GetSeeker().GetLiveEndCycle(), argument), result);
            break;

        case ReverseCommand::RewindFrame:
            hr = m_controller.GetStepper().StepBackCycles (ReverseController::kFrameCycles, result);
            break;

        case ReverseCommand::SkipBack:
            hr = m_controller.GetStepper().StepBackCycles (ReverseController::kSkipCycles, result);
            break;

        case ReverseCommand::SkipForward:
            hr = SkipForward (result);
            break;

        case ReverseCommand::SwitchBranch:
            hr = m_controller.GetSeeker().SwitchBranch (static_cast<uint32_t> (argument), result);
            break;

        default:
            CBRAEx (false, E_INVALIDARG);
            break;
    }

    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SkipForward
//
//  Ten seconds toward the live end along the active path. When the live end is
//  nearer, this is the same as Go live, with the same cut when a keyframe
//  doesn't load.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReverseHost::SkipForward (ReverseResult & result)
{
    HRESULT   hr     = S_OK;
    EmuCpu  * cpu    = m_machine.GetCpu();
    uint64_t  target = 0;



    CBRA (cpu);

    target = cpu->GetHistoryCycles() + ReverseController::kSkipCycles;

    if (target >= m_controller.GetSeeker().GetLiveEndCycle())
    {
        hr = m_controller.GetSeeker().GoLive (result);
    }
    else
    {
        hr = m_controller.GetSeeker().SeekToCycle (target, result);
    }

    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeSettings
//
//  The controller's settings from the user's: the keyframe budget in
//  megabytes, and the keyframe interval in video frames.
//
////////////////////////////////////////////////////////////////////////////////

ReverseSettings ReverseHost::MakeSettings (
    int  budgetMb,
    int  intervalFrames)
{
    constexpr size_t  kBytesPerMb = 1024 * 1024;
    ReverseSettings   settings;



    settings.keyframes.budgetBytes    = static_cast<size_t> (std::max (budgetMb, 1)) * kBytesPerMb;
    settings.keyframes.intervalCycles = KeyframeSettings::kFrameCycles * static_cast<uint64_t> (std::max (intervalFrames, 1));

    return settings;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetStatus
//
//  Live, or not recording, the machine is no distance behind. Behind live,
//  the disks whose newest writes are in no file are counted too, after a
//  failed save on the way there.
//
////////////////////////////////////////////////////////////////////////////////

HistoryStatus ReverseHost::GetStatus() const
{
    HistoryStatus    status;
    EmuCpu         * cpu       = m_machine.GetCpu();
    uint64_t         position  = m_machine.GetRunner().GetPosition();
    uint64_t         cycle     = (cpu != nullptr) ? cpu->GetHistoryCycles() : 0;
    uint64_t         endPos    = m_controller.GetSeeker().GetLiveEndPosition();
    uint64_t         endCycle  = m_controller.GetSeeker().GetLiveEndCycle();
    size_t           diskBytes = 0;



    status.isRecording  = m_controller.GetSpan().IsRecording();
    status.isBehindLive = m_controller.GetSpan().IsInHistory();
    status.cycle        = cycle;
    status.wallTime     = m_controller.GetTimeline().GetWallTimeAt (cycle);
    status.position     = position;

    if (status.isRecording)
    {
        FillBudget (m_controller.GetKeyframes(), status);

        diskBytes           = m_machine.GetStorage().GetImageHistoryBytes();
        status.usedBytes    = std::min (status.usedBytes + diskBytes, status.budgetBytes);
        status.storedBytes += diskBytes;
    }

    if (status.isBehindLive)
    {
        status.instructionsBehind = (endPos   > position) ? endPos   - position : 0;
        status.cyclesBehind       = (endCycle > cycle)    ? endCycle - cycle    : 0;
        status.unsavedDisks       = m_machine.GetDiskStore().GetFlusher().CountUnsavedAtLeave();
    }

    return status;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FillBudget
//
//  The bytes the store holds against its budget, never more than the budget
//  and all of it once the oldest are being dropped, whether they are, and the
//  cycle and host time of its oldest keyframe, which move forward as the
//  oldest groups are dropped to stay within it.
//
////////////////////////////////////////////////////////////////////////////////

void ReverseHost::FillBudget (
    const KeyframeStore  & store,
    HistoryStatus        & status)
{
    size_t  budget = store.GetSettings().budgetBytes;
    size_t  count  = store.GetArena().GetCount();



    status.budgetBytes   = budget;
    status.usedBytes     = store.GetArena().GetUsedBytes (store.GetSettings().budgetBytes);
    status.storedBytes   = store.GetArena().GetByteCount();
    status.arenaBytes    = store.GetArena().GetArenaBytes();
    status.hasHistory    = count > 0;
    status.isFull        = store.GetArena().IsFull();
    status.beginCycle    = (count > 0) ? store.GetArena().GetInfo (0).cycle    : 0;
    status.beginWallTime = (count > 0) ? store.GetArena().GetInfo (0).wallTime : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRecentTrace
//
//  Behind live, up to count instructions that led to the current position,
//  oldest first, as trace entries; their text and symbols are left for the
//  trace command's describer. Nothing while live.
//
////////////////////////////////////////////////////////////////////////////////

void ReverseHost::GetRecentTrace (
    size_t                      count,
    std::vector<TraceRecord>  & outEntries) const
{
    std::vector<ReplayStep>  steps;
    TraceRecord              record;



    outEntries.clear();

    if (!m_controller.GetSpan().IsInHistory())
    {
        return;
    }

    m_controller.GetStepper().GetRecentSteps (count, steps);

    for (const ReplayStep & step : steps)
    {
        record        = TraceRecord();
        record.cycles = step.cycles;
        record.pc     = step.pc;
        record.opcode = step.opcode;
        record.op1    = step.op1;
        record.op2    = step.op2;
        record.a      = step.a;
        record.x      = step.x;
        record.y      = step.y;
        record.sp     = step.sp;
        record.p      = step.p;

        outEntries.push_back (record);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseHost::GetCycleBack
//
////////////////////////////////////////////////////////////////////////////////

uint64_t ReverseHost::GetCycleBack (uint64_t liveEnd, uint64_t milliseconds)
{
    static constexpr double  kMsPerSecond = 1000.0;
    double                   back         = (double) milliseconds * HistoryStatus::kCyclesPerSecond / kMsPerSecond;



    //  Compared as a double, so a time longer than 64 bits of cycles goes to
    //  the start rather than overflowing.
    return (back >= (double) liveEnd) ? 0 : liveEnd - (uint64_t) back;
}
