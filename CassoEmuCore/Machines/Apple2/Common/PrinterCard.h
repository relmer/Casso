#pragma once

#include "Pch.h"

#include "Core/MemoryDevice.h"
#include "Devices/Printer/PrinterByteRing.h"
#include "Machines/Apple2/Common/PrinterCardRom.h"

struct DeviceConfig;

class MemoryBus;





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterCard
//
//  Generic parallel interface card claiming the slot's 16-byte I/O window
//  ($C080 + slot*$10; slot 1 -> $C090-$C09F). A write to +$0 latches a data
//  byte into the SPSC ring the presenter drains; every read returns a status
//  byte with the ready convention asserted. Reads are tolerant across the
//  window (drivers poke different offsets); writes above +$0 are ignored.
//
//  The ring is the machine's, set when the ImageWriter II is attached to
//  this card. With none set the connector is empty: the card reads busy and
//  drops what is written, as a card with no printer cable does.
//
//  The ready bit de-asserts within a high-water margin of the ring capacity
//  so a guest honoring the handshake stalls rather than overflowing when the
//  UI-thread drain is delayed (FR-002). In normal operation the drain keeps
//  the ring near-empty and ready stays asserted continuously.
//
//  When the card is disabled in machine config it is simply not attached, so
//  the slot presents today's empty-slot behavior (FR-001) -- the card never
//  needs to model the disabled case itself.
//
////////////////////////////////////////////////////////////////////////////////

class PrinterCard : public MemoryDevice
{
public:
    static constexpr Word   kSlotIoBase   = 0xC080;
    static constexpr Word   kSlotIoStride = 0x10;
    static constexpr Word   kSlotIoSize   = 0x10;

    static constexpr Word   kDataOffset   = 0x0;   // +$0 write: data latch
    static constexpr Word   kStatusOffset = 0x1;   // +$1 read:  status

    // Ready value locked from the Print Shop capture (R-001/T011): its
    // Grappler+ driver probes (status & $07) == $03 before sending a single
    // byte -- Centronics SELECT/FAULT# high with PAPER-OUT low -- while our
    // firmware and the Apple II Parallel driver poll bit 7 set. $83 serves
    // all three; the old $FF guess failed the Grappler+ probe (its bit 2 --
    // paper out -- must be CLEAR).
    static constexpr Byte   kStatusReady  = 0x83;
    static constexpr Byte   kStatusBusy   = 0x00;

    // Ready de-asserts once free ring space drops to this margin.
    static constexpr uint32_t   kReadyHighWater = 256;

    explicit PrinterCard (int slot);

    static unique_ptr<MemoryDevice> Create (const DeviceConfig & config, MemoryBus & bus);

    Byte  Read     (Word address) override;
    void  Write    (Word address, Byte value) override;
    Word  GetStart () const override { return m_ioStart; }
    Word  GetEnd   () const override { return m_ioEnd; }
    void  Reset    () override;

    // The ring the printer drains, or null for an empty connector. Caller
    // owned; it outlives the card.
    void              SetByteRing (PrinterByteRing * ring) { m_ring = ring; }
    PrinterByteRing * GetByteRing () const                 { return m_ring; }

    // FR-020: true once the guest first writes a data byte. The host reveals
    // the panel on the rising edge.
    bool HasBeenTouched() const { return m_everTouched; }

    int  GetSlot() const { return m_slot; }

    // Whether the card takes a byte now: a printer is attached, and its ring
    // has more free space than the margin.
    bool IsReady() const;

    // The card's page at $Cn00-$CnFF.
    PrinterCardRom & GetRom() { return m_rom; }

private:
    Byte ReadStatus() const;

    int               m_slot        = 0;
    Word              m_ioStart     = 0;
    Word              m_ioEnd       = 0;
    bool              m_everTouched = false;
    PrinterByteRing * m_ring        = nullptr;
    PrinterCardRom    m_rom;
};
