#include "Pch.h"

#include "Config/LaunchPlacement.h"
#include "Config/TemporaryMachine.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceAttachments.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/Disk/ImageClassifier.h"
#include "Machines/MachineDefinitions.h"
#include "Shell/BootDriveRule.h"
#include "Machines/MachineDefinition.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageFacts::FromHeader
//
////////////////////////////////////////////////////////////////////////////////

DiskImageFacts DiskImageFacts::FromHeader (std::wstring_view extension, uint64_t fileBytes, std::span<const Byte> head)
{
    DiskImageFacts  facts;



    if (_wcsicmp (std::wstring (extension).c_str(), L".d13") == 0)
    {
        facts.kind = LaunchImageKind::ThirteenSector;
        return facts;
    }

    return FromClass (ImageClassifier::ClassifyHeader (extension, fileBytes, head));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageFacts::Read
//
////////////////////////////////////////////////////////////////////////////////

DiskImageFacts DiskImageFacts::Read (IDiskFileIo & fileIo, const std::string & path)
{
    DiskImageFacts  facts;



    if (_wcsicmp (fs::path (path).extension().wstring().c_str(), L".d13") == 0)
    {
        facts.kind = LaunchImageKind::ThirteenSector;
        return facts;
    }

    return FromClass (ImageClassifier::Classify (fileIo, path));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageFacts::FromClass
//
//  A Disk II mounts sector, nibble, WOZ and 2IMG images. A 5.25-inch image in
//  a Disk Copy container is blocks, so it goes on a 3.5-inch drive, which
//  takes a 140K block image. So does a 3.5-inch WOZ image, which every
//  3.5-inch drive reads.
//
////////////////////////////////////////////////////////////////////////////////

DiskImageFacts DiskImageFacts::FromClass (const ImageClass & imageClass)
{
    DiskImageFacts  facts;
    bool            isDiskIiLayout = imageClass.layout == ImageLayout::Sector
                                  || imageClass.layout == ImageLayout::Nibble
                                  || imageClass.layout == ImageLayout::Woz
                                  || imageClass.layout == ImageLayout::TwoImg;



    if (!imageClass.IsClassified())
    {
        return facts;
    }

    facts.blocks = imageClass.blockCount;

    if (imageClass.formFactor == ImageFormFactor::Floppy525 && isDiskIiLayout)
    {
        facts.kind = LaunchImageKind::Floppy525;
    }
    else if (imageClass.blockCount == 0)
    {
        facts.kind = LaunchImageKind::Unsupported;
    }
    else if (imageClass.formFactor == ImageFormFactor::HardDisk)
    {
        facts.kind = LaunchImageKind::HardDisk;
    }
    else if (imageClass.formFactor == ImageFormFactor::Floppy525 || imageClass.formFactor == ImageFormFactor::Floppy35)
    {
        facts.kind = LaunchImageKind::FloppyBlocks;
    }

    return facts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchPlacement::Place
//
//  A plan with a refusal has no config. The only disk image in the copy is the
//  one being opened. A copy with less than 64K gets a language card, since
//  ProDOS requires 64K.
//
////////////////////////////////////////////////////////////////////////////////

LaunchPlan LaunchPlacement::Place (
    const DiskImageFacts  & facts,
    const std::string     & imagePath,
    const StockMachine    & machine,
    const MachineConfig   & savedConfig)
{
    LaunchPlan    plan;
    std::wstring  reason;
    bool          isBlocks = facts.kind == LaunchImageKind::FloppyBlocks || facts.kind == LaunchImageKind::HardDisk;



    plan.config = TemporaryMachine::MakeCopy (savedConfig);

    if (facts.kind == LaunchImageKind::Unsupported)
    {
        reason = L"it isn't a disk image Casso can boot";
    }
    else if (machine.romBoot == RomBoot::BuiltInDrive && facts.kind != LaunchImageKind::Floppy525)
    {
        reason = L"it boots only 16-sector 5.25-inch disks";
    }
    else if (!isBlocks)
    {
        size_t  position   = 0;
        bool    hasDrive   = !machine.hasSlots || plan.config.AttachedDiskIiDriveCount() > 0 || EnableDiskIi (plan.config);
        bool    hasPort525 = HasDiskPortDrive (plan.config, kpszDiskIicDevice, position);



        if (hasDrive)
        {
            plan.disk1Path = imagePath;
        }
        else
        {
            reason = L"it has no 5.25-inch drive";
        }

        //  The //c Plus takes a 5.25-inch drive on its disk port, after any
        //  3.5-inch drives there.
        if (hasDrive && !machine.has525 && !hasPort525)
        {
            PortConfig  * diskPort = nullptr;
            PortConfig    drive;



            drive.device = kpszDiskIicDevice;

            for (PortConfig & port : plan.config.ports)
            {
                diskPort = port.name == "disk" ? &port : diskPort;
            }

            if (diskPort != nullptr)
            {
                diskPort->chain.push_back (drive);
            }
            else
            {
                reason = L"it has no 5.25-inch drive";
            }
        }

        //  The ][ monitor doesn't boot a disk, so slot 6 is started for it.
        if (hasDrive && machine.romBoot == RomBoot::None)
        {
            plan.config.bootSlot = FindEnabledSlot (plan.config, kpszDiskIiDevice);
        }
    }
    else if (machine.hasSlots)
    {
        PlaceOnCard (plan, facts, imagePath, machine, reason);
    }
    else
    {
        PlaceOnPort (plan, facts, imagePath, reason);
    }

    if (!reason.empty())
    {
        plan            = LaunchPlan();
        plan.refusal    = std::format (L"The {} can't open {}: {}.",
                                       machine.label,
                                       fs::path (imagePath).filename().wstring(),
                                       reason);
        return plan;
    }

    if (plan.config.GetTotalRamK() < (uint32_t) kMinimumRamK)
    {
        AddLanguageCard (plan.config);
    }

    return plan;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchPlacement::PlaceSecond
//
//  The refusals are complete sentences, for a message box and for the MCP
//  server. Drive 2 is on drive 1's card or port,
//  so the first image has to be a 5.25-inch one too.
//
////////////////////////////////////////////////////////////////////////////////

void LaunchPlacement::PlaceSecond (
    LaunchPlan            & plan,
    const DiskImageFacts  & facts,
    const std::string     & imagePath,
    const StockMachine    & machine)
{
    std::wstring  reason;



    if (!facts.IsFloppy525())
    {
        reason = L"It isn't a 5.25-inch disk image.";
    }
    else if (plan.disk1Path.empty())
    {
        reason = L"The first image isn't a 5.25-inch disk image.";
    }
    else if (!TryAddDrive2 (plan.config, machine))
    {
        reason = std::format (L"The {} takes only one 5.25-inch drive.", machine.label);
    }

    if (!reason.empty())
    {
        plan         = LaunchPlan();
        plan.refusal = std::format (L"{} can't go in drive 2. {}", fs::path (imagePath).filename().wstring(), reason);
        return;
    }

    plan.disk2Path = imagePath;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchPlacement::TryAddDrive2
//
//  Attaches a drive to the second connector of the Disk II card, or a Disk
//  IIc to the //c's disk port, after any 3.5-inch drives there. The //c Plus
//  takes one 5.25-inch drive, which is drive 1. An Apple /// without an
//  external drive gets one.
//
////////////////////////////////////////////////////////////////////////////////

bool LaunchPlacement::TryAddDrive2 (MachineConfig & config, const StockMachine & machine)
{
    bool        isAdded  = false;
    PortConfig  drive;



    if (machine.hasSlots)
    {
        return config.SetDiskIiPortAttached (1, true);
    }

    if (!machine.has525)
    {
        return false;
    }

    if (machine.romBoot == RomBoot::BuiltInDrive)
    {
        config.externalDrives = std::max (config.externalDrives, 1);
        return true;
    }

    isAdded = config.CountDiskPortFloppies() > 0 || config.SetDiskPortAttached (true);

    for (PortConfig & port : config.ports)
    {
        if (!isAdded && port.name == "disk")
        {
            drive.device = kpszDiskIicDevice;
            port.chain.push_back (drive);
            isAdded = true;
        }
    }

    return isAdded;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchPlacement::PlaceAsIs
//
//  The refusal is the picker's line beside the machine, such as "Your Apple
//  ][+ doesn't have a 3.5-inch drive". ProDOS requires 64K, so an image
//  on a machine with less isn't taken as it is.
//
////////////////////////////////////////////////////////////////////////////////

LaunchPlan LaunchPlacement::PlaceAsIs (
    const DiskImageFacts  & facts,
    const std::string     & imagePath,
    const StockMachine    & machine,
    const MachineConfig   & savedConfig)
{
    LaunchPlan    plan;
    std::wstring  reason;
    bool          isBlocks = facts.kind == LaunchImageKind::FloppyBlocks || facts.kind == LaunchImageKind::HardDisk;



    plan.config = savedConfig;

    if (facts.kind == LaunchImageKind::Unsupported)
    {
        reason = L"can't boot this image";
    }
    else if (machine.romBoot == RomBoot::BuiltInDrive && facts.kind != LaunchImageKind::Floppy525)
    {
        reason = L"boots only 16-sector 5.25-inch disks";
    }
    else if (!isBlocks)
    {
        PlaceDisk525AsIs (plan, imagePath, machine, reason);
    }
    else
    {
        PlaceBlocksAsIs (plan, facts, imagePath, machine, reason);
    }

    if (reason.empty() && plan.config.GetTotalRamK() < (uint32_t) kMinimumRamK)
    {
        reason = L"has less than 64K of memory";
    }

    if (!reason.empty())
    {
        plan         = LaunchPlan();
        plan.refusal = std::format (L"Your {} {}", machine.label, reason);
    }

    return plan;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchPlacement::Check
//
//  A machine that can't take the image as it is takes it in a temporary
//  copy when Place can add what's missing. When Place can't, the warning is
//  Place's reason.
//
////////////////////////////////////////////////////////////////////////////////

MachineCheck LaunchPlacement::Check (
    const DiskImageFacts  & facts,
    const std::string     & imagePath,
    const StockMachine    & machine,
    const MachineConfig   & savedConfig)
{
    MachineCheck  check;
    LaunchPlan    asIs = PlaceAsIs (facts, imagePath, machine, savedConfig);
    LaunchPlan    copy;



    if (!asIs.IsRefused())
    {
        check.fit = MachineFit::AsIs;
        return check;
    }

    copy = Place (facts, imagePath, machine, savedConfig);

    if (copy.IsRefused())
    {
        check.fit     = MachineFit::CantBoot;
        check.warning = copy.refusal;
        return check;
    }

    check.fit     = MachineFit::NeedsAdditions;
    check.warning = asIs.refusal;
    check.added   = ListAdditions (facts, machine, savedConfig, copy);
    check.removed = copy.removed;
    return check;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchPlacement::FormatTemporaryLabel
//
//  "Use a temporary copy of your Apple //e with a 3.5-inch drive and
//  controller in slot 7 added and the SCSI card removed".
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LaunchPlacement::FormatTemporaryLabel (const MachineCheck & check, const StockMachine & machine)
{
    std::wstring  label = std::format (L"Use a temporary copy of your {}", machine.label);



    if (!check.added.empty())
    {
        label += L" with " + JoinList (check.added) + L" added";
    }

    if (!check.removed.empty())
    {
        label += (check.added.empty() ? L" with " : L" and ") + JoinList (check.removed) + L" removed";
    }

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchPlacement::FormatAddingNote
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LaunchPlacement::FormatAddingNote (const MachineCheck & check)
{
    if (check.added.empty())
    {
        return {};
    }

    return L"Temporarily adding " + JoinList (check.added);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchPlacement::JoinList
//
//  "a", "a and b", "a, b, and c".
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LaunchPlacement::JoinList (const std::vector<std::wstring> & items)
{
    std::wstring  text;



    for (size_t i = 0; i < items.size(); i++)
    {
        bool  isLast = i + 1 == items.size();



        if (i > 0)
        {
            text += (items.size() == 2) ? L" and " : (isLast ? L", and " : L", ");
        }

        text += items[i];
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchPlacement::ListAdditions
//
//  What Place added to the copy: a drive and its controller, and a language
//  card on a machine with less than 64K.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> LaunchPlacement::ListAdditions (const DiskImageFacts & facts, const StockMachine & machine, const MachineConfig & savedConfig, const LaunchPlan & copy)
{
    std::vector<std::wstring>  parts;
    LaunchPlan                 asIs;
    std::wstring               noDrive;
    bool                       isBlocks     = facts.kind == LaunchImageKind::FloppyBlocks || facts.kind == LaunchImageKind::HardDisk;
    bool                       hasAddedLc   = savedConfig.GetTotalRamK() < (uint32_t) kMinimumRamK;
    bool                       hasAddedCard = !copy.addedSlots.empty();



    asIs.config = savedConfig;

    //  For a 5.25-inch image on a machine that has the drive, only the
    //  language card is added.
    if (!isBlocks)
    {
        PlaceDisk525AsIs (asIs, std::string(), machine, noDrive);
    }

    if (!isBlocks && !noDrive.empty() && machine.hasSlots)
    {
        parts.push_back (std::format (L"a 5.25-inch drive and controller in slot {}", FindEnabledSlot (copy.config, kpszDiskIiDevice)));
    }
    else if (!isBlocks && !noDrive.empty())
    {
        parts.push_back (L"a 5.25-inch drive on the disk port");
    }
    else if (facts.kind == LaunchImageKind::HardDisk && hasAddedCard)
    {
        parts.push_back (std::format (L"a hard disk controller in slot {}", kBootSlot));
    }
    else if (isBlocks && hasAddedCard)
    {
        parts.push_back (std::format (L"a 3.5-inch drive and controller in slot {}", kBootSlot));
    }
    else if (isBlocks && !machine.hasSlots)
    {
        parts.push_back (L"a 3.5-inch drive on the disk port");
    }

    if (hasAddedLc)
    {
        parts.push_back (L"a language card");
    }

    return parts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchPlacement::PlaceDisk525AsIs
//
//  The //c's drive is built in. The //c Plus takes a 5.25-inch drive on its
//  disk port.
//
////////////////////////////////////////////////////////////////////////////////

void LaunchPlacement::PlaceDisk525AsIs (LaunchPlan & plan, const std::string & imagePath, const StockMachine & machine, std::wstring & outReason)
{
    size_t  position = 0;
    bool    hasDrive = machine.hasSlots ? plan.config.AttachedDiskIiDriveCount() > 0
                                        : machine.has525 || HasDiskPortDrive (plan.config, kpszDiskIicDevice, position);



    if (!hasDrive)
    {
        outReason = L"doesn't have a 5.25-inch drive";
        return;
    }

    plan.disk1Path = imagePath;

    if (machine.romBoot == RomBoot::None)
    {
        plan.config.bootSlot = FindEnabledSlot (plan.config, kpszDiskIiDevice);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchPlacement::PlaceBlocksAsIs
//
//  A hard disk image goes on the first SCSI card, and a 3.5-inch-size image
//  on the first UniDisk 3.5 interface card. That card's slot is started,
//  since a card in a higher slot boots first. Without slots, a 3.5-inch-size
//  image goes in the //c Plus's internal drive, else on the first 3.5-inch
//  drive of the disk port.
//
////////////////////////////////////////////////////////////////////////////////

void LaunchPlacement::PlaceBlocksAsIs (LaunchPlan & plan, const DiskImageFacts & facts, const std::string & imagePath, const StockMachine & machine, std::wstring & outReason)
{
    BlockDeviceAttachments::Attachment               attachment;
    std::vector<BlockDeviceAttachments::Attachment>  hd;
    std::vector<BlockDeviceAttachments::Attachment>  smartPort;
    std::string                                      error;
    HRESULT                                          hr         = S_OK;
    size_t                                           position   = 0;
    bool                                             isHardDisk = facts.kind == LaunchImageKind::HardDisk;



    attachment.image = imagePath;

    if (machine.hasSlots)
    {
        attachment.slot = FindEnabledSlot (plan.config, isHardDisk ? kpszAppleScsiCardDevice : kpszLironCardDevice);

        if (attachment.slot == 0)
        {
            outReason = isHardDisk ? L"doesn't have a hard disk controller" : L"doesn't have a 3.5-inch drive";
            return;
        }

        plan.config.bootSlot = attachment.slot;
        hd.push_back (attachment);
    }
    else if (isHardDisk)
    {
        outReason = L"doesn't have a hard disk";
        return;
    }
    else
    {
        for (PortConfig & port : plan.config.ports)
        {
            if (port.name == BootDriveRule::kpszInternalPort && port.device == kpszApple35DriveDevice)
            {
                port.image = imagePath;
                return;
            }
        }

        if (!HasDiskPortDrive (plan.config, kpszUniDisk35Device, position) && !HasDiskPortDrive (plan.config, kpszApple35DriveDevice, position))
        {
            outReason = L"doesn't have a 3.5-inch drive";
            return;
        }

        attachment.chain = (int) position + 1;
        smartPort.push_back (attachment);
    }

    hr = BlockDeviceAttachments::Apply (hd, smartPort, plan.config, error);

    if (FAILED (hr))
    {
        outReason = TextEncoding::NarrowToWide (error);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchPlacement::FindEnabledSlot
//
//  The first enabled slot with the device; 0 when none has it.
//
////////////////////////////////////////////////////////////////////////////////

int LaunchPlacement::FindEnabledSlot (const MachineConfig & config, const char * device)
{
    for (const SlotConfig & entry : config.slots)
    {
        if (entry.enabled && entry.device == device)
        {
            return entry.slot;
        }
    }

    return 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchPlacement::HasDiskPortDrive
//
//  Whether the disk port has the drive, and its position in the chain.
//
////////////////////////////////////////////////////////////////////////////////

bool LaunchPlacement::HasDiskPortDrive (const MachineConfig & config, const char * device, size_t & outPosition)
{
    const PortConfig  * diskPort = config.FindPort ("disk");



    if (diskPort == nullptr)
    {
        return false;
    }

    for (size_t i = 0; i < diskPort->chain.size(); i++)
    {
        if (diskPort->chain[i].device == device)
        {
            outPosition = i;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchPlacement::EnableDiskIi
//
//  Turns on a Disk II card the user disabled, and plugs a drive into its
//  first connector when nothing is plugged in. False when the machine has no
//  Disk II card.
//
////////////////////////////////////////////////////////////////////////////////

bool LaunchPlacement::EnableDiskIi (MachineConfig & config)
{
    for (SlotConfig & entry : config.slots)
    {
        bool  hasDrive = entry.ports.empty();



        if (entry.device != kpszDiskIiDevice)
        {
            continue;
        }

        for (const PortConfig & port : entry.ports)
        {
            hasDrive = hasDrive || !port.device.empty();
        }

        entry.enabled = true;

        if (!hasDrive)
        {
            entry.ports[0].device = kpszDiskIiDrive;
        }

        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchPlacement::ResolveFirmware
//
//  A card the placement added has no firmware path yet, and neither does a
//  drive it put on the disk port. A card the catalog doesn't list for the
//  model runs Casso's firmware, so only its drives are looked up.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LaunchPlacement::ResolveFirmware (
    LaunchPlan                                & plan,
    const std::string                         & machineId,
    const std::vector<fs::path>               & searchPaths,
    const MachineConfigLoader::FileResolver   & resolver,
    std::string                               & outError)
{
    HRESULT                    hr         = S_OK;
    const MachineDefinition  * definition = MachineDefinitions::Find (machineId);



    for (SlotConfig & slot : plan.config.slots)
    {
        const BlockCardSpec  * card    = BlockDeviceCatalog::FindCard (slot.device);
        bool                   isAdded = std::ranges::find (plan.addedSlots, slot.slot) != plan.addedSlots.end();



        if (card == nullptr)
        {
            continue;
        }

        //  A drive the placement put on a card the machine had, with the image.
        if (!isAdded)
        {
            for (PortConfig & port : slot.ports)
            {
                if (!port.image.empty())
                {
                    MachineConfigLoader::ResolveDriveFirmware (searchPaths, resolver, port, slot.deviceProblem);
                }
            }

            continue;
        }

        if (BlockDeviceCatalog::CanHost (*card, machineId))
        {
            MachineConfigLoader::ResolveBlockCard (machineId, searchPaths, resolver, slot);
            continue;
        }

        for (PortConfig & port : slot.ports)
        {
            MachineConfigLoader::ResolveDriveFirmware (searchPaths, resolver, port, slot.deviceProblem);
        }
    }

    hr = MachineConfigLoader::ResolveDiskPortChains (searchPaths, resolver, plan.config.ports, outError,
                                                     definition != nullptr ? (size_t) definition->diskPortFloppyCount : 1,
                                                     definition != nullptr ? (size_t) definition->diskPortApple35Count : 0);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchPlacement::PlaceOnPort
//
//  A model without slots: a 3.5-inch-size image goes in the //c Plus's
//  internal drive, else on the first drive of the disk port. The disk port
//  doesn't take a hard disk.
//
////////////////////////////////////////////////////////////////////////////////

void LaunchPlacement::PlaceOnPort (LaunchPlan & plan, const DiskImageFacts & facts, const std::string & imagePath, std::wstring & outReason)
{
    PortConfig                                   * internal  = nullptr;
    std::vector<BlockDeviceAttachments::Attachment>  smartPort (1);
    std::string                                    error;
    HRESULT                                        hr        = S_OK;
    bool                                           hasDiskPort = plan.config.FindPort ("disk") != nullptr;



    if (!hasDiskPort)
    {
        outReason = L"it has no slot or disk port for the image";
        return;
    }

    if (facts.kind == LaunchImageKind::HardDisk)
    {
        outReason = L"the disk port doesn't take a hard disk image";
        return;
    }

    for (PortConfig & port : plan.config.ports)
    {
        if (port.name == BootDriveRule::kpszInternalPort && port.device == kpszApple35DriveDevice)
        {
            internal = &port;
        }
    }

    if (internal != nullptr)
    {
        internal->image = imagePath;
        return;
    }

    smartPort[0].chain = 1;
    smartPort[0].image = imagePath;

    hr = BlockDeviceAttachments::Apply ({}, smartPort, plan.config, error);

    if (FAILED (hr))
    {
        outReason = TextEncoding::NarrowToWide (error);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchPlacement::PlaceOnCard
//
//  A hard disk image goes on the copy's first SCSI card, or on one added in
//  slot 7. A 3.5-inch-size image goes on a UniDisk 3.5 interface card in
//  slot 7, since the ROM boots from slot 7 first and slot 6's Disk II, with
//  no disk, stops the search before slot 5.
//
////////////////////////////////////////////////////////////////////////////////

void LaunchPlacement::PlaceOnCard (LaunchPlan & plan, const DiskImageFacts & facts, const std::string & imagePath, const StockMachine & machine, std::wstring & outReason)
{
    const BlockCardSpec                            * liron  = BlockDeviceCatalog::FindCard (kpszLironCardDevice);
    std::vector<BlockDeviceAttachments::Attachment>  hd (1);
    std::string                                      error;
    HRESULT                                          hr     = S_OK;
    int                                              slot   = 0;



    if (facts.kind == LaunchImageKind::HardDisk)
    {
        for (const SlotConfig & entry : plan.config.slots)
        {
            if (slot == 0 && entry.enabled && entry.device == kpszAppleScsiCardDevice)
            {
                slot = entry.slot;
            }
        }

        if (slot == 0)
        {
            slot = PutCardInBootSlot (plan, kpszAppleScsiCardDevice, machine.is6502).slot;
        }
    }
    else
    {
        if (!BlockDeviceCatalog::CanHost (*liron, machine.id))
        {
            outReason = std::format (L"the {} works in the {}",
                                     TextEncoding::NarrowToWide (liron->label),
                                     TextEncoding::NarrowToWide (BlockDeviceCatalog::GetHostList (*liron)));
            return;
        }

        slot = PutCardInBootSlot (plan, kpszLironCardDevice, machine.is6502).slot;
    }

    hd[0].slot  = slot;
    hd[0].image = imagePath;

    //  A ROM that passes over the card, or boots nothing, has the card's
    //  slot started for it.
    if (machine.romBoot != RomBoot::AnyCard)
    {
        plan.config.bootSlot = slot;
    }

    hr = BlockDeviceAttachments::Apply (hd, {}, plan.config, error);

    if (FAILED (hr))
    {
        outReason = TextEncoding::NarrowToWide (error);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchPlacement::PutCardInBootSlot
//
//  Replaces whatever slot 7 has in the copy. A card added to a 6502 model
//  runs Casso's block firmware, which uses 6502 instructions only.
//
////////////////////////////////////////////////////////////////////////////////

SlotConfig & LaunchPlacement::PutCardInBootSlot (LaunchPlan & plan, const char * device, bool is6502)
{
    const BlockCardSpec  * card  = BlockDeviceCatalog::FindCard (device);
    SlotConfig           * entry = nullptr;



    for (SlotConfig & existing : plan.config.slots)
    {
        if (existing.slot == kBootSlot)
        {
            entry = &existing;
        }
    }

    if (entry == nullptr)
    {
        plan.config.slots.push_back (SlotConfig());
        entry = &plan.config.slots.back();
    }

    if (entry->enabled && !entry->device.empty())
    {
        const BlockCardSpec  * replaced = BlockDeviceCatalog::FindCard (entry->device);



        plan.removed.push_back (replaced != nullptr ? std::format (L"the {} in slot {}", TextEncoding::NarrowToWide (replaced->label), kBootSlot)
                                                    : std::format (L"the card in slot {}", kBootSlot));
    }

    *entry               = SlotConfig();
    entry->slot          = kBootSlot;
    entry->device        = device;
    entry->firmware      = card->defaultFirmware;
    entry->cassoFirmware = is6502 && card->hasCassoFirmware;

    plan.addedSlots.push_back (kBootSlot);

    return *entry;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchPlacement::AddLanguageCard
//
////////////////////////////////////////////////////////////////////////////////

void LaunchPlacement::AddLanguageCard (MachineConfig & config)
{
    InternalDevice  card;



    card.type = kpszLanguageCardDevice;
    config.internalDevices.push_back (card);
}
