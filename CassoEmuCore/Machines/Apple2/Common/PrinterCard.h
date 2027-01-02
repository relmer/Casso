#pragma once

#include "Pch.h"

#include "Core/IMachineState.h"
#include "Core/MemoryDevice.h"
#include "Debugger/IDiagnosticsProvider.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Devices/Printer/PrinterByteRing.h"
#include "Machines/Apple2/Common/PrinterCardRom.h"
#include "Shell/HostInputGate.h"

struct DeviceConfig;

class ICommEventSink;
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

class PrinterCard : public MemoryDevice, public IDiagnosticsProvider, public IMachineState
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

    //  A path in CASSO_PRINTER_TEXT makes the card keep a text copy of what
    //  the guest prints, for reading a program's output back.
    static constexpr const char *  kTextPathVariable = "CASSO_PRINTER_TEXT";

    static unique_ptr<MemoryDevice> Create (const DeviceConfig & config, MemoryBus & bus);

    Byte  Read      (Word address) override;
    bool  TryPeekIo (Word address, Byte & value) override { (void) address; value = ReadStatus(); return true; }
    void  Write     (Word address, Byte value) override;
    Word  GetStart  () const override { return m_ioStart; }
    Word  GetEnd    () const override { return m_ioEnd; }
    void  Reset     () override;

    // The ring the printer drains, or null for an empty connector. Caller
    // owned; it outlives the card.
    void              SetByteRing (PrinterByteRing * ring) { m_ring = ring; m_isAttached = ring != nullptr; }
    PrinterByteRing * GetByteRing () const                 { return m_ring; }

    // FR-020: true once the guest first writes a data byte. The host reveals
    // the panel on the rising edge.
    bool HasBeenTouched() const { return m_everTouched; }

    int  GetSlot() const { return m_slot; }

    // The debugger's device log: each data byte the guest writes goes to
    // `sink`, or nowhere when it is null.
    void SetCommEventSink (ICommEventSink * sink) { m_commSink = sink; }

    // While muted, a data byte the guest writes reaches neither the printer
    // nor the text copy. Reverse execution mutes it during a replay.
    void SetMuted (bool isMuted) { m_isMuted = isMuted; }
    bool IsMuted  () const       { return m_isMuted; }

    // Reverse execution: the journal for a status byte that differs from the
    // last one read, and the gate that indicates whether the machine is behind
    // live, where a read returns the journaled status. ApplyInput takes a
    // journaled status in a replay.
    void SetInputJournal  (InputJournal * journal)     { m_inputJournal = journal; }
    void SetHostInputGate (const HostInputGate * gate) { m_inputGate = gate; }
    bool ApplyInput       (const InputRecord & record);

    // The machine is live again at a point in the past, or a state file was
    // loaded: the card has a printer when one is attached now. True when that
    // is a change.
    bool UseCurrentAttachment ();

    // The printer panel: the card's status and the bytes waiting for the printer.
    std::string  GetDiagnosticsId    () const override { return "printer"; }
    std::string  GetDiagnosticsTitle () const override { return "Printer"; }
    void         GetDiagnostics      (DiagnosticsSnapshot & snapshot) const override;

    // IMachineState: whether the guest has written to the card, whether a
    // printer is attached and the last status byte read. Bytes in the ring were
    // sent to the printer and are output, which a load does not take back; the
    // text copy is a host file. Version 1 has the first only.
    HRESULT  SaveState (StateWriter & writer) const override;
    HRESULT  LoadState (StateReader & reader) override;

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('P', 'R', 'N', 'T');
    static constexpr uint16_t  kStateVersion = 2;

    // The status as the guest reads it. PollStatus is a guest's read, and
    // IsReady the debugger's.
    Byte PollStatus ();
    bool IsReady    () const { return ReadStatus() == kStatusReady; }

    // The card's page at $Cn00-$CnFF.
    PrinterCardRom & GetRom() { return m_rom; }

private:
    Byte ReadStatus    () const;
    bool IsBehindLive  () const { return m_inputGate != nullptr && m_inputGate->IsHeld(); }
    void WriteTextCopy (Byte value);
    void AddToLastLine (Byte value);

    int                    m_slot         = 0;
    Word                   m_ioStart      = 0;
    Word                   m_ioEnd        = 0;
    bool                   m_everTouched  = false;
    bool                   m_isMuted      = false;
    bool                   m_isAttached   = false;          // at this point in history
    Byte                   m_readStatus   = kStatusBusy;    // the last one read
    PrinterByteRing      * m_ring         = nullptr;
    ICommEventSink       * m_commSink     = nullptr;
    InputJournal         * m_inputJournal = nullptr;
    const HostInputGate  * m_inputGate    = nullptr;
    std::string            m_lastLine;                      // for the panel, not saved
    bool                   m_isLineEnded  = false;
    std::string            m_textPath;
    std::ofstream          m_text;
    PrinterCardRom         m_rom;
};
