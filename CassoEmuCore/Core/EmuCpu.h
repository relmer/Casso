#pragma once

#include "Pch.h"
#include "Cpu6502.h"
#include "ICpu.h"
#include "MemoryBus.h"
#include "MemoryBusCpu.h"
#include "IMachineState.h"

class Prng;
class VideoTiming;
class ICycleSink;





////////////////////////////////////////////////////////////////////////////////
//
//  EmuCpu
//
//  Strategy-holder over an ICpu instance. Owns std::unique_ptr<ICpu>
//  (defaulting to a MemoryBusCpu wired to the supplied MemoryBus) and
//  exposes the legacy 6502-flavoured surface that EmulatorShell + tests
//  depend on as forwarders. Future CPU strategies (65C02, fake CPUs for
//  unit tests) plug in via the ICpu-accepting constructor without
//  changing any caller.
//
//  Per FR-030 (CPU strategy abstraction) and the Phase 1 design in
//  specs/004-apple-iie-fidelity.
//
////////////////////////////////////////////////////////////////////////////////

class EmuCpu : public IMachineState
{
public:
    // Default: construct an internal MemoryBusCpu bound to `memoryBus`.
    explicit EmuCpu (MemoryBus & memoryBus);

    // Strategy-injection constructor. Caller supplies the CPU; EmuCpu does
    // not know how it was wired. The instance MUST also be a Cpu6502 so
    // the 6502-specific debug surface (PeekByte/PokeByte/GetMemory/...) can
    // continue to be served. Asserts on a non-6502 strategy.
    EmuCpu (MemoryBus & memoryBus, std::unique_ptr<ICpu> cpu);

    ~EmuCpu () = default;

    // Strategy access — for callers that want to talk to the CPU directly
    // through one of the contracts.
    ICpu           * GetCpu     () { return m_cpu.get (); }
    const ICpu     * GetCpu     () const { return m_cpu.get (); }
    Cpu6502        * GetCpu6502 () { return m_cpu6502; }
    const Cpu6502  * GetCpu6502 () const { return m_cpu6502; }

    // ICpu surface
    HRESULT          Reset            ()                 { return m_cpu->Reset (); }
    HRESULT          Step             (uint32_t & cyc)   { return m_cpu->Step (cyc); }
    void             SetInterruptLine (CpuInterruptKind k, bool a) { m_cpu->SetInterruptLine (k, a); }
    uint64_t         GetCycleCount    () const           { return m_cpu->GetCycleCount (); }

    // Cycle counter pass-through (Cpu6502 hosts the accumulator)
    uint64_t          GetTotalCycles       () const  { return m_cpu6502->GetCycleCount (); }
    void              ResetCycles          ()        { m_cpu6502->ResetCycles (); }
    uint64_t        * GetCycleCounterPtr   ()        { return m_cpu6502->GetCycleCounterPtr (); }
    uint64_t          GetHistoryCycles     () const  { return m_cpu6502->GetHistoryCycleCount(); }
    const uint64_t  * GetCycleBasePtr      () const  { return m_cpu6502->GetCycleBasePtr(); }
    void              AdvanceHistoryCycles (uint64_t atLeast) { m_cpu6502->AdvanceHistoryCycleCount (atLeast); }
    uint64_t        * GetBusCyclePtr       ()        { return m_cpu6502->GetBusCyclePtr (); }
    void              SyncBusCycle         ()        { m_cpu6502->SyncBusCycle(); }
    void              AddCycles            (Byte n);

    // Phase 5 / FR-033. Optional sink ticked once per AddCycles call so
    // the //e video timing model stays phase-locked to CPU progress.
    // Null-safe: ][/][+ or unit tests that do not need a video timer
    // simply leave it unset and AddCycles becomes a single forwarder.
    void             SetVideoTiming      (VideoTiming * vt)  { m_videoTiming = vt; }
    VideoTiming *    GetVideoTiming      () const            { return m_videoTiming; }

    // //c mouse sink: an optional second per-AddCycles sink for devices that
    // must observe CPU progress between bus accesses (the IOU mouse's
    // VBL-edge + paced movement interrupts). Null-safe like the video sink.
    void             SetCycleSink        (ICycleSink * sink) { m_cycleSink = sink; }

    // 6502 execution surface. StepOne polls the interrupt lines first (
    // the //c mouse/VBL IRQs are the first hardware sources asserted through
    // InterruptController): a pending NMI / unmasked IRQ dispatches its
    // 7-cycle vector prologue INSTEAD of an opcode fetch, reported through
    // GetLastInstructionCycles so the StepOne+AddCycles hosts (EmulatorShell
    // slice loop, headless RunCycles) account for it exactly like an
    // instruction. Machines with no asserted sources take the fast path.
    void             StepOne                  ()
    {
        if (!m_cpu6502->TryStepInterrupt())
        {
            m_cpu6502->StepOne();
        }
    }

    Byte             GetLastInstructionCycles () const                        { return m_cpu6502->GetLastInstructionCycles (); }
    Byte             GetLastPenalties         () const                        { return m_cpu6502->GetLastPenalties (); }
    bool             TryGetLastBranch         (Word & from) const             { return m_cpu6502->TryGetLastBranch (from); }
    bool             TryGetLastBranchTarget   (Word & to) const               { return m_cpu6502->TryGetLastBranchTarget (to); }

    // Interrupt-aware companion to StepOne; see Cpu6502::TryStepInterrupt.
    bool             TryStepInterrupt() { return m_cpu6502->TryStepInterrupt(); }

    // Execution trace (--trace switch). Forwarded to the underlying 6502.
    void               EnableTrace       (size_t capacity)  { m_cpu6502->GetTrace().Enable (capacity); }
    bool               IsTraceEnabled    () const           { return m_cpu6502->GetTrace().IsEnabled(); }
    void               GetTracePcs       (std::vector<Word> & outPcs) const { m_cpu6502->GetTrace().GetPcs (outPcs); }
    void               GetTraceSteps     (std::vector<CpuTraceStep> & outSteps) const { m_cpu6502->GetTrace().GetSteps (outSteps); }
    const Microcode  * GetInstructionSet () const        { return m_cpu6502->GetInstructionSet (); }
    uint64_t           GetTraceCount     () const           { return m_cpu6502->GetTrace().GetCount(); }
    HRESULT          DumpTraceToFile (const std::wstring & path,
                                      const std::string  & preamble,
                                      const std::function<void (uint64_t, uint64_t)> & onProgress) const
                                                        { return m_cpu6502->GetTrace().DumpToFile (path, preamble, onProgress); }

    // True once an NMOS JAM opcode has halted the CPU, until a reset.
    bool             IsJammed   () const  { return m_cpu6502->IsJammed(); }

    // 6502 register accessors
    Word             GetPC      () const  { return m_cpu6502->GetPC (); }
    void             SetPC      (Word pc) { m_cpu6502->SetPC (pc); }
    Byte             GetA       () const  { return m_cpu6502->GetA (); }
    Byte             GetX       () const  { return m_cpu6502->GetX (); }
    Byte             GetY       () const  { return m_cpu6502->GetY (); }
    Byte             GetSP      () const  { return m_cpu6502->GetSP (); }

    // The address of the instruction executing, for a device that reports
    // which instruction touched it (Cpu::GetInstructionStartPtr).
    const Word *     GetInstructionStartPtr () const { return m_cpu6502->GetInstructionStartPtr(); }

    // 6502 memory surface
    Byte             PeekByte   (Word address) const            { return m_cpu6502->PeekByte (address); }
    void             PokeByte   (Word address, Byte value)      { m_cpu6502->PokeByte (address, value); m_memoryBus.MarkPointerWritten (m_cpu6502->GetMemory() + address); }
    Word             PeekWord   (Word address) const            { return m_cpu6502->PeekWord (address); }
    const Byte *     GetMemory  () const                        { return m_cpu6502->GetMemory (); }

    // Bus-routed accessors. Forwarded directly to MemoryBus so callers
    // observe the same I/O dispatch the CPU sees during Step. (Cpu's own
    // ReadByte/WriteByte are protected and intentionally inaccessible.)
    Byte             ReadByte   (Word address)                  { return m_memoryBus.ReadByte (address); }
    void             WriteByte  (Word address, Byte value)      { m_memoryBus.WriteByte (address, value); }
    Word             ReadWord   (Word address);
    void             WriteWord  (Word address, Word value);

    // Power-on initialization (DRAM randomization from the shared Prng +
    // reset-vector fetch). No-op if the strategy is not a MemoryBusCpu.
    void             InitForEmulation (Prng & prng);

    // Phase 4 split-reset (FR-034 / FR-035). Forwarded to the underlying
    // MemoryBusCpu when present; no-op if the strategy is some other ICpu.
    void             SoftReset  ();
    void             PowerCycle (Prng & prng);

    // IMachineState, forwarded to the strategy. EmuCpu holds no state of its
    // own; a strategy without state support fails with E_NOTIMPL.
    HRESULT          SaveState  (StateWriter & writer) const override;
    HRESULT          LoadState  (StateReader & reader) override;

private:
    MemoryBus &              m_memoryBus;
    std::unique_ptr<ICpu>    m_cpu;
    Cpu6502 *                m_cpu6502     = nullptr;
    VideoTiming *            m_videoTiming = nullptr;
    ICycleSink *             m_cycleSink   = nullptr;
    IMachineState *          m_cpuState    = nullptr;
};
