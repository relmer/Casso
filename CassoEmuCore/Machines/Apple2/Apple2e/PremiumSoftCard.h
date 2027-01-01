#pragma once

#include "Pch.h"

#include "Core/IMachineState.h"
#include "Core/IParallelProcessor.h"
#include "Core/IWatchSink.h"
#include "Core/MemoryBus.h"
#include "Debugger/IDiagnosticsProvider.h"
#include "IZ80Bus.h"
#include "Z80/CpuZ80.h"

class Apple2eMmu;
class Prng;





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard
//
//  The Microsoft Premium SoftCard IIe, a card for the auxiliary slot with a
//  Z80B, 64 KB, and an 80-column display. The 64 KB is the //e's auxiliary
//  memory. Until a program writes to $C07E, the //e works as it does with
//  Apple's extended 80-column card.
//
//  The Z80 runs at the same time as the 6502, and can access only the card's
//  memory. For a command to the Apple, CP/M stores the command in that memory
//  and loads the I register with bit 7 set, which stops the Z80. A 6502 program
//  polls I, runs the command, and starts the Z80 again.
//
//  The register at $C07E:
//
//    bit 0   clear, the Z80 is in reset
//    bit 2   set, address bit 15 is inverted for the 6502, so that it can copy
//            to the Z80's address 0 at $8000 and not in the 6502's zero page
//    bit 6   set, the Z80 runs. The 6502 reads the Z80's I register at every
//            auxiliary address except the text page, and its writes are lost
//
//  The text page is the card's display memory, which the 6502 accesses at any
//  time. The Z80's $0400-$07FF is other memory, at $8400-$87FF with bit 2 set.
//
//  The register isn't in Microsoft's manual. The bits are from the 6502 and Z80
//  code on the CP/M disks for the card. The manual has the Z80's rate only as
//  three times the first SoftCard's, and the part is rated for 6 MHz.
//
//  The auxiliary slot has no reset line, so only a power cycle clears the
//  register.
//
////////////////////////////////////////////////////////////////////////////////

class PremiumSoftCard : public IIoAccessObserver, public IParallelProcessor, public IZ80Bus, public IMachineState, public IDiagnosticsProvider
{
public:
    static constexpr Word      kRegisterAddress = 0xC07E;
    static constexpr Byte      kNotReset        = 0x01;
    static constexpr Byte      kInvertAddress   = 0x04;
    static constexpr Byte      kRun             = 0x40;
    static constexpr uint32_t  kClockHz         = 6'000'000;

    // True for the Z80's memory under the text page.
    static bool            IsUnderText          (Word address) { return address >= kTextFirst && address < kTextFirst + kTextSize; }

    PremiumSoftCard (uint32_t machineClockHz, MemoryBus & bus, Apple2eMmu & mmu);

    // IIoAccessObserver
    bool                   OnIoAccess           (Word address, bool isWrite, Byte value, Byte & outValue) override;

    // IParallelProcessor
    void                   Advance              (uint32_t machineCycles) override;
    bool                   IsDue                () const override { return m_isRunning && m_credit > 0; }
    void                   Step                 () override;
    IZ80DebugInfo        & GetZ80               () override { return m_cpu; }

    // IZ80Bus
    Byte                   ReadMemory           (Word address) override;
    void                   WriteMemory          (Word address, Byte value) override;

    // The debugger's reads and writes of the Z80's memory, which the watch
    // sink doesn't receive.
    Byte                   PeekMemory           (Word address) override { return *GetMemory (address); }
    void                   PokeMemory           (Word address, Byte value);
    Byte                   ReadPort             (Word port) override;
    void                   WritePort            (Word port, Byte value) override;
    Byte                   AcknowledgeInterrupt () override { return kUndrivenByte; }

    void                   PowerCycle           (Prng & prng);

    // IMachineState: the register, the Z80, the time it hasn't run for yet, the
    // counts, and its $0400-$07FF. The rest of its memory is in the MMU's section.
    HRESULT                SaveState            (StateWriter & writer) const override;
    HRESULT                LoadState            (StateReader & reader) override;

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('P', 'S', 'C', ' ');
    static constexpr uint16_t  kStateVersion = 2;

    // IDiagnosticsProvider
    std::string            GetDiagnosticsId     () const override { return "premium-softcard"; }
    std::string            GetDiagnosticsTitle  () const override { return "Premium SoftCard IIe"; }
    void                   GetDiagnostics       (DiagnosticsSnapshot & snapshot) const override;
    void                   AddIoRegisters       (std::vector<DiagnosticsIoRegister> & registers) const override;

    //  "6502" or "65C02", the Apple's processor in the panel.
    void                   Set6502Name          (const std::string & name) { m_name6502 = name; }

    Byte                   GetRegister          () const { return m_register; }

    // False in reset, with bit 6 clear, and from a request until the 6502's
    // next write to the register.
    bool                   IsRunning            () const { return m_isRunning; }

    const IZ80DebugInfo  & GetZ80               () const { return m_cpu; }

    // The debugger's watch: the sink receives the Z80's accesses to the pages
    // marked. A null sink ends the watch.
    void                   SetWatch             (IWatchSink * sink, const std::array<bool, 0x100> & pages);

    // Another sink for the same pages, for a replay of history.
    void                   SetWatchSink         (IWatchSink * sink) { m_watchSink = sink; }
    IWatchSink           * GetWatchSink         () const            { return m_watchSink; }

    // The Z80's address of the memory at a cell of the 6502's page tables;
    // false when the cell isn't in the Z80's memory.
    bool                   TryGetZ80Address     (const Byte * cell, Word & address) const;

private:
    void                   SetRegister          (Byte value);
    void                   ResetZ80             ();
    Byte                 * GetMemory            (Word address);

    static constexpr Byte      kUndrivenByte  = 0xFF;
    static constexpr Byte      kRequest       = 0x80;   // in I
    static constexpr size_t    kMemorySize    = 0x10000;
    static constexpr uint16_t  kCountsVersion = 2;
    static constexpr Word      kTextFirst     = 0x0400;
    static constexpr Word      kTextSize      = 0x0400;
    static constexpr Word      kHiResFirst    = 0x2000;
    static constexpr Word      kHiResLast     = 0x5FFF;

    // More T-states than any instruction takes.
    static constexpr int64_t  kMostTStates  = 64;

    // The most machine cycles in one step of the machine.
    static constexpr int64_t  kMostCycles   = 0xFF;

    MemoryBus     & m_bus;
    Apple2eMmu    & m_mmu;
    uint32_t        m_machineClockHz = 0;
    vector<Byte>    m_underText;                        // The Z80's $0400-$07FF
    Byte            m_register       = 0;
    Byte            m_interruptPage  = 0;               // I, as of the last instruction
    bool            m_isRunning      = false;
    std::string     m_name6502       = "6502";

    // Since power-on, for the panel.
    uint64_t        m_startCount       = 0;
    uint64_t        m_instructionCount = 0;

    // Time that the Z80 hasn't run for yet, in units of 1 / (kClockHz *
    // m_machineClockHz) of a second.
    int64_t         m_credit         = 0;
    CpuZ80          m_cpu;

    IWatchSink                 * m_watchSink    = nullptr;
    std::array<bool, 0x100>      m_watchedPages = {};
};
