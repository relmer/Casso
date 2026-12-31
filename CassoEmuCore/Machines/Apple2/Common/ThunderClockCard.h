#pragma once

#include "Pch.h"

#include "Core/IMachineState.h"
#include "Core/MemoryDevice.h"
#include "Debugger/IDiagnosticsProvider.h"
#include "Machines/Apple2/Common/HostTimeInput.h"

struct DeviceConfig;

class ICommEventSink;
class MemoryBus;





////////////////////////////////////////////////////////////////////////////////
//
//  ThunderClockCard
//
//  A clock card ProDOS recognizes and reads the date and time from, set to
//  the PC's local time. The firmware in the card's $Cn00 page is Casso's.
//
//  Any write to the card's 16 I/O locations ($C080 + slot * $10) copies the
//  time to them as text: "mo,da,dt,hr,mn" and a return, one character per
//  location, high bit set. The text doesn't change until the next write, so
//  the firmware never reads half of one minute and half of the next.
//
//  The host time is read through HostTimeInput, so a replay reads exactly what
//  the live run read.
//
//  The real card's clock chip, interrupts, and other text formats are not
//  emulated.
//
////////////////////////////////////////////////////////////////////////////////

class ThunderClockCard : public MemoryDevice, public IDiagnosticsProvider, public IMachineState
{
public:
    using TimeSource = HostTimeInput::TimeSource;

    static constexpr Word    kSlotIoBase   = 0xC080;
    static constexpr Word    kSlotIoStride = 0x10;
    static constexpr Word    kSlotIoSize   = 0x10;
    static constexpr size_t  kTextLength   = 15;

    ThunderClockCard (int slot, TimeSource timeSource);

    static std::unique_ptr<MemoryDevice>  Create            (const DeviceConfig & config, MemoryBus & bus);
    static std::vector<Byte>              GetFirmware       ();
    static std::string                    GetFirmwareSource ();

    Byte  Read      (Word address) override;
    void  Write     (Word address, Byte value) override;
    bool  TryPeekIo (Word address, Byte & value) override { value = Read (address); return true; }
    Word  GetStart  () const override { return m_ioStart; }
    Word  GetEnd    () const override { return static_cast<Word> (m_ioStart + kSlotIoSize - 1); }
    void  Reset     () override;

    //  IDiagnosticsProvider: the time last copied for the program, and its
    //  text.
    std::string  GetDiagnosticsId    () const override { return "thunderclock"; }
    std::string  GetDiagnosticsTitle () const override { return "ThunderClock"; }
    void         GetDiagnostics      (DiagnosticsSnapshot & snapshot) const override;

    // IMachineState: the time text the guest reads. A load drops any journaled
    // time not yet read.
    HRESULT  SaveState (StateWriter & writer) const override;
    HRESULT  LoadState (StateReader & reader) override;

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('T', 'C', 'L', 'K');
    static constexpr uint16_t  kStateVersion = 1;

    void  SetTimeSource    (TimeSource timeSource)      { m_hostTime.SetTimeSource    (std::move (timeSource)); }
    void  SetInputJournal  (InputJournal * journal)     { m_hostTime.SetInputJournal  (journal); }
    void  SetHostInputGate (const HostInputGate * gate) { m_hostTime.SetHostInputGate (gate); }
    bool  ApplyInput       (const InputRecord & record) { return m_hostTime.ApplyInput (record); }

    //  The debugger's device log: each time the program takes goes to `sink`,
    //  or nowhere when it is null.
    void  SetCommEventSink (ICommEventSink * sink) { m_commSink = sink; }

    int   GetSlot () const { return (m_ioStart - kSlotIoBase) / kSlotIoStride; }

    static std::string  FormatTime (const HostTime & time);

private:
    static constexpr int   kDefaultSlot = 4;
    static constexpr Byte  kHighBit     = 0x80;

    HostTimeInput                    m_hostTime;
    ICommEventSink                 * m_commSink = nullptr;
    std::array<Byte, kSlotIoSize>    m_text     = {};
    Word                             m_ioStart  = 0;
};
