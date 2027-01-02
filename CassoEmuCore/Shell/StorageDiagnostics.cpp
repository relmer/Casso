#include "Pch.h"

#include "Shell/StorageDiagnostics.h"
#include "Debugger/DeviceEventText.h"
#include "Debugger/DeviceValueText.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/BlockDevice/BlockTransferStats.h"
#include "Devices/BlockDevice/ProFileCard.h"
#include "Devices/BlockDevice/ProFileDrive.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
#include "Devices/BlockDevice/SiderCard.h"
#include "Devices/BlockDevice/XebecS1410.h"
#include "Devices/Floppy35/Apple2cPlusDiskPort.h"
#include "Devices/Floppy35/Apple2cSmartPort.h"
#include "Devices/Floppy35/Apple35ControllerCard.h"
#include "Devices/Floppy35/LironCard.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "Machines/Apple2/Apple2cPlus/MigChip.h"
#include "Machines/Apple2/Common/MemoryExpansionCard.h"
#include "Machines/Apple3/Apple3ProFileCard.h"
#include "Shell/MachineRefs.h"





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::HasDevices
//
////////////////////////////////////////////////////////////////////////////////

bool StorageDiagnostics::HasDevices() const
{
    switch (m_kind)
    {
        case Kind::HardDisks:
            return !m_refs.siderCards.empty() || !m_refs.proFileCards.empty() || !m_refs.apple3ProFileCards.empty() || !m_refs.scsiCards.empty();

        case Kind::Floppies35:
            return !m_refs.floppy35Drives.empty() || !m_refs.lironCards.empty() || !m_refs.apple35Cards.empty() ||
                   m_refs.apple2cSmartPort != nullptr || m_refs.apple2cPlusDiskPort != nullptr;

        case Kind::MemoryExpansion:
            return !m_refs.memoryExpansions.empty();
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::GetDiagnosticsId
//
////////////////////////////////////////////////////////////////////////////////

std::string StorageDiagnostics::GetDiagnosticsId() const
{
    switch (m_kind)
    {
        case Kind::HardDisks:        return "hard-disks";
        case Kind::Floppies35:       return "floppy35";
        case Kind::MemoryExpansion:  return "memory-expansion";
    }

    return std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::GetDiagnosticsTitle
//
////////////////////////////////////////////////////////////////////////////////

std::string StorageDiagnostics::GetDiagnosticsTitle() const
{
    switch (m_kind)
    {
        case Kind::HardDisks:        return "Hard disks";
        case Kind::Floppies35:       return "3.5-inch drives";
        case Kind::MemoryExpansion:  return "Memory expansion";
    }

    return std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::GetDiagnostics
//
////////////////////////////////////////////////////////////////////////////////

void StorageDiagnostics::GetDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    switch (m_kind)
    {
        case Kind::HardDisks:        AddHardDisks       (snapshot);  break;
        case Kind::Floppies35:       AddFloppies35      (snapshot);  break;
        case Kind::MemoryExpansion:  AddMemoryExpansion (snapshot);  break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::AddIoRegisters
//
////////////////////////////////////////////////////////////////////////////////

void StorageDiagnostics::AddIoRegisters (std::vector<DiagnosticsIoRegister> & registers) const
{
    if (m_kind != Kind::MemoryExpansion)
    {
        return;
    }

    for (const MemoryExpansionCard * card : m_refs.memoryExpansions)
    {
        card->AddRegisterDescriptions (registers, std::format ("{}, slot {}", GetDiagnosticsTitle(), card->GetSlot()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::FormatMedia
//
////////////////////////////////////////////////////////////////////////////////

std::string StorageDiagnostics::FormatMedia (const BlockDeviceMedia & media)
{
    std::string  name = std::filesystem::path (media.GetPath()).filename().string();



    if (!media.IsAttached())
    {
        return "Empty";
    }

    return std::format ("{} ({} blocks)", name.empty() ? std::string ("Image") : name, media.GetBlockCount());
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::FormatTransfer
//
////////////////////////////////////////////////////////////////////////////////

std::string StorageDiagnostics::FormatTransfer (const BlockTransferStats & activity)
{
    const char  * verb = (activity.lastOp == BlockDeviceOp::Read) ? "Read" : "Write";



    if (!activity.HasTransfer())
    {
        return "none";
    }

    return (activity.blockCount <= 1) ? std::format ("{} block {}", verb, activity.firstBlock)
                                      : std::format ("{} blocks {} to {}", verb, activity.firstBlock, activity.firstBlock + activity.blockCount - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::FormatResult
//
//  A Sider's code is a sense code and a SCSI disk's a sense key. Casso's block
//  firmware reports ProDOS errors, for either a SCSI disk or a ProFile.
//
////////////////////////////////////////////////////////////////////////////////

std::string StorageDiagnostics::FormatResult (BlockDeviceKind kind, Byte result)
{
    static const std::map<Byte, const char *>  s_kSiderErrors =
    {
        { XebecS1410::kSenseWriteFault,     "write fault"          },
        { XebecS1410::kSenseNotReady,       "not ready"            },
        { XebecS1410::kSenseDataError,      "data error"           },
        { XebecS1410::kSenseInvalidCommand, "invalid command"      },
        { XebecS1410::kSenseIllegalAddress, "block out of range"   },
    };
    static const std::map<Byte, const char *>  s_kScsiErrors =
    {
        { ScsiHardDisk::kSenseNotReady,       "not ready"          },
        { ScsiHardDisk::kSenseMediumError,    "medium error"       },
        { ScsiHardDisk::kSenseIllegalRequest, "block out of range" },
        { ScsiHardDisk::kSenseDataProtect,    "write protected"    },
    };
    constexpr Byte                        kFirstProDosError = 0x27;
    const std::map<Byte, const char *>  & errors            = (kind == BlockDeviceKind::Sider) ? s_kSiderErrors : s_kScsiErrors;
    std::string                           name;



    if (result == 0)
    {
        return "OK";
    }

    if (kind != BlockDeviceKind::ProFile && errors.contains (result))
    {
        name = errors.at (result);
    }
    else if (kind != BlockDeviceKind::Sider && result >= kFirstProDosError)
    {
        name = DeviceEventText::GetProDosError (result);
    }

    return std::format ("{} (${:02X})", name.empty() ? std::string ("unknown error") : name, result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::GetVolumeName
//
//  The name is read again when a write or another image changes the media.
//
////////////////////////////////////////////////////////////////////////////////

std::string StorageDiagnostics::GetVolumeName (const BlockDeviceMedia & media) const
{
    constexpr uint32_t                                 kVolumeBlock = 2;
    VolumeName                                       & entry        = m_volumeNames[&media];
    std::array<Byte, BlockDeviceMedia::kBlockBytes>    block        = {};
    HRESULT                                            hr           = S_OK;
    bool                                               isCurrent    = entry.path == media.GetPath() && entry.version == media.GetVersion() && entry.version != 0;



    if (!isCurrent)
    {
        hr         = media.PeekBlock (kVolumeBlock, block);
        entry      = { media.GetPath(), media.GetVersion(), {} };
        entry.name = SUCCEEDED (hr) ? DeviceValueText::GetVolumeName (block) : std::string();
    }

    return entry.name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::AddMedia
//
//  A drive's image, then with one attached its file, its volume, and the last
//  block used.
//
////////////////////////////////////////////////////////////////////////////////

void StorageDiagnostics::AddMedia (DiagnosticsGroup & group, const BlockDeviceMedia & media) const
{
    std::string              name;
    std::optional<uint32_t>  block = media.GetLastBlock();



    group.rows.push_back (MakeTextRow ("Image", FormatMedia (media)));

    if (!media.IsAttached())
    {
        return;
    }

    name = GetVolumeName (media);

    group.rows.push_back (MakeTextRow ("Path",            media.GetPath()));
    group.rows.push_back (MakeTextRow ("Format",          media.GetFormat()));
    group.rows.push_back (MakeTextRow ("Volume",          name.empty() ? std::string ("none") : name));
    group.rows.push_back (MakeFlagRow ("Write protected", media.IsWriteProtected()));
    group.rows.push_back (MakeFlagRow ("Unsaved changes", media.HasPendingWrites() || media.IsUnsaved()));
    group.rows.push_back (MakeTextRow ("Last block",      block.has_value() ? std::format ("{}", *block) : std::string ("none")));
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::AddActivity
//
//  A drive's last read or write, how it ended, and the data moved so far.
//
////////////////////////////////////////////////////////////////////////////////

void StorageDiagnostics::AddActivity (DiagnosticsGroup & group, BlockDeviceKind kind, const BlockTransferStats & activity)
{
    constexpr double  kKilobyte = 1024.0;



    group.rows.push_back (MakeTextRow ("Last transfer", FormatTransfer (activity)));
    group.rows.push_back (MakeTextRow ("Last result",   activity.HasTransfer() ? FormatResult (kind, activity.result) : std::string ("none")));
    group.rows.push_back (MakeTextRow ("Data read",     std::format ("{:.1f} KB", (double) activity.bytesRead    / kKilobyte)));
    group.rows.push_back (MakeTextRow ("Data written",  std::format ("{:.1f} KB", (double) activity.bytesWritten / kKilobyte)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::GetCardTitle
//
//  A card's slot, then its name as Settings lists it.
//
////////////////////////////////////////////////////////////////////////////////

std::string StorageDiagnostics::GetCardTitle (int slot, const char * device)
{
    const BlockCardSpec  * spec = BlockDeviceCatalog::FindPortCard (device);



    return std::format ("Slot {}: {}", slot, (spec != nullptr) ? spec->label : device);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::AddHardDisks
//
//  The cards in slot order, whatever their kinds.
//
////////////////////////////////////////////////////////////////////////////////

void StorageDiagnostics::AddHardDisks (DiagnosticsSnapshot & snapshot) const
{
    std::multimap<int, std::function<void()>>  cards;



    for (SiderCard * card : m_refs.siderCards)
    {
        cards.emplace (card->GetSlot(), [this, &snapshot, card] { AddSider (snapshot, *card); });
    }

    for (ProFileCard * card : m_refs.proFileCards)
    {
        cards.emplace (card->GetSlot(), [this, &snapshot, card] { AddProFile (snapshot, *card); });
    }

    for (Apple3ProFileCard * card : m_refs.apple3ProFileCards)
    {
        cards.emplace (card->GetSlot(), [this, &snapshot, card] { AddApple3ProFile (snapshot, *card); });
    }

    for (AppleScsiCard * card : m_refs.scsiCards)
    {
        cards.emplace (card->GetSlot(), [this, &snapshot, card] { AddScsi (snapshot, *card); });
    }

    for (const auto & [slot, add] : cards)
    {
        add();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::AddSider
//
//  The card's bus state, then each drive with its controller's phase and
//  command.
//
////////////////////////////////////////////////////////////////////////////////

void StorageDiagnostics::AddSider (DiagnosticsSnapshot & snapshot, SiderCard & card) const
{
    DiagnosticsGroup  group { GetCardTitle (card.GetSlot(), kpszSiderCardDevice), {} };



    card.AddDiagnostics (group);
    snapshot.groups.push_back (std::move (group));

    for (size_t port = 0; port < SiderCard::kPortCount; port++)
    {
        if (card.HasDrive (port))
        {
            const XebecS1410  & drive = card.GetDrive (port);
            DiagnosticsGroup    disk  { std::format ("Drive {}", port + 1), {}, 1 };

            AddMedia             (disk, card.GetDrive (port).GetMedia());
            drive.AddDiagnostics (disk);
            AddActivity          (disk, BlockDeviceKind::Sider, drive.GetActivity());
            snapshot.groups.push_back (std::move (disk));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::AddProFile
//
////////////////////////////////////////////////////////////////////////////////

void StorageDiagnostics::AddProFile (DiagnosticsSnapshot & snapshot, ProFileCard & card) const
{
    ProFileDrive      & drive = card.GetDrive();
    DiagnosticsGroup    group { GetCardTitle (card.GetSlot(), kpszProFileCardDevice), {} };
    DiagnosticsGroup    disk  { "Drive", {}, 1 };



    group.rows.push_back (MakeTextRow ("Firmware", card.IsCassoFirmware() ? "Casso" : "ProFile"));
    group.rows.push_back (MakeHexRow  ("Lines",    card.GetLines(), kByteDigits));

    AddMedia             (disk, drive.GetMedia());
    drive.AddDiagnostics (disk);
    AddActivity          (disk, BlockDeviceKind::ProFile, drive.GetActivity());

    snapshot.groups.push_back (std::move (group));
    snapshot.groups.push_back (std::move (disk));
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::AddApple3ProFile
//
//  The Apple ///'s card has no firmware.
//
////////////////////////////////////////////////////////////////////////////////

void StorageDiagnostics::AddApple3ProFile (DiagnosticsSnapshot & snapshot, Apple3ProFileCard & card) const
{
    ProFileDrive      & drive = card.GetDrive();
    DiagnosticsGroup    group { GetCardTitle (card.GetSlot(), kpszApple3ProFileCardDevice), {} };
    DiagnosticsGroup    disk  { "Drive", {}, 1 };



    group.rows.push_back (MakeHexRow ("Lines", card.GetLines(), kByteDigits));

    AddMedia             (disk, drive.GetMedia());
    drive.AddDiagnostics (disk);
    AddActivity          (disk, BlockDeviceKind::ProFile, drive.GetActivity());

    snapshot.groups.push_back (std::move (group));
    snapshot.groups.push_back (std::move (disk));
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::AddScsi
//
//  The card and the phase its bus is in, the registers of its 5380, the chip
//  between the Apple and the SCSI bus, then the drive at each ID that has an
//  image. An ID with none doesn't answer.
//
////////////////////////////////////////////////////////////////////////////////

void StorageDiagnostics::AddScsi (DiagnosticsSnapshot & snapshot, AppleScsiCard & card) const
{
    static constexpr const char *  kPhases[] = { "bus free", "selection", "message out", "command", "data in", "data out", "status", "message in" };
    DiagnosticsGroup               group     { GetCardTitle (card.GetSlot(), kpszAppleScsiCardDevice), {} };
    DiagnosticsGroup               chip      { "5380 SCSI controller", {}, 1 };



    group.rows.push_back (MakeTextRow ("Firmware", card.IsCassoFirmware() ? "Casso" : "Apple"));
    group.rows.push_back (MakeHexRow  ("Bank",     card.GetBankLatch(), kByteDigits));
    group.rows.push_back (MakeTextRow ("Phase",    kPhases[(size_t) card.GetScsiBus().GetPhase()]));

    card.GetNcr5380().AddDiagnostics (chip);

    snapshot.groups.push_back (std::move (group));
    snapshot.groups.push_back (std::move (chip));

    for (size_t i = 0; i < card.GetTargetCount(); i++)
    {
        const ScsiHardDisk  & target = card.GetTargetAt (i);
        DiagnosticsGroup      disk   { std::format ("Drive at SCSI ID {}", target.GetScsiId()), {}, 1 };



        if (!target.GetMedia().IsAttached())
        {
            continue;
        }

        AddMedia (disk, target.GetMedia());
        disk.rows.push_back (MakeTextRow ("Last command", target.FormatLastCommand()));
        AddActivity (disk, BlockDeviceKind::Scsi, target.GetActivity());

        snapshot.groups.push_back (std::move (disk));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::AddFloppies35
//
//  A //c's disk port, with its chips and the drives on it, or each card in
//  slot order, with its chip and its drives.
//
////////////////////////////////////////////////////////////////////////////////

void StorageDiagnostics::AddFloppies35 (DiagnosticsSnapshot & snapshot) const
{
    std::multimap<int, std::function<void()>>  cards;



    auto  addChip = [&snapshot] (const std::string & name, const auto & chip)
    {
        DiagnosticsGroup  group { name, {}, 1 };

        chip.AddDiagnostics (group);
        snapshot.groups.push_back (std::move (group));
    };

    auto  addChain = [&snapshot] (auto & port, int firstDrive)
    {
        for (size_t i = 0; i < port.GetDriveCount(); i++)
        {
            AddFloppyDrive (snapshot, std::format ("Drive {}", firstDrive + (int) i), port.GetDrive (i).GetMechanism());
        }
    };



    if (m_refs.apple2cSmartPort != nullptr)
    {
        snapshot.groups.push_back ({ "Disk port", {} });
        addChip  ("IWM", m_refs.apple2cSmartPort->GetIwm());
        addChain (m_refs.apple2cSmartPort->GetPort(), 1);
    }

    if (m_refs.apple2cPlusDiskPort != nullptr)
    {
        Apple2cPlusDiskPort  & port      = *m_refs.apple2cPlusDiskPort;
        int                    externals = port.GetExternalCount();

        snapshot.groups.push_back ({ "Disk port", {} });
        addChip ("IWM", port.GetIwm());

        if (m_refs.migChip != nullptr)
        {
            addChip ("MIG", *m_refs.migChip);
        }

        AddFloppyDrive (snapshot, "Internal drive", port.GetInternalDrive());

        for (int i = 0; i < externals; i++)
        {
            AddFloppyDrive (snapshot, std::format ("Drive {}", i + 1), port.GetExternalDrive (i));
        }

        addChain (port.GetPort(), externals + 1);
    }

    for (LironCard * card : m_refs.lironCards)
    {
        cards.emplace (card->GetSlot(), [&snapshot, &addChip, &addChain, card]
        {
            snapshot.groups.push_back ({ GetCardTitle (card->GetSlot(), kpszLironCardDevice), {} });
            addChip  ("IWM", card->GetIwm());
            addChain (*card, 1);
        });
    }

    for (Apple35ControllerCard * card : m_refs.apple35Cards)
    {
        cards.emplace (card->GetSlot(), [&snapshot, &addChip, card]
        {
            snapshot.groups.push_back ({ GetCardTitle (card->GetSlot(), kpszApple35CardDevice), {} });
            addChip ("SWIM", card->GetCardMemory().GetIwm());

            for (int i = 0; i < Apple35CardMemory::kDrives; i++)
            {
                AddFloppyDrive (snapshot, std::format ("Drive {}", i + 1), card->GetCardMemory().GetDrive (i));
            }
        });
    }

    for (const auto & [slot, add] : cards)
    {
        add();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::AddFloppyDrive
//
////////////////////////////////////////////////////////////////////////////////

void StorageDiagnostics::AddFloppyDrive (DiagnosticsSnapshot & snapshot, const std::string & title, const Sony35Drive & drive)
{
    DiagnosticsGroup  group { title, {}, 1 };
    std::string       name  = std::filesystem::path (drive.GetImagePath()).filename().string();



    group.rows.push_back (MakeTextRow ("Disk",            drive.HasDisk() ? (name.empty() ? std::string ("Inserted") : name) : std::string ("Empty")));
    group.rows.push_back (MakeTextRow ("Sides",           std::format ("{}", drive.GetSides())));
    group.rows.push_back (MakeFlagRow ("Write protected", drive.IsWriteProtected()));
    group.rows.push_back (MakeFlagRow ("Motor",           drive.IsMotorOn()));
    group.rows.push_back (MakeTextRow ("Track",           std::format ("{}", drive.GetTrack())));
    group.rows.push_back (MakeTextRow ("Side",            std::format ("{}", drive.GetSide())));

    snapshot.groups.push_back (std::move (group));
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::AddMemoryExpansion
//
////////////////////////////////////////////////////////////////////////////////

void StorageDiagnostics::AddMemoryExpansion (DiagnosticsSnapshot & snapshot) const
{
    for (const MemoryExpansionCard * card : m_refs.memoryExpansions)
    {
        DiagnosticsGroup  group { std::format ("Slot {}", card->GetSlot()), {} };

        card->AddDiagnostics (group);
        snapshot.groups.push_back (std::move (group));
    }
}
