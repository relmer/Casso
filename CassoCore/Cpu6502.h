#pragma once

#include "Cpu.h"
#include "I6502DebugInfo.h"
#include "ICpu.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cpu6502
//
//  Concrete 6502-family CPU implementation that exposes the family-agnostic
//  ICpu strategy interface and the family-specific I6502DebugInfo
//  register-inspection interface. Inherits the existing Cpu execution core
//  unchanged — Cpu6502 is a thin adapter that adds:
//    - HRESULT-returning Reset/Step over Cpu's void surface
//    - SetInterruptLine + IRQ/NMI vectored dispatch state
//    - GetCycleCount accumulator (m_totalCycles)
//    - GetRegisters / SetRegisters debug accessors
//
////////////////////////////////////////////////////////////////////////////////

class Cpu6502 : public Cpu, public ICpu, public I6502DebugInfo
{
public:
                                  Cpu6502 ();
                                  ~Cpu6502 () override = default;

    // ICpu
    HRESULT                       Reset                  () override;
    HRESULT                       Step                   (uint32_t & outCycles) override;
    void                          SetInterruptLine       (CpuInterruptKind kind, bool asserted) override;
    void                          AssertInterruptLineAt  (CpuInterruptKind kind, uint64_t cycle) override;
    void                          ReleaseInterruptLineAt (CpuInterruptKind kind, uint64_t cycle) override;
    uint64_t                      GetCycleCount          () const override { return m_totalCycles; }

    // Cycle-counter mutators used by host wiring (e.g. EmuCpu, speaker
    // sample timing). The accumulator is shared with ICpu::GetCycleCount
    // and advances once per instruction at the post-StepOne rollup.
    void                          AddCycles          (Byte n) { m_totalCycles += n; }
    void                          ResetCycles        ()       { m_totalCycles = 0; m_busCycle = 0; m_irqPollCycle = 0; m_irqReleaseCycle = kNoIrqRelease; }
    uint64_t *                    GetCycleCounterPtr ()       { return &m_totalCycles; }

    // History's cycles: the cycle count plus a base that each power cycle
    // grows by the count at that moment, so they never go back. The base is
    // saved with the CPU's state. A state loaded into history counts from
    // the power-on before its save, so the base is raised to bring history's
    // cycles up to atLeast when they fall short of it.
    uint64_t                      GetHistoryCycleCount     () const { return m_cycleBase + m_totalCycles; }
    const uint64_t *              GetCycleBasePtr          () const { return &m_cycleBase; }
    void                          AdvanceHistoryCycleCount (uint64_t atLeast) { m_cycleBase = (GetHistoryCycleCount() < atLeast) ? atLeast - m_totalCycles : m_cycleBase; }

    // The cycle of the last memory access outside the direct-read pages. Unlike
    // m_totalCycles, which only advances at the post-StepOne rollup, this is
    // current to the access in progress, so a $C0Ex disk read uses the
    // rotational position at the access cycle rather than at the instruction
    // boundary.
    uint64_t *                    GetBusCyclePtr     ()       { return &m_busCycle; }

    // Sets the bus cycle to the instruction boundary, for a device that reads
    // the time between instructions: there it is otherwise the cycle of the
    // last access that went through the bus, which a watch on a page moves.
    void                          SyncBusCycle       ()       { m_busCycle = m_totalCycles; }

    // I6502DebugInfo
    Cpu6502Registers              GetRegisters     () const override;
    void                          SetRegisters     (const Cpu6502Registers & regs) override;

    // Test/debug helpers — not part of ICpu, used by CpuIrqTests to inspect
    // the latched interrupt line state independent of dispatch.
    bool                          IsIrqLineAsserted () const { return m_irqLine; }
    bool                          IsNmiLineAsserted () const { return m_nmiLine; }
    bool                          IsNmiPending      () const { return m_nmiPending; }

    // Host-loop interrupt poll for StepOne + AddCycles hosts (EmulatorShell's
    // slice loop, the headless RunCycles). Dispatches a pending NMI (edge,
    // always) or unmasked IRQ, recording the 7-cycle prologue as the
    // last-instruction cost WITHOUT advancing m_totalCycles -- the host's
    // AddCycles rollup owns that, exactly as for a real instruction. Returns
    // true when an interrupt was dispatched (host skips StepOne that step).
    //
    // An opcode watcher hears of the interrupt before it is taken (see
    // IOpcodeWatcher).
    //
    // Inlined: this runs once per instruction in the slice loop, and the
    // common path (no pending interrupt) is a few branch tests. Keeping it in
    // the header lets it fold into EmuCpu::StepOne and the loop; only the rare
    // dispatch path pays the out-of-line (virtual) DispatchVector call. It is
    // forced inline: left to the compiler it was called, and the linker kept
    // whichever object's copy it met first, so an unrelated edit could move
    // it far from the loop and change the loop's speed by 15%.
    //
    // The poll after CLI, SEI or PLP uses the I flag from before that
    // instruction; see Cpu::LatchIrqMask. RTI has no such delay.
    //
    // An IRQ asserted or released on a known cycle is taken only if the line
    // was low when the last instruction sampled it; see IsIrqPollDue.
    __forceinline bool            TryStepInterrupt()
    {
        bool  isIrqMasked = status.flags.interruptDisable != 0;



        //  A jammed CPU ignores interrupts; only a reset restarts it.
        if (m_isJammed)
        {
            return false;
        }

        if (m_isIrqMaskLatched)
        {
            isIrqMasked        = m_latchedIrqMask;
            m_isIrqMaskLatched = false;
        }

        if (m_nmiPending)
        {
            m_nmiPending = false;

            m_fetchObservers.ObserveInterrupt (PC, SP, true);
            ObserveInterrupt (CpuTrace::kIntrNmi);
            DispatchVector (nmiVector, false);

            m_lastCycles    = 7;
            m_lastPenalties = 0;
            return true;
        }

        if (!isIrqMasked && IsIrqPollDue())
        {
            m_fetchObservers.ObserveInterrupt (PC, SP, false);
            ObserveInterrupt (CpuTrace::kIntrIrq);
            DispatchVector (irqVector, false);

            m_lastCycles    = 7;
            m_lastPenalties = 0;
            return true;
        }

        return false;
    }

protected:
    // Returns true if a pending NMI or unmasked IRQ was dispatched. On
    // dispatch, sets outCycles = 7 and accumulates m_totalCycles.
    bool                          TryDispatchInterrupt (uint32_t & outCycles);

    // Pushes PC + status (with B/U bits set per `fromBrk`), sets I=1, and
    // loads PC from the indicated vector. Used by IRQ/NMI dispatch. Virtual so
    // the 65C02 core can additionally clear the decimal flag on entry.
    virtual void                  DispatchVector (Word vector, bool fromBrk);

    // Sets m_busCycle to the cycle of the memory access in progress. The
    // MemoryBusCpu read and write overrides call it before each bus access.
    void                          UpdateBusCycle ();

    // The CPU samples IRQ on the second-to-last cycle of an instruction. After
    // one that ends at a total of E cycles, that is cycle E - 2. The poll takes
    // an IRQ asserted on cycle F and released on cycle R if F <= E - 2 < R,
    // where F is the first cycle the line is low and R is the first cycle it is
    // high again. So the poll takes an IRQ that is released at the end of
    // either of the instruction's last two cycles, and misses one that is
    // asserted at the end of either of them.
    //
    // The line can be released and asserted again within an instruction. The
    // poll checks both assertions, and an instruction takes one interrupt.
    //
    // An IRQ asserted or released with no cycle is not sampled: the poll uses
    // the state of the line at the end of the instruction.
    //
    // After an NMOS branch taken within its page, the CPU sampled IRQ a cycle
    // earlier; see CpuOperations::ChargeBranchCycles.
    bool                          IsIrqPollDue() const
    {
        return (m_irqLine && IsAssertedBySample (m_irqPollCycle)) || IsReleasedIrqPollDue();
    }

    // The sample is on or after the assertion unless the total is one or two
    // less than `pollCycle`.
    //
    // Only those two totals are excluded, not every smaller one. A line that
    // is asserted when the cycle counter is zeroed is therefore never ignored
    // for longer than one instruction. The subtraction wraps for a
    // total at or past `pollCycle`, and for the 0 of an untimed assertion.
    bool                          IsAssertedBySample (uint64_t pollCycle) const
    {
        uint64_t  early = m_isIrqSampledEarly ? 1 : 0;



        return pollCycle + early - m_totalCycles - 1 >= kIrqPollCycles + early;
    }

    // The sample is ahead of the release when the total is less than two cycles
    // past it. The subtraction wraps for a total below m_irqReleaseCycle, which
    // it is after the cycle counter is zeroed, and for kNoIrqRelease.
    bool                          IsReleasedIrqPollDue() const
    {
        uint64_t  early = m_isIrqSampledEarly ? 1 : 0;



        return m_totalCycles - m_irqReleaseCycle < kIrqPollCycles + early && IsAssertedBySample (m_releasedPollCycle);
    }

protected:
    static constexpr Byte         kStatusBreakBit     = 0x10;
    static constexpr Byte         kStatusAlwaysOneBit = 0x20;

    // Cycles from an IRQ assertion to the end of the earliest instruction that
    // can be followed by the interrupt.
    static constexpr uint64_t     kIrqPollCycles      = 2;

    // m_irqReleaseCycle when the line has no timed release. No total is within
    // two cycles of it.
    static constexpr uint64_t     kNoIrqRelease       = UINT64_MAX / 2;

    bool      m_irqLine      = false;
    bool      m_nmiLine      = false;
    bool      m_nmiPending   = false;
    uint64_t  m_totalCycles  = 0;
    uint64_t  m_busCycle     = 0;
    uint64_t  m_cycleBase    = 0;     // the cycles counted before the last power cycle

    // The lowest total cycle count at which a poll can take the asserted IRQ,
    // or 0 if the cycle it was asserted on is unknown.
    uint64_t  m_irqPollCycle = 0;

    // The cycle on which the last timed release took effect, and the
    // m_irqPollCycle of the assertion that it ended.
    uint64_t  m_irqReleaseCycle   = kNoIrqRelease;
    uint64_t  m_releasedPollCycle = 0;
};
