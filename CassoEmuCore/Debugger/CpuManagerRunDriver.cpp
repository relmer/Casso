#include "Pch.h"

#include "Debugger/CpuManagerRunDriver.h"

#include "Debugger/IRunObserver.h"
#include "Debugger/RunStopHook.h"
#include "Shell/CpuManager.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CpuManagerRunDriver::CpuManagerRunDriver
//
////////////////////////////////////////////////////////////////////////////////

CpuManagerRunDriver::CpuManagerRunDriver (MachineHost & host, CpuManager & cpuManager, RunStopHook & hook) :
    m_host       (host),
    m_cpuManager (cpuManager),
    m_hook       (hook)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpuManagerRunDriver::Start
//
//  Records the run and lets the frame loop execute it.
//
//  The machine may ALREADY BE RUNNING, which is the ordinary case rather than
//  an error: an emulator session begins free-running, and a `g` from a client
//  attached to a game already in play adopts it into a debugger run. Un-pausing
//  something that was never paused is what makes those two paths one path.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CpuManagerRunDriver::Start (const RunRequest & request)
{
    HRESULT  hr     = S_OK;
    bool     hasCpu = m_host.GetCpu() != nullptr;



    CBRAEx (hasCpu, E_UNEXPECTED);

    m_pauseRequested = false;
    m_isStep         = request.kind == RunKind::StepInto || request.kind == RunKind::Trace;
    m_isStepRun      = request.kind == RunKind::StepOver || request.kind == RunKind::StepOut;
    m_spent          = 0;
    m_budget         = request.budget;
    m_previousHook   = m_host.GetRunner().GetDebugHook();

    //  `GG` asks for the run to go as fast as the host can manage. The speed
    //  the operator chose is put back when the run stops, so a debugger run
    //  does not quietly redefine what "normal" means for the rest of the
    //  session.
    m_speedChanged = request.fullSpeed && m_cpuManager.GetSpeedMode() != SpeedMode::Maximum;

    if (m_speedChanged)
    {
        m_previousSpeed = m_cpuManager.GetSpeedMode();
        m_cpuManager.SetSpeedMode (SpeedMode::Maximum, SpeedChooser::Automatic);
    }

    m_hook.Begin (request);
    m_host.GetRunner().SetDebugHook (&m_hook);

    m_isRunning = true;

    m_cpuManager.SetPaused (false);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpuManagerRunDriver::Pause
//
//  Asks the machine to stop, in step with when the request was made. The CPU
//  manager gives how far through the current host tick that was, and the next
//  pass runs that share of its frame and stops at an instruction boundary, so
//  pauses made at different moments land at different beam positions. The
//  stop itself is delivered by the CPU thread when the pass reaches the point.
//
//  A pause with NO RUN IN PROGRESS still stops the machine. The emulator is
//  free-running whenever nobody has started a debugger run, and a client that
//  asks it to stop means the machine rather than the bookkeeping.
//
//  A machine already paused runs no pass to reach a landing point, so it is
//  held paused, and a run on it ends where it stands.
//
////////////////////////////////////////////////////////////////////////////////

void CpuManagerRunDriver::Pause()
{
    if (m_cpuManager.IsPaused())
    {
        EndForUserPause();
        return;
    }

    m_pauseRequested = true;
    m_pauseFraction  = m_cpuManager.GetRequestTickFraction();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpuManagerRunDriver::OnSliceExecuted
//
//  The CPU thread's report that a slice has run, and the one place a run ends.
//
//  ORDER MATTERS: the hook is asked first, because a breakpoint that fired in
//  the same slice as a budget ran out is a breakpoint. The reason a client is
//  told is the reason it would act on, and "budget" for an instruction it had
//  set a breakpoint on would send it looking for a fault that is not there.
//
//  With no run on foot the hook still watches the breakpoints, so a hit while
//  the machine runs freely ends here too. Without that the hook holds the CPU
//  at the breakpoint with the machine unpaused and nobody told.
//
////////////////////////////////////////////////////////////////////////////////

bool CpuManagerRunDriver::OnSliceExecuted (uint32_t cyclesExecuted)
{
    bool  budgetSpent = false;



    if (!m_isRunning)
    {
        if (m_hook.HasStopped())
        {
            Finish (m_hook.GetReason(), cyclesExecuted);
            return true;
        }

        if (m_observer != nullptr)
        {
            m_observer->OnFreeRunSlice();
        }

        return false;
    }

    m_spent    += cyclesExecuted;
    budgetSpent = m_budget.has_value() && m_spent >= *m_budget;

    if (m_hook.HasStopped())
    {
        Finish (m_hook.GetReason(), m_spent);
        return true;
    }

    if (budgetSpent)
    {
        Finish (m_hook.GetBudgetReason(), m_spent);
        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LimitSlice
//
//  A budget is checked after each slice, so a slice longer than the budget
//  left would run the machine past it. The slice is never cut to nothing: a
//  budget already spent ends the run at the next OnSliceExecuted.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t CpuManagerRunDriver::LimitSlice (uint32_t sliceTarget) const
{
    uint64_t  left = 0;



    if (!m_isRunning || !m_budget.has_value())
    {
        return sliceTarget;
    }

    left = (*m_budget > m_spent) ? *m_budget - m_spent : 1;

    return (uint32_t) std::min<uint64_t> (sliceTarget, left);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpuManagerRunDriver::OnPausePointReached
//
//  The pass a pending pause shortened has run to its landing point. A run
//  reports what it spent across all its slices, a free-running machine what
//  this pass ran. Nothing pending, as after a breakpoint that ended the pass
//  on the way, means nothing to do.
//
////////////////////////////////////////////////////////////////////////////////

void CpuManagerRunDriver::OnPausePointReached (uint32_t cyclesExecuted)
{
    if (!m_pauseRequested)
    {
        return;
    }

    Finish (StopReason::Pause, m_isRunning ? m_spent : cyclesExecuted);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpuManagerRunDriver::EndForUserPause
//
////////////////////////////////////////////////////////////////////////////////

void CpuManagerRunDriver::EndForUserPause()
{
    if (m_isRunning)
    {
        Finish (StopReason::Pause, m_spent);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpuManagerRunDriver::Finish
//
//  Stops the machine, puts back what the run borrowed, and announces the stop.
//  A stop with no run on foot borrowed nothing: the hook installed is the
//  target's own, and it stays.
//
//  THE MACHINE IS PAUSED BEFORE THE REGISTERS ARE READ, so what a client is
//  told is what the machine holds rather than what it held a few thousand
//  cycles ago.
//
////////////////////////////////////////////////////////////////////////////////

void CpuManagerRunDriver::Finish (StopReason reason, uint64_t cycles)
{
    StopEvent  stop;



    m_cpuManager.SetPaused (true);

    m_hook.End();

    if (m_isRunning)
    {
        m_host.GetRunner().SetDebugHook (m_previousHook);
    }

    if (m_speedChanged)
    {
        m_cpuManager.SetSpeedMode (m_previousSpeed, SpeedChooser::Automatic);
        m_speedChanged = false;
    }

    m_isRunning      = false;
    m_pauseRequested = false;
    m_pauseFraction  = 0.0;
    m_isStep         = false;
    m_isStepRun      = false;

    stop.reason    = reason;
    stop.registers = m_host.GetCpu()->GetCpu6502()->GetRegisters();
    stop.pc        = stop.registers.pc;
    stop.processor = m_hook.GetProcessor();
    stop.cycles    = cycles;

    if (m_observer != nullptr)
    {
        m_observer->OnStopped (stop);
    }
}
