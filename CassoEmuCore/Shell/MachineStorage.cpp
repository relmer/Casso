#include "Pch.h"

#include "Shell/MachineStorage.h"
#include "Core/MachineConfig.h"
#include "Core/TextEncoding.h"
#include "Debugger/Reverse/KeyframeTypes.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/BlockDevice/ProFileCard.h"
#include "Devices/BlockDevice/SiderCard.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/Inspector/TrackCopy.h"
#include "Devices/Disk/MountDiagnosis.h"
#include "Devices/Disk/MountedImageState.h"
#include "Devices/Floppy35/Apple2cPlusDiskPort.h"
#include "Devices/Floppy35/Apple2cSmartPort.h"
#include "Devices/Floppy35/Apple35ControllerCard.h"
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
#include "Shell/MachineParts.h"
#include "Shell/MachineStateStream.h"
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
        DiskManager::ProbeFileWritability (path, info.readOnlyFile, info.noPermission);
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
    EjectFloppy35Elsewhere (slot, drive, path);

    hr = target->Insert (GetBlockMediaFileIo(), path, ProbeBlockMedia (path), outError);
    m_diskStore.NotifyMediaChanged();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::EjectFloppy35Elsewhere
//
//  Ejects the image at `path` from every 3.5-inch drive but (slot, drive).
//  An image is attached to one drive at a time.
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::EjectFloppy35Elsewhere (int slot, int drive, const std::string & path)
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
            IGNORE_RETURN_VALUE (hr, S_OK);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::InsertStartupFloppies
//
//  After every drive is registered, so each address resolves and each drive
//  gets its history position from the disk store.
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::InsertStartupFloppies()
{
    VisitFloppies35 ([this] (Sony35Drive & drive, int slot, int index)
    {
        drive.SetPositionSource ([this] { return m_diskStore.IsRetainingMedia() ? std::optional<uint64_t> (m_diskStore.GetPosition()) : std::nullopt; });
        drive.SetFileVersions   (m_floppy35Versions);
        drive.SetMoveListener   ([this, slot, index] (const std::string & path, const std::string & newPath, bool isInDrive)
        {
            ReportMovedImage (false, slot, index, path, newPath, isInDrive);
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
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStorage::EjectFloppy35 (int slot, int drive)
{
    HRESULT        hr     = S_OK;
    Sony35Drive  * target = FindFloppy35 (slot, drive);



    CBREx (target != nullptr, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    hr = target->Eject();
    CHR (hr);

    m_diskStore.NotifyMediaChanged();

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
    std::string              previous;
    std::string              newPath;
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
    previous = media->GetPath();

    hr = media->FlushOrSaveBeside (GetBlockMediaFileIo(), newPath);
    CHRF (hr, outError = std::format (L"\"{}\" has changes that couldn't be saved, so the disk wasn't changed.", std::filesystem::path (TextEncoding::Utf8ToWide (previous)).filename().wstring()));

    if (!newPath.empty())
    {
        ReportMovedImage (true, slot, drive, previous, newPath, false);
        previous = newPath;
    }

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

    port->image = path;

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
//  A null image, on an eject, selects the drive's empty disk.
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::ConnectDiskToController (int slot, int drive)
{
    Disk2Controller  * controller = FindDiskController (slot);



    if (controller == nullptr)
    {
        return;
    }

    controller->SetExternalDisk (drive, m_diskStore.GetImage (slot, drive));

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
//  MachineStorage::GetHardDiskPaths
//
////////////////////////////////////////////////////////////////////////////////

std::vector<HardDiskPath> MachineStorage::GetHardDiskPaths() const
{
    std::vector<HardDiskPath>  paths;



    VisitHardDisks ([&paths, this] (BlockDeviceMedia & media, int slot, int drive)
    {
        for (const SlotConfig & entry : m_config.slots)
        {
            if (media.IsAttached() && entry.slot == slot && (size_t) drive < entry.ports.size() && entry.ports[drive].image != media.GetFirstPath())
            {
                paths.push_back (HardDiskPath { slot, (size_t) drive, media.GetFirstPath() });
            }
        }
    });

    return paths;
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
                const BlockDeviceMedia &  media = card->GetTarget ((int) i).GetMedia();

                if (media.IsAttached())
                {
                    entry.ports[i].image = media.GetPath();
                }
            }
        }

        for (ProFileCard * card : m_parts.refs.proFileCards)
        {
            if (card->GetDrive().GetSlot() == entry.slot && !entry.ports.empty() && card->GetDrive().GetMedia().IsAttached())
            {
                entry.ports[0].image = card->GetDrive().GetMedia().GetPath();
            }
        }

        for (SiderCard * card : m_parts.refs.siderCards)
        {
            for (size_t i = 0; card->GetSlot() == entry.slot && i < entry.ports.size() && card->HasDrive (i); i++)
            {
                const BlockDeviceMedia &  media = card->GetDrive (i).GetMedia();

                if (media.IsAttached())
                {
                    entry.ports[i].image = media.GetPath();
                }
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::ReturnImagesToFiles
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::ReturnImagesToFiles()
{
    VisitHardDisks ([] (BlockDeviceMedia & media, int, int) { media.ReleaseRetainedFiles(); });

    VisitHardDisks ([this] (BlockDeviceMedia & media, int slot, int drive)
    {
        HRESULT  hr = S_OK;



        if (media.IsInMemoryCopy())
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
            ReportMovedImage (false, slot, index, path, newPath, true);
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
    HRESULT             hr    = S_OK;
    ISavedImageDrive  * found = FindImageDrive (isHardDisk, slot, drive);



    CBREx (found != nullptr, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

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
//  MachineStorage::ReportMovedImage
//
//  A file that is gone is reported as one that didn't open.
//
////////////////////////////////////////////////////////////////////////////////

void MachineStorage::ReportMovedImage (
    bool                 isHardDisk,
    int                  slot,
    int                  drive,
    const std::string  & path,
    const std::string  & newPath,
    bool                 isInDrive)
{
    RestoredImage  moved;



    moved.isHardDisk = isHardDisk;
    moved.slot       = slot;
    moved.drive      = drive;
    moved.path       = path;
    moved.newPath    = newPath;
    moved.file       = GetBlockMediaFileIo().Exists (path) ? RestoredImageFile::Changed : RestoredImageFile::Unavailable;
    moved.found      = ChangeFound::WhileRunning;
    moved.isInDrive  = isInDrive;

    ReportImage (moved);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage::FlushImages
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStorage::FlushImages (std::string & outUnsaved)
{
    HRESULT  hr = S_OK;



    outUnsaved.clear();

    VisitImageDrives ([this, &hr, &outUnsaved] (ISavedImageDrive & drive, bool isHardDisk, int slot, int index)
    {
        std::string  path   = drive.GetImagePath();
        std::string  newPath;
        HRESULT      hrDisk = drive.FlushOrSaveBeside (GetBlockMediaFileIo(), newPath);



        if (FAILED (hrDisk) && SUCCEEDED (hr))
        {
            hr         = hrDisk;
            outUnsaved = path;
        }

        if (!newPath.empty())
        {
            ReportMovedImage (isHardDisk, slot, index, path, newPath, false);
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
//  MachineStorage::IsImageHistorySavable
//
////////////////////////////////////////////////////////////////////////////////

bool MachineStorage::IsImageHistorySavable()
{
    bool  isSavable = true;



    VisitHardDisks  ([&isSavable] (BlockDeviceMedia & media, int, int) { isSavable = isSavable && media.IsHistorySavable(); });
    VisitFloppies35 ([&isSavable] (Sony35Drive & drive, int, int)      { isSavable = isSavable && drive.IsHistorySavable(); });

    return isSavable;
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
            hr = media.SaveHistory (ids, saved.version, saved.keyframeVersions, saved.log);
        }
    });

    CHR (hr);

    VisitFloppies35 ([&outImages] (Sony35Drive & drive, int, int) { outImages.floppy35Ids.push_back (drive.GetMediaId()); });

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
    HRESULT                          hr        = S_OK;
    bool                             hasDrives = false;
    bool                             hasCount  = false;
    std::vector<BlockDeviceMedia *>  hardDisks;
    std::vector<Sony35Drive *>       floppies;



    VisitHardDisks  ([&hardDisks] (BlockDeviceMedia & media, int, int) { hardDisks.push_back (&media); });
    VisitFloppies35 ([&floppies] (Sony35Drive & drive, int, int)       { floppies.push_back  (&drive); });

    hasDrives = hardDisks.size() == images.hardDisks.size() && floppies.size() == images.floppy35Ids.size();
    CBREx (hasDrives, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (size_t i = 0; i < hardDisks.size(); i++)
    {
        hasCount = images.hardDisks[i].keyframeVersions.size() == count;
        CBREx (hasCount, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        hr = hardDisks[i]->RestoreHistory (firstId, images.hardDisks[i].version, images.hardDisks[i].keyframeVersions, images.hardDisks[i].log);
        CHR (hr);
    }

    for (size_t i = 0; i < floppies.size(); i++)
    {
        hr = floppies[i]->RestoreHistory (images.floppy35Ids[i], firstId, count);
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
