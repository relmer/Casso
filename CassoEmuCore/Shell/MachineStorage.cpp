#include "Pch.h"

#include "Shell/MachineStorage.h"
#include "Core/MachineConfig.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Core/TextEncoding.h"
#include "Debugger/Reverse/KeyframeTypes.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/BlockDevice/HardDiskStatus.h"
#include "Devices/BlockDevice/ProFileCard.h"
#include "Devices/BlockDevice/SiderCard.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
#include "Devices/Disk/Archives/ContainerPath.h"
#include "Devices/Disk/ChangePrompt.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/HistoryEnd.h"
#include "Devices/Disk/Inspector/TrackCopy.h"
#include "Devices/Disk/MountDiagnosis.h"
#include "Devices/Disk/MountedImageState.h"
#include "Devices/Disk/PackedImage.h"
#include "Devices/Disk/SavedImage.h"
#include "Devices/Disk/Store/DiskFileOps.h"
#include "Devices/Disk/Store/DiskStoreMessages.h"
#include "Devices/Floppy35/Apple2cPlusDiskPort.h"
#include "Devices/Floppy35/Apple2cSmartPort.h"
#include "Devices/Floppy35/Apple35ControllerCard.h"
#include "Devices/Floppy35/Floppy35Status.h"
#include "Devices/Floppy35/LironCard.h"
#include "Devices/Floppy35/SmartPortHost.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "Devices/Floppy35/UniDisk35Drive.h"
#include "Devices/RomDevice.h"
#include "Machines/Apple2/Apple2c/Apple2cRomBank.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "Seams/Win32DiskFileIo.h"
#include "Shell/DiskManager.h"
#include "Shell/Layout/DriveLamp.h"
#include "Shell/MachineParts.h"
#include "Shell/SavedImageLoader.h"
#include "Shell/StorageCardWiring.h"





//  The slots, and the most 3.5-inch drives at one of them, 0 for a //c's disk
//  port.
static constexpr int  s_kSlotCount  = 8;
static constexpr int  s_kDriveLimit = 8;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::MachineStorage
//
////////////////////////////////////////////////////////////////////////////////

MachineStorage::MachineStorage (MachineParts & parts, MachineConfig & config, DiskImageStore & diskStore) :
    m_parts            (parts),
    m_config           (config),
    m_diskStore        (diskStore),
    m_floppy35Versions (std::make_shared<HostFileVersions>())
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::~MachineStorage
//
//  Out of line, where IDiskFileIo is complete.
//
////////////////////////////////////////////////////////////////////////////////

MachineStorage::~MachineStorage()
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::SetBlockMediaFileIo
//
//  Null restores the host's file system and its write-protect probe.
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::SetBlockMediaFileIo (IDiskFileIo * fileIo, WriteProtectProbe probe)
{
    m_blockFileIo = fileIo;
    m_blockProbe  = std::move (probe);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::SetCopyFolder
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::SetCopyFolder (const std::string & folder)
{
    m_copyFolder = folder;

    m_diskStore.SetCopyFolder (folder);

    VisitImageDrives ([this] (ISavedImageDrive & drive, bool, int, int) { drive.SetCopyFolder (m_copyFolder); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::GetBlockMediaFileIo
//
////////////////////////////////////////////////////////////////////////////////

IDiskFileIo & MachineStorage::GetBlockMediaFileIo()
{
    if (m_blockFileIo != nullptr)
    {
        return *m_blockFileIo;
    }

    if (m_hostBlockFileIo == nullptr)
    {
        m_hostBlockFileIo = std::make_unique<Win32DiskFileIo>();
    }

    return *m_hostBlockFileIo;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::ProbeBlockMedia
//
//  The host file's read-only attribute and write permission, for the host's
//  file system; nothing for an in-memory one without a probe.
//
////////////////////////////////////////////////////////////////////////////////

WriteProtectInfo MachineStorage::ProbeBlockMedia (const std::string & path) const
{
    WriteProtectInfo  info;



    if (m_blockProbe)
    {
        return m_blockProbe (path);
    }

    if (m_blockFileIo == nullptr)
    {
        DiskFileOps::ProbeWritability (path, info.readOnlyFile, info.noPermission);
    }

    return info;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::FindFloppy35
//
//  The //c Plus's drive 0 is its internal drive, then its external drives,
//  then the chain in order.
//
////////////////////////////////////////////////////////////////////////////////

Sony35Drive * MachineStorage::FindFloppy35 (int slot, int drive) const
{
    const MachineRefs  & refs     = m_parts.refs;
    Sony35Drive        * found    = nullptr;
    size_t               index    = (size_t) drive;
    size_t               external = 0;



    ASSERT_THREAD_OWNERSHIP (m_diskStore.GetThreadOwnership());

    if (slot == 0 && refs.apple2cPlusDiskPort != nullptr)
    {
        Apple2cPlusDiskPort  & port = *refs.apple2cPlusDiskPort;



        external = (size_t) port.GetExternalCount();

        if (drive == 0)
        {
            found = &port.GetInternalDrive();
        }
        else if (index <= external)
        {
            found = &port.GetExternalDrive (drive - 1);
        }
        else if (index - 1 - external < port.GetPort().GetDriveCount())
        {
            found = &port.GetPort().GetDrive (index - 1 - external).GetMechanism();
        }
    }
    else if (slot == 0 && refs.apple2cSmartPort != nullptr && index < refs.apple2cSmartPort->GetPort().GetDriveCount())
    {
        found = &refs.apple2cSmartPort->GetPort().GetDrive (index).GetMechanism();
    }

    for (LironCard * card : refs.lironCards)
    {
        if (card->GetSlot() == slot && index < card->GetDriveCount())
        {
            found = &card->GetDrive (index).GetMechanism();
        }
    }

    for (Apple35ControllerCard * card : refs.apple35Cards)
    {
        if (card->GetSlot() == slot && (drive == 0 || drive == 1))
        {
            found = &card->GetCardMemory().GetDrive (drive);
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::SampleFloppies35
//
//  A copy of every 3.5-inch drive for the drive status, which has no
//  reference to the drive.
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::SampleFloppies35 (Floppy35Sample & outSample) const
{
    const Sony35Drive  * drive = nullptr;



    outSample.drives.clear();
    outSample.activity.clear();

    for (int s = 0; s < s_kSlotCount; s++)
    {
        for (int d = 0; d < s_kDriveLimit; d++)
        {
            drive = FindFloppy35 (s, d);

            if (drive != nullptr)
            {
                outSample.drives.push_back (
                {
                    .slot             = s,
                    .drive            = d,
                    .hasDisk          = drive->HasDisk(),
                    .path             = drive->GetImagePath(),
                    .sides            = drive->HasDisk() ? drive->GetSides() : 0,
                    .isWriteProtected = drive->IsWriteProtected(),
                    .isRealSpeed      = drive->IsRealSpeed(),
                });

                outSample.activity.push_back ({ .isMotorOn = drive->IsMotorOn(), .track = drive->GetTrack() });
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::SampleHardDisks
//
//  A copy of every hard disk for the drive status, which has no reference to
//  the drive. The Sider's capacity is read each time, because the guest sets
//  the geometry. The image's blocks aren't read.
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::SampleHardDisks (HardDiskSample & outSample) const
{
    uint64_t  now    = (m_parts.cpu != nullptr) ? *m_parts.cpu->GetBusCyclePtr() : 0;
    uint64_t  window = m_config.clockSpeed / DriveLamp::kWindowsPerSecond;



    auto  add = [&outSample, now, window] (int slot, int drive, const BlockDeviceMedia & media, uint32_t capacityBlocks, uint64_t lastActivityCycle)
    {
        outSample.drives.push_back (
        {
            .slot             = slot,
            .drive            = drive,
            .hasImage         = media.IsAttached(),
            .path             = media.GetPath(),
            .isWriteProtected = media.IsWriteProtected(),
            .imageBlocks      = media.IsAttached() ? media.GetBlockCount() : 0,
            .capacityBlocks   = capacityBlocks,
        });

        outSample.activity.push_back ({ .isBusy = DriveLamp::IsLit (lastActivityCycle, now, window) });
    };

    ASSERT_THREAD_OWNERSHIP (m_diskStore.GetThreadOwnership());

    outSample.drives.clear();
    outSample.activity.clear();

    for (AppleScsiCard * card : m_parts.refs.scsiCards)
    {
        for (int id = 0; id < AppleScsiCard::kTargets; id++)
        {
            const ScsiHardDisk  & target = card->GetTarget (id);

            add (card->GetSlot(), id, target.GetMedia(), 0, target.GetLastActivityCycle());
        }
    }

    for (ProFileCard * card : m_parts.refs.proFileCards)
    {
        const ProFileDrive  & drive = card->GetDrive();

        add (drive.GetSlot(), 0, drive.GetMedia(), drive.GetCapacity(), drive.GetLastActivityCycle());
    }

    for (SiderCard * card : m_parts.refs.siderCards)
    {
        for (size_t port = 0; port < SiderCard::kPortCount && card->HasDrive (port); port++)
        {
            const XebecS1410  & drive = card->GetDrive (port);

            add (card->GetSlot(), (int) port, drive.GetMedia(), drive.GetSectorCount() / 2, drive.GetLastActivityCycle());
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::InsertFloppy
//
//  History takes a boundary keyframe after a 3.5-inch insert, as the disk
//  store has it do after a 5.25-inch one, and after one that fails too, which
//  ejects the disk that was in the drive.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStorage::InsertFloppy (
    FloppyMedium         medium,
    int                  slot,
    int                  drive,
    const std::string  & path,
    MountDiagnosis     & outDiagnosis,
    std::wstring       & outError)
{
    HRESULT        hr     = S_OK;
    Sony35Drive  * target = nullptr;



    if (medium == FloppyMedium::FiveQuarterInch)
    {
        hr = m_diskStore.Mount (slot, drive, path, outDiagnosis);
        CHR (hr);
        BAIL_OUT_IF (true, S_OK);
    }

    target = FindFloppy35 (slot, drive);
    CBREx (target != nullptr, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    //  An image in another 3.5-inch drive moves to this one.
    hr = EjectFloppy35Elsewhere (slot, drive, path);

    if (FAILED (hr))
    {
        m_diskStore.NotifyMediaChanged();
    }

    CHRF (hr, outError = ChangePrompt::FormatNotChanged (path));

    hr = target->Insert (GetBlockMediaFileIo(), path, ProbeBlockMedia (path), outError);
    m_diskStore.NotifyMediaChanged();
    CHR (hr);

    NoteImageChanged (false, slot, drive);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::EjectFloppy35Elsewhere
//
//  Ejects the image at `path` from every 3.5-inch drive but (slot, drive).
//  An image is attached to one drive at a time, so this fails when a disk
//  can't be saved and stays in its drive.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStorage::EjectFloppy35Elsewhere (int slot, int drive, const std::string & path)
{
    HRESULT        hr    = S_OK;
    Sony35Drive  * other = nullptr;



    for (int s = 0; s < s_kSlotCount; s++)
    {
        for (int d = 0; d < s_kDriveLimit; d++)
        {
            other = (s == slot && d == drive) ? nullptr : FindFloppy35 (s, d);

            if (other == nullptr || !other->HasDisk() || !MountedImageState::IsSamePath (other->GetImagePath(), path))
            {
                continue;
            }

            hr = other->Eject();
            CHR (hr);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::InsertStartupFloppies
//
//  After every drive is registered, so each address resolves and each drive
//  gets its history position and its flush flag from the disk store.
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::InsertStartupFloppies()
{
    NoteAllImagesChanged();

    VisitImageDrives ([this] (ISavedImageDrive & drive, bool, int, int)
    {
        drive.SetFlushHold  (m_diskStore.GetFlushHold());
        drive.SetCopyFolder (m_copyFolder);
    });

    VisitFloppies35 ([this] (Sony35Drive & drive, int slot, int index)
    {
        drive.SetPositionSource ([this] { return m_diskStore.IsRetainingMedia() ? std::optional<uint64_t> (m_diskStore.GetPosition()) : std::nullopt; });
        drive.SetFileVersions   (m_floppy35Versions);
        drive.SetMoveListener   ([this, slot, index] (const std::string & path, const std::string & newPath, ImageMoveReason reason, bool isInDrive)
        {
            ReportMovedImage (false, slot, index, path, newPath, reason, isInDrive);
        });

        //  A replay of the eject could save the disk, so history takes a
        //  boundary keyframe after the failure.
        drive.SetEjectFailureListener ([this, slot, index, &drive]
        {
            if (!m_diskStore.IsReplaying())
            {
                m_diskStore.NotifyMediaChanged();
            }

            ReportFailedEject (slot, index, drive.GetImagePath(), drive.IsInMemory());
        });
    });

    for (const StartupFloppy & floppy : m_parts.refs.startupFloppies)
    {
        MountDiagnosis  diagnosis;
        std::wstring    error;
        HRESULT         hr = InsertFloppy (FloppyMedium::ThreePointFiveInch, floppy.slot, floppy.drive, floppy.path, diagnosis, error);



        if (FAILED (hr))
        {
            m_blockMediaProblems.push_back ({ std::format (L"{}: {}", floppy.where, error), BlockMediaProblem::Drive { false, floppy.slot, floppy.drive } });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::EjectFloppy35
//
//  An eject that fails flushes the disk's tracks, so history takes a boundary
//  keyframe then too.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStorage::EjectFloppy35 (int slot, int drive)
{
    HRESULT        hr     = S_OK;
    Sony35Drive  * target = FindFloppy35 (slot, drive);



    CBREx (target != nullptr, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    hr = target->Eject();
    m_diskStore.NotifyMediaChanged();
    CHRF (hr, ReportFailedEject (slot, drive, target->GetImagePath(), target->IsInMemory()));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::AttachHardDisk
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStorage::AttachHardDisk (int slot, int drive, const std::string & path, std::wstring & outError)
{
    return ChangeHardDisk (slot, drive, path, false, outError);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::ReloadImage
//
//  A 3.5-inch file that doesn't go in stops the drive's motor and flushes its
//  tracks, so history takes a boundary keyframe then too.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStorage::ReloadImage (bool isHardDisk, int slot, int drive, const std::string & path, std::wstring & outError)
{
    HRESULT        hr     = S_OK;
    Sony35Drive  * target = nullptr;



    if (isHardDisk)
    {
        hr = ChangeHardDisk (slot, drive, path, true, outError);
        CHR (hr);
        BAIL_OUT_IF (true, S_OK);
    }

    target = FindFloppy35 (slot, drive);
    CBREx (target != nullptr, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    hr = target->ReplaceDisk (GetBlockMediaFileIo(), path, ProbeBlockMedia (path), outError);

    if (SUCCEEDED (hr))
    {
        NoteImageChanged (false, slot, drive);
    }

    m_diskStore.NotifyMediaChanged();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::VisitImageDrives
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::VisitImageDrives (const ImageDriveVisitor & visit)
{
    VisitHardDisks  ([&visit] (BlockDeviceMedia & media, int slot, int drive) { visit (media, true, slot, drive); });
    VisitFloppies35 ([&visit] (Sony35Drive & drive, int slot, int index)      { visit (drive, false, slot, index); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::FindImageDrive
//
//  Null for an address without a drive.
//
////////////////////////////////////////////////////////////////////////////////

ISavedImageDrive * MachineStorage::FindImageDrive (bool isHardDisk, int slot, int drive)
{
    ISavedImageDrive  * found = nullptr;



    VisitImageDrives ([&] (ISavedImageDrive & candidate, bool isCandidateHardDisk, int candidateSlot, int candidateDrive)
    {
        if (isCandidateHardDisk == isHardDisk && candidateSlot == slot && candidateDrive == drive)
        {
            found = &candidate;
        }
    });

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::GetImageId
//
////////////////////////////////////////////////////////////////////////////////

uint64_t MachineStorage::GetImageId (bool isHardDisk, int slot, int drive) const
{
    auto  found = m_imageIds.find ({ isHardDisk, slot, drive });



    return (found != m_imageIds.end()) ? found->second : m_allImagesId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::NoteImageChanged
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::NoteImageChanged (bool isHardDisk, int slot, int drive)
{
    m_imageIds[{ isHardDisk, slot, drive }] = ++m_lastImageId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::NoteAllImagesChanged
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::NoteAllImagesChanged()
{
    m_imageIds.clear();
    m_allImagesId = ++m_lastImageId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::ChangeHardDisk
//
//  The image before is attached again when the new one fails, so a failed
//  change is no change. A disk in memory has no file to attach again, so it
//  is retained, and released once the new one is in.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStorage::ChangeHardDisk (int slot, int drive, const std::string & path, bool isReload, std::wstring & outError)
{
    HRESULT                 hr          = S_OK;
    HRESULT                 hrPrevious  = S_OK;
    BlockDeviceMedia      * media       = nullptr;
    PortConfig            * port        = nullptr;
    const BlockDriveSpec  * spec        = nullptr;
    uint32_t                maxBlocks   = 0;
    bool                    isRetained  = false;
    bool                    isSameImage = false;
    SiderCard             * sider       = nullptr;
    uint64_t                imageBytes  = 0;
    std::string             device;
    std::string              label      = "hard disk";
    std::wstring             notice;
    std::string              original;
    std::string              previous;
    std::string              newPath;
    ImageMoveReason          reason      = ImageMoveReason::FileChanged;
    std::wstring             ignored;



    for (AppleScsiCard * card : m_parts.refs.scsiCards)
    {
        if (card->GetSlot() == slot && drive >= 0 && drive < AppleScsiCard::kTargets)
        {
            media = &card->GetTarget (drive).GetMedia();
        }
    }

    for (SiderCard * card : m_parts.refs.siderCards)
    {
        if (card->GetDrive().GetSlot() == slot && drive >= 0 && card->HasDrive ((size_t) drive))
        {
            media = &card->GetDrive ((size_t) drive).GetMedia();
            sider = card;
        }
    }

    for (ProFileCard * card : m_parts.refs.proFileCards)
    {
        if (card->GetDrive().GetSlot() == slot && drive == 0)
        {
            media     = &card->GetDrive().GetMedia();
            maxBlocks = card->GetDrive().GetCapacity();
        }
    }

    for (SlotConfig & entry : m_config.slots)
    {
        if (entry.slot == slot && drive >= 0 && (size_t) drive < entry.ports.size())
        {
            port = &entry.ports[(size_t) drive];
        }
    }

    CBREx (media != nullptr && port != nullptr, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    spec = BlockDeviceCatalog::FindDrive (port->device);

    if (spec != nullptr)
    {
        label = spec->label;
    }

    hr = StorageCardWiring::CheckChdImage (GetBlockMediaFileIo(), path, sider != nullptr, label, outError);
    CHR (hr);

    if (sider != nullptr)
    {
        hr = StorageCardWiring::GetSiderImageBytes (GetBlockMediaFileIo(), path, imageBytes);
        CHRF (hr, outError = L"The image can't be read.");

        device = port->device;
        hr     = StorageCardWiring::ChooseSiderModel (imageBytes, device, notice, outError);
        CHR (hr);

        spec      = BlockDeviceCatalog::FindDrive (device);
        maxBlocks = spec->maxBlocks;
    }

    if (maxBlocks == 0)
    {
        spec = BlockDeviceCatalog::FindDrive (port->device);
        CBREx (spec != nullptr, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

        maxBlocks = spec->maxBlocks;
    }

    //  With history on, the image the drive already has is written to its
    //  file and stays: detaching it would drop the blocks an earlier state
    //  needs.
    isSameImage = !isReload && m_diskStore.IsRetainingMedia() && media->IsOnPath (GetBlockMediaFileIo(), path);

    if (isSameImage)
    {
        hr = media->Flush();
    }

    BAIL_OUT_IF (isSameImage, hr);

    //  The disk is taken out of the drive, so writes its file can't take go to a new
    //  file first.
    original = media->GetPath();

    hr = media->FlushOrSaveBeside (GetBlockMediaFileIo(), isReload ? ImageFlush::Writes : ImageFlush::Whole, newPath, reason);
    CHRF (hr, outError = ChangePrompt::FormatNotChanged (original));

    previous = media->GetPath();

    isRetained  = media->IsAttached() && (m_diskStore.IsRetainingMedia() || media->IsInMemoryCopy());

    if (!m_diskStore.IsRetainingMedia())
    {
        media->ReleaseRetained();
    }

    if (isRetained)
    {
        hr = media->Retain();
        CHR (hr);
    }

    hr = media->Attach (GetBlockMediaFileIo(), path, maxBlocks, ProbeBlockMedia (path), outError);

    if (SUCCEEDED (hr) && StorageCardWiring::RejectFloppyImage (*media, outError))
    {
        hr = HRESULT_FROM_WIN32 (ERROR_INVALID_DATA);
    }

    if (FAILED (hr) && isRetained)
    {
        hrPrevious = media->UndoRetain();
        IGNORE_RETURN_VALUE (hrPrevious, S_OK);
    }
    else if (isRetained)
    {
        hrPrevious = media->CommitRetain();
        IGNORE_RETURN_VALUE (hrPrevious, S_OK);

        //  The disks from before the reload don't go back over the file
        //  another program changed.
        if (isReload)
        {
            media->ClearCopiesFileIdentity (path);
        }
    }
    else if (FAILED (hr) && !previous.empty())
    {
        hrPrevious = media->Attach (GetBlockMediaFileIo(), previous, maxBlocks, ProbeBlockMedia (previous), ignored);
        IGNORE_RETURN_VALUE (hrPrevious, S_OK);
    }

    if (isRetained && !m_diskStore.IsRetainingMedia())
    {
        media->ReleaseRetained();
    }

    CHR (hr);

    media->ClearCopiesOfChangedFile();

    port->image = path;
    NoteImageChanged (true, slot, drive);

    if (sider != nullptr && !notice.empty())
    {
        port->device = device;
        sider->SetDriveModel (device, (size_t) drive);
        outError     = notice;
    }

    //  History takes a boundary keyframe after the change, as it does after
    //  a floppy insert.
    m_diskStore.NotifyMediaChanged();

Error:
    if (!newPath.empty())
    {
        MatchHardDiskImages();
        ReportMovedImage (true, slot, drive, original, newPath, reason, FAILED (hr));
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::FindDiskController
//
//  The main card is slot 6's, or the first one on a machine with none in
//  slot 6, and its drives are bay 6 of the store. A second card's drives are
//  the bay of its slot, which is never 6.
//
////////////////////////////////////////////////////////////////////////////////

Disk2Controller * MachineStorage::FindDiskController (int slot) const
{
    const MachineRefs  & refs  = m_parts.refs;
    Disk2Controller    * found = nullptr;



    if (slot == kMainBay)
    {
        return refs.diskController;
    }

    for (Disk2Controller * controller : refs.diskControllers)
    {
        if (controller != refs.diskController && controller->GetSlot() == slot)
        {
            found = controller;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::GetDiskBays
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> MachineStorage::GetDiskBays() const
{
    const MachineRefs  & refs = m_parts.refs;
    std::vector<int>     bays;



    if (refs.diskController != nullptr)
    {
        bays.push_back (kMainBay);
    }

    for (Disk2Controller * controller : refs.diskControllers)
    {
        if (controller != refs.diskController)
        {
            bays.push_back (controller->GetSlot());
        }
    }

    return bays;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::ConnectDiskToController
//
//  A null image, on an eject or while an eject's save has the disk out of the
//  drive, selects the drive's empty disk.
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::ConnectDiskToController (int slot, int drive)
{
    Disk2Controller  * controller = FindDiskController (slot);



    if (controller == nullptr)
    {
        return;
    }

    controller->SetExternalDisk (drive, m_diskStore.GetImageInDrive (slot, drive));

    if (drive == 0)
    {
        MatchDisk2Rom (slot);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::BindDiskDrives
//
//  Each drive of each Disk II card reads the disk in its bay, or its empty
//  disk when the bay is empty.
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::BindDiskDrives()
{
    int  slot  = 0;
    int  drive = 0;



    for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            ConnectDiskToController (slot, drive);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::GetCardProblems
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> MachineStorage::GetCardProblems() const
{
    std::vector<std::wstring>  problems;



    for (const BlockMediaProblem & problem : m_blockMediaProblems)
    {
        if (!problem.drive.has_value())
        {
            problems.push_back (problem.text);
        }
    }

    return problems;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::GetImageProblems
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> MachineStorage::GetImageProblems()
{
    std::vector<std::wstring>    problems;
    const ISavedImageDrive     * drive    = nullptr;



    for (const BlockMediaProblem & problem : m_blockMediaProblems)
    {
        if (problem.drive.has_value())
        {
            drive = FindImageDrive (problem.drive->isHardDisk, problem.drive->slot, problem.drive->drive);

            if (drive == nullptr || !drive->HasImage())
            {
                problems.push_back (problem.text);
            }
        }
    }

    return problems;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::MatchImage
//
//  An image that didn't open has no media, and its path stays in the port. One
//  that a temporary machine has only in memory isn't in the port, since a
//  rebuild of the machine attaches the files in its ports.
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::MatchImage (const BlockDeviceMedia & media, PortConfig & ioPort)
{
    if (media.IsKeptInMemory())
    {
        ioPort.image.clear();
    }
    else if (media.IsAttached() || media.IsEmptyInHistory())
    {
        ioPort.image = media.GetPath();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::MatchHardDiskImages
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::MatchHardDiskImages()
{
    for (SlotConfig & entry : m_config.slots)
    {
        for (AppleScsiCard * card : m_parts.refs.scsiCards)
        {
            for (size_t i = 0; card->GetSlot() == entry.slot && i < entry.ports.size() && i < (size_t) AppleScsiCard::kTargets; i++)
            {
                MatchImage (card->GetTarget ((int) i).GetMedia(), entry.ports[i]);
            }
        }

        for (ProFileCard * card : m_parts.refs.proFileCards)
        {
            if (card->GetDrive().GetSlot() == entry.slot && !entry.ports.empty())
            {
                MatchImage (card->GetDrive().GetMedia(), entry.ports[0]);
            }
        }

        for (SiderCard * card : m_parts.refs.siderCards)
        {
            for (size_t i = 0; card->GetSlot() == entry.slot && i < entry.ports.size() && card->HasDrive (i); i++)
            {
                MatchImage (card->GetDrive (i).GetMedia(), entry.ports[i]);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::IsTemporary
//
////////////////////////////////////////////////////////////////////////////////

bool MachineStorage::IsTemporary() const
{
    return m_config.isTemporary;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::IsKeptInMemory
//
////////////////////////////////////////////////////////////////////////////////

bool MachineStorage::IsKeptInMemory (const std::string & path) const
{
    bool  wasInDrive = std::any_of (m_filesBeforeLoad.begin(), m_filesBeforeLoad.end(), [&path] (const std::string & before)
    {
        return MountedImageState::IsSamePath (before, path);
    });



    return IsTemporary() && !wasInDrive;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::SetFilesBeforeLoad
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::SetFilesBeforeLoad()
{
    m_filesBeforeLoad.clear();

    VisitImageDrives ([this] (ISavedImageDrive & drive, bool, int, int)
    {
        if (drive.HasImage() && !drive.IsInMemory())
        {
            m_filesBeforeLoad.push_back (drive.GetImagePath());
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::ReturnImagesToFiles
//
//  Not a hard disk that is in memory since its file changed or didn't open.
//  As for a 3.5-inch disk, the user picks where it goes, and history that
//  starts with a loaded state doesn't report the file a second time.
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::ReturnImagesToFiles()
{
    VisitHardDisks ([] (BlockDeviceMedia & media, int, int) { media.ReleaseRetainedFiles(); });

    VisitHardDisks ([this] (BlockDeviceMedia & media, int slot, int drive)
    {
        HRESULT  hr = S_OK;



        if (media.IsInMemoryCopy() && !media.IsUnsaved() && !m_isReplacingImages)
        {
            hr = media.ReturnToFile (GetBlockMediaFileIo());

            if (m_hardDiskReturnListener)
            {
                m_hardDiskReturnListener (slot, drive, media.GetPath(), hr);
            }
        }
    });

    ReturnFloppies35ToFiles();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::VisitFloppies35
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::VisitFloppies35 (const std::function<void (Sony35Drive & drive, int slot, int index)> & visit)
{
    Sony35Drive  * drive = nullptr;



    for (int s = 0; s < s_kSlotCount; s++)
    {
        for (int d = 0; d < s_kDriveLimit; d++)
        {
            drive = FindFloppy35 (s, d);

            if (drive != nullptr)
            {
                visit (*drive, s, d);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::ReturnFloppies35ToFiles
//
//  A disk that moved from one drive to another is on its file in the second,
//  so every drive releases its files before any disk goes back to one.
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::ReturnFloppies35ToFiles()
{
    VisitFloppies35 ([] (Sony35Drive & drive, int, int) { drive.ReleaseReplacedFiles(); });

    if (m_isReplacingImages)
    {
        return;
    }

    VisitFloppies35 ([this] (Sony35Drive & drive, int slot, int index)
    {
        std::string  path    = drive.GetImagePath();
        std::string  newPath;
        HRESULT      hr      = drive.ReturnToFile (GetBlockMediaFileIo(), newPath);



        if (FAILED (hr))
        {
            RestoredImage  lost;

            lost.isHardDisk = false;
            lost.slot       = slot;
            lost.drive      = index;
            lost.path       = path;
            lost.file       = RestoredImageFile::Unavailable;
            lost.isInMemory = true;
            lost.found      = ChangeFound::WhileRunning;

            ReportImage (lost);
        }

        if (!newPath.empty())
        {
            ReportMovedImage (false, slot, index, path, newPath, ImageMoveReason::FileChanged, true);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::SaveImageAs
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStorage::SaveImageAs (bool isHardDisk, int slot, int drive, const std::string & path, std::wstring & outError)
{
    HRESULT  hr           = S_OK;
    bool     isBehindLive = m_diskStore.GetFlusher().IsBehindLive();



    if (isBehindLive)
    {
        outError = DiskStoreMessages::FormatBehindLiveSaveMessage();
    }

    CBREx (!isBehindLive, HRESULT_FROM_WIN32 (ERROR_BUSY));

    hr = SaveImageAtExit (isHardDisk, slot, drive, path, outError);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::SaveImageAtExit
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStorage::SaveImageAtExit (bool isHardDisk, int slot, int drive, const std::string & path, std::wstring & outError)
{
    HRESULT             hr       = S_OK;
    ISavedImageDrive  * found    = FindImageDrive (isHardDisk, slot, drive);
    bool                isBehind = m_diskStore.GetFlusher().IsBehindLive();
    bool                isOlder  = false;



    CBREx (found != nullptr, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    isOlder = isBehind && MountedImageState::IsSamePath (found->GetImagePath(), path);
    CBREx (!isOlder, HRESULT_FROM_WIN32 (ERROR_BUSY));

    hr = found->SaveToFile (GetBlockMediaFileIo(), path, outError);
    CHR (hr);

    MatchHardDiskImages();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::NotifyImageChanged
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::NotifyImageChanged() const
{
    m_diskStore.NotifyMediaChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::ReportImage
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::ReportImage (const RestoredImage & image)
{
    if (m_imageListener)
    {
        m_imageListener (image);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::ReportFailedEject
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::ReportFailedEject (int slot, int drive, const std::string & path, bool isInMemory)
{
    RestoredImage  image;



    image.isHardDisk = false;
    image.slot       = slot;
    image.drive      = drive;
    image.path       = path;
    image.file       = RestoredImageFile::NotEjected;
    image.found      = ChangeFound::WhileRunning;
    image.isInMemory = isInMemory;

    ReportImage (image);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::ReportMovedImage
//
//  A file that is gone is reported as one that didn't open, and is never one
//  that couldn't be written, since a removed file is a changed one.
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::ReportMovedImage (
    bool                 isHardDisk,
    int                  slot,
    int                  drive,
    const std::string  & path,
    const std::string  & newPath,
    ImageMoveReason      reason,
    bool                 isInDrive)
{
    RestoredImage  moved;
    bool           isChanged = reason == ImageMoveReason::FileChanged && GetBlockMediaFileIo().Exists (path);



    moved.isHardDisk = isHardDisk;
    moved.slot       = slot;
    moved.drive      = drive;
    moved.path       = path;
    moved.newPath    = newPath;
    moved.file       = isChanged                                   ? RestoredImageFile::Changed
                     : reason == ImageMoveReason::NotWritten       ? RestoredImageFile::SavedBeside
                     : reason == ImageMoveReason::TemporaryMachine ? RestoredImageFile::OnlyInMemory
                     : reason == ImageMoveReason::FileNewer        ? RestoredImageFile::FileNewer
                                                                   : RestoredImageFile::Unavailable;
    moved.found      = ChangeFound::WhileRunning;
    moved.isInDrive  = isInDrive;
    moved.isCut      = !m_discardedPaths.contains (path);

    ReportImage (moved);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::FlushImages
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStorage::FlushImages (ImageFlush flush, std::vector<UnsavedImage> & outUnsaved)
{
    HRESULT  hr = S_OK;



    outUnsaved.clear();

    VisitImageDrives ([this, flush, &hr, &outUnsaved] (ISavedImageDrive & drive, bool isHardDisk, int slot, int index)
    {
        std::string      path   = drive.GetImagePath();
        std::string      newPath;
        ImageMoveReason  reason = ImageMoveReason::FileChanged;
        HRESULT          hrDisk = drive.FlushOrSaveBeside (GetBlockMediaFileIo(), flush, newPath, reason);



        if (FAILED (hrDisk))
        {
            hr = SUCCEEDED (hr) ? hrDisk : hr;
            outUnsaved.push_back (UnsavedImage { isHardDisk, slot, index, path, drive.IsInMemory() });
        }

        if (!newPath.empty())
        {
            ReportMovedImage (isHardDisk, slot, index, path, newPath, reason, false);
        }
    });

    MatchHardDiskImages();

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::NoteKeyframe
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::NoteKeyframe (uint64_t id)
{
    VisitHardDisks  ([id] (BlockDeviceMedia & media, int, int) { media.NoteKeyframe (id); });
    VisitFloppies35 ([id] (Sony35Drive & drive, int, int)      { drive.NoteKeyframe (id); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::FlushImagesForClose
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::FlushImagesForClose (bool isCopyAllowed, std::vector<ClosingImage> & outDisks)
{
    ImageFlush  flush = isCopyAllowed ? ImageFlush::Whole : ImageFlush::InPlace;



    VisitImageDrives ([this, flush, &outDisks] (ISavedImageDrive & drive, bool isHardDisk, int slot, int index)
    {
        ClosingImage     disk   = { isHardDisk, slot, index, drive.GetImagePath(), std::string() };
        ImageMoveReason  reason = ImageMoveReason::FileChanged;
        HRESULT          hr     = drive.FlushOrSaveBeside (GetBlockMediaFileIo(), flush, disk.newPath, reason);



        if (FAILED (hr) || !disk.newPath.empty())
        {
            outDisks.push_back (disk);
        }
    });

    MatchHardDiskImages();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::PruneRetainedImages
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::PruneRetainedImages (std::span<const uint64_t> ids)
{
    VisitHardDisks  ([ids] (BlockDeviceMedia & media, int, int) { media.PruneRetained (ids); });
    VisitFloppies35 ([ids] (Sony35Drive & drive, int, int)      { drive.PruneHistory  (ids); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::ForkImageHistory
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::ForkImageHistory()
{
    VisitHardDisks ([] (BlockDeviceMedia & media, int, int) { media.ForkHistory(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::SaveImageHistory
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStorage::SaveImageHistory (std::span<const uint64_t> ids, SavedImageHistory & outImages)
{
    HRESULT  hr = S_OK;



    outImages = {};

    VisitHardDisks ([ids, &outImages, &hr] (BlockDeviceMedia & media, int, int)
    {
        SavedImageHistory::HardDisk  & saved = outImages.hardDisks.emplace_back();



        if (SUCCEEDED (hr))
        {
            hr = media.SaveHistory (ids, saved);
        }
    });

    CHR (hr);

    VisitFloppies35 ([ids, &outImages, &hr] (Sony35Drive & drive, int, int)
    {
        SavedImageHistory::Floppy35  & saved = outImages.floppies35.emplace_back();



        if (SUCCEEDED (hr))
        {
            hr = drive.SaveHistory (ids, saved);
        }
    });

    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::RestoreImageHistory
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStorage::RestoreImageHistory (uint64_t firstId, size_t count, const SavedImageHistory & images)
{
    HRESULT                          hr             = S_OK;
    bool                             hasDrives      = false;
    bool                             hasCount       = false;
    std::vector<BlockDeviceMedia *>  hardDisks;
    std::vector<Sony35Drive *>       floppies;
    SavedImageHistory::PathTest      isKeptInMemory = [this] (const std::string & path) { return IsKeptInMemory (path); };



    VisitHardDisks  ([&hardDisks] (BlockDeviceMedia & media, int, int) { hardDisks.push_back (&media); });
    VisitFloppies35 ([&floppies] (Sony35Drive & drive, int, int)       { floppies.push_back  (&drive); });

    hasDrives = hardDisks.size() == images.hardDisks.size() && floppies.size() == images.floppies35.size();
    CBREx (hasDrives, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (size_t i = 0; i < hardDisks.size(); i++)
    {
        const SavedImageHistory::HardDisk  & saved = images.hardDisks[i];



        hasCount = saved.writes.keyframeVersions.size() == count &&
                   std::all_of (saved.retained.begin(), saved.retained.end(), [count] (const SavedImageHistory::RetainedDisk & disk) { return disk.writes.keyframeVersions.size() == count; });
        CBREx (hasCount, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        hr = hardDisks[i]->RestoreHistory (firstId, saved, isKeptInMemory);
        CHR (hr);
    }

    for (size_t i = 0; i < floppies.size(); i++)
    {
        hasCount = images.floppies35[i].keyframeIds.size() == count;
        CBREx (hasCount, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        hr = floppies[i]->RestoreHistory (firstId, images.floppies35[i], isKeptInMemory);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::StopImageHistory
//
//  A 3.5-inch disk in memory goes back to its file, since no later point of
//  the machine's run does it.
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::StopImageHistory()
{
    VisitHardDisks  ([] (BlockDeviceMedia & media, int, int) { media.StopHistory(); });
    VisitFloppies35 ([] (Sony35Drive & drive, int, int)      { drive.PruneHistory ({}); });

    ReturnFloppies35ToFiles();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::FlushBeforeHistory
//
//  The hard disks and 3.5-inch disks. DiskFlusher::SaveBeforeHistory saves the
//  5.25-inch disks. A disk that is only in memory on a temporary machine, and
//  that the guest hasn't written to, isn't unsaved: the state file has it.
//
//  A disk in memory since a fork that the guest hasn't written to goes to a new
//  file here, so the branch has a file of its latest version.
//  ImageChangeMonitor saves one that the guest wrote to.
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::FlushBeforeHistory()
{
    m_unsavedAtLive.clear();

    VisitImageDrives ([this] (ISavedImageDrive & drive, bool isHardDisk, int slot, int index)
    {
        HRESULT  hrDisk = S_OK;



        if (drive.HasImage() && drive.IsOlderThanFile())
        {
            hrDisk = SaveOlderDisk (drive, isHardDisk, slot, index);
        }
        else if (drive.HasImage())
        {
            hrDisk = drive.Flush();
        }

        if (drive.HasImage() && (drive.IsFlushedToNewFile (ImageFlush::Whole) || drive.HasPendingWrites()))
        {
            NoteUnsavedAtLive (drive, isHardDisk, slot, index, hrDisk);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::SaveOlderDisk
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStorage::SaveOlderDisk (ISavedImageDrive & drive, bool isHardDisk, int slot, int index)
{
    HRESULT          hr     = S_OK;
    std::string      path   = drive.GetImagePath();
    std::string      newPath;
    ImageMoveReason  reason = ImageMoveReason::FileNewer;



    hr = drive.FlushOrSaveBeside (GetBlockMediaFileIo(), ImageFlush::Whole, newPath, reason);

    if (!newPath.empty())
    {
        MatchHardDiskImages();
        ReportMovedImage (isHardDisk, slot, index, path, newPath, reason, true);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::NoteUnsavedAtLive
//
//  The disk's image and its written blocks or tracks, as a state file has them.
//  An image is packed once. With no image, the disk's writes can't be saved at a
//  cut. hrSave is the result of the save that left them in no file.
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::NoteUnsavedAtLive (ISavedImageDrive & drive, bool isHardDisk, int slot, int index, HRESULT hrSave)
{
    HRESULT                      hr     = S_OK;
    std::shared_ptr<SavedImage>  image  = std::make_shared<SavedImage>();
    UnsavedImage                 disk   = { isHardDisk, slot, index, drive.GetImagePath(), drive.IsInMemory(), drive.ComputeContentsId() };
    BlockDeviceMedia           * media  = dynamic_cast<BlockDeviceMedia *> (&drive);
    Sony35Drive                * floppy = dynamic_cast<Sony35Drive *>      (&drive);
    StateWriter                  writer;



    hr = drive.SaveImage (*image);
    CHR (hr);

    if (media != nullptr)
    {
        media->SaveState (writer);
    }
    else if (floppy != nullptr)
    {
        hr = floppy->SaveState (writer);
        CHR (hr);
    }

    disk.image = image;
    disk.state = writer.GetBytes();

Error:
    disk.error = FAILED (hrSave) ? hrSave : hr;
    m_unsavedAtLive.push_back (std::move (disk));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::LeaveNewerFiles
//
//  When the later history was discarded, a disk with every write from live goes
//  to its file with its next flush. A disk that history put back in its drive,
//  whose file another program changed since, is for ReturnImagesToFiles, which
//  doesn't write that file.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineStorage::LeaveNewerFiles (HistoryEnd end)
{
    bool                                   isAny = m_diskStore.GetFlusher().LeaveNewerFiles (end);
    std::vector<const ISavedImageDrive *>  current;



    VisitFloppies35 ([] (Sony35Drive & drive, int, int) { drive.ReleaseReplacedFiles(); });

    if (end == HistoryEnd::Discarded)
    {
        std::erase_if (m_unsavedAtLive, [this, &current] (const UnsavedImage & disk)
        {
            bool  isSame = ComputeContentsId (disk) == disk.contentsId;



            if (isSame)
            {
                current.push_back (FindImageDrive (disk.isHardDisk, disk.slot, disk.drive));
            }

            return isSame;
        });
    }

    VisitImageDrives ([this, end, &current, &isAny] (ISavedImageDrive & drive, bool isHardDisk, int slot, int index)
    {
        HRESULT        hr      = S_OK;
        bool           isMoved = false;
        bool           isLeft  = end == HistoryEnd::Discarded && drive.IsInMemory() && IsChangedOutside (isHardDisk, drive.GetImagePath());
        RestoredImage  image;



        if (drive.HasImage() && !isLeft && !std::ranges::contains (current, &drive))
        {
            image.isHardDisk = isHardDisk;
            image.slot       = slot;
            image.drive      = index;
            image.path       = drive.GetImagePath();
            image.found      = ChangeFound::WhileRunning;
            image.isCut      = end == HistoryEnd::NotReplayed;

            hr = drive.LeaveNewerFile (GetBlockMediaFileIo(), ProbeBlockMedia (image.path), isMoved);

        }

        if (isMoved)
        {
            isAny = true;

            ReportOlderDisk (drive, image, hr);
        }
    });

    SaveOrReportLostWrites (end);

    return isAny;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::ReportOlderDisk
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::ReportOlderDisk (const ISavedImageDrive & drive, RestoredImage & image, HRESULT hr)
{
    image.file       = (hr == STG_E_NOTCURRENT) ? RestoredImageFile::FileNewer : RestoredImageFile::Unavailable;
    image.isInMemory = drive.IsInMemory();

    m_discardedPaths.erase (image.path);

    if (!image.isCut)
    {
        m_discardedPaths.insert (image.path);
    }

    ReportImage (image);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::GetImagePaths
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::GetImagePaths (DiskFilePaths & outFiles)
{
    for (const DiskImageStore::MountedSource & floppy : m_diskStore.GetMountedSourcePaths())
    {
        outFiles.push_back ({ DiskFileDrive::Floppy525, floppy.slot, floppy.drive, floppy.path });
    }

    VisitImageDrives ([&outFiles] (ISavedImageDrive & drive, bool isHardDisk, int slot, int index)
    {
        if (drive.HasImage())
        {
            outFiles.push_back ({ isHardDisk ? DiskFileDrive::HardDisk : DiskFileDrive::Floppy35, slot, index, drive.GetImagePath() });
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::PutImagesOnBranchFiles
//
//  Two drives can have each other's files, so every disk that goes to another
//  file is moved to memory first. A disk with no file in the list stays on its
//  file if the contents match. ReturnImagesToFiles saves and reports a disk
//  whose file another program changed.
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::PutImagesOnBranchFiles (const DiskFilePaths & files)
{
    auto  getPath = [&files] (const ISavedImageDrive & drive, bool isHardDisk, int slot, int index)
    {
        DiskFileDrive  kind  = isHardDisk ? DiskFileDrive::HardDisk : DiskFileDrive::Floppy35;
        auto           found = std::ranges::find_if (files, [kind, slot, index] (const DiskFilePath & file) { return file.kind == kind && file.slot == slot && file.drive == index; });

        return (found != files.end()) ? found->path : drive.GetImagePath();
    };



    for (const DiskImageStore::MountedSource & floppy : m_diskStore.GetMountedSourcePaths())
    {
        auto  found = std::ranges::find_if (files, [&floppy] (const DiskFilePath & file) { return file.kind == DiskFileDrive::Floppy525 && file.slot == floppy.slot && file.drive == floppy.drive; });

        m_diskStore.GetFlusher().ReturnToBranchFile (floppy.slot, floppy.drive, (found != files.end()) ? found->path : floppy.path);

        if (m_branchMoveListener && m_diskStore.GetSourcePath (floppy.slot, floppy.drive) != floppy.path)
        {
            m_branchMoveListener (floppy.slot, floppy.drive);
        }
    }

    VisitHardDisks  ([] (BlockDeviceMedia & media, int, int) { media.ReleaseRetainedFiles(); });
    VisitFloppies35 ([] (Sony35Drive & drive, int, int)      { drive.ReleaseReplacedFiles(); });

    VisitImageDrives ([this, &getPath] (ISavedImageDrive & drive, bool isHardDisk, int slot, int index)
    {
        HRESULT  hr = S_OK;



        if (drive.HasImage() && getPath (drive, isHardDisk, slot, index) != drive.GetImagePath())
        {
            hr = drive.MoveToMemory (GetBlockMediaFileIo());
            IGNORE_RETURN_VALUE (hr, S_OK);
        }
    });

    VisitImageDrives ([this, &getPath] (ISavedImageDrive & drive, bool isHardDisk, int slot, int index)
    {
        HRESULT        hr          = S_OK;
        std::string    oldPath     = drive.GetImagePath();
        std::string    path        = getPath (drive, isHardDisk, slot, index);
        bool           isSamePath  = path == oldPath;
        bool           isReported  = drive.IsInMemory() && (!isSamePath || drive.IsOlderThanFile());
        bool           isMoved     = false;
        RestoredImage  image;



        if (!drive.HasImage() || (isSamePath && drive.IsInMemory() && IsChangedOutside (isHardDisk, path)))
        {
            return;
        }

        hr = drive.ReturnToBranchFile (GetBlockMediaFileIo(), path, ProbeBlockMedia (path), isMoved);

        image.isHardDisk = isHardDisk;
        image.slot       = slot;
        image.drive      = index;
        image.found      = ChangeFound::WhileRunning;
        image.isCut      = false;

        if (isMoved)
        {
            image.path = path;
            ReportOlderDisk (drive, image, hr);
        }
        else if (SUCCEEDED (hr) && isReported && !drive.IsInMemory())
        {
            image.path    = oldPath;
            image.newPath = path;
            image.file    = RestoredImageFile::BranchFile;
            ReportImage (image);
        }
    });

    MatchHardDiskImages();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::ReportLostWrite
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::ReportLostWrite (int slot, int drive, const std::string & path, const std::vector<Byte> & bytes, bool isWoz, HRESULT error)
{
    RestoredImage  image;
    UnsavedImage   disk  = { false, slot, drive, path, true };



    image.isHardDisk = false;
    image.slot       = slot;
    image.drive      = drive;
    image.path       = path;
    image.file       = RestoredImageFile::LostUnsaved;

    disk.fileBytes   = bytes;
    disk.isDiskIi    = true;
    disk.isWoz       = isWoz;
    disk.error       = error;
    image.lostId     = AddLostDisk (disk);
    image.error      = error;

    ReportImage (image);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::AddLostDisk
//
//  0 for a disk whose contents couldn't be read, which can't be saved.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t MachineStorage::AddLostDisk (const UnsavedImage & disk)
{
    bool      hasContents = !disk.fileBytes.empty() || (disk.image != nullptr && disk.image->image != nullptr);
    uint64_t  id          = 0;



    if (hasContents)
    {
        id = ++m_lastLostId;
        m_lostDisks.emplace (id, disk);
    }

    return id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::SaveLostDisk
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStorage::SaveLostDisk (uint64_t id, const std::string & chosen, std::string & outNewPath, std::wstring & outError)
{
    HRESULT                   hr      = S_OK;
    auto                      found   = m_lostDisks.find (id);
    bool                      isFound = found != m_lostDisks.end();
    DiskFlusher::UnsavedDisk  floppy;



    CBREx (isFound, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    if (found->second.isDiskIi)
    {
        floppy.path  = found->second.path;
        floppy.slot  = found->second.slot;
        floppy.drive = found->second.drive;
        floppy.bytes = found->second.fileBytes;
        floppy.isWoz = found->second.isWoz;

        hr = m_diskStore.GetFlusher().SaveLostDisk (floppy, chosen, outNewPath);
    }
    else
    {
        hr = SaveDiskFromLive (found->second, chosen, outNewPath, outError);
    }

    if (FAILED (hr))
    {
        found->second.error = hr;
    }

    CHR (hr);

    m_lostDisks.erase (found);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::ComputeContentsId
//
//  0 when another disk, or no disk, is in the drive.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t MachineStorage::ComputeContentsId (const UnsavedImage & disk)
{
    ISavedImageDrive  * drive    = FindImageDrive (disk.isHardDisk, disk.slot, disk.drive);
    uint64_t            contents = 0;



    if (drive != nullptr && drive->HasImage() && drive->GetImagePath() == disk.path)
    {
        contents = drive->ComputeContentsId();
    }

    return contents;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::IsChangedOutside
//
//  For a disk that isn't on its file now. A hard disk's file is known only to be
//  gone.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineStorage::IsChangedOutside (bool isHardDisk, const std::string & path)
{
    IDiskFileIo  & fileIo = GetBlockMediaFileIo();
    FileStamp      stamp;
    HRESULT        hr     = fileIo.Stat (path.substr (0, path.find (ContainerPath::kPathSeparator)), stamp);



    return FAILED (hr) || (!isHardDisk && m_floppy35Versions->IsChanged (fileIo, path));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::SaveDiskFromLive
//
//  The disk is put in a drive of its kind that no machine has, as a load of a
//  state file does, and is saved from there: to `chosen`, or to a new file
//  beside its file when that is empty.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStorage::SaveDiskFromLive (const UnsavedImage & disk, const std::string & chosen, std::string & outNewPath, std::wstring & outError)
{
    HRESULT             hr       = S_OK;
    bool                hasImage = disk.image != nullptr && disk.image->image != nullptr;
    BlockDeviceMedia    media;
    Sony35Drive         floppy   (0);
    ISavedImageDrive  & drive    = disk.isHardDisk ? static_cast<ISavedImageDrive &> (media) : floppy;
    StateReader         reader   (disk.state);
    std::vector<Byte>   content;



    CBREx (hasImage, STG_E_CANTSAVE);

    drive.SetCopyFolder (m_copyFolder);

    hr = disk.image->image->Unpack (content);
    CHR (hr);

    hr = drive.MountSaved (*disk.image, std::make_shared<const std::vector<Byte>> (std::move (content)));
    CHR (hr);

    hr = disk.isHardDisk ? media.LoadState (reader) : floppy.LoadState (reader);
    CHR (hr);

    if (chosen.empty())
    {
        hr = drive.SaveBesideFile (GetBlockMediaFileIo(), outNewPath);
        CHR (hr);
    }
    else
    {
        hr = drive.SaveToFile (GetBlockMediaFileIo(), chosen, outError);
        CHR (hr);

        outNewPath = chosen;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::SaveOrReportLostWrites
//
//  The 5.25-inch disks' writes are saved, and reported, by the disk store. The
//  ones it returns couldn't be saved.
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::SaveOrReportLostWrites (HistoryEnd end)
{
    std::vector<UnsavedImage>  unsaved = std::move (m_unsavedAtLive);



    m_unsavedAtLive.clear();

    for (const DiskFlusher::UnsavedDisk & disk : m_diskStore.GetFlusher().TakeUnsavedAtLeave())
    {
        UnsavedImage  floppy = { false, disk.slot, disk.drive, disk.path, true };

        floppy.fileBytes = disk.bytes;
        floppy.isDiskIi  = true;
        floppy.isWoz     = disk.isWoz;
        floppy.error     = disk.error;

        unsaved.push_back (std::move (floppy));
    }

    for (UnsavedImage & disk : unsaved)
    {
        RestoredImage  image;
        std::wstring   error;
        HRESULT        hr       = SaveDiskFromLive (disk, std::string(), image.newPath, error);
        bool           hasImage = disk.image != nullptr && disk.image->image != nullptr;



        //  With no image, the error is from the save at live or from the disk
        //  store.
        if (FAILED (hr) && hasImage)
        {
            disk.error = hr;
        }

        image.isHardDisk = disk.isHardDisk;
        image.slot       = disk.slot;
        image.drive      = disk.drive;
        image.path       = disk.path;
        image.file       = SUCCEEDED (hr)                 ? RestoredImageFile::SavedFromHistory
                         : (end == HistoryEnd::Discarded) ? RestoredImageFile::LeftInBranch
                                                          : RestoredImageFile::LostInHistory;
        image.lostId     = SUCCEEDED (hr) ? 0 : AddLostDisk (disk);
        image.error      = SUCCEEDED (hr) ? S_OK : disk.error;

        ReportImage (image);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::GetImageHistoryBytes
//
////////////////////////////////////////////////////////////////////////////////

size_t MachineStorage::GetImageHistoryBytes()
{
    size_t  bytes = 0;



    VisitHardDisks ([&bytes] (BlockDeviceMedia & media, int, int) { bytes += media.GetHistoryBytes(); });

    VisitFloppies35 ([&bytes] (Sony35Drive & drive, int, int) { bytes += drive.GetHistoryBytes(); });

    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::VisitHardDisks
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::VisitHardDisks (const std::function<void (BlockDeviceMedia & media, int slot, int drive)> & visit) const
{
    for (AppleScsiCard * card : m_parts.refs.scsiCards)
    {
        for (int id = 0; id < AppleScsiCard::kTargets; id++)
        {
            visit (card->GetTarget (id).GetMedia(), card->GetSlot(), id);
        }
    }

    for (ProFileCard * card : m_parts.refs.proFileCards)
    {
        visit (card->GetDrive().GetMedia(), card->GetDrive().GetSlot(), 0);
    }

    for (SiderCard * card : m_parts.refs.siderCards)
    {
        for (size_t port = 0; port < SiderCard::kPortCount && card->HasDrive (port); port++)
        {
            visit (card->GetDrive (port).GetMedia(), card->GetSlot(), (int) port);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::GetReplayMedia
//
//  Each card's or port's drives, in the order the builder built them.
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::GetReplayMedia (std::vector<IReplayMedia *> & outDrives)
{
    outDrives.clear();

    for (IReplayMediaSource * source : m_parts.refs.replayMediaSources)
    {
        source->GetReplayMedia (outDrives);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::CopyReplayMedia
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStorage::CopyReplayMedia (std::vector<ReplayBlockMedia> & outCopies)
{
    HRESULT                      hr = S_OK;
    std::vector<IReplayMedia *>  drives;
    size_t                       i  = 0;



    GetReplayMedia (drives);

    outCopies.assign (drives.size(), ReplayBlockMedia {});

    for (i = 0; i < drives.size(); i++)
    {
        hr = drives[i]->CopyForReplay (outCopies[i]);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::IsSameReplayMedia
//
//  The same content, path and write log, and the same retained images.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineStorage::IsSameReplayMedia (const ReplayBlockMedia & a, const ReplayBlockMedia & b)
{
    bool  isSame = a.mediaId == b.mediaId && a.content == b.content && a.log == b.log && a.path == b.path && a.formerPaths == b.formerPaths && a.retained.size() == b.retained.size();



    for (size_t i = 0; isSame && i < a.retained.size(); i++)
    {
        isSame = a.retained[i].mediaId == b.retained[i].mediaId && a.retained[i].content == b.retained[i].content && a.retained[i].log == b.retained[i].log && a.retained[i].path == b.retained[i].path && a.retained[i].formerPaths == b.retained[i].formerPaths;
    }

    return isSame;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::MountReplayMedia
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStorage::MountReplayMedia (const std::vector<ReplayBlockMedia> & copies, std::vector<ReplayBlockMedia> & mounted)
{
    HRESULT                      hr           = S_OK;
    bool                         isSameDrives = false;
    bool                         isSame       = false;
    std::vector<IReplayMedia *>  drives;
    size_t                       i            = 0;



    GetReplayMedia (drives);

    isSameDrives = copies.size() == drives.size();
    CBREx (isSameDrives, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (mounted.size() != drives.size())
    {
        mounted.assign (drives.size(), ReplayBlockMedia {});
    }

    for (i = 0; i < drives.size(); i++)
    {
        isSame = IsSameReplayMedia (copies[i], mounted[i]);

        if (!isSame)
        {
            mounted[i] = {};

            hr = drives[i]->MountReplayCopy (copies[i]);
            CHR (hr);

            mounted[i] = copies[i];
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::AddDisk2Roms
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::AddDisk2Roms (int cardSlot, std::vector<Byte> rom16, std::vector<Byte> rom13, RomDevice * device)
{
    Disk2Roms  roms;



    roms.slot     = (m_config.slots.empty() || cardSlot == m_config.GetDiskIiSlot()) ? kMainBay : cardSlot;
    roms.cardSlot = cardSlot;
    roms.rom16    = std::move (rom16);
    roms.rom13    = std::move (rom13);
    roms.device   = device;

    m_bootRoms.push_back  ({ roms.rom16, roms.rom13 });
    m_disk2Roms.push_back (std::move (roms));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::ClearDisk2Roms
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::ClearDisk2Roms()
{
    m_disk2Roms.clear();
    m_bootRoms.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::MatchDisk2Rom
//
//  A real card has one ROM or the other. Swapping it with the disk lets a
//  13-sector disk boot with PR#6 or a power cycle on any machine with the
//  card, and a 16-sector disk boot after it. On a //c the built-in drive's
//  boot page at $C600 in the main ROM bank is swapped the same way.
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::MatchDisk2Rom (int slot)
{
    DiskImage  * image  = m_diskStore.GetImage (slot, 0);
    bool         want13 = false;



    for (Disk2Roms & roms : m_disk2Roms)
    {
        if (roms.slot != slot || roms.rom16.empty() || roms.rom13.size() != roms.rom16.size())
        {
            continue;
        }

        want13 = image != nullptr && IsThirteenSectorBoot (*image, roms);

        if (want13 == roms.is13)
        {
            continue;
        }

        if (roms.device != nullptr)
        {
            roms.device->Patch (want13 ? roms.rom13 : roms.rom16);
        }
        else if (m_parts.apple2cRomBank != nullptr)
        {
            m_parts.apple2cRomBank->PatchMainBankPage (0xC600, want13 ? roms.rom13 : roms.rom16);
        }
        else if (m_parts.mmu != nullptr)
        {
            m_parts.mmu->PatchSlotRom (roms.cardSlot, want13 ? roms.rom13 : roms.rom16);
        }

        roms.is13 = want13;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::IsThirteenSectorBoot
//
//  Each reverse step loads a keyframe, and each load connects drive 1 again,
//  so track 0 would be decoded on every load. A copy of the track is compared
//  instead, and only a track with other contents is decoded. A track with no
//  address field is never cached, since the answer then depends on the other
//  tracks.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineStorage::IsThirteenSectorBoot (const DiskImage & image, Disk2Roms & roms)
{
    int                               slot       = image.ResolveWholeTrack (0);
    std::shared_ptr<const TrackCopy>  track;
    bool                              isSame     = false;
    bool                              isSettled  = false;
    bool                              isThirteen = false;



    if (slot >= 0)
    {
        track  = TrackCopy::MakeFromImage (image, slot);
        isSame = roms.bootTrack != nullptr
              && track->kind      == roms.bootTrack->kind
              && track->bitCount  == roms.bootTrack->bitCount
              && track->bits      == roms.bootTrack->bits
              && track->fluxBytes == roms.bootTrack->fluxBytes;
    }

    if (isSame)
    {
        isSettled  = true;
        isThirteen = roms.isBootTrack13;
    }
    else if (track != nullptr)
    {
        isSettled = ThirteenSectorCodec::TryReadBootTrack (*track, isThirteen);
    }

    roms.bootTrack     = isSettled ? track : nullptr;
    roms.isBootTrack13 = isThirteen;

    return isSettled ? isThirteen : ThirteenSectorCodec::IsThirteenSector (image);
}
