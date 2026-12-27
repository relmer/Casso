#include "Pch.h"

#include "Machines/Apple2/Common/ThunderClockCard.h"
#include "Debugger/Events/ICommEventSink.h"
#include "Core/MachineConfig.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Machines/Apple2/Common/ThunderClockFirmware.h"

#include "ThunderClockFirmware.s.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ThunderClockCard
//
////////////////////////////////////////////////////////////////////////////////

ThunderClockCard::ThunderClockCard (int slot, TimeSource timeSource)
    : m_hostTime (std::move (timeSource), static_cast<uint16_t> (slot)),
      m_ioStart  (static_cast<Word> (kSlotIoBase + slot * kSlotIoStride))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Create
//
//  ComponentRegistry factory. The card reads the PC's local time.
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<MemoryDevice> ThunderClockCard::Create (const DeviceConfig & config, MemoryBus & bus)
{
    int  slot = config.hasSlot ? config.slot : kDefaultSlot;



    UNREFERENCED_PARAMETER (bus);

    return std::make_unique<ThunderClockCard> (slot, HostClock::GetLocalHostTime);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetFirmware
//
//  The bytes at the start of the card's $Cn00 page, the same in every slot.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> ThunderClockCard::GetFirmware()
{
    return std::vector<Byte> (std::begin (s_kThunderClockFirmwareBytes), std::end (s_kThunderClockFirmwareBytes));
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetFirmwareSource
//
////////////////////////////////////////////////////////////////////////////////

std::string ThunderClockCard::GetFirmwareSource()
{
    return std::string (reinterpret_cast<const char *> (s_kThunderClockFirmwareSource), sizeof (s_kThunderClockFirmwareSource) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FormatTime
//
//  "mo,da,dt,hr,mn" and a return, in plain ASCII. The day of the week is 00
//  for Sunday, one less than HostTime's.
//
////////////////////////////////////////////////////////////////////////////////

std::string ThunderClockCard::FormatTime (const HostTime & time)
{
    return std::format ("{:02},{:02},{:02},{:02},{:02}\r", time.month, time.dayOfWeek - 1, time.day, time.hour, time.minute);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
////////////////////////////////////////////////////////////////////////////////

Byte ThunderClockCard::Read (Word address)
{
    size_t  offset = static_cast<size_t> (address - m_ioStart);



    return (offset < m_text.size()) ? m_text[offset] : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Write
//
////////////////////////////////////////////////////////////////////////////////

void ThunderClockCard::Write (Word address, Byte value)
{
    HostTime     time = m_hostTime.Read();
    std::string  text = FormatTime (time);
    std::string  read = HostClock::Format (time);
    IoEvent      event;



    UNREFERENCED_PARAMETER (value);

    for (size_t i = 0; i < kTextLength && i < text.size(); i++)
    {
        m_text[i] = static_cast<Byte> (text[i] | kHighBit);
    }

    if (m_commSink != nullptr)
    {
        event.kind    = IoEventKind::ClockRead;
        event.chip    = IoEventLog::kThunderClock;
        event.slot    = (Byte) GetSlot();
        event.address = address;

        m_commSink->OnCommEvent (event, std::span<const Byte> (reinterpret_cast<const Byte *> (read.data()), read.size()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
////////////////////////////////////////////////////////////////////////////////

void ThunderClockCard::Reset()
{
    m_text = {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ThunderClockCard::SaveState (StateWriter & writer) const
{
    writer.BeginSection (kStateTag, kStateVersion);
    writer.WriteBytes   (m_text.data(), m_text.size());

    return writer.EndSection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ThunderClockCard::LoadState (StateReader & reader)
{
    HRESULT   hr      = S_OK;
    uint16_t  version = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadBytes (m_text.data(), m_text.size());

    hr = reader.EndSection();
    CHR (hr);

    m_hostTime.ClearReplay();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDiagnostics
//
//  The text is "mo,da,dt,hr,mn", two digits to a field, and empty until the
//  first write to the card.
//
////////////////////////////////////////////////////////////////////////////////

void ThunderClockCard::GetDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    static constexpr size_t  kMonth  = 0;
    static constexpr size_t  kDay    = 6;
    static constexpr size_t  kHour   = 9;
    static constexpr size_t  kMinute = 12;
    static constexpr size_t  kField  = 2;
    DiagnosticsGroup         group   { "Clock", {} };
    std::string              text;



    for (size_t i = 0; i + 1 < kTextLength && m_text[i] != 0; i++)
    {
        text += static_cast<char> (m_text[i] & ~kHighBit);
    }

    group.rows.push_back (MakeTextRow ("Last time read", text.empty() ? std::string ("none") : std::format ("{}-{} {}:{}", text.substr (kMonth, kField), text.substr (kDay,    kField),
                                                                                                             text.substr (kHour,  kField), text.substr (kMinute, kField))));
    group.rows.push_back (MakeTextRow ("Text",           text.empty() ? std::string ("none") : text));

    snapshot.groups.push_back (std::move (group));
}
