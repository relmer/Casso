#pragma once

#include "Pch.h"
#include "Cpu6502.h"
#include "IMachineState.h"
#include "MemoryBus.h"
#include "RamPages.h"

class Prng;





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryBusCpu
//
//  Concrete Cpu6502 strategy that routes ReadByte/WriteByte through the
//  emulator MemoryBus instead of the inherited Cpu::memory[] array. The
//  Cpu::memory[] vector is registered as the default RAM backing for the
//  bus's $00-$BF page table at construction time, keeping PeekByte /
//  PokeByte / GetMemory() coherent with bus-routed accesses.
//
//  Used by EmuCpu via std::unique_ptr<ICpu>; EmulatorShell holds the
//  EmuCpu wrapper and never sees this type directly.
//
////////////////////////////////////////////////////////////////////////////////

class MemoryBusCpu : public Cpu6502, public IMachineState
{
public:
    explicit MemoryBusCpu (MemoryBus & memoryBus);

    Byte    ReadByteSlow     (Word address) override;
    void    WriteByte        (Word address, Byte value) override;
    void    WritePushed      (Word address, Byte value) override;
    Word    ReadWord         (Word address) override;
    void    WriteWord        (Word address, Word value) override;

    // Where every read and write the CPU itself makes is reported, for the
    // heat map; null for nowhere. Reads reach here only from pages off the
    // inline read table, so the bus must put every page on its watched path.
    void          SetAccessSink (IWatchSink * sink) { m_accessSink = sink; }
    IWatchSink  * GetAccessSink () const            { return m_accessSink; }

    // Randomize main RAM from the shared Prng (DRAM power-on simulation),
    // set initial register state and load PC from the reset vector via the
    // bus. Uses the same Prng as PowerCycle so the deterministic-seed knob
    // (and the per-boot seed log) cover the cold-init path too.
    void    InitForEmulation (Prng & prng);

    //  Each opcode's instruction length, from this CPU's instruction set.
    std::array<uint8_t, 256>  MakeOpcodeLengths () const;

    // Phase 4 split-reset (FR-034 / FR-035).
    //
    // SoftReset matches the //e CPU's reaction to /RESET: I=1, SP=0xFD,
    // PC re-loaded from $FFFC. A/X/Y and DRAM are preserved.
    //
    // PowerCycle re-seeds the inherited Cpu::memory[] from the shared
    // Prng (deterministic stand-in for indeterminate DRAM at power-on),
    // zeros A/X/Y, clears the cycle counter, then performs the SoftReset
    // register/PC initialization.
    void    SoftReset  ();
    void    PowerCycle (Prng & prng);

    // IMachineState: registers, interrupt lines, cycle counters, the last
    // instruction's cost and branch, and the RAM this CPU backs ($0000-$BFFF,
    // main RAM wherever no MMU re-points those pages). The instruction table,
    // trace ring and opcode watch are not state.
    HRESULT SaveState  (StateWriter & writer) const override;
    HRESULT LoadState  (StateReader & reader) override;

    // The section without the RAM, for a CPU whose memory is all on its
    // bus, such as a drive's: a version's registers, lines, counters and
    // last instruction.
    void    SaveRegisters (StateWriter & writer) const;
    void    LoadRegisters (StateReader & reader, uint16_t version);

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('C', 'P', 'U', ' ');
    static constexpr uint16_t  kStateVersion = 5;
    static constexpr size_t    kStateRamSize = 0xC000;

private:
    //  The accesses while an access sink is set.
    Byte          ReadReported  (Word address);
    void          WriteReported (Word address, Byte value);

    void          SaveIrqTiming (StateWriter & writer) const;
    void          LoadIrqTiming (StateReader & reader, uint16_t version);

    MemoryBus   & m_memoryBus;
    RamPages      m_pages;                  // marks memory[]'s written pages; see RamPages
    IWatchSink  * m_accessSink = nullptr;
};
