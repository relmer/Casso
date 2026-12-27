#pragma once

#include "Pch.h"

#include "Core/IMachineState.h"
#include "Core/MemoryDevice.h"
#include "Core/ThreadOwnership.h"
#include "Devices/BlockDevice/IReplayMedia.h"
#include "Devices/BlockDevice/CassoBlockFirmware.h"
#include "Devices/BlockDevice/IBlockDeviceEventSink.h"
#include "Devices/BlockDevice/ProFileDrive.h"
#include "Machines/Apple2/Common/IExpansionRomCard.h"
#include "Machines/Apple2/Common/SlotRomPage.h"

class MemoryBus;
struct DeviceConfig;





////////////////////////////////////////////////////////////////////////////////
//
//  ProFileCard
//
//  Apple's ProFile interface card in slot n, with its 2 KB ROM (341-0271-A for
//  the 5 MB drive, 341-0299-B for the 10 MB one), read from the ROM:
//
//      $C0n0         write: the data out latch, strobed to the drive
//      $C0n1         read: the data in latch, strobed from the drive
//      $C0n2         read: status; bit 7 the drive's BSY line, 1 when idle,
//                    and bit 0 set when no drive is connected
//      $C0n3         read and written around each transfer, with no effect
//                    here
//      $Cn00-$CnFF   the ROM's last page; $C800-$CEFF its first $700 bytes
//
//  The handshake lines are a latch set by accesses to $Cn00-$Cn07: the
//  address's bits 1 and 2 select a line and bit 0 is its level. Line 2
//  falling while line 3 is set starts a handshake, and an access to $Cn00
//  ends one. Instruction fetches from the page's first bytes, at boot, pass
//  with line 3 clear, so they start nothing.
//
//  With Casso's firmware in place of the ROM, the slot page and the $C0n0
//  window are CassoBlockFirmware's, and the drive is ProDOS's drive 1 and
//  SmartPort's unit 1.
//
////////////////////////////////////////////////////////////////////////////////

class ProFileCard : public MemoryDevice, public IExpansionRomCard, public IBlockDeviceEventSource, public IMachineState, public IReplayMediaSource
{
public:
    static constexpr size_t  kRomSize      = 0x800;
    static constexpr Word    kRomPageAt    = 0x700;

    ProFileCard (int slot, MemoryBus & bus);

    static std::unique_ptr<MemoryDevice> Create (const DeviceConfig & config, MemoryBus & bus);

    // MemoryDevice: the $C0n0-$C0nF window.
    Byte  Read       (Word address) override;
    void  Write      (Word address, Byte value) override;
    Word  GetStart   () const override { return m_ioStart; }
    Word  GetEnd     () const override { return m_ioEnd; }
    void  Reset      () override;
    void  SoftReset  () override;
    bool  TryPeekIo  (Word address, Byte & value) override;

    // IExpansionRomCard
    Byte  OnSlotPageAccess       (Word address, bool isWrite, Byte value) override;
    Byte  PeekSlotPage           (Word address) const override;
    bool  IsExpansionRomSelected () const override { return m_selected; }
    Byte  ReadExpansionRom       (Word address) override;
    Byte  PeekExpansionRom       (Word address) const override;
    void  DeselectExpansionRom   () override { m_selected = false; }

    // IBlockDeviceEventSource
    void  SetBlockDeviceEventSink (IBlockDeviceEventSink * sink, ObserverSlot slot = ObserverSlot::Panel) override { m_drive->SetBlockDeviceEventSink (sink, slot); }

    //  Exactly kRomSize bytes, or the card has no firmware.
    HRESULT  SetFirmware (std::vector<Byte> firmware);
    bool     HasFirmware () const { return !m_rom.empty(); }

    //  The drive model sets the capacity; the card starts with a 5 MB drive.
    void            SetDrive      (std::unique_ptr<ProFileDrive> drive) { m_drive = std::move (drive); }

    HRESULT               UseCassoFirmware ();
    bool                  IsCassoFirmware  () const { return m_casso.IsEnabled(); }
    CassoBlockFirmware  & GetCassoFirmware ()       { return m_casso; }

    //  The disk store's token, which guards the drive. GetDrive runs on the
    //  thread with the token only, and the window reads the published
    //  DriveStatus.
    void                  SetThreadOwnership (const ThreadOwnership & ownership) { m_ownership.Set (ownership); }
    ProFileDrive        & GetDrive           () { ASSERT_THREAD_OWNERSHIP (m_ownership.Get()); return *m_drive; }

    SlotRomPage         & GetSlotPage      () { return m_slotPage; }
    int                   GetSlot          () const override { return m_slot; }
    Byte                  GetLines         () const { return m_lines; }

    //  IMachineState: the handshake lines, the expansion ROM's selection
    //  and the drive, its written blocks included.
    HRESULT  SaveState      (StateWriter & writer) const override;
    HRESULT  LoadState      (StateReader & reader) override;
    void     GetReplayMedia (std::vector<IReplayMedia *> & outDrives) override;

    static constexpr uint32_t  kStateTag      = IMachineState::MakeTag ('P', 'R', 'O', 'F');
    static constexpr uint16_t  kStateVersion  = 2;
    static constexpr uint16_t  kFirstWithHead = 2;   // the drive's head position and the block firmware's ports

private:
    static constexpr Word  kSlotIoBase   = 0xC080;
    static constexpr Word  kSlotIoStride = 0x10;
    static constexpr Word  kExpansionAt  = 0xC800;

    Byte  PeekIo       (Word offset) const;
    void  OnLineAccess (Byte offset);

    ThreadOwnershipLink             m_ownership;
    int                             m_slot     = 0;
    Word                            m_ioStart  = 0;
    Word                            m_ioEnd    = 0;
    MemoryBus                     & m_bus;
    CassoBlockFirmware              m_casso;
    SlotRomPage                     m_slotPage;
    std::unique_ptr<ProFileDrive>   m_drive;
    std::vector<Byte>               m_rom;
    Byte                            m_lines    = 0;
    bool                            m_selected = false;
};
