#pragma once

#include "Pch.h"

#include "Core/IMachineState.h"
#include "Core/MemoryDevice.h"
#include "Core/ThreadOwnership.h"
#include "Devices/BlockDevice/IBlockDeviceEventSink.h"
#include "Devices/BlockDevice/IReplayMedia.h"
#include "Devices/BlockDevice/ISasiController.h"
#include "Devices/BlockDevice/XebecS1410.h"
#include "Machines/Apple2/Common/IExpansionRomCard.h"
#include "Machines/Apple2/Common/SlotRomPage.h"

class MemoryBus;
struct DeviceConfig;
struct DiagnosticsGroup;





////////////////////////////////////////////////////////////////////////////////
//
//  SiderCard
//
//  First Class Peripherals' Sider host adapter in slot n, with its 2 KB
//  Multi-OS ROM (Xebec 103684C), cabled to a Xebec S1410 controller for each
//  drive:
//
//      $C0n0         write: the data latch, a command or data byte for the
//                    controller, or its ID bit during selection
//      $C0n0         read: status; bit 7 REQ, bit 6 C/D, bit 5 set when the
//                    controller isn't driving I/O, bit 4 MSG, bit 3 BSY
//      $C0n1         read: the controller's byte in the data in, status and
//                    message phases, which the read acknowledges; the data
//                    latch in any other phase
//      $C0n1         write: control, each bit asserted while set; bit 7
//                    SEL, bit 6 BSY from the host, bit 5 reset
//      $Cn00-$CnFF   the ROM's last page; $C800-$CFFE the whole ROM, which
//                    only $CFFF deselects
//
//  ID bit $01 selects the first drive's controller and ID bit $02 the second
//  drive's. A controller selects while SEL is asserted with its ID bit in the
//  data latch. A card with no ROM is absent: its registers and pages read the
//  floating bus.
//
////////////////////////////////////////////////////////////////////////////////

class SiderCard : public MemoryDevice, public IExpansionRomCard, public IBlockDeviceEventSource, public IMachineState, public IReplayMediaSource
{
public:
    static constexpr size_t  kRomSize   = 0x800;
    static constexpr Word    kRomPageAt = 0x700;
    static constexpr size_t  kPortCount = 2;

    static constexpr Byte  kStatusReq      = 0x80;
    static constexpr Byte  kStatusCommand  = 0x40;
    static constexpr Byte  kStatusIoFree   = 0x20;
    static constexpr Byte  kStatusMessage  = 0x10;
    static constexpr Byte  kStatusBusy     = 0x08;
    static constexpr Byte  kControlSelect  = 0x80;
    static constexpr Byte  kControlBusy    = 0x40;
    static constexpr Byte  kControlReset   = 0x20;

    SiderCard (int slot, MemoryBus & bus);

    static std::unique_ptr<MemoryDevice> Create (const DeviceConfig & config, MemoryBus & bus);

    // MemoryDevice: the $C0n0-$C0nF window.
    Byte  Read       (Word address) override;
    void  Write      (Word address, Byte value) override;
    Word  GetStart   () const override { return m_ioStart; }
    Word  GetEnd     () const override { return m_ioEnd; }
    void  Reset      () override;
    void  SoftReset  () override;

    // IExpansionRomCard
    Byte  OnSlotPageAccess       (Word address, bool isWrite, Byte value) override;
    Byte  PeekSlotPage           (Word address) const override;
    bool  IsExpansionRomSelected () const override { return m_selected; }
    Byte  ReadExpansionRom       (Word address) override;
    Byte  PeekExpansionRom       (Word address) const override;
    void  DeselectExpansionRom   () override { m_selected = false; }
    bool  UsesStrobePage         () const override { return true; }
    int   GetSlot                () const override { return m_slot; }

    // IBlockDeviceEventSource
    void  SetBlockDeviceEventSink (IBlockDeviceEventSink * sink, ObserverSlot slot = ObserverSlot::Panel) override;

    // IMachineState and IReplayMediaSource: the card's latches and each
    // drive, with its disk's writes.
    HRESULT  SaveState      (StateWriter & writer) const override;
    HRESULT  LoadState      (StateReader & reader) override;
    void     GetReplayMedia (std::vector<IReplayMedia *> & outDrives) override;

    //  Exactly kRomSize bytes, or the card has no firmware.
    HRESULT  SetFirmware (std::vector<Byte> firmware);
    bool     HasFirmware () const { return !m_rom.empty(); }

    //  The drive models' geometry, at 32 sectors a track.
    static constexpr uint16_t  k10MbCylinders = 612;
    static constexpr Byte      k10MbHeads     = 2;
    static constexpr uint16_t  k20MbCylinders = 612;
    static constexpr Byte      k20MbHeads     = 4;

    //  The drive model of a port, sider-10mb or sider-20mb; any other is the
    //  20 MB drive. The card starts with a 20 MB drive on the first port and
    //  no second drive.
    void            SetDriveModel  (const std::string & device, size_t port = 0);

    //  The disk store's token, which guards the drives. GetDrive runs on the
    //  thread with the token only, and the window reads the published
    //  DriveStatus.
    void            SetThreadOwnership (const ThreadOwnership & ownership) { m_ownership.Set (ownership); }
    XebecS1410    & GetDrive           (size_t port = 0) { ASSERT_THREAD_OWNERSHIP (m_ownership.Get()); return *m_drives[port]; }

    bool            HasDrive       (size_t port) const { return port < kPortCount && m_drives[port] != nullptr; }
    void            AddSecondDrive ();
    SlotRomPage   & GetSlotPage    () { return m_slotPage; }
    Byte            GetStatus      () const;
    void            AddDiagnostics (DiagnosticsGroup & group) const;

    //  A controller in place of a port's drive, for a test.
    void            SetController  (ISasiController & controller, size_t port = 0) { m_controllers[port] = &controller; }

private:
    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('S', 'I', 'D', 'R');
    static constexpr uint16_t  kStateVersion = 1;

    static constexpr Word  kSlotIoBase   = 0xC080;
    static constexpr Word  kSlotIoStride = 0x10;
    static constexpr Word  kExpansionAt  = 0xC800;
    static constexpr Word  kDataOffset   = 0x0;
    static constexpr Word  kInputOffset  = 0x1;

    void                WriteControl     (Byte value);
    bool                IsDrivingBus     () const;
    ISasiController   & GetActive        () const;
    void                ResetControllers ();

    ThreadOwnershipLink                                    m_ownership;
    int                                                    m_slot        = 0;
    Word                                                   m_ioStart     = 0;
    Word                                                   m_ioEnd       = 0;
    MemoryBus                                            & m_bus;
    SlotRomPage                                            m_slotPage;
    std::array<std::unique_ptr<XebecS1410>, kPortCount>    m_drives;
    std::array<ISasiController *, kPortCount>              m_controllers {};
    ObserverSlots<IBlockDeviceEventSink>                   m_sinks;
    std::vector<Byte>                                      m_rom;
    Byte                                                   m_dataOut     = 0;
    Byte                                                   m_control     = 0;
    bool                                                   m_selected    = false;
};
