#include "Pch.h"

#include "Cpu6502.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cpu6502
//
////////////////////////////////////////////////////////////////////////////////

Cpu6502::Cpu6502()
    : Cpu()
{
    m_trace.SetCycleSources (&m_totalCycles, &m_cycleBase);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
//  ICpu Reset entry point. Delegates to Cpu::Reset for the existing
//  byte-exact reset semantics, then clears interrupt-line state and the
//  total cycle counter.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Cpu6502::Reset()
{
    HRESULT     hr = S_OK;



    Cpu::Reset();

    m_irqLine         = false;
    m_nmiLine         = false;
    m_nmiPending      = false;
    m_totalCycles     = 0;
    m_busCycle        = 0;
    m_irqPollCycle    = 0;
    m_irqReleaseCycle = kNoIrqRelease;

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Step
//
//  Executes exactly one instruction. If a pending NMI edge or an unmasked
//  IRQ is asserted, dispatches via the corresponding vector instead of
//  fetching the next opcode. Reports cycles consumed via outCycles.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Cpu6502::Step (uint32_t & outCycles)
{
    HRESULT     hr         = S_OK;
    bool        dispatched = false;



    outCycles = 0;

    dispatched = TryDispatchInterrupt (outCycles);

    if (!dispatched)
    {
        StepOne();

        outCycles      = static_cast<uint32_t> (m_lastCycles);
        m_totalCycles += outCycles;
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateBusCycle
//
//  Sets m_busCycle to the cycle of the memory access in progress. During an
//  instruction m_totalCycles is the count at its start, whether the host drives
//  the CPU by Step or by StepOne + AddCycles, because it is only rolled forward
//  after the instruction retires. Cpu::m_accessCycle is the access's cycle
//  within the instruction.
//
//  Devices sample this through GetBusCyclePtr, so a disk controller's rotational
//  position or a VIA timer's count is current to the access.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu6502::UpdateBusCycle()
{
    m_busCycle = m_totalCycles + m_accessCycle;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetInterruptLine
//
//  IRQ (kMaskable) is level-sensitive — the line state simply tracks the
//  caller's last assertion. NMI (kNonMaskable) is edge-triggered — a
//  false->true transition latches m_nmiPending; the dispatch is consumed
//  by the next Step.
//
//  An IRQ asserted here has no known cycle, so the next poll can take it. An
//  IRQ released here is not taken, whatever the poll would have sampled.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu6502::SetInterruptLine (CpuInterruptKind kind, bool asserted)
{
    if (kind == CpuInterruptKind::kMaskable)
    {
        if (asserted != m_irqLine)
        {
            m_irqLine      = asserted;
            m_irqPollCycle = 0;

            if (!asserted)
            {
                m_irqReleaseCycle = kNoIrqRelease;
            }
        }
    }
    else
    {
        if (asserted && !m_nmiLine)
        {
            m_nmiPending = true;
        }

        m_nmiLine = asserted;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssertInterruptLineAt
//
//  Asserts IRQ on `cycle`, the total cycle count at which the line goes low.
//  If the line is already asserted, the earlier of the two cycles applies:
//  devices are ticked one after another at the end of an instruction, so their
//  assertions within it can arrive out of order.
//
//  The cycle of an NMI is not modeled.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu6502::AssertInterruptLineAt (CpuInterruptKind kind, uint64_t cycle)
{
    uint64_t  pollCycle = cycle + kIrqPollCycles;



    if (kind != CpuInterruptKind::kMaskable)
    {
        SetInterruptLine (kind, true);
    }
    else if (!m_irqLine || pollCycle < m_irqPollCycle)
    {
        m_irqLine      = true;
        m_irqPollCycle = pollCycle;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReleaseInterruptLineAt
//
//  Releases IRQ on `cycle`, the total cycle count at which the line goes high.
//  The poll after the current instruction takes the interrupt if the line was
//  low when the CPU sampled it; see IsIrqPollDue. A later assertion is polled
//  separately. Only the last release has a cycle.
//
//  The cycle of an NMI is not modeled.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu6502::ReleaseInterruptLineAt (CpuInterruptKind kind, uint64_t cycle)
{
    if (kind != CpuInterruptKind::kMaskable)
    {
        SetInterruptLine (kind, false);
    }
    else if (m_irqLine)
    {
        m_irqLine           = false;
        m_releasedPollCycle = m_irqPollCycle;
        m_irqReleaseCycle   = cycle;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRegisters
//
////////////////////////////////////////////////////////////////////////////////

Cpu6502Registers Cpu6502::GetRegisters() const
{
    Cpu6502Registers    regs = {};



    regs.pc = PC;
    regs.a  = A;
    regs.x  = X;
    regs.y  = Y;
    regs.sp = SP;
    regs.p  = status.status;

    return regs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetRegisters
//
////////////////////////////////////////////////////////////////////////////////

void Cpu6502::SetRegisters (const Cpu6502Registers & regs)
{
    PC            = regs.pc;
    A             = regs.a;
    X             = regs.x;
    Y             = regs.y;
    SP            = regs.sp;
    status.status = regs.p;

    m_isIrqMaskLatched  = false;
    m_isIrqSampledEarly = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryDispatchInterrupt
//
//  Checked at the instruction-loop boundary in Step. NMI edge takes
//  priority and is dispatched regardless of the I flag; IRQ is dispatched
//  only when (P & I) == 0, where I is the flag from before the last
//  instruction if that was CLI, SEI or PLP, and only when the line was low on
//  the second-to-last cycle of that instruction. On dispatch, both consume 7
//  cycles.
//
////////////////////////////////////////////////////////////////////////////////

bool Cpu6502::TryDispatchInterrupt (uint32_t & outCycles)
{
    // TryStepInterrupt performs the dispatch; this only publishes the cycle
    // cost, so `outCycles` is left alone when no interrupt was pending.
    bool  dispatched = TryStepInterrupt();



    if (dispatched)
    {
        outCycles      = static_cast<uint32_t> (m_lastCycles);
        m_totalCycles += outCycles;
    }

    return dispatched;
}




// TryStepInterrupt is defined inline in Cpu6502.h -- it runs once per
// instruction in the host slice loop, so its common (no-interrupt) path folds
// into the caller. TryDispatchInterrupt above is the Step()-path companion.





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchVector
//
//  Common 6502 interrupt prologue: push PCH, PCL, then status (with B
//  cleared for hardware IRQ/NMI, set for software BRK; U is always
//  set on the pushed copy). Sets I=1, then loads PC from the vector.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu6502::DispatchVector (Word vector, bool fromBrk)
{
    Byte    pStatus = 0;



    PushWord (PC, kPushCycle);

    pStatus  = status.status;
    pStatus |= kStatusAlwaysOneBit;

    if (fromBrk)
    {
        pStatus |= kStatusBreakBit;
    }
    else
    {
        pStatus &= static_cast<Byte> (~kStatusBreakBit);
    }

    PushByte (pStatus, kPushCycle + 2);

    status.flags.interruptDisable = 1;

    PC = ReadWord (vector, kVectorCycle);
}
