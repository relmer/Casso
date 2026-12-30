#include "Pch.h"

#include "Shell/StorageDiagnostics.h"
#include "Debugger/DeviceValueText.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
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
            return !m_refs.floppy35Drives.empty();

        case Kind::Controllers:
            return !m_refs.lironCards.empty() || !m_refs.apple35Cards.empty() || !m_refs.scsiCards.empty() ||
                   !m_refs.siderCards.empty() || !m_refs.proFileCards.empty() || !m_refs.apple3ProFileCards.empty() ||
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
        case Kind::Controllers:      return "drive-controllers";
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
        case Kind::Controllers:      return "Drive controllers";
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
        case Kind::Controllers:      AddControllers     (snapshot);  break;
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
//  A drive's image, then with one attached its volume, whether it is write
//  protected and the last block used.
//
////////////////////////////////////////////////////////////////////////////////

void StorageDiagnostics::AddMedia (DiagnosticsGroup & group, const std::string & label, const BlockDeviceMedia & media) const
{
    std::string              name;
    std::optional<uint32_t>  block = media.GetLastBlock();



    group.rows.push_back (MakeTextRow (label, FormatMedia (media)));

    if (!media.IsAttached())
    {
        return;
    }

    name = GetVolumeName (media);

    group.rows.push_back (MakeTextRow (label + " volume",          name.empty() ? std::string ("none") : name));
    group.rows.push_back (MakeFlagRow (label + " write protected", media.IsWriteProtected()));
    group.rows.push_back (MakeTextRow (label + " last block",      block.has_value() ? std::format ("{}", *block) : std::string ("none")));
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::AddHardDisks
//
////////////////////////////////////////////////////////////////////////////////

void StorageDiagnostics::AddHardDisks (DiagnosticsSnapshot & snapshot) const
{
    for (SiderCard * card : m_refs.siderCards)
    {
        DiagnosticsGroup  group { std::format ("Sider, slot {}", card->GetSlot()), {} };

        group.rows.push_back (MakeHexRow ("Status", card->GetStatus(), kByteDigits));

        for (size_t port = 0; port < SiderCard::kPortCount; port++)
        {
            if (card->HasDrive (port))
            {
                AddMedia (group, std::format ("Drive {}", port + 1), card->GetDrive (port).GetMedia());
            }
        }

        snapshot.groups.push_back (std::move (group));
    }

    for (ProFileCard * card : m_refs.proFileCards)
    {
        DiagnosticsGroup  group { std::format ("ProFile, slot {}", card->GetSlot()), {} };

        group.rows.push_back (MakeTextRow ("Firmware", card->IsCassoFirmware() ? "Casso" : "ProFile"));
        group.rows.push_back (MakeHexRow  ("Lines",    card->GetLines(), kByteDigits));
        AddMedia (group, "Drive", card->GetDrive().GetMedia());
        group.rows.push_back (MakeFlagRow ("Busy",     card->GetDrive().IsBusy()));

        snapshot.groups.push_back (std::move (group));
    }

    for (Apple3ProFileCard * card : m_refs.apple3ProFileCards)
    {
        DiagnosticsGroup  group { std::format ("ProFile, slot {}", card->GetSlot()), {} };

        group.rows.push_back (MakeHexRow  ("Lines", card->GetLines(), kByteDigits));
        group.rows.push_back (MakeTextRow ("Drive", FormatMedia (card->GetDrive().GetMedia())));
        group.rows.push_back (MakeFlagRow ("Busy",  card->GetDrive().IsBusy()));

        snapshot.groups.push_back (std::move (group));
    }

    for (AppleScsiCard * card : m_refs.scsiCards)
    {
        DiagnosticsGroup  group { std::format ("SCSI card, slot {}", card->GetSlot()), {} };

        group.rows.push_back (MakeTextRow ("Firmware", card->IsCassoFirmware() ? "Casso" : "Apple"));
        group.rows.push_back (MakeHexRow  ("Bank",     card->GetBankLatch(), kByteDigits));

        for (size_t i = 0; i < card->GetTargetCount(); i++)
        {
            const ScsiHardDisk  & target = card->GetTargetAt (i);

            AddMedia (group, std::format ("ID {}", target.GetScsiId()), target.GetMedia());
        }

        snapshot.groups.push_back (std::move (group));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::AddFloppies35
//
////////////////////////////////////////////////////////////////////////////////

void StorageDiagnostics::AddFloppies35 (DiagnosticsSnapshot & snapshot) const
{
    for (size_t i = 0; i < m_refs.floppy35Drives.size(); i++)
    {
        const Sony35Drive  & drive = *m_refs.floppy35Drives[i];
        DiagnosticsGroup     group { std::format ("Drive {}", i + 1), {} };
        std::string          name  = std::filesystem::path (drive.GetImagePath()).filename().string();

        group.rows.push_back (MakeTextRow ("Disk",            drive.HasDisk() ? (name.empty() ? std::string ("Inserted") : name) : std::string ("Empty")));
        group.rows.push_back (MakeTextRow ("Sides",           std::format ("{}", drive.GetSides())));
        group.rows.push_back (MakeFlagRow ("Write protected", drive.IsWriteProtected()));
        group.rows.push_back (MakeFlagRow ("Motor",           drive.IsMotorOn()));
        group.rows.push_back (MakeTextRow ("Track",           std::format ("{}", drive.GetTrack())));
        group.rows.push_back (MakeTextRow ("Side",            std::format ("{}", drive.GetSide())));

        snapshot.groups.push_back (std::move (group));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics::AddControllers
//
//  The IWM of each 3.5-inch card and of a //c's disk port, the //c Plus's MIG,
//  each SCSI card's 5380, each ProFile, and each Sider card and its drives'
//  controllers.
//
////////////////////////////////////////////////////////////////////////////////

void StorageDiagnostics::AddControllers (DiagnosticsSnapshot & snapshot) const
{
    auto  addGroup = [&snapshot] (const std::string & name, const auto & chip)
    {
        DiagnosticsGroup  group { name, {} };

        chip.AddDiagnostics (group);
        snapshot.groups.push_back (std::move (group));
    };



    if (m_refs.apple2cSmartPort != nullptr)
    {
        addGroup ("IWM", m_refs.apple2cSmartPort->GetIwm());
    }

    if (m_refs.apple2cPlusDiskPort != nullptr)
    {
        addGroup ("IWM", m_refs.apple2cPlusDiskPort->GetIwm());
    }

    if (m_refs.migChip != nullptr)
    {
        addGroup ("MIG", *m_refs.migChip);
    }

    for (LironCard * card : m_refs.lironCards)
    {
        addGroup (std::format ("IWM, slot {}", card->GetSlot()), card->GetIwm());
    }

    for (Apple35ControllerCard * card : m_refs.apple35Cards)
    {
        addGroup (std::format ("SWIM, slot {}", card->GetSlot()), card->GetCardMemory().GetIwm());
    }

    for (AppleScsiCard * card : m_refs.scsiCards)
    {
        addGroup (std::format ("5380, slot {}", card->GetSlot()), card->GetNcr5380());

        for (size_t i = 0; i < card->GetTargetCount(); i++)
        {
            const ScsiHardDisk  & target = card->GetTargetAt (i);

            snapshot.groups.back().rows.push_back (MakeTextRow (std::format ("ID {} last command", target.GetScsiId()), target.FormatLastCommand()));
        }
    }

    for (ProFileCard * card : m_refs.proFileCards)
    {
        addGroup (std::format ("ProFile, slot {}", card->GetSlot()), card->GetDrive());
    }

    for (Apple3ProFileCard * card : m_refs.apple3ProFileCards)
    {
        addGroup (std::format ("ProFile, slot {}", card->GetSlot()), card->GetDrive());
    }

    for (SiderCard * card : m_refs.siderCards)
    {
        addGroup (std::format ("Sider, slot {}", card->GetSlot()), *card);

        for (size_t port = 0; port < SiderCard::kPortCount; port++)
        {
            if (card->HasDrive (port))
            {
                addGroup (std::format ("Sider drive {}, slot {}", port + 1, card->GetSlot()), card->GetDrive (port));
            }
        }
    }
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
