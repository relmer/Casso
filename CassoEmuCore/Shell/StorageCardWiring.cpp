#include "Pch.h"

#include "StorageCardWiring.h"

#include "Audio/DriveAudioMixer.h"
#include "Audio/Floppy35AudioSource.h"
#include "Core/MachineConfig.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/ProFileCard.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
#include "Devices/BlockDevice/SiderCard.h"
#include "Devices/BlockDevice/StockHardDiskImage.h"
#include "Devices/Disk/Chd/ChdImage.h"
#include "Devices/Disk/Chd/ChdDiskFile.h"
#include "Devices/Floppy35/Apple2cPlusDiskPort.h"
#include "Devices/Floppy35/Apple2cSmartPort.h"
#include "Devices/Floppy35/Apple35ControllerCard.h"
#include "Devices/Floppy35/LironCard.h"
#include "Machines/Apple2/Apple2cPlus/MigChip.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/CxxxRomRouter.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2c/Apple2cRomBank.h"
#include "WasapiAudio.h"
#include "../AssetBootstrap.h"





////////////////////////////////////////////////////////////////////////////////
//
//  StorageCardWiring::StorageCardWiring
//
////////////////////////////////////////////////////////////////////////////////

StorageCardWiring::StorageCardWiring (MachineBuilder & builder, MachineHost & host, MachineBuildServices & services)
    : m_builder  (builder),
      m_host     (host),
      m_services (services)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireAppleScsiCard
//
//  Connects an Apple II SCSI Card the registry just created: its firmware,
//  its page and the expansion space, and an image on each SCSI ID its ports
//  list. A missing firmware file, or the machine file's cassoFirmware, puts
//  Casso's block firmware in its place. When an image fails to attach, its
//  drive is empty, and the reason is added to the machine's media problems.
//
////////////////////////////////////////////////////////////////////////////////

void StorageCardWiring::WireAppleScsiCard (const SlotConfig & slot, AppleScsiCard & card)
{
    HRESULT                hr      = S_OK;
    const BlockDriveSpec * drive   = BlockDeviceCatalog::FindDrive (kpszHd20scDevice);
    vector<Byte>           firmware;



    card.SetThreadOwnership (m_host.GetDiskStore().GetThreadOwnership());

    if (slot.firmwareStatus == SlotFirmwareStatus::Present)
    {
        hr = MachineBuilder::ReadRomFileBytes (slot.firmwarePath, firmware);

        if (SUCCEEDED (hr))
        {
            hr = card.SetFirmware (move (firmware));
        }

        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    UseCassoFirmware (slot, card, L"SCSI card");

    m_builder.AddExpansionRomCard (slot.slot, card, card.GetSlotPage());

    for (size_t id = 0; id < slot.ports.size() && id < (size_t) AppleScsiCard::kTargets; id++)
    {
        const PortConfig  & port   = slot.ports[id];
        ScsiHardDisk      & target = card.GetTarget ((int) id);
        std::string         image  = port.image;
        std::wstring        error;



        target.SetRealTiming (port.realTiming, m_host.GetConfig().clockSpeed, 0);

        if (!port.device.empty())
        {
            card.SetHasDrive (true);
        }

        if (port.device.empty() || image.empty())
        {
            continue;
        }

        if (image == kpszStockImage)
        {
            if (m_host.GetStorage().GetStockImageFolder().empty())
            {
                continue;
            }

            hr = StockHardDiskImage::Ensure (m_host.GetStorage().GetBlockMediaFileIo(), m_host.GetStorage().GetStockImageFolder(), image);

            if (FAILED (hr))
            {
                m_host.GetStorage().GetBlockMediaProblems().push_back ({ std::format (L"Slot {}, SCSI ID {}: the stock hard disk image can't be made.", slot.slot, id), BlockMediaProblem::Drive { true, slot.slot, (int) id } });
                continue;
            }
        }

        hr = CheckChdImage (m_host.GetStorage().GetBlockMediaFileIo(), image, false, drive->label, error);

        if (SUCCEEDED (hr))
        {
            hr = target.GetMedia().Attach (m_host.GetStorage().GetBlockMediaFileIo(), image, drive->maxBlocks, m_host.GetStorage().ProbeBlockMedia (image), error);
        }

        if (FAILED (hr) || RejectFloppyImage (target.GetMedia(), error))
        {
            m_host.GetStorage().GetBlockMediaProblems().push_back ({ std::format (L"Slot {}, SCSI ID {}: {}", slot.slot, id, error), BlockMediaProblem::Drive { true, slot.slot, (int) id } });
        }
    }

    m_host.GetRefs().scsiCards.push_back (&card);
    m_host.GetRefs().blockDeviceSources.push_back (&card);
    m_host.GetRefs().replayMediaSources.push_back (&card);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UseCassoFirmware
//
//  Puts Casso's block firmware on a hard disk card when the machine file
//  sets cassoFirmware or the card's ROM isn't installed. Without the ROM, a
//  note about the firmware in use is added to the machine's media problems.
//
////////////////////////////////////////////////////////////////////////////////

template <typename TCard>
void StorageCardWiring::UseCassoFirmware (const SlotConfig & slot, TCard & card, const wchar_t * cardName)
{
    HRESULT  hr        = S_OK;
    bool     isMissing = !card.HasFirmware();



    if (!slot.cassoFirmware && !isMissing)
    {
        return;
    }

    hr = card.UseCassoFirmware();

    if (FAILED (hr))
    {
        m_host.GetStorage().GetBlockMediaProblems().push_back ({ std::format (L"Slot {}: Casso's firmware for the {} can't be assembled.", slot.slot, cardName), std::nullopt });
    }
    else if (isMissing && !slot.cassoFirmware)
    {
        m_host.GetStorage().GetBlockMediaProblems().push_back ({ std::format (L"Slot {}: Apple's {} ROM isn't installed, so Casso's fast firmware is used.", slot.slot, cardName), std::nullopt });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RejectFloppyImage
//
//  A 140K, 400K or 800K image is a floppy disk, whatever its container, and
//  an HD20SC or a ProFile doesn't mount one: a floppy drive mounts it. Any other size the drive fits mounts, since real SCSI
//  cards take a disk of any capacity and people make images of every size. The CFFA and A2Pico cards host floppy images legitimately, so
//  this is checked here and not in BlockDeviceMedia.
//
////////////////////////////////////////////////////////////////////////////////

bool StorageCardWiring::RejectFloppyImage (BlockDeviceMedia & media, std::wstring & outError)
{
    uint32_t  blocks   = media.GetBlockCount();
    bool      isFloppy = media.IsAttached() && BlockDeviceMedia::IsFloppyBlockCount (blocks);
    HRESULT   hr       = S_OK;



    if (isFloppy)
    {
        hr = media.Detach();
        IGNORE_RETURN_VALUE (hr, S_OK);

        outError = std::format (L"The image is a {}K floppy disk image, not a hard disk image.", blocks / 2);
    }

    return isFloppy;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireProFileCard
//
//  Connects a ProFile interface card: the drive its port lists, 5 or 10 MB,
//  the ROM for that model, its page and the expansion space, and the drive's
//  image. The 10 MB drive takes 341-0299-B from the same folder when the
//  entry lists the 5 MB ROM or none. A missing ROM, or the machine file's
//  cassoFirmware, puts Casso's block firmware in its place. When an image
//  fails to attach, the drive is empty, and the reason is added to the
//  machine's media problems.
//
////////////////////////////////////////////////////////////////////////////////

void StorageCardWiring::WireProFileCard (const SlotConfig & slot, ProFileCard & card)
{
    constexpr const char *  kpsz5MbRom  = "341-0271-A.rom";
    constexpr const char *  kpsz10MbRom = "341-0299-B.rom";
    HRESULT                 hr          = S_OK;
    std::string             device      = slot.ports.empty() ? std::string (kpszProFile5Device) : slot.ports[0].device;
    const BlockDriveSpec  * drive       = BlockDeviceCatalog::FindDrive (device);
    std::string             romPath     = slot.firmwarePath;
    std::wstring            error;
    vector<Byte>            firmware;



    card.SetThreadOwnership (m_host.GetDiskStore().GetThreadOwnership());

    if (drive == nullptr)
    {
        drive  = BlockDeviceCatalog::FindDrive (kpszProFile5Device);
        device = kpszProFile5Device;
    }

    card.SetDrive (std::make_unique<ProFileDrive> (slot.slot, drive->maxBlocks));
    card.GetDrive().SetRealTiming (!slot.ports.empty() && slot.ports[0].realTiming, m_host.GetConfig().clockSpeed, 0);

    if (device == kpszProFile10Device && std::filesystem::path (romPath).filename() == kpsz5MbRom)
    {
        romPath = (std::filesystem::path (romPath).parent_path() / kpsz10MbRom).string();
    }

    if (slot.firmwareStatus == SlotFirmwareStatus::Present || std::filesystem::exists (romPath))
    {
        hr = MachineBuilder::ReadRomFileBytes (romPath, firmware);

        if (SUCCEEDED (hr))
        {
            hr = card.SetFirmware (move (firmware));
        }

        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    UseCassoFirmware (slot, card, L"ProFile card");

    m_builder.AddExpansionRomCard (slot.slot, card, card.GetSlotPage());

    if (!slot.ports.empty() && !slot.ports[0].image.empty())
    {
        const std::string  & image = slot.ports[0].image;



        hr = CheckChdImage (m_host.GetStorage().GetBlockMediaFileIo(), image, false, drive->label, error);

        if (SUCCEEDED (hr))
        {
            hr = card.GetDrive().GetMedia().Attach (m_host.GetStorage().GetBlockMediaFileIo(), image, drive->maxBlocks, m_host.GetStorage().ProbeBlockMedia (image), error);
        }

        if (FAILED (hr) || RejectFloppyImage (card.GetDrive().GetMedia(), error))
        {
            m_host.GetStorage().GetBlockMediaProblems().push_back ({ std::format (L"Slot {}, ProFile: {}", slot.slot, error), BlockMediaProblem::Drive { true, slot.slot, 0 } });
        }
    }

    m_host.GetRefs().proFileCards.push_back (&card);
    m_host.GetRefs().blockDeviceSources.push_back (&card);
    m_host.GetRefs().replayMediaSources.push_back (&card);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CheckChdImage
//
//  Any other image is checked when it attaches.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT StorageCardWiring::CheckChdImage (IDiskFileIo & fileIo, const std::string & path, bool isSider, std::string_view driveLabel, std::wstring & outError)
{
    HRESULT            hr = S_OK;
    std::vector<Byte>  file;
    std::string        error;



    BAIL_OUT_IF (!ChdDiskFile::IsChdExtension (path), S_OK);

    hr = fileIo.ReadAllBytes (path, file);
    CHRF (hr, outError = L"The image can't be read.");

    hr = isSider ? ChdDiskFile::CheckSider (file, error) : ChdDiskFile::CheckBlocks (file, driveLabel, error);
    CHRF (hr, outError = TextEncoding::NarrowToWide (error));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSiderImageBytes
//
//  A CHD file is compressed, so its drive's size is the size in its header,
//  not the file's.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT StorageCardWiring::GetSiderImageBytes (IDiskFileIo & fileIo, const std::string & path, uint64_t & outBytes)
{
    HRESULT                   hr        = S_OK;
    uint32_t                  hunkBytes = 0;
    uint32_t                  unitBytes = 0;
    FileStamp                 stamp;
    std::vector<Byte>         file;
    std::vector<ChdMetadata>  metadata;
    std::string               ignored;



    outBytes = 0;

    if (!ChdDiskFile::IsChdExtension (path))
    {
        hr = fileIo.Stat (path, stamp);
        CHR (hr);

        outBytes = stamp.sizeBytes;
        BAIL_OUT_IF (true, S_OK);
    }

    hr = fileIo.ReadAllBytes (path, file);
    CHR (hr);

    hr = ChdImage::ReadLayout (file, outBytes, hunkBytes, unitBytes, metadata, ignored);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChooseSiderModel
//
//  A Sider image is the drive's sectors with no header, so its size selects
//  the model.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT StorageCardWiring::ChooseSiderModel (uint64_t imageBytes, std::string & ioDevice, std::wstring & outNotice, std::wstring & outError)
{
    constexpr uint64_t      k10MbBytes = (uint64_t) BlockDeviceMedia::kSider10MbBlocks * BlockDeviceMedia::kBlockBytes;
    constexpr uint64_t      k20MbBytes = (uint64_t) BlockDeviceMedia::kSider20MbBlocks * BlockDeviceMedia::kBlockBytes;
    HRESULT                 hr         = S_OK;
    const char            * fits       = nullptr;
    const BlockDriveSpec  * spec       = nullptr;



    if (imageBytes == k10MbBytes)
    {
        fits = kpszSider10Device;
    }
    else if (imageBytes == k20MbBytes)
    {
        fits = kpszSider20Device;
    }

    CBRF (fits != nullptr,
          outError = L"The Sider disk image must be exactly 10 MB (10,027,008 bytes) or 20 MB (20,054,016 bytes).");

    if (ioDevice != fits)
    {
        spec      = BlockDeviceCatalog::FindDrive (fits);
        ioDevice  = fits;
        outNotice = std::format (L"The image is the size of the {} drive, so the drive is changed to that model.", TextEncoding::NarrowToWide (spec->label));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireSiderPort
//
//  Attaches the image a port lists to the port's drive. An image of the
//  other model's size changes the port's drive to that model. When an image
//  fails to attach, the drive is empty, and the reason is added to the
//  machine's media problems.
//
////////////////////////////////////////////////////////////////////////////////

void StorageCardWiring::WireSiderPort (int slotNumber, SiderCard & card, size_t portIndex, PortConfig & port)
{
    HRESULT                 hr         = S_OK;
    HRESULT                 hrStat     = E_FAIL;
    std::string             device     = kpszSider20Device;
    std::string             image      = port.image;
    const BlockDriveSpec  * drive      = nullptr;
    uint64_t                imageBytes = 0;
    std::wstring            notice;
    std::wstring            error;



    if (BlockDeviceCatalog::FindDrive (port.device) != nullptr)
    {
        device = port.device;
    }

    if (!image.empty())
    {
        hrStat = GetSiderImageBytes (m_host.GetStorage().GetBlockMediaFileIo(), image, imageBytes);
    }

    if (SUCCEEDED (hrStat))
    {
        hr = CheckChdImage (m_host.GetStorage().GetBlockMediaFileIo(), image, true, {}, error);

        if (SUCCEEDED (hr))
        {
            hr = ChooseSiderModel (imageBytes, device, notice, error);
        }

        if (FAILED (hr))
        {
            m_host.GetStorage().GetBlockMediaProblems().push_back ({ std::format (L"Slot {}, Sider: {}", slotNumber, error), BlockMediaProblem::Drive { true, slotNumber, (int) portIndex } });
            image.clear();
        }
        else if (!notice.empty())
        {
            m_host.GetStorage().GetBlockMediaProblems().push_back ({ std::format (L"Slot {}, Sider: {}", slotNumber, notice), std::nullopt });
            port.device = device;
        }
    }

    drive = BlockDeviceCatalog::FindDrive (device);
    card.SetDriveModel (device, portIndex);
    card.GetDrive (portIndex).SetRealTiming (port.realTiming, m_host.GetConfig().clockSpeed);

    if (!image.empty())
    {
        hr = card.GetDrive (portIndex).GetMedia().Attach (m_host.GetStorage().GetBlockMediaFileIo(), image, drive->maxBlocks, m_host.GetStorage().ProbeBlockMedia (image), error);

        if (FAILED (hr))
        {
            m_host.GetStorage().GetBlockMediaProblems().push_back ({ std::format (L"Slot {}, Sider: {}", slotNumber, error), BlockMediaProblem::Drive { true, slotNumber, (int) portIndex } });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireSiderCard
//
//  Connects a Sider host adapter: its ROM, its page and the expansion space,
//  and a drive for each port the slot lists, the first answering ID bit $01
//  and the second ID bit $02. Without its ROM the card is absent from the
//  slot.
//
////////////////////////////////////////////////////////////////////////////////

void StorageCardWiring::WireSiderCard (const SlotConfig & slot, SiderCard & card)
{
    HRESULT        hr       = S_OK;
    SlotConfig   * entry    = nullptr;
    vector<Byte>   firmware;



    card.SetThreadOwnership (m_host.GetDiskStore().GetThreadOwnership());

    if (slot.firmwareStatus == SlotFirmwareStatus::Present)
    {
        hr = MachineBuilder::ReadRomFileBytes (slot.firmwarePath, firmware);

        if (SUCCEEDED (hr))
        {
            hr = card.SetFirmware (move (firmware));
        }

        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    if (!card.HasFirmware())
    {
        m_host.GetStorage().GetBlockMediaProblems().push_back ({ std::format (L"Slot {}: the Sider's ROM isn't installed, so the card is absent.", slot.slot), std::nullopt });
    }

    m_builder.AddExpansionRomCard (slot.slot, card, card.GetSlotPage());

    for (SlotConfig & candidate : m_host.GetConfig().slots)
    {
        if (candidate.slot == slot.slot)
        {
            entry = &candidate;
        }
    }

    if (entry != nullptr && entry->ports.size() > 1)
    {
        card.AddSecondDrive();
    }

    for (size_t i = 0; entry != nullptr && i < entry->ports.size() && i < SiderCard::kPortCount; i++)
    {
        WireSiderPort (slot.slot, card, i, entry->ports[i]);
    }

    m_host.GetRefs().siderCards.push_back (&card);
    m_host.GetRefs().blockDeviceSources.push_back (&card);
    m_host.GetRefs().replayMediaSources.push_back (&card);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireApple35Card
//
//  Connects an Apple II 3.5 Disk Controller Card: its firmware, its slot page
//  and the expansion space. The disk for each Apple 3.5 Drive in the slot's
//  ports is inserted. A disk that fails to insert is added to the machine's
//  media problems, and its drive is left empty.
//
////////////////////////////////////////////////////////////////////////////////

void StorageCardWiring::WireApple35Card (const SlotConfig & slot, Apple35ControllerCard & card)
{
    HRESULT       hr = S_OK;
    vector<Byte>  firmware;



    if (slot.firmwareStatus == SlotFirmwareStatus::Present)
    {
        hr = MachineBuilder::ReadRomFileBytes (slot.firmwarePath, firmware);

        if (SUCCEEDED (hr))
        {
            hr = card.SetFirmware (move (firmware));
        }

        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    m_builder.AddExpansionRomCard (slot.slot, card, card.GetSlotPage());

    for (size_t port = 0; port < slot.ports.size() && port < (size_t) Apple35CardMemory::kDrives; port++)
    {
        const PortConfig  & entry = slot.ports[port];



        if (entry.device.empty() || entry.image.empty())
        {
            continue;
        }

        m_host.GetRefs().startupFloppies.push_back ({ slot.slot, (int) port, entry.image, std::format (L"Slot {}, drive {}", slot.slot, port + 1), port });
    }

    m_host.GetRefs().apple35Cards.push_back (&card);
    m_host.GetRefs().floppy35Drives.push_back (&card.GetCardMemory().GetDrive (0));
    m_host.GetRefs().floppy35Drives.push_back (&card.GetCardMemory().GetDrive (1));
    m_host.GetRefs().floppy35Sources.push_back (&card);
    m_host.GetRefs().catchUpDevices.push_back (&card);
    m_host.GetRefs().replayMediaSources.push_back (&card);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireLironCard
//
//  Connects a UniDisk 3.5 interface card: its firmware, its slot page and the
//  expansion space, and a UniDisk 3.5 for each port in chain order, with its
//  ROM and its disk. A drive without its ROM is left off the chain; a disk
//  that fails to insert is added to the machine's media problems, and its
//  drive is left empty.
//
////////////////////////////////////////////////////////////////////////////////

void StorageCardWiring::WireLironCard (const SlotConfig & slot, LironCard & card)
{
    HRESULT       hr = S_OK;
    vector<Byte>  firmware;



    if (slot.firmwareStatus == SlotFirmwareStatus::Present)
    {
        hr = MachineBuilder::ReadRomFileBytes (slot.firmwarePath, firmware);

        if (SUCCEEDED (hr))
        {
            hr = card.SetFirmware (move (firmware));
        }

        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    m_builder.AddExpansionRomCard (slot.slot, card, card.GetSlotPage());

    for (size_t port = 0; port < slot.ports.size(); port++)
    {
        const PortConfig                & entry = slot.ports[port];
        std::unique_ptr<UniDisk35Drive>   drive;
        vector<Byte>                      driveRom;



        if (entry.device != kpszUniDisk35Device || entry.firmwarePath.empty())
        {
            continue;
        }

        drive = std::make_unique<UniDisk35Drive>();

        hr = MachineBuilder::ReadRomFileBytes (entry.firmwarePath, driveRom);

        if (SUCCEEDED (hr))
        {
            hr = drive->SetFirmware (move (driveRom));
        }

        if (FAILED (hr))
        {
            continue;
        }

        if (!entry.image.empty())
        {
            m_host.GetRefs().startupFloppies.push_back ({ slot.slot, (int) card.GetDriveCount(), entry.image, std::format (L"Slot {}, drive {}", slot.slot, port + 1), port });
        }

        m_host.GetRefs().floppy35Drives.push_back (&drive->GetMechanism());
        card.AddDrive (std::move (drive));
    }

    m_host.GetRefs().lironCards.push_back (&card);
    m_host.GetRefs().floppy35Sources.push_back (&card);
    m_host.GetRefs().catchUpDevices.push_back (&card);
    m_host.GetRefs().replayMediaSources.push_back (&card);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireDiskPortChain
//
//  The //c's disk port with a SmartPort chain: a UniDisk 3.5 for each entry,
//  with its ROM and its disk, on the port's IWM. A drive without its ROM is
//  left off the chain, and a drive whose disk fails to insert is empty;
//  each reason is added to the machine's media problems.
//
////////////////////////////////////////////////////////////////////////////////

void StorageCardWiring::WireDiskPortChain (Disk2Controller & controller)
{
    for (const PortConfig & port : m_host.GetConfig().ports)
    {
        std::unique_ptr<Apple2cSmartPort>  chain;
        bool                               hasFloppy = false;



        if (port.chain.empty())
        {
            continue;
        }

        hasFloppy = port.chain.back().device == kpszDiskIicDevice;
        chain     = std::make_unique<Apple2cSmartPort> (hasFloppy);

        AddChainDrives (port, chain->GetPort(), 0);

        controller.SetPort (chain.get());
        m_host.GetRefs().apple2cSmartPort = chain.get();
        m_host.GetRefs().floppy35Sources.push_back (chain.get());
        m_host.GetRefs().catchUpDevices.push_back (chain.get());
        m_host.GetRefs().replayMediaSources.push_back (chain.get());
        m_host.GetOwnedDevices().push_back (std::move (chain));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddChainDrives
//
//  A UniDisk 3.5 for each of a port's chain entries, with its ROM and its
//  disk. A drive without its ROM is left off the chain, and a drive whose
//  disk fails to insert is empty; each reason is added to the machine's
//  media problems.
//
////////////////////////////////////////////////////////////////////////////////

void StorageCardWiring::AddChainDrives (const PortConfig & port, SmartPortHost & host, int firstDrive)
{
    for (size_t index = 0; index < port.chain.size(); index++)
    {
        const PortConfig                & entry = port.chain[index];
        std::unique_ptr<UniDisk35Drive>   drive;
        vector<Byte>                      driveRom;
        HRESULT                           hr    = S_OK;



        if (entry.device != kpszUniDisk35Device)
        {
            continue;
        }

        if (entry.firmwarePath.empty())
        {
            m_host.GetStorage().GetBlockMediaProblems().push_back ({ std::format (L"Disk port, drive {}: the UniDisk 3.5's ROM, Devices/UniDisk35/UniDisk35.rom, is missing.", index + 1), std::nullopt });
            continue;
        }

        drive = std::make_unique<UniDisk35Drive>();

        hr = MachineBuilder::ReadRomFileBytes (entry.firmwarePath, driveRom);

        if (SUCCEEDED (hr))
        {
            hr = drive->SetFirmware (move (driveRom));
        }

        if (FAILED (hr))
        {
            continue;
        }

        if (!entry.image.empty())
        {
            m_host.GetRefs().startupFloppies.push_back ({ 0, firstDrive + (int) host.GetDriveCount(), entry.image, std::format (L"Disk port, drive {}", index + 1), index, port.name });
        }

        m_host.GetRefs().floppy35Drives.push_back (&drive->GetMechanism());
        host.AddDrive (std::move (drive));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireApple2cPlusDrives
//
//  The //c Plus's internal Apple 3.5 Drive, with the disk the machine's
//  `internal` port has, and the disk port's chain. The Apple 3.5 Drives at
//  the chain's start are the port's external drives. The 5.25-inch drives
//  at the chain's end are counted for the port; their disks are the Disk II
//  controller's.
//
////////////////////////////////////////////////////////////////////////////////

void StorageCardWiring::WireApple2cPlusDrives (Apple2cPlusDiskPort & port)
{
    for (const PortConfig & entry : m_host.GetConfig().ports)
    {
        if (entry.name == "internal" && !entry.image.empty())
        {
            m_host.GetRefs().startupFloppies.push_back ({ 0, 0, entry.image, L"Internal drive", 0, entry.name });
        }

        for (size_t i = 0; i < entry.chain.size() && entry.chain[i].device == kpszApple35DriveDevice; i++)
        {
            const PortConfig  & external = entry.chain[i];



            port.AddExternalDrive();

            if (!external.image.empty())
            {
                m_host.GetRefs().startupFloppies.push_back ({ 0, (int) i + 1, external.image, std::format (L"Disk port, drive {}", i + 1), i, entry.name });
            }
        }

        if (!entry.chain.empty())
        {
            AddChainDrives (entry, port.GetPort(), 1 + port.GetExternalCount());
        }
    }

    port.SetFloppyCount (m_host.GetConfig().CountDiskPortFloppies());

    m_host.GetRefs().apple2cPlusDiskPort = &port;
    m_host.GetRefs().floppy35Drives.push_back (&port.GetInternalDrive());

    for (int i = 0; i < Apple2cPlusDiskPort::kMaxExternal; i++)
    {
        m_host.GetRefs().floppy35Drives.push_back (&port.GetExternalDrive (i));
    }

    m_host.GetRefs().floppy35Sources.push_back (&port);
    m_host.GetRefs().catchUpDevices.push_back (&port);
    m_host.GetRefs().replayMediaSources.push_back (&port);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireMig
//
//  The //c Plus's MIG: in the internal ROM window ahead of the ROM, the
//  switch for the internal drive, and the IWM's reset.
//
////////////////////////////////////////////////////////////////////////////////

void StorageCardWiring::WireMig()
{
    Apple2cPlusDiskPort       * port = m_host.GetRefs().apple2cPlusDiskPort;
    std::unique_ptr<MigChip>    mig;



    if (port == nullptr || m_host.GetMmu() == nullptr)
    {
        return;
    }

    mig = std::make_unique<MigChip> (m_host.GetApple2cRomBank());

    m_host.GetMmu()->GetCxxxRouter()->SetWindowHandler (mig.get());
    m_host.GetRefs().migChip = mig.get();
    port->AdoptMig (std::move (mig));

    m_host.GetMmu()->RebindCxxxInternalRom();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireDeviceAudio
//
//  A synthesized sound source for each 3.5-inch drive controller, fed by its
//  event feed and mixed with the Disk II's. Hard disks are silent.
//
////////////////////////////////////////////////////////////////////////////////

void StorageCardWiring::WireDeviceAudio()
{
    MachineRefs  & refs  = m_host.GetRefs();
    uint32_t       rate  = 0;
    float          motor = 1.0f;
    float          head  = 1.0f;
    float          door  = 1.0f;



    if (m_services.deviceAudioSources == nullptr || m_services.driveAudioMixer == nullptr)
    {
        return;
    }

    m_services.deviceAudioSources->clear();

    if (m_services.wasapiAudio != nullptr && m_services.wasapiAudio->IsInitialized())
    {
        rate = m_services.wasapiAudio->GetSampleRate();
    }

    if (m_services.driveMotorVolume != nullptr)
    {
        motor = *m_services.driveMotorVolume;
        head  = *m_services.driveHeadVolume;
        door  = *m_services.driveDoorVolume;
    }

    for (IFloppy35EventSource * source : refs.floppy35Sources)
    {
        auto     audio  = std::make_unique<Floppy35AudioSource>();
        HRESULT  hrLoad = S_OK;



        //  Before audio starts there is no rate; the sounds are loaded when
        //  it starts.
        if (rate != 0)
        {
            hrLoad = audio->LoadSamples (AssetBootstrap::GetDriveSoundsDirectory() / Floppy35AudioSource::kSampleFolder, rate);
            IGNORE_RETURN_VALUE (hrLoad, S_OK);
        }

        audio->SetVolumes (motor, head, door);
        source->SetFloppy35EventSink (audio.get(), ObserverSlot::Audio);
        m_services.driveAudioMixer->RegisterSource (audio.get());
        m_services.deviceAudioSources->push_back (std::move (audio));
    }
}
