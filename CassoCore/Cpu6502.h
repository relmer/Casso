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
    HRESULT                       Reset            () override;
    HRESULT                       Step             (uint32_t & outCycles) override;
    void                          SetInterruptLine (CpuInterruptKind kind, bool asserted) override;
    uint64_t                      GetCycleCount    () const override { return m_totalCycles; }

    // Cycle-counter mutators used by host wiring (e.g. EmuCpu, speaker
    // sample timing). The accumulator is shared with ICpu::GetCycleCount
    // and advances once per instruction at the post-StepOne rollup.
    void                          AddCycles          (Byte n) { m_totalCycles += n; }
    void                          ResetCycles        ()       { m_totalCycles = 0; m_busCycle = 0; }
    uint64_t *                    GetCycleCounterPtr ()       { return &m_totalCycles; }

    // History's cycles: the cycle count plus a base that each power cycle
    // grows by the count at that moment, so they never go back. The base is
    // saved with the CPU's state. A state loaded into history counts from
    // the power-on before its save, so the base is raised to bring history's
    // cycles up to atLeast when they fall short of it.
    uint64_t                      GetHistoryCycleCount     () const { return m_cycleBase + m_totalCycles; }
    const uint64_t *              GetCycleBasePtr          () const { return &m_cycleBase; }
    void                          AdvanceHistoryCycleCount (uint64_t atLeast) { m_cycleBase = (GetHistoryCycleCount() < atLeast) ? atLeast - m_totalCycles : m_cycleBase; }

    // Issue #67: sub-instruction bus-cycle estimate. Unlike m_totalCycles
    // (which only advances at the post-StepOne rollup), this is current to
    // the in-flight memory access, so a $C0Ex disk read sees rotational
    // position at the access cycle rather than the instruction boundary.
    // Matches AppleWin attributing the disk update to the exact bus cycle.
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
    // common path (no pending interrupt) is two branch tests. Keeping it in
    // the header lets it fold into EmuCpu::StepOne and the loop; only the rare
    // dispatch path pays the out-of-line (virtual) DispatchVector call. It is
    // forced inline: left to the compiler it was called, and the linker kept
    // whichever object's copy it met first, so an unrelated edit could move
    // it far from the loop and change the loop's speed by 15%.
    __forceinline bool            TryStepInterrupt()
    {
        //  A jammed CPU ignores interrupts; only a reset restarts it.
        if (m_isJammed)
        {
            return false;
        }

        if (m_nmiPending)
        {
            m_nmiPending = false;

            m_fetchObservers.ObserveInterrupt (PC, SP);
            m_trace.MarkInterrupt (CpuTrace::kIntrNmi);
            DispatchVector (nmiVector, false);

            m_lastCycles    = 7;
            m_lastPenalties = 0;
            return true;
        }

        if (m_irqLine && status.flags.interruptDisable == 0)
        {
            m_fetchObservers.ObserveInterrupt (PC, SP);
            m_trace.MarkInterrupt (CpuTrace::kIntrIrq);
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

    // Issue #67: refresh m_busCycle to the cycle of the in-flight memory
    // access. Called from the MemoryBusCpu read/write override so the disk
    // catch-up sees sub-instruction rotational position.
    void                          UpdateBusCycle ();

protected:
    static constexpr Byte         kStatusBreakBit     = 0x10;
    static constexpr Byte         kStatusAlwaysOneBit = 0x20;

    bool      m_irqLine     = false;
    bool      m_nmiLine     = false;
    bool      m_nmiPending  = false;
    uint64_t  m_totalCycles = 0;
    uint64_t  m_busCycle    = 0;
    uint64_t  m_cycleBase   = 0;     // the cycles counted before the last power cycle
};
