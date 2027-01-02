#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Core/MachineConfig.h"
#include "Core/MemoryBus.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/ProFileCard.h"




static constexpr Word  s_kDataOut      = 0x0;
static constexpr Word  s_kDataIn       = 0x1;
static constexpr Word  s_kStatus       = 0x2;
static constexpr Byte  s_kStatusIdle   = 0x80;
static constexpr Byte  s_kStatusAbsent = 0x01;
static constexpr Byte  s_kLineCount    = 8;
static constexpr Byte  s_kEndLine      = 0x01;
static constexpr Byte  s_kStartLine    = 0x04;
static constexpr Byte  s_kArmLine      = 0x08;





////////////////////////////////////////////////////////////////////////////////
//
//  ProFileCard
//
////////////////////////////////////////////////////////////////////////////////

ProFileCard::ProFileCard (int slot, MemoryBus & bus) :
    m_slot     (slot),
    m_bus      (bus),
    m_casso    (slot, bus),
    m_slotPage (slot, *this),
    m_drive    (std::make_unique<ProFileDrive> (slot, BlockDeviceCatalog::FindDrive (kpszProFile5Device)->maxBlocks))
{
    m_ioStart = (Word) (kSlotIoBase + slot * kSlotIoStride);
    m_ioEnd   = (Word) (m_ioStart + kSlotIoStride - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Create
//
//  ComponentRegistry factory. The card defaults to slot 5.
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<MemoryDevice> ProFileCard::Create (const DeviceConfig & config, MemoryBus & bus)
{
    constexpr int  kDefaultSlot = 5;
    int            slot         = config.hasSlot ? config.slot : kDefaultSlot;



    return std::make_unique<ProFileCard> (slot, bus);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
//  PeekIo's byte. A read of the data in latch takes its byte off the
//  drive.
//
////////////////////////////////////////////////////////////////////////////////

Byte ProFileCard::Read (Word address)
{
    Word  offset = (Word) (address - m_ioStart);
    Byte  value  = PeekIo (offset);



    if (m_casso.IsEnabled())
    {
        value = m_casso.Read (offset);
    }
    else if (offset == s_kDataIn)
    {
        m_drive->TakeData();
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PeekIo
//
//  The byte a read of the card's I/O offset returns, without the read's
//  change.
//
////////////////////////////////////////////////////////////////////////////////

Byte ProFileCard::PeekIo (Word offset) const
{
    Byte  value = m_bus.GetFloatingBusValue();



    if (offset == s_kDataIn)
    {
        value = m_drive->PeekData();
    }
    else if (offset == s_kStatus)
    {
        value = (Byte) ((m_drive->IsBusy() ? 0 : s_kStatusIdle) | (m_drive->IsPresent() ? 0 : s_kStatusAbsent));
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryPeekIo
//
////////////////////////////////////////////////////////////////////////////////

bool ProFileCard::TryPeekIo (Word address, Byte & value)
{
    value = PeekIo ((Word) (address - m_ioStart));

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Write
//
////////////////////////////////////////////////////////////////////////////////

void ProFileCard::Write (Word address, Byte value)
{
    Word  offset = (Word) (address - m_ioStart);



    if (m_casso.IsEnabled())
    {
        m_casso.Write (offset, value);
    }
    else if (offset == s_kDataOut)
    {
        m_drive->WriteData (value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
////////////////////////////////////////////////////////////////////////////////

void ProFileCard::Reset()
{
    SoftReset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftReset
//
//  The Apple's RESET line clears the line latch and the drive's exchange.
//
////////////////////////////////////////////////////////////////////////////////

void ProFileCard::SoftReset()
{
    m_lines    = 0;
    m_selected = false;
    m_drive->Reset();
    m_casso.Reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnSlotPageAccess
//
//  An access to $Cn00-$CnFF selects the expansion space and reads the ROM's
//  last page; one to $Cn00-$Cn07 also sets a handshake line. With Casso's
//  firmware it reads that firmware's page, and nothing is selected.
//
////////////////////////////////////////////////////////////////////////////////

Byte ProFileCard::OnSlotPageAccess (Word address, bool isWrite, Byte value)
{
    constexpr Word  kPageMask = 0xFF;
    Byte            offset    = (Byte) (address & kPageMask);



    (void) isWrite;
    (void) value;

    if (m_casso.IsEnabled())
    {
        return m_casso.ReadSlotPage (address);
    }

    m_selected = true;

    if (offset < s_kLineCount)
    {
        OnLineAccess (offset);
    }

    return PeekSlotPage (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PeekSlotPage
//
//  The ROM's last page.
//
////////////////////////////////////////////////////////////////////////////////

Byte ProFileCard::PeekSlotPage (Word address) const
{
    constexpr Word  kPageMask = 0xFF;



    return m_rom.empty() ? m_bus.GetFloatingBusValue() : m_rom[kRomPageAt + (address & kPageMask)];
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadExpansionRom
//
////////////////////////////////////////////////////////////////////////////////

Byte ProFileCard::ReadExpansionRom (Word address)
{
    return PeekExpansionRom (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PeekExpansionRom
//
////////////////////////////////////////////////////////////////////////////////

Byte ProFileCard::PeekExpansionRom (Word address) const
{
    Word  offset = (Word) (address - kExpansionAt);



    return (m_rom.empty() || offset >= kRomPageAt) ? m_bus.GetFloatingBusValue() : m_rom[offset];
}





////////////////////////////////////////////////////////////////////////////////
//
//  UseCassoFirmware
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ProFileCard::UseCassoFirmware()
{
    return m_casso.Enable ([this] (int drive) -> ICassoBlockUnit * { return drive == 0 ? m_drive.get() : nullptr; }, { "PROFILE", 0x02, 0x00 });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetFirmware
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ProFileCard::SetFirmware (std::vector<Byte> firmware)
{
    HRESULT  hr     = S_OK;
    size_t   length = firmware.size();



    m_rom.clear();
    CBREx (length == kRomSize, HRESULT_FROM_WIN32 (ERROR_BAD_LENGTH));

    m_rom = std::move (firmware);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnLineAccess
//
//  Sets the line the offset selects to the offset's low bit, then starts a
//  handshake on line 2's falling edge with line 3 set, or ends one on an
//  access to $Cn00.
//
////////////////////////////////////////////////////////////////////////////////

void ProFileCard::OnLineAccess (Byte offset)
{
    Byte  line    = (Byte) (1 << (offset >> 1));
    bool  isHigh  = (offset & 1) != 0;
    Byte  before  = m_lines;



    m_lines = isHigh ? (Byte) (m_lines | line) : (Byte) (m_lines & ~line);

    if (line == s_kStartLine && !isHigh && (before & s_kStartLine) != 0 && (before & s_kArmLine) != 0)
    {
        m_drive->StartHandshake();
    }
    else if (line == s_kEndLine && !isHigh)
    {
        m_drive->EndHandshake();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProFileCard::GetReplayMedia
//
//  The one drive.
//
////////////////////////////////////////////////////////////////////////////////

void ProFileCard::GetReplayMedia (std::vector<IReplayMedia *> & outDrives)
{
    outDrives.push_back (&GetDrive().GetMedia());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProFileCard::SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ProFileCard::SaveState (StateWriter & writer) const
{
    HRESULT  hr = S_OK;



    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteByte (m_lines);
    writer.WriteBool (m_selected);

    hr = m_drive->SaveState (writer);
    CHR (hr);

    writer.WriteUInt32 (m_drive->GetCylinder());
    m_casso.SaveState  (writer);

    hr = writer.EndSection();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProFileCard::LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ProFileCard::LoadState (StateReader & reader)
{
    HRESULT   hr       = S_OK;
    uint16_t  version  = 0;
    uint32_t  cylinder = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadByte (m_lines);
    reader.ReadBool (m_selected);

    hr = m_drive->LoadState (reader);
    CHR (hr);

    //  A state from before the head and the firmware ports were saved has
    //  the head at cylinder 0 and the ports as a reset has them.
    if (version >= kFirstWithHead)
    {
        reader.ReadUInt32 (cylinder);
        m_casso.LoadState (reader);
    }

    m_drive->SetCylinder (cylinder);

    hr = reader.EndSection();

Error:
    return hr;
}
