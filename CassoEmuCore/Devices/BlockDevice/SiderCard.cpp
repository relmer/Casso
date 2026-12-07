#include "Pch.h"

#include "Core/MachineConfig.h"
#include "Core/MemoryBus.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/SiderCard.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SiderCard
//
////////////////////////////////////////////////////////////////////////////////

SiderCard::SiderCard (int slot, MemoryBus & bus) :
    m_slot     (slot),
    m_bus      (bus),
    m_slotPage (slot, *this),
    m_drive    (std::make_unique<XebecS1410> (slot, k20MbCylinders, kHeads))
{
    m_ioStart   = (Word) (kSlotIoBase + slot * kSlotIoStride);
    m_ioEnd      = (Word) (m_ioStart + kSlotIoStride - 1);
    m_controller = m_drive.get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Create
//
//  ComponentRegistry factory. The card defaults to slot 7.
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<MemoryDevice> SiderCard::Create (const DeviceConfig & config, MemoryBus & bus)
{
    constexpr int  kDefaultSlot = 7;
    int            slot         = config.hasSlot ? config.slot : kDefaultSlot;



    return std::make_unique<SiderCard> (slot, bus);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetDriveModel
//
////////////////////////////////////////////////////////////////////////////////

void SiderCard::SetDriveModel (const std::string & device)
{
    uint16_t  cylinders = device == kpszSider10Device ? k10MbCylinders : k20MbCylinders;



    m_drive->SetGeometry (cylinders, kHeads);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsDrivingBus
//
//  Whether the controller drives the data lines: in the data in, status
//  and message phases.
//
////////////////////////////////////////////////////////////////////////////////

bool SiderCard::IsDrivingBus() const
{
    SasiPhase  phase = m_controller->GetPhase();



    return phase == SasiPhase::DataIn || phase == SasiPhase::Status || phase == SasiPhase::Message;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetStatus
//
//  The status register from the controller's phase and REQ, and the BSY
//  the host drives.
//
////////////////////////////////////////////////////////////////////////////////

Byte SiderCard::GetStatus() const
{
    SasiPhase  phase  = m_controller->GetPhase();
    Byte       status = 0;



    if (m_controller->IsRequesting())
    {
        status |= kStatusReq;
    }

    if (phase == SasiPhase::Command || phase == SasiPhase::Status || phase == SasiPhase::Message)
    {
        status |= kStatusCommand;
    }

    if (!IsDrivingBus())
    {
        status |= kStatusIoFree;
    }

    if (phase == SasiPhase::Message)
    {
        status |= kStatusMessage;
    }

    if (phase != SasiPhase::Idle || (m_control & kControlBusy) != 0)
    {
        status |= kStatusBusy;
    }

    return status;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
////////////////////////////////////////////////////////////////////////////////

Byte SiderCard::Read (Word address)
{
    Word  offset = (Word) (address - m_ioStart);
    Byte  value  = m_bus.GetFloatingBusValue();



    if (m_rom.empty())
    {
        return value;
    }

    if (offset == kDataOffset)
    {
        value = GetStatus();
    }
    else if (offset == kInputOffset)
    {
        value = IsDrivingBus() ? m_controller->ReadByte() : m_dataOut;
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Write
//
////////////////////////////////////////////////////////////////////////////////

void SiderCard::Write (Word address, Byte value)
{
    Word  offset = (Word) (address - m_ioStart);



    if (m_rom.empty())
    {
        return;
    }

    if (offset == kDataOffset)
    {
        m_dataOut = value;
        m_controller->WriteByte (value);
    }
    else if (offset == kInputOffset)
    {
        WriteControl (value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteControl
//
//  Reset, while asserted, keeps the controller idle and cancels selection.
//  SEL asserted with the ID bit in the data latch selects the controller at
//  once.
//
////////////////////////////////////////////////////////////////////////////////

void SiderCard::WriteControl (Byte value)
{
    m_control = value;

    if ((value & kControlReset) != 0)
    {
        m_controller->ResetController();
        return;
    }

    if ((value & kControlSelect) != 0)
    {
        m_controller->Select (m_dataOut);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
////////////////////////////////////////////////////////////////////////////////

void SiderCard::Reset()
{
    SoftReset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftReset
//
//  The Apple's RESET line deselects the expansion ROM, clears the control
//  latch and resets the controller.
//
////////////////////////////////////////////////////////////////////////////////

void SiderCard::SoftReset()
{
    m_selected = false;
    m_control  = 0;
    m_controller->ResetController();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnSlotPageAccess
//
//  An access to $Cn00-$CnFF selects the expansion space and reads the ROM's
//  last page.
//
////////////////////////////////////////////////////////////////////////////////

Byte SiderCard::OnSlotPageAccess (Word address, bool isWrite, Byte value)
{
    constexpr Word  kPageMask = 0xFF;
    Byte            offset    = (Byte) (address & kPageMask);



    (void) isWrite;
    (void) value;

    if (m_rom.empty())
    {
        return m_bus.GetFloatingBusValue();
    }

    m_selected = true;

    return m_rom[kRomPageAt + offset];
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadExpansionRom
//
////////////////////////////////////////////////////////////////////////////////

Byte SiderCard::ReadExpansionRom (Word address)
{
    Word  offset = (Word) (address - kExpansionAt);



    return (m_rom.empty() || offset >= kRomPageAt) ? m_bus.GetFloatingBusValue() : m_rom[offset];
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetFirmware
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderCard::SetFirmware (std::vector<Byte> firmware)
{
    HRESULT  hr     = S_OK;
    size_t   length = firmware.size();



    m_rom.clear();
    CBREx (length == kRomSize, HRESULT_FROM_WIN32 (ERROR_BAD_LENGTH));

    m_rom = std::move (firmware);

Error:
    return hr;
}
