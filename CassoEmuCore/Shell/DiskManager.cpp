#include "Pch.h"

#include "DiskManager.h"
#include "Core/PathResolver.h"

#include "Core/MemoryBus.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple3/Apple3DiskController.h"
#include "Debugger/Reverse/DiskFileChange.h"
#include "Shell/DiskDriveCommands.h"
#include "Shell/MachineHost.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/DiskBayTable.h"
#include "Devices/Disk/Store/DiskStoreMessages.h"
#include "Devices/Disk/Win32ImageWatcher.h"
#include "Devices/Disk/WriteProtectChange.h"
#include "Seams/Win32DiskFileIo.h"
#include "Audio/DriveAudioMixer.h"
#include "Machines/Apple2/Common/Disk2AudioSource.h"
#include "Config/IFileSystem.h"
#include "Config/DiskSettings.h"
#include "../WasapiAudio.h"
#include "../Ui/Chrome/DriveWidget.h"
#include "../Ui/DriveWidgetController.h"
#include "../Ui/DriveWidgetState.h"
#include "../resource.h"
#include "CpuManager.h"
#include "Devices/Disk/MountDiagnosis.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskManager
//
////////////////////////////////////////////////////////////////////////////////

DiskManager::DiskManager (
    MachineHost                                              & machine,
    DiskImageStore                                           & diskStore,
    std::vector<std::unique_ptr<Disk2AudioSource>>           & diskAudioSources,
    WasapiAudio                                              & wasapiAudio,
    DriveWidgetController                                    & driveWidgets,
    std::array<DriveWidgetState, DiskBayTable::kDriveCount>  & driveWidgetState,
    std::array<DriveWidget, DiskBayTable::kDriveCount>       & driveChrome,
    CpuManager                                               & cpuManager,
    const std::wstring                                       & currentMachineName,
    UserConfigStore                                          & userConfigStore,
    IFileSystem                                              & fileSystem,
    std::array<bool, DiskBayTable::kDriveCount>              & userWriteProtect,
    const std::string                                        & workingDirectory)
    : m_machine            (machine),
      m_diskStore          (diskStore),
      m_diskAudioSources   (diskAudioSources),
      m_wasapiAudio        (wasapiAudio),
      m_driveWidgets       (driveWidgets),
      m_driveWidgetState   (driveWidgetState),
      m_driveChrome        (driveChrome),
      m_cpuManager         (cpuManager),
      m_currentMachineName (currentMachineName),
      m_userConfigStore    (userConfigStore),
      m_fileSystem         (fileSystem),
      m_userWriteProtect   (userWriteProtect),
      m_workingDirectory   (workingDirectory)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetNowMs
//
//  Steady-clock millisecond timestamp used by the drive-widget door
//  animation FSM. Monotonic so an NTP step doesn't strand a half-open
//  door.
//
////////////////////////////////////////////////////////////////////////////////

int64_t DiskManager::GetNowMs()
{
    auto  duration = std::chrono::steady_clock::now().time_since_epoch();



    return std::chrono::duration_cast<std::chrono::milliseconds> (duration).count();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyExternalWriteProtect
//
//  Re-asserts the user's per-drive write-protect preference onto a freshly
//  mounted image. The preference applies only to the main card's drives. The
//  backing file's writability is probed by the store's mount and reload jobs,
//  on its I/O thread, and the image's embedded flag (WOZ INFO chunk) is set by
//  its loader.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::ApplyExternalWriteProtect (int slot, int drive)
{
    bool  userWp = false;



    if (slot == 6 && drive >= 0 && drive < static_cast<int> (m_userWriteProtect.size()))
    {
        userWp = m_userWriteProtect[drive];
    }

    m_diskStore.SetUserWriteProtectFlag (slot, drive, userWp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToggleImageWriteProtect
//
//  Write-protects an unprotected image, or write-enables a protected one.
//  WriteProtectChange::MakePlan decides which mechanisms that touches: a WOZ
//  or a 2IMG file is protected by its header's flag, any other format by the
//  backing file's read-only attribute, and write-enabling clears whichever
//  of the two are set, or both.
//
//  The attribute is cleared BEFORE the flag is, because the flag lives in
//  the file and patching it needs the file writable. SetImageWriteProtect
//  does the whole flag operation -- flush pending guest writes, patch the
//  one byte, recompute a WOZ's CRC, write it back atomically, then move
//  the live image's flag to match. Setting the attribute flushes first for
//  the same reason: a protected image drops dirty content at flush.
//
//  Each step's file work runs on the store's I/O queue, and the next step
//  starts in its completion. Failures report through the shared EHM notifier.
//  Each step finds the disk by its drive, so each first checks that the disk
//  in the drive is the one the toggle started on, and the toggle stops when
//  another disk has been put there.
//
//  A step back in history, a machine switch and a state load wait for the
//  toggle. One that takes too long stops before its next change to the file or
//  the disk.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskManager::ToggleImageWriteProtect (int slot, int drive)
{
    HRESULT                         hr     = S_OK;
    DiskImage                     * image  = nullptr;
    bool                            isLive = false;
    WriteProtectInfo                info;
    shared_ptr<WriteProtectToggle>  job    = std::make_shared<WriteProtectToggle>();



    CBRAEx (drive >= 0 && drive < DiskBayTable::kDriveCount, E_INVALIDARG);

    //  A command that arrives on this thread behind live changes nothing.
    isLive = !m_diskStore.IsFlushHeld() && !m_diskStore.IsReplaying();
    CBRFEx (isLive, HRESULT_FROM_WIN32 (ERROR_INVALID_STATE),
            EhmNotifyUser (DiskStoreMessages::FormatBehindLiveWriteProtectMessage (drive).c_str()));

    image = m_diskStore.GetImage (slot, drive);
    CBREx (image != nullptr, HRESULT_FROM_WIN32 (ERROR_NOT_READY));

    info           = image->GetWriteProtectInfo();
    job->slot      = slot;
    job->drive     = drive;
    job->imageId   = image->GetImageId();
    job->path      = m_diskStore.GetSourcePath (slot, drive);
    job->wide      = fs::path (job->path).wstring();
    job->flagKind  = info.flagKind;
    job->imageFlag = info.imageFlag;
    job->change    = m_diskStore.GetChangesInFlight().Start();

    m_diskStore.GetIoQueue().Post ([this, job] { job->hr = m_fileSystem.GetReadOnlyAttribute (job->wide, job->isReadOnly); },
                                   [this, job] { PlanWriteProtectToggle (job); });

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlanWriteProtectToggle
//
//  After the attribute's read: the plan, and the save before a protect.
//  Setting the attribute saves first, because a protected image drops dirty
//  content at a save.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::PlanWriteProtectToggle (const shared_ptr<WriteProtectToggle> & job)
{
    if (FAILED (job->hr))
    {
        EhmNotifyUser (L"The disk file's attributes could not be read.");
        FinishWriteProtectToggle (job);
    }
    else if (!IsToggledDiskInDrive (*job) || IsToggleCanceled (*job))
    {
        FinishWriteProtectToggle (job);
    }
    else
    {
        job->plan = WriteProtectChange::MakePlan (job->flagKind,
                                                  job->imageFlag,
                                                  job->isReadOnly,
                                                  fs::path (job->path).filename().wstring());

        if (job->plan.changesAttribute && job->plan.protecting)
        {
            m_diskStore.GetFlusher().Flush (job->slot, job->drive, [this, job] (HRESULT hrSave)
            {
                job->hr = hrSave;

                if (FAILED (hrSave))
                {
                    FinishWriteProtectToggle (job);
                }
                else
                {
                    SetWriteProtectAttribute (job);
                }
            });
        }
        else
        {
            SetWriteProtectAttribute (job);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetWriteProtectAttribute
//
//  The attribute is set on the I/O queue, and cleared BEFORE the flag is,
//  because the flag is in the file, and the patch writes the file.
//  SetImageWriteProtect then does the whole flag operation.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::SetWriteProtectAttribute (const shared_ptr<WriteProtectToggle> & job)
{
    if (!IsToggledDiskInDrive (*job))
    {
        FinishWriteProtectToggle (job);
    }
    else if (!job->plan.changesAttribute)
    {
        SetWriteProtectFlag (job);
    }
    else if (IsToggleCanceled (*job))
    {
        FinishWriteProtectToggle (job);
    }
    else
    {
        m_diskStore.GetIoQueue().Post ([this, job] { job->hr = m_fileSystem.SetReadOnlyAttribute (job->wide, job->plan.protecting); },
                                       [this, job]
        {
            if (FAILED (job->hr))
            {
                EhmNotifyUser (L"The disk file's read-only attribute could not be changed.");
                FinishWriteProtectToggle (job);
            }
            else
            {
                SetWriteProtectFlag (job);
            }
        });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetWriteProtectFlag
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::SetWriteProtectFlag (const shared_ptr<WriteProtectToggle> & job)
{
    if (!IsToggledDiskInDrive (*job))
    {
        FinishWriteProtectToggle (job);
    }
    else if (!job->plan.changesImageFlag)
    {
        job->isCompleted = true;
        FinishWriteProtectToggle (job);
    }
    else if (IsToggleCanceled (*job))
    {
        FinishWriteProtectToggle (job);
    }
    else
    {
        m_diskStore.GetFlusher().SetImageWriteProtect (job->slot, job->drive, job->plan.protecting, [this, job] (HRESULT hrFlag)
        {
            job->hr          = hrFlag;
            job->isCompleted = SUCCEEDED (hrFlag);
            FinishWriteProtectToggle (job);
        });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FinishWriteProtectToggle
//
//  Truth, not intent: whatever happened, the file is probed again on the
//  I/O queue and the effective state applied, so the padlock, tooltip and
//  menu label reflect what happened, never what was merely attempted. Only
//  a change carried out in full is reported through the write-protect
//  callback.
//
//  The protection is in the disk's state, so SetFileWriteProtect reports a new
//  one as a media change, which reverse execution takes a keyframe after. With
//  the machine behind live by then, it is applied at live, since the disk in the
//  drive is one from the past.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::FinishWriteProtectToggle (const shared_ptr<WriteProtectToggle> & job)
{
    m_diskStore.GetIoQueue().Post ([this, job]
    {
        HRESULT  hrRead = m_fileSystem.GetReadOnlyAttribute (job->wide, job->isReadOnly);



        job->isDenied = false;

        //  The probe opens the file, which a read-only attribute makes needless.
        if (FAILED (hrRead) || !job->isReadOnly)
        {
            DiskFileOps::ProbeWritability (job->path, job->isReadOnly, job->isDenied);
        }
    },
    [this, job]
    {
        m_diskStore.GetChangesInFlight().End (job->change);
        m_diskStore.GetWriteEndQueue().Run   (job->slot, job->drive, [this, job] { ApplyToggledProtection (*job); });
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyToggledProtection
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::ApplyToggledProtection (const WriteProtectToggle & job)
{
    if (m_diskStore.IsMounted (job.slot, job.drive) && m_diskStore.GetSourcePath (job.slot, job.drive) == job.path)
    {
        ApplyExternalWriteProtect (job.slot, job.drive);
        m_diskStore.SetFileWriteProtect (job.slot, job.drive, job.isReadOnly, job.isDenied);
    }

    if (job.isCompleted && m_onWriteProtectChanged)
    {
        m_onWriteProtectChanged (WriteProtectChange::DescribeResult (job.plan));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsToggledDiskInDrive
//
////////////////////////////////////////////////////////////////////////////////

bool DiskManager::IsToggledDiskInDrive (const WriteProtectToggle & job)
{
    DiskImage  * image = m_diskStore.GetImage (job.slot, job.drive);



    return image != nullptr && image->GetImageId() == job.imageId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsToggleCanceled
//
//  Whether the toggle stops, with a notice when that is because the machine is
//  behind live.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskManager::IsToggleCanceled (const WriteProtectToggle & job)
{
    MountFailure  reason = m_diskStore.GetChangesInFlight().FindReason (*job.change);



    if (reason == MountFailure::BehindLive)
    {
        EhmNotifyUser (DiskStoreMessages::FormatBehindLiveWriteProtectMessage (job.drive).c_str());
    }

    return reason != MountFailure::None;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindSlot6Controller
//
//  The Disk II controller the builder wired, or nullptr on a machine without
//  one. Read off the machine's references rather than found by scanning its
//  owned-device list: the UI thread asks every frame, and a machine switch on
//  the CPU thread clears and refills that list while it rebuilds. Iterating a
//  vector another thread is emptying dereferenced a freed device and took the
//  process down.
//
////////////////////////////////////////////////////////////////////////////////

Disk2Controller * DiskManager::FindSlot6Controller()
{
    return m_machine.GetRefs().diskController;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PublishDriveStatus
//
//  Publishes the drive status from the store, the Disk II controllers, the
//  3.5-inch drives and the hard disks, on the thread that has the store's
//  token, and calls m_statusWake when a disk changed, so an idle window draws
//  the change at once.
//
//  Code on this thread that posts a message whose handler reads the drive
//  status publishes first, as CompleteMount does before its report.
//
////////////////////////////////////////////////////////////////////////////////

DriveStatusChange DiskManager::PublishDriveStatus (bool isActivityDue)
{
    Floppy35Sample     floppies35;
    HardDiskSample     hardDisks;
    DriveStatusChange  change     = DriveStatusChange::None;
    bool               isWake     = false;



    m_machine.GetStorage().SampleFloppies35 (floppies35);
    m_machine.GetStorage().SampleHardDisks  (hardDisks);

    change = m_statusPublisher.Publish (m_diskStore, FindSlot6Controller(), isActivityDue, m_machine.GetRefs().diskControllers, floppies35, hardDisks, m_machine.GetRefs().apple3Disk);
    isWake = change == DriveStatusChange::Bays && m_statusWake;

    if (isWake)
    {
        m_statusWake();
    }

    return change;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountCommandLineDisks
//
//  Resolves the per-drive image to mount: explicit command-line path
//  wins, otherwise the last-session registry remembers it, except on a
//  temporary machine. A missing
//  remembered file is cleared on the spot (FR-047) so a moved or
//  deleted image stops resurrecting every launch. A drive past the
//  machine's last is skipped.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::MountCommandLineDisks (const DrivePaths & paths)
{
    HRESULT     hr         = S_OK;
    DrivePaths  resolved;
    int         driveCount = std::min (GetDriveCount(), DiskBayTable::kDriveCount);
    int         drive      = 0;
    bool        useSaved   = !m_machine.GetConfig().isTemporary && !m_currentMachineName.empty();



    // Ahead of the main card's, so a disk both cards had last goes in the main
    // card's drive.
    MountSecondCardDisks();

    for (drive = 0; drive < driveCount; drive++)
    {
        resolved[drive] = PathResolver::MakeAbsolutePath (paths[drive], m_workingDirectory);
    }

    // A temporary machine starts with only the image it was opened with. A
    // saved disk for a drive that isn't attached, such as a //c's
    // disconnected external drive, is cleared: a drive connected later may
    // not take the disk.
    for (drive = 0; drive < driveCount; drive++)
    {
        if (!resolved[drive].empty() || !useSaved)
        {
            continue;
        }

        if (drive > 0 && !m_diskStore.IsDriveAttached (6, drive))
        {
            ClearSavedDrivePathUnlessGiven (drive, paths[drive]);
        }
        else
        {
            resolved[drive] = ReadSavedDrivePath (drive);
        }
    }

    // ONE FILE CANNOT GO IN TWO DRIVES, and the lower drive gets it: drive 1
    // is the drive the machine boots from. The store fails the second bay's
    // mount whichever order the mounts come in, and the higher drives go in
    // first, so without this the boot drive's mount would be the one to fail.
    //
    // A DUPLICATE THAT CAME OUT OF THE SAVED PATHS IS CLEARED, not just
    // skipped. Prefs written before the store checked for this can have the
    // same file for two drives, and a launch that only skipped it would fail
    // the same mount on every launch after.
    for (drive = 1; drive < driveCount; drive++)
    {
        for (int lower = 0; lower < drive && !resolved[drive].empty(); lower++)
        {
            if (!resolved[lower].empty() && MountedImageState::IsSamePath (resolved[lower], resolved[drive]))
            {
                resolved[drive].clear();
                ClearSavedDrivePathUnlessGiven (drive, paths[drive]);
            }
        }
    }

    // The highest drive goes in first so drive 1's disk -- the one the
    // machine boots from -- is the last of the mounts and therefore the top
    // entry in the recent-disks picker, which the mount completion feeds in
    // the order the mounts finish. The bays are independent, so the order
    // costs nothing else.
    for (drive = driveCount - 1; drive >= 0; drive--)
    {
        if (!resolved[drive].empty())
        {
            hr = MountFloppy (FloppyMedium::FiveQuarterInch, 6, drive, resolved[drive]);
            IGNORE_RETURN_VALUE (hr, S_OK);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveDrivePaths
//
//  Saves the disk in each 5.25-inch drive as the machine's disk for its next
//  launch. A resumed state replaces the disks that were mounted ahead of it,
//  and those can be the ones from the machine switched away from.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::SaveDrivePaths()
{
    HRESULT  hr = S_OK;



    if (m_currentMachineName.empty())
    {
        return;
    }

    for (int slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        bool  hasCard = m_machine.GetStorage().FindDiskController (slot) != nullptr;



        for (int drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            if (hasCard && m_diskStore.IsDriveAttached (slot, drive))
            {
                hr = DiskSettings::WriteSavedDiskPath (m_userConfigStore, m_fileSystem, slot, drive, m_currentMachineName,
                                                       fs::path (m_diskStore.GetSourcePath (slot, drive)).wstring());
                IGNORE_RETURN_VALUE (hr, S_OK);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadSavedDrivePath
//
//  The image last mounted in a drive of this machine, or empty. A saved
//  file that no longer exists is cleared.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskManager::ReadSavedDrivePath (int drive)
{
    std::wstring  saved;
    std::string   path;
    HRESULT       hrRead  = S_OK;
    HRESULT       hrClear = S_OK;



    if (m_currentMachineName.empty())
    {
        return path;
    }

    hrRead = DiskSettings::ReadSavedDiskPath (m_userConfigStore, m_fileSystem, 6, drive, m_currentMachineName, saved);

    if (hrRead == S_OK && !saved.empty())
    {
        if (m_fileSystem.Exists (saved))
        {
            path = fs::path (saved).string();
        }
        else
        {
            OutputDebugStringW (std::format (L"[DiskManager] FR-047: drive {} last-mounted image missing; clearing.\n", drive).c_str());
            hrClear = DiskSettings::WriteSavedDiskPath (m_userConfigStore, m_fileSystem, 6, drive, m_currentMachineName, std::wstring());
            IGNORE_RETURN_VALUE (hrClear, S_OK);
        }
    }

    return path;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClearSavedDrivePathUnlessGiven
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::ClearSavedDrivePathUnlessGiven (int drive, const std::string & given)
{
    HRESULT  hrClear = S_OK;



    if (given.empty() && !m_currentMachineName.empty())
    {
        hrClear = DiskSettings::WriteSavedDiskPath (m_userConfigStore, m_fileSystem, 6, drive, m_currentMachineName, std::wstring());
        IGNORE_RETURN_VALUE (hrClear, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDriveCount
//
//  The slot 6 drives this machine has: the Apple ///'s built-in drive and
//  its external drives, or the Disk II controller's two.
//
////////////////////////////////////////////////////////////////////////////////

int DiskManager::GetDriveCount()
{
    const Apple3DiskController  * apple3Disk = m_machine.GetRefs().apple3Disk;



    return (apple3Disk != nullptr) ? 1 + apple3Disk->GetExternalDriveCount() : Disk2Controller::kDriveCount;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountFloppy
//
//  A 5.25-inch mount goes through the DiskImageStore so dirty writes
//  auto-flush back to the host filesystem on Eject, SwitchMachine,
//  PowerCycle, and Shutdown. The controller's nibble engine is then
//  re-pointed at the store-owned DiskImage via SetExternalDisk so the
//  controller drives the same image bytes the store will eventually
//  serialize.
//
//  Whatever the outcome, it leaves through the completion callback: this
//  runs on the CPU thread for every user-initiated mount, a salvaged copy's
//  included, so the HRESULT returned here reaches nobody who can act on it. A mount that failed used
//  to end here in silence, with the machine sitting at a bare text screen and
//  nothing said about why.
//
//  The missing-controller bail is the one exception, and deliberately so.
//  There is no drive to mount into on a machine without a Disk II, so no
//  mount was attempted and there is no outcome to report; the only caller
//  that can reach it already checks HasSlot6Controller first.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskManager::MountFloppy (
    FloppyMedium         medium,
    int                  slot,
    int                  drive,
    const std::string  & path)
{
    HRESULT            hr       = S_OK;
    bool               isDiskIi = medium == FloppyMedium::FiveQuarterInch;
    bool               hasDrive = !isDiskIi || m_machine.GetStorage().FindDiskController (slot) != nullptr;
    FloppyMountReport  report;



    CBR (hasDrive);

    // For a 5.25-inch disk, the store reports the insert to its bay-change
    // sink, so re-pointing the controller, re-applying write protection, the
    // debug event, and the door and its sound all happen in OnBayChange,
    // from inside this call. Cold-boot suppression of the sound is there too.
    hr = m_machine.GetStorage().InsertFloppy (medium, slot, drive, path, report.diagnosis, report.error);

    // Past the drive check a mount was genuinely attempted, so its outcome is
    // reported whichever way it goes.
    report.medium = medium;
    report.slot   = slot;
    report.drive  = drive;
    report.path   = path;
    report.result = hr;
    CompleteMount (report);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartFloppyMount
//
//  A 5.25-inch MountFloppy for a command: the store's file work runs on its I/O
//  queue, and the outcome is reported from its completion, on the thread
//  with the store's token, so the machine runs while the file is read and
//  the disk in the drive is saved.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskManager::StartFloppyMount (int slot, int drive, const std::string & path)
{
    HRESULT              hr         = S_OK;
    Disk2Controller  *   controller = m_machine.GetStorage().FindDiskController (slot);



    CBR (controller != nullptr);

    m_diskStore.Mount (slot, drive, path, [this, slot, drive, path] (HRESULT hrMount, const MountDiagnosis & diagnosis)
    {
        FloppyMountReport  report;



        report.slot      = slot;
        report.drive     = drive;
        report.path      = path;
        report.result    = hrMount;
        report.diagnosis = diagnosis;
        CompleteMount (report);
    });

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CompleteMount
//
//  What follows an attempted mount, whichever way it went: a 5.25-inch
//  disk's path is saved for the next launch and a declined insert's door
//  closes, and for either medium the status is published and the completion
//  is reported.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::CompleteMount (FloppyMountReport report)
{
    bool  isDiskIi = report.medium == FloppyMedium::FiveQuarterInch;



    if (SUCCEEDED (report.result) && isDiskIi)
    {
        report.fullPath = m_diskStore.GetSourcePath (report.slot, report.drive);
    }
    else if (SUCCEEDED (report.result))
    {
        report.fullPath = PathResolver::MakeAbsolutePath (report.path, m_machine.GetStorage().GetBlockMediaFileIo().GetWorkingDirectory());
    }

    // Persist this drive's mount path so the next launch / next time
    // this machine is selected auto-mounts the same disk. Don't
    // pollute hr with the registry result -- a missing key is
    // non-fatal.
    if (SUCCEEDED (report.result) && isDiskIi && !m_currentMachineName.empty())
    {
        std::wstring  wPath = fs::path (report.fullPath).wstring();
        HRESULT       hrReg = DiskSettings::WriteSavedDiskPath (m_userConfigStore, m_fileSystem,
                                                                report.slot, report.drive, m_currentMachineName, wPath);
        IGNORE_RETURN_VALUE (hrReg, S_OK);
    }

    //  After a declined insert the disk that was in the drive is there, so the
    //  door the window opened for the insert closes again.
    if (FAILED (report.result) && isDiskIi)
    {
        RestoreDoor (report.slot, report.drive);
    }

    // Last, so whatever the callback does, such as raising a dialog, runs
    // with the drive in its settled state: mounted, or as it was after the
    // failure. Published first, so the completion's handler finds the mount.
    (void) PublishDriveStatus (true);

    if (m_onMountCompleted)
    {
        m_onMountCompleted (report);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountDiskForCommand
//
//  The mount for an insert command, in the main card's drives or a second
//  card's. A command that arrives on this thread behind
//  live is one the window's divergence gate did not stop, so it changes
//  nothing and is reported as MountFloppy reports a failure. The check is not
//  in MountFloppy, which the command line's mounts and the remounts also
//  call, and a machine switch's remount runs after recording stops.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskManager::MountDiskForCommand (int slot, int drive, const std::string & path)
{
    HRESULT  hr     = S_OK;
    bool     isLive = !m_diskStore.IsFlushHeld() && !m_diskStore.IsReplaying();



    CBRFEx (isLive, HRESULT_FROM_WIN32 (ERROR_INVALID_STATE), DeclineBehindLiveInsert (slot, drive, path));

    FinishGuestWrite();

    hr = StartFloppyMount (slot, drive, path);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FinishGuestWrite
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::FinishGuestWrite()
{
    bool  isFinished = m_cpuManager.IsPaused() || m_machine.FinishDiskWrites();



    //  After a write that never ends, the disk is saved to a recovery copy.
    IGNORE_RETURN_VALUE (isFinished, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeclineBehindLiveInsert
//
//  The report of an insert declined behind live: the door closes again over
//  a disk in the drive, the status is published, and the completion has
//  MountFailure::BehindLive.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::DeclineBehindLiveInsert (int slot, int drive, const std::string & path)
{
    FloppyMountReport  report;



    report.slot              = slot;
    report.drive             = drive;
    report.path              = path;
    report.result            = HRESULT_FROM_WIN32 (ERROR_INVALID_STATE);
    report.diagnosis.failure = MountFailure::BehindLive;

    if (m_diskStore.IsMounted (slot, drive))
    {
        report.diagnosis.keptPath = m_diskStore.GetSourcePath (slot, drive);
    }

    RestoreDoor (slot, drive);

    (void) PublishDriveStatus (true);

    if (m_onMountCompleted)
    {
        m_onMountCompleted (report);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EjectDisk
//
//  Auto-flushes dirty bits via the store, which announces the eject through
//  its bay-change sink -- so detaching the controller, the debug event, the
//  door, its sound and the saved disk path all happen in OnBayChange, not
//  here. After a declined eject, or one waiting for an answer, the disk is in
//  the drive, and the door closes again.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::EjectDisk (int slot, int drive)
{
    bool  isLive = !m_diskStore.IsFlushHeld() && !m_diskStore.IsReplaying();



    //  A command that arrives on this thread behind live changes nothing. The
    //  eject's save runs on the store's I/O queue, and the door closes again
    //  from its completion when the disk is in the drive after it.
    if (isLive)
    {
        FinishGuestWrite();

        m_diskStore.Eject (slot, drive, [this, slot, drive] (bool isEjected)
        {
            if (!isEjected)
            {
                RestoreDoor (slot, drive);
            }
        });
    }
    else
    {
        EhmNotifyUser (DiskStoreMessages::FormatBehindLiveEjectMessage (drive).c_str());

        if (m_diskStore.IsMounted (slot, drive))
        {
            RestoreDoor (slot, drive);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InsertFloppy35
//
//  The insert ejects the disk in the drive.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskManager::InsertFloppy35 (int slot, int drive, const std::string & path)
{
    FinishGuestWrite();

    return MountFloppy (FloppyMedium::ThreePointFiveInch, slot, drive, path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EjectFloppy35
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskManager::EjectFloppy35 (int slot, int drive)
{
    FinishGuestWrite();

    return m_machine.GetStorage().EjectFloppy35 (slot, drive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RestoreDoor
//
//  Publishes DoorRestore for a drive whose disk is in its bay. A drive with no
//  disk rests with its door open, as a real Disk II does. A second card's
//  drives have no widget, so they have no door to close.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::RestoreDoor (int slot, int drive)
{
    if (slot == 6 && m_diskStore.IsMounted (slot, drive))
    {
        m_driveWidgets.PublishSyncEvent (drive, DriveWidgetController::SyncAction::DoorRestore, GetNowMs());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnBayChange
//
//  The store's bay-change sink. One reaction to a disk changing in a bay,
//  whoever moved it.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::OnBayChange (int slot, int drive, BayChange change)
{
    Disk2Controller *  controller = nullptr;
    DiskImage *        image      = nullptr;
    bool               inserted   = false;
    bool               suppressFx = false;
    bool               hasWidget  = slot == 6;



    controller = m_machine.GetStorage().FindDiskController (slot);

    //  A bay with no card behind it has nothing to update.
    if ((!hasWidget && controller == nullptr) || drive < 0 || drive >= DiskBayTable::kDriveCount)
    {
        return;
    }

    //  An eject's save has the disk out of the drive, or the eject declined
    //  and the disk is back: only the drive follows. The door, the sounds and
    //  the saved path go with the eject itself.
    if (change == BayChange::OutOfDrive || change == BayChange::BackInDrive)
    {
        m_machine.GetStorage().ConnectDiskToController (slot, drive);
        return;
    }

    image      = m_diskStore.GetImage (slot, drive);
    inserted   = (change == BayChange::Inserted || change == BayChange::Swapped);

    //  Insert and swap sounds are held during the cold-boot mount window and a
    //  programmatic remount (reset / power-cycle rebuild); an eject sound
    //  is never suppressed. This is the pre-central rule of MountFloppy and
    //  EjectDisk, in one place.
    suppressFx = m_coldBootMountWindow || m_programmaticRemount;

    //  Re-point the controller at what the store now holds -- the new image on
    //  an insert or a swap, null on an eject, which restores the internal disk.
    //  This sink replaces MachineHost's, so it makes the same call. A
    //  restored state has the same image in the bay.
    if (change != BayChange::Restored)
    {
        m_machine.GetStorage().ConnectDiskToController (slot, drive);
    }

    //  Re-assert the effective write protection on a disk that just arrived:
    //  the user's per-drive preference plus the backing file's read-only state.
    if (inserted && image != nullptr)
    {
        ApplyExternalWriteProtect (slot, drive);
    }

    //  The debug event fires whichever way the disk went, and is not held at
    //  cold boot: the debug log is not something a launch should hide. A
    //  restored state doesn't move a disk.
    if (controller != nullptr && change != BayChange::Restored)
    {
        if (inserted)
        {
            controller->GetSignals().OnDiskInserted (drive);
        }
        else
        {
            controller->GetSignals().OnDiskEjected (drive);
        }
    }

    //  The disk left, by a user eject, an eject an answer finished, a move to
    //  another drive or a file that vanished: the next launch comes up with
    //  this drive empty. The outgoing machine's disks that a machine switch
    //  ejects are saved for that machine's next time.
    if (change == BayChange::Ejected && !m_isSwitchEject && !m_currentMachineName.empty())
    {
        HRESULT  hrReg = DiskSettings::WriteSavedDiskPath (m_userConfigStore, m_fileSystem,
                                                           slot, drive, m_currentMachineName, L"");
        IGNORE_RETURN_VALUE (hrReg, S_OK);
    }

    PlayBayChangeEffects (slot, drive, change, suppressFx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskManager::OnBayMoved
//
//  The store's bay-moved sink. The disk is in the drive with another file, and
//  the next launch opens that file.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::OnBayMoved (int slot, int drive, const std::string & path)
{
    HRESULT  hr = S_OK;



    if (!m_isSwitchEject && !m_currentMachineName.empty())
    {
        hr = DiskSettings::WriteSavedDiskPath (m_userConfigStore, m_fileSystem, slot, drive, m_currentMachineName, fs::path (path).wstring());
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskManager::PlayBayChangeEffects
//
//  The door and the sound of a bay change. The visual door for a plain insert
//  or eject rides the source-path poll in UpdateDriveWidgets, which sees the
//  file in the bay change; a swap keeps the same file, so its open-then-close
//  door is published here as the event the poll cannot infer.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::PlayBayChangeEffects (int slot, int drive, BayChange change, bool suppressFx)
{
    Disk2AudioSource *  audio = FindDriveAudio (slot, drive);
    int64_t             nowMs = 0;



    if (audio == nullptr)
    {
        return;
    }

    //  A second card's drives have no widget and no door to animate, and their
    //  sounds are off while MountSecondCardDisks swaps the disks.
    if (slot != 6)
    {
        if (!suppressFx)
        {
            switch (change)
            {
                case BayChange::Ejected:   audio->OnDiskEjected();   break;
                case BayChange::Inserted:  audio->OnDiskInserted();  break;
                case BayChange::Swapped:   audio->OnDiskSwapped();   break;
                case BayChange::Restored:                            break;
            }
        }

        return;
    }

    nowMs = GetNowMs();

    switch (change)
    {
        case BayChange::Ejected:
            m_wasapiAudio.RecordDriveDoorSyncEvent (drive, nowMs);
            m_driveWidgets.PublishSyncEvent (drive,
                                             DriveWidgetController::SyncAction::DoorOpen, nowMs);
            audio->OnDiskEjected();
            break;

        case BayChange::Inserted:
            if (!suppressFx)
            {
                m_wasapiAudio.RecordDriveDoorSyncEvent (drive, nowMs);
                m_driveWidgets.PublishSyncEvent (drive,
                                                 DriveWidgetController::SyncAction::DoorClose, nowMs);
                audio->OnDiskInserted();
            }

            break;

        case BayChange::Restored:
            break;

        case BayChange::Swapped:
            if (!suppressFx)
            {
                m_wasapiAudio.RecordDriveDoorSyncEvent (drive, nowMs);
                m_driveWidgets.PublishSyncEvent (drive,
                                                 DriveWidgetController::SyncAction::DoorReinsert, nowMs);
                audio->OnDiskSwapped();
            }

            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskManager::FindDriveAudio
//
//  The first sources are the main card's drives', then one for each other
//  card in the order of MachineRefs::diskControllers.
//
////////////////////////////////////////////////////////////////////////////////

Disk2AudioSource * DiskManager::FindDriveAudio (int slot, int drive)
{
    MachineRefs      & refs   = m_machine.GetRefs();
    Disk2Controller  * wanted = m_machine.GetStorage().FindDiskController (slot);
    size_t             index  = (size_t) drive;



    if (slot != 6)
    {
        index = Disk2Controller::kDriveCount;

        for (Disk2Controller * controller : refs.diskControllers)
        {
            if (controller == wanted)
            {
                break;
            }

            index += (controller != refs.diskController) ? 1 : 0;
        }
    }

    return (index < m_diskAudioSources.size()) ? m_diskAudioSources[index].get() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RemountDisks
//
//  Mounts every Disk II card's disks again from their files, so a file regenerated
//  outside the emulator (a developer iterating on a demo image) is what
//  the next boot reads. Used by the Reset and Power Cycle menu commands.
//  Each remount is a mount of the file in the bay: the disk is saved first
//  and the file is read after, and when the file is as the bay last wrote
//  it, the disk stays and nothing is read. A disk whose save fails is in
//  the drive afterward, with its writes. A disk with a question on screen
//  is skipped, since the answer selects its version.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::RemountDisks()
{
    HRESULT             hrMount = S_OK;
    CopyReportDeferral  reports (m_diskStore.GetFlusher());



    // A remount flushes the disk and reads its file back. While reverse
    // execution holds the disks, a reset and a power cycle write nothing and
    // keep the disks as the machine has them.
    if (m_diskStore.IsFlushHeld())
    {
        return;
    }

    m_programmaticRemount = true;

    for (int slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (int drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            std::string                path    = m_diskStore.GetSourcePath  (slot, drive);
            const MountedImageState  * state   = m_diskStore.GetSharedState (slot, drive);
            bool                       isAsked = state != nullptr && state->GetQuestion().IsOpen();



            if (!path.empty() && !isAsked && m_machine.GetStorage().FindDiskController (slot) != nullptr)
            {
                hrMount = MountFloppy (FloppyMedium::FiveQuarterInch, slot, drive, path);
                IGNORE_RETURN_VALUE (hrMount, S_OK);
            }
        }
    }

    m_programmaticRemount = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskManager::MountSecondCardDisks
//
//  At launch and after a machine switch. The main card's disks go along on a
//  switch; a second card's are the ones the machine had last, so the outgoing
//  machine's are ejected first. A missing file's saved path is cleared.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::MountSecondCardDisks()
{
    HRESULT       hr       = S_OK;
    bool          useSaved = !m_machine.GetConfig().isTemporary && !m_currentMachineName.empty();
    std::wstring  saved;



    m_programmaticRemount = true;

    for (int slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        bool  hasCard = slot != 6 && m_machine.GetStorage().FindDiskController (slot) != nullptr;



        for (int drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            if (slot != 6 && m_diskStore.IsMounted (slot, drive))
            {
                m_isSwitchEject = true;
                m_diskStore.Eject (slot, drive);
                m_isSwitchEject = false;
            }

            if (!hasCard || !useSaved || !m_diskStore.IsDriveAttached (slot, drive))
            {
                continue;
            }

            hr = DiskSettings::ReadSavedDiskPath (m_userConfigStore, m_fileSystem, slot, drive, m_currentMachineName, saved);

            if (hr != S_OK || saved.empty())
            {
                continue;
            }

            if (m_fileSystem.Exists (saved))
            {
                hr = MountFloppy (FloppyMedium::FiveQuarterInch, slot, drive, fs::path (saved).string());
                IGNORE_RETURN_VALUE (hr, S_OK);
            }
            else
            {
                hr = DiskSettings::WriteSavedDiskPath (m_userConfigStore, m_fileSystem, slot, drive, m_currentMachineName, std::wstring());
                IGNORE_RETURN_VALUE (hr, S_OK);
            }
        }
    }

    m_programmaticRemount = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Mount  (IDriveCommandSink-style)
//
//  UI-thread entry point. Routes through the existing IDM_DISK_INSERT*
//  command queue so the actual mount runs on the CPU thread, mirroring
//  the menu-driven path. Slot 6 is the main Disk II card.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskManager::Mount (int slot, int drive, const std::wstring & path)
{
    HRESULT  hr      = S_OK;
    WORD     command = 0;



    if (slot != 6)
    {
        MountCardFloppy (slot, drive, path);
        BAIL_OUT_IF (true, S_OK);
    }

    command = DiskDriveCommands::GetCommand (DiskDriveCommands::Kind::Insert, drive);
    CBRAEx (command != 0, E_INVALIDARG);

    m_cpuManager.PostCommand (command, fs::path (path).string());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountCardFloppy
//
//  A 3.5-inch drive, by its card's slot, or a second Disk II card's drive.
//  Slot 6 is a storage card there with 3.5-inch drives, since `Mount` for
//  slot 6 is the main Disk II card, whichever slot that card is in.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::MountCardFloppy (int slot, int drive, const std::wstring & path)
{
    m_cpuManager.PostCommand (IDM_FLOPPY35_INSERT, std::format ("{} {} {}", slot, drive, TextEncoding::WideToUtf8 (path)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  EjectCardFloppy
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::EjectCardFloppy (int slot, int drive)
{
    m_cpuManager.PostCommand (IDM_FLOPPY35_EJECT, std::format ("{} {}", slot, drive));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Eject
//
//  Ejects a drive: posts the command to the CPU thread and starts the door
//  animation.
//
//  The command is POSTED rather than performed, because ejecting detaches a
//  disk the drive engine may be actively reading -- it has to land between
//  instructions.
//
//  The door animation is started HERE rather than being left to the
//  path-change watcher, and that is the point of this function. The watcher in
//  UpdateDriveWidgets only calls BeginEject when the mounted path actually
//  transitions to empty, so clicking eject on an already-empty drive would be
//  a visual no-op -- the user would press the button and see nothing happen.
//
//  Only slot 6's drives have an eject affordance. For anything else the
//  command is 0, which is the nothing-to-do signal for both halves.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::Eject (int slot, int drive)
{
    WORD  command = 0;



    // Only slot 6's drives have an eject affordance; command stays 0 for
    // anything else, which is the "nothing to do" signal below.
    if (slot == 6)
    {
        command = DiskDriveCommands::GetCommand (DiskDriveCommands::Kind::Eject, drive);
    }
    else
    {
        EjectCardFloppy (slot, drive);
    }

    if (command != 0)
    {
        m_cpuManager.PostCommand (command);

        // Open the door as immediate visual feedback, but leave the mount
        // bookkeeping alone: the path-change watcher in UpdateDriveWidgets
        // runs the real BeginEject once the store actually empties. The
        // old immediate BeginEject cleared mountedImagePath here, so the
        // watcher's very next tick read the still-mounted store as a fresh
        // INSERT (door flaps closed), then as an eject once the CPU thread
        // caught up (door reopens) -- one click, two open animations. The
        // flap predates the modal keep-alive; it just never PRESENTED
        // before, because the old pre-picker pump stalled.
        m_driveWidgetState[drive].StartDoorTransition (DriveWidgetState::Door::Opening, GetNowMs());
        m_driveWidgetState[drive].isEjectPosted = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateDriveWidgets
//
//  Per-UI-frame sync into the (UI-thread-only) DriveWidgetState from the
//  newest published drive status, which GetShownDriveStatus then returns for
//  the rest of the frame: the door from the bay, the lamp and head from the
//  drive's activity, and the padlock and the WOZ info icon from the bay. It
//  reads no store, image or controller; only the CPU thread may access those
//  while it runs.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::UpdateDriveWidgets()
{
    int64_t                                               nowMs        = GetNowMs();
    std::vector<DriveWidgetController::DriveSyncEvent>    syncEvents   = m_driveWidgets.ConsumeSyncEvents();
    WozMachineFacts                                       machineFacts = WozCompatibility::GetMachineFacts (m_machine.GetConfig());
    bool                                                  isBaysMoved  = false;
    int                                                   drive        = 0;



    m_shownStatus = m_statusPublisher.Take();
    isBaysMoved   = m_shownStatus->GetBayGeneration() != m_shownBayGeneration;

    for (drive = 0; drive < static_cast<int> (m_driveWidgetState.size()); drive++)
    {
        DriveWidgetState  & st  = m_driveWidgetState[drive];
        const BayStatus   & bay = m_shownStatus->GetBay (6, drive);

        ApplySyncEvents   (st, drive, syncEvents, nowMs);
        SyncDoorFromBay   (st, drive, bay, nowMs);
        SyncDriveActivity (st, drive, m_shownStatus->GetActivity (6, drive), m_shownStatus->HasController(), nowMs);

        // The padlock cue + hover tooltip, and what the image declares about
        // the machine for the info icon, copied when a bay changed. Empty
        // drive -> no protection, nothing declared.
        if (isBaysMoved)
        {
            st.writeProtect    = bay.writeProtect;
            st.wozRequirements = bay.wozRequirements;
        }

        st.wozConflict     = WozCompatibility::HasConflict (st.wozRequirements, machineFacts);
        st.wozMachine      = machineFacts;

        // Copied only when it changes, which is only on a machine switch.
        if (st.wozMachineName != m_machine.GetConfig().name)
        {
            st.wozMachineName = m_machine.GetConfig().name;
        }
    }

    m_shownBayGeneration = m_shownStatus->GetBayGeneration();

    m_driveWidgets.SyncFromStates (m_driveWidgetState);

    for (drive = 0; drive < static_cast<int> (m_driveChrome.size()); drive++)
    {
        m_driveChrome[drive].SyncFromState (m_driveWidgetState[drive]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsReplacePromptNeeded
//
//  Whether inserting into a drive replaces a disk, from the window frame's
//  drive status: a disk is in the bay, and no eject the window posted is
//  waiting for the CPU thread.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskManager::IsReplacePromptNeeded (int drive) const
{
    bool  isValid   = drive >= 0 && drive < static_cast<int> (m_driveWidgetState.size());
    bool  isMounted = m_shownStatus->GetBay (6, drive).isMounted;



    return isValid && isMounted && !m_driveWidgetState[drive].isEjectPosted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplySyncEvents
//
//  The door transitions that come from an event rather than from the bay's
//  path. After a swap the bay has the same file, so the path diff finds no
//  change, and OnBayChange publishes a DoorReinsert instead: open, then
//  close. After a declined insert or eject the bay has the same file too, and
//  DoorRestore closes the door the window opened. It also clears the window's
//  posted eject, so a later insert into the drive raises the replace prompt.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::ApplySyncEvents (
    DriveWidgetState                                            & st,
    int                                                           drive,
    const std::vector<DriveWidgetController::DriveSyncEvent>    & events,
    int64_t                                                       nowMs)
{
    for (const auto & evt : events)
    {
        if (evt.driveId == drive)
        {
            st.lastSyncEventId = evt.eventId;

            if (evt.action == DriveWidgetController::SyncAction::DoorReinsert)
            {
                st.BeginReinsert (nowMs);
            }
            else if (evt.action == DriveWidgetController::SyncAction::DoorRestore)
            {
                st.isEjectPosted = false;

                if (st.IsMounted())
                {
                    st.StartDoorTransition (DriveWidgetState::Door::Closing, nowMs);
                }
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncDoorFromBay
//
//  The door follows the bay's path: an insert when a path appears or
//  changes, an eject when it goes.
//
//  THE NARROW PATH IS DIFFED FIRST, so the wide conversion runs only on the
//  frame a disk actually goes in or out, not on every one of the ~60 frames a
//  second the widgets are synced. The wide path is decoded through fs::path,
//  the inverse of the narrowing the mount used: a manual wstring (begin, end)
//  widen would sign-extend a high byte like 0xF8 into U+FFF8 and render as a
//  tofu box in the drive label.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::SyncDoorFromBay (DriveWidgetState & st, int drive, const BayStatus & bay, int64_t nowMs)
{
    std::wstring  wPath;



    if (bay.path != m_lastDriveSourcePath[drive])
    {
        m_lastDriveSourcePath[drive] = bay.path;
        st.isEjectPosted             = false;

        wPath = fs::path (bay.path).wstring();

        if (wPath.empty())
        {
            st.BeginEject (nowMs);
        }
        else
        {
            st.BeginInsert (wPath, nowMs);
        }
    }

    st.TickDoorAnimation (nowMs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncDriveActivity
//
//  The lamp and the head: the motor as the drive reports it, and the drive
//  active when its nibble counters moved since the previous frame (FR-025
//  active LED).
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::SyncDriveActivity (
    DriveWidgetState     & st,
    int                    drive,
    const DriveActivity  & activity,
    bool                   hasController,
    int64_t                nowMs)
{
    bool  isActive = hasController &&
                     (activity.readNibbles  != m_lastReadNibbles[drive] ||
                      activity.writeNibbles != m_lastWriteNibbles[drive]);



    m_lastReadNibbles[drive]  = activity.readNibbles;
    m_lastWriteNibbles[drive] = activity.writeNibbles;

    st.motorOn.store          (activity.isMotorOn,        std::memory_order_relaxed);
    st.diskActive.store       (isActive,                  std::memory_order_relaxed);
    st.headQuarterTrack.store (activity.headQuarterTrack, std::memory_order_relaxed);

    if (activity.isMotorOn || isActive)
    {
        st.lastActiveMs = nowMs;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskManager::InstallSharedImageSupport
//
//  Builds the platform pieces a shared image needs and hands them over.
//
//  THE HAND-OVER IS THE WHOLE JOB. Registering a watch at mount and dropping it
//  at eject is orchestration, and orchestration lives in the store where a fake
//  watcher can assert it; choosing which implementation to build is what an
//  executable is for.
//
//  `disabled` INSTALLS ONE THAT REFUSES EVERY WATCH rather than installing
//  none. That is the measurement seam, and the distinction matters: the store
//  still asks, still records that it is not watching, and still refuses to
//  write over a change it never saw -- which is precisely the guarantee being
//  measured.
//
////////////////////////////////////////////////////////////////////////////////

//
//  A watcher that cannot watch anything, standing in for a location that
//  cannot be watched. Behind the seam so the degraded path is reachable
//  without a network share.
//
class RefusingImageWatcher : public IImageWatcher
{
public:
    bool  Watch (const std::string &, Callback) override { return false; }
    void  Unwatch (const std::string &) override {}
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskManager::InstallSharedImageSupport
//
//  Sets the watcher, the file probe and the I/O queue on the store.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::InstallSharedImageSupport (bool watchDisabled)
{
    if (watchDisabled)
    {
        m_imageWatcher = std::make_unique<RefusingImageWatcher> ();
    }
    else
    {
        m_imageWatcher = std::make_unique<Win32ImageWatcher> ();
    }

    //  The same platform seam the command line writes disk images through, so
    //  "is somebody else holding this file" is answered one way in one place.
    m_imageFileIo = std::make_unique<Win32DiskFileIo> ();

    //  The store's file work runs on a separate thread, and its results are
    //  applied on the thread with the store's token, which drains them from the
    //  CPU thread's service pass.
    m_ioQueue = std::make_unique<ThreadedDiskIoQueue> ();

    m_diskStore.SetImageWatcher (m_imageWatcher.get());
    m_diskStore.SetFileIo       (m_imageFileIo.get());
    m_diskStore.SetIoQueue      (m_ioQueue.get());

    //  Every path that moves a disk ends at OnBayChange, so the door, its
    //  sounds and the debug event are lit from one place. Set here, before the
    //  command-line disks mount, so a cold-boot mount reaches the same handler
    //  (which suppresses its launch-time sound).
    m_diskStore.SetBayChangeSink ([this] (int slot, int drive, BayChange change)
    {
        OnBayChange (slot, drive, change);
    });

    //  "Discard changes" in the infobar about a declined insert inserts the
    //  disk as a command does.
    m_diskStore.SetInsertSink ([this] (int slot, int drive, const std::string & path)
    {
        HRESULT  hr = StartFloppyMount (slot, drive, path);

        IGNORE_RETURN_VALUE (hr, S_OK);
    });

    m_diskStore.SetBayMovedSink ([this] (int slot, int drive, const std::string & path)
    {
        OnBayMoved (slot, drive, path);
    });

    //  The disk log's row for a change in a disk's file.
    m_diskStore.SetFileChangeSink ([this] (int slot, int drive, const std::string & path, uint64_t modified, ChangeAction action)
    {
        m_machine.GetHostInput().RecordDiskFileChange ({ DiskLoad::Drive::Floppy525, slot, drive, action, modified, path });
    });
}
