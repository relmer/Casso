#include "Pch.h"

#include "Core/MachineConfig.h"
#include "Core/MemoryBus.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Debugger/IDiagnosticsProvider.h"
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
    m_slotPage (slot, *this)
{
    m_ioStart        = (Word) (kSlotIoBase + slot * kSlotIoStride);
    m_ioEnd          = (Word) (m_ioStart + kSlotIoStride - 1);
    m_drives[0]      = std::make_unique<XebecS1410> (slot, k20MbCylinders, k20MbHeads);
    m_controllers[0] = m_drives[0].get();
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

void SiderCard::SetDriveModel (const std::string & device, size_t port)
{
    bool      is10Mb    = device == kpszSider10Device;
    uint16_t  cylinders = is10Mb ? k10MbCylinders : k20MbCylinders;
    Byte      heads     = is10Mb ? k10MbHeads     : k20MbHeads;



    if (HasDrive (port))
    {
        m_drives[port]->SetGeometry (cylinders, heads);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddSecondDrive
//
//  Add a 20 MB drive on the second port, behind a controller selected by ID
//  bit $02.
//
////////////////////////////////////////////////////////////////////////////////

void SiderCard::AddSecondDrive()
{
    constexpr Byte  kSecondUnit = 1;



    if (m_drives[1] != nullptr)
    {
        return;
    }

    m_drives[1] = std::make_unique<XebecS1410> (m_slot, k20MbCylinders, k20MbHeads);
    m_drives[1]->SetAddress (XebecS1410::kSecondIdBit, kSecondUnit);

    for (ObserverSlot slot : { ObserverSlot::Panel, ObserverSlot::History, ObserverSlot::Breakpoints, ObserverSlot::Audio })
    {
        m_drives[1]->SetBlockDeviceEventSink (m_sinks.Get (slot), slot);
    }

    m_controllers[1] = m_drives[1].get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetBlockDeviceEventSink
//
////////////////////////////////////////////////////////////////////////////////

void SiderCard::SetBlockDeviceEventSink (IBlockDeviceEventSink * sink, ObserverSlot slot)
{
    m_sinks.Set (slot, sink);

    for (std::unique_ptr<XebecS1410> & drive : m_drives)
    {
        if (drive != nullptr)
        {
            drive->SetBlockDeviceEventSink (sink, slot);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetActive
//
//  The controller that is out of the idle phase, or the first one. Only
//  one controller at a time is selected.
//
////////////////////////////////////////////////////////////////////////////////

ISasiController & SiderCard::GetActive() const
{
    for (ISasiController * controller : m_controllers)
    {
        if (controller != nullptr && controller->GetPhase() != SasiPhase::Idle)
        {
            return *controller;
        }
    }

    return *m_controllers[0];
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
    SasiPhase  phase = GetActive().GetPhase();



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
    SasiPhase  phase  = GetActive().GetPhase();
    Byte       status = 0;



    if (GetActive().IsRequesting())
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
        value = IsDrivingBus() ? GetActive().ReadByte() : m_dataOut;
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
        GetActive().WriteByte (value);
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
        ResetControllers();
        return;
    }

    if ((value & kControlSelect) == 0 || GetActive().GetPhase() != SasiPhase::Idle)
    {
        return;
    }

    for (ISasiController * controller : m_controllers)
    {
        if (controller != nullptr)
        {
            controller->Select (m_dataOut);
        }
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
//  ResetControllers
//
////////////////////////////////////////////////////////////////////////////////

void SiderCard::ResetControllers()
{
    for (ISasiController * controller : m_controllers)
    {
        if (controller != nullptr)
        {
            controller->ResetController();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftReset
//
//  The Apple's RESET line deselects the expansion ROM, clears the control
//  latch and resets the controllers.
//
////////////////////////////////////////////////////////////////////////////////

void SiderCard::SoftReset()
{
    m_selected = false;
    m_control  = 0;
    ResetControllers();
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
    (void) isWrite;
    (void) value;

    if (!m_rom.empty())
    {
        m_selected = true;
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

Byte SiderCard::PeekSlotPage (Word address) const
{
    constexpr Word  kPageMask = 0xFF;



    return m_rom.empty() ? m_bus.GetFloatingBusValue() : m_rom[kRomPageAt + (address & kPageMask)];
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadExpansionRom
//
//  $C800-$CFFE is the whole ROM, $000-$7FE.
//
////////////////////////////////////////////////////////////////////////////////

Byte SiderCard::ReadExpansionRom (Word address)
{
    return PeekExpansionRom (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PeekExpansionRom
//
////////////////////////////////////////////////////////////////////////////////

Byte SiderCard::PeekExpansionRom (Word address) const
{
    Word  offset = (Word) (address - kExpansionAt);



    return (m_rom.empty() || offset >= kRomSize) ? m_bus.GetFloatingBusValue() : m_rom[offset];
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





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
//  Which ports have a drive is part of the state: a state with a second
//  drive doesn't load into a card without one.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderCard::SaveState (StateWriter & writer) const
{
    HRESULT  hr = S_OK;



    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteByte (m_dataOut);
    writer.WriteByte (m_control);
    writer.WriteBool (m_selected);

    for (const std::unique_ptr<XebecS1410> & drive : m_drives)
    {
        writer.WriteBool (drive != nullptr);

        if (drive != nullptr)
        {
            hr = drive->SaveState (writer);
            CHR (hr);
        }
    }

    hr = writer.EndSection();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderCard::LoadState (StateReader & reader)
{
    HRESULT   hr       = S_OK;
    uint16_t  version  = 0;
    bool      hasDrive = false;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadByte (m_dataOut);
    reader.ReadByte (m_control);
    reader.ReadBool (m_selected);

    for (std::unique_ptr<XebecS1410> & drive : m_drives)
    {
        reader.ReadBool (hasDrive);

        hr = reader.GetResult();
        CHR (hr);
        CBREx (hasDrive == (drive != nullptr), HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        if (drive != nullptr)
        {
            hr = drive->LoadState (reader);
            CHR (hr);
        }
    }

    hr = reader.EndSection();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetReplayMedia
//
//  Each port's drive, first port first.
//
////////////////////////////////////////////////////////////////////////////////

void SiderCard::GetReplayMedia (std::vector<IReplayMedia *> & outDrives)
{
    for (std::unique_ptr<XebecS1410> & drive : m_drives)
    {
        if (drive != nullptr)
        {
            outDrives.push_back (&drive->GetMedia());
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderCard::AddDiagnostics
//
////////////////////////////////////////////////////////////////////////////////

void SiderCard::AddDiagnostics (DiagnosticsGroup & group) const
{
    using  Row = IDiagnosticsProvider;



    group.rows.push_back (Row::MakeByteRow ("Status",     GetStatus(), { "REQ", "C/D", "I/O off", "MSG", "BSY", "", "", "" }));
    group.rows.push_back (Row::MakeByteRow ("Control",    m_control,   { "SEL", "BSY", "RST", "", "", "", "", "" }));
    group.rows.push_back (Row::MakeHexRow  ("Data latch", m_dataOut,   IDiagnosticsProvider::kByteDigits));
}
