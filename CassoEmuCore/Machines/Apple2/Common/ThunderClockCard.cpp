#include "Pch.h"

#include "Machines/Apple2/Common/ThunderClockCard.h"
#include "Core/MachineConfig.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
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
    std::string  text = FormatTime (m_hostTime.Read());



    UNREFERENCED_PARAMETER (address);
    UNREFERENCED_PARAMETER (value);

    for (size_t i = 0; i < kTextLength && i < text.size(); i++)
    {
        m_text[i] = static_cast<Byte> (text[i] | kHighBit);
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
