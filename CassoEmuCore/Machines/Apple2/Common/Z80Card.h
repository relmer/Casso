#pragma once

#include "Pch.h"

#include "Core/ICoprocessor.h"
#include "Core/MemoryDevice.h"
#include "IZ80Bus.h"
#include "Z80/CpuZ80.h"

class MemoryBus;

struct DeviceConfig;





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Rate
//
//  A Z80's speed against the Apple's: tStates of its clock in cycles of the
//  Apple's. With isAligned, each instruction starts at the start of an Apple
//  cycle, so its time is rounded up to whole cycles. Otherwise the part of a
//  cycle that's left over counts toward the next instruction.
//
////////////////////////////////////////////////////////////////////////////////

struct Z80Rate
{
    uint32_t    tStates   = 1;
    uint32_t    cycles    = 1;
    bool        isAligned = false;
};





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
////////////////////////////////////////////////////////////////////////////////

class Z80Card : public MemoryDevice, public ICoprocessor, public IZ80Bus
{
public:
    static constexpr Word       kPageSize     = 0x100;
    static constexpr int        kDefaultSlot  = 4;
    static constexpr Z80Rate    kSoftCardRate = { 2, 1, false };    // 2.041 MHz

    Z80Card (int slot, MemoryBus & bus, const Z80Rate & rate);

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

    // IZ80Bus
    Byte                   ReadMemory           (Word address) override;
    void                   WriteMemory          (Word address, Byte value) override;
    Byte                   ReadPort             (Word port) override;
    void                   WritePort            (Word port, Byte value) override;
    Byte                   AcknowledgeInterrupt () override { return kUndrivenByte; }

    int                    GetSlot              () const { return m_slot; }
    const IZ80DebugInfo  & GetZ80               () const { return m_cpu; }

private:
    static constexpr Byte    kUndrivenByte = 0xFF;

    MemoryBus  & m_bus;
    int          m_slot      = 0;
    Word         m_start     = 0;
    Z80Rate      m_rate;
    uint32_t     m_remainder = 0;   // time that doesn't fill a machine cycle yet, in units of 1/tStates of one
    bool         m_isActive  = false;
    CpuZ80       m_cpu;
};
