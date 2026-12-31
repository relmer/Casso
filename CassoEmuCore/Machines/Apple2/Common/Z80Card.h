#pragma once

#include "Pch.h"

#include "Core/ICoprocessor.h"
#include "Core/IMachineState.h"
#include "Core/MemoryDevice.h"
#include "IZ80Bus.h"
#include "Z80/CpuZ80.h"

class MemoryBus;

struct DeviceConfig;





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

class Z80Card : public MemoryDevice, public ICoprocessor, public IZ80Bus, public IMachineState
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

    // IMachineState: which processor runs, the T-state left over, and the Z80.
    HRESULT                SaveState            (StateWriter & writer) const override;
    HRESULT                LoadState            (StateReader & reader) override;

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('Z', '8', '0', 'C');
    static constexpr uint16_t  kStateVersion = 1;

    int                    GetSlot              () const { return m_slot; }
    const IZ80DebugInfo  & GetZ80               () const { return m_cpu; }

private:
    static constexpr Byte    kUndrivenByte = 0xFF;

    MemoryBus  & m_bus;
    int          m_slot      = 0;
    Word         m_start     = 0;
    OddTState    m_oddTState = OddTState::kCounted;
    uint32_t     m_remainder = 0;   // T-states that don't fill a machine cycle yet
    bool         m_isActive  = false;
    CpuZ80       m_cpu;
};
