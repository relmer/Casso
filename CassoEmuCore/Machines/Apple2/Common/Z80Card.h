#pragma once

#include "Pch.h"

#include "Core/ICoprocessor.h"
#include "Core/IMachineState.h"
#include "Core/MemoryDevice.h"
#include "Debugger/IDiagnosticsProvider.h"
#include "IZ80Bus.h"
#include "Z80/CpuZ80.h"

class MemoryBus;

struct DeviceConfig;
struct DiagnosticsGroup;





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Card
//
//  A Z80 on the Apple's bus: the Microsoft SoftCard, and the Z80 of the Applied
//  Engineering boards for the //c. A write to the control page by either
//  processor stops it and runs the other one. For a SoftCard the page is its
//  slot's $Cn00-$CnFF.
//
//  The card has no ROM and no registers, so a read of its page returns what an
//  empty slot does, and doesn't switch processors. The Z80 accesses the Apple's
//  memory and I/O through the same bus as the 6502, at the addresses in
//  Z80AddressMap. As shipped, the card doesn't connect the Apple's interrupts
//  to the Z80, so they are pending until the 6502 runs again.
//
//  The Z80 runs two T-states in each of the Apple's cycles, 2.041 MHz. An
//  instruction with an odd number of T-states has one left over. On a SoftCard
//  it counts toward the next instruction. On a Z-RAM it's dropped.
//
////////////////////////////////////////////////////////////////////////////////

class Z80Card : public MemoryDevice, public ICoprocessor, public IZ80Bus, public IMachineState, public IDiagnosticsProvider
{
public:
    enum class OddTState
    {
        kCounted,
        kDropped,
    };

    static constexpr Word       kPageSize        = 0x100;
    static constexpr int        kDefaultSlot     = 4;
    static constexpr uint32_t   kTStatesPerCycle = 2;

    Z80Card (int slot, MemoryBus & bus, OddTState oddTState);

    static unique_ptr<MemoryDevice>  Create (const DeviceConfig & config, MemoryBus & bus);

    // MemoryDevice
    Byte                   Read                 (Word address) override;
    void                   Write                (Word address, Byte value) override;
    Word                   GetStart             () const override { return m_start; }
    Word                   GetEnd               () const override { return (Word) (m_start + kPageSize - 1); }

    // MemoryDevice and ICoprocessor
    void                   Reset                () override;

    // ICoprocessor
    bool                   IsActive             () const override { return m_isActive; }
    uint32_t               Step                 () override;
    IZ80DebugInfo        & GetZ80               () override { return m_cpu; }

    // IZ80Bus
    Byte                   ReadMemory           (Word address) override;
    void                   WriteMemory          (Word address, Byte value) override;
    Byte                   PeekMemory           (Word address) override;
    Byte                   ReadPort             (Word port) override;
    void                   WritePort            (Word port, Byte value) override;
    Byte                   AcknowledgeInterrupt () override { return kUndrivenByte; }

    // IMachineState: which processor runs, the T-state left over, the counts,
    // and the Z80.
    HRESULT                SaveState            (StateWriter & writer) const override;
    HRESULT                LoadState            (StateReader & reader) override;

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('Z', '8', '0', 'C');
    static constexpr uint16_t  kStateVersion = 2;

    // IDiagnosticsProvider, for a SoftCard. A Z-RAM's panel has a group with
    // the same rows.
    std::string            GetDiagnosticsId     () const override { return "softcard"; }
    std::string            GetDiagnosticsTitle  () const override { return "Z-80 SoftCard"; }
    void                   GetDiagnostics       (DiagnosticsSnapshot & snapshot) const override;
    void                   AddIoRegisters       (std::vector<DiagnosticsIoRegister> & registers) const override;

    DiagnosticsGroup       MakeProcessorGroup   () const;

    //  "6502" or "65C02", the Apple's processor in the panel.
    void                   Set6502Name          (const std::string & name) { m_name6502 = name; }

    int                    GetSlot              () const { return m_slot; }
    const IZ80DebugInfo  & GetZ80               () const { return m_cpu; }

private:
    static constexpr Byte      kUndrivenByte  = 0xFF;
    static constexpr uint16_t  kCountsVersion = 2;

    MemoryBus  & m_bus;
    int          m_slot      = 0;
    Word         m_start     = 0;
    OddTState    m_oddTState = OddTState::kCounted;
    uint32_t     m_remainder = 0;   // T-states that don't fill a machine cycle yet
    bool         m_isActive  = false;
    std::string  m_name6502  = "6502";

    // Since the last reset, for the panel.
    uint64_t     m_turnCount        = 0;
    uint64_t     m_instructionCount = 0;

    CpuZ80       m_cpu;
};
