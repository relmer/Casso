#include "Pch.h"

#include "DiskManager.h"

#include "Core/MemoryBus.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple3/Apple3DiskController.h"
#include "Shell/DiskDriveCommands.h"
#include "Shell/MachineHost.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/DiskBayTable.h"
#include "Devices/Disk/Store/DiskSourceFormat.h"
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
    MachineHost                                                & machine,
    DiskImageStore                                             & diskStore,
    std::vector<std::unique_ptr<Disk2AudioSource>>             & diskAudioSources,
    WasapiAudio                                                & wasapiAudio,
    DriveWidgetController                                      & driveWidgets,
    std::array<DriveWidgetState, DiskBayTable::kDriveCount>  & driveWidgetState,
    std::array<DriveWidget, DiskBayTable::kDriveCount>       & driveChrome,
    CpuManager                                                 & cpuManager,
    const std::wstring                                         & currentMachineName,
    UserConfigStore                                            & userConfigStore,
    IFileSystem                                                & fileSystem,
    std::array<bool, DiskBayTable::kDriveCount>              & userWriteProtect)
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
      m_userWriteProtect   (userWriteProtect)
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
//  ProbeFileWritability
//
//  Determines whether the backing host file can be written back to.
//  Prefers the read-only attribute (surfaced via the owner_write perms
//  bit on Windows) so a plain read-only file reports its true cause;
//  otherwise probes with a non-truncating read+write open to catch ACL
//  denials / exclusive locks. A missing / empty path is writable --
//  there is nothing to protect.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::ProbeFileWritability (
    const std::string & path,
    bool              & outReadOnly,
    bool              & outNoPermission)
{
    std::error_code  ec;
    fs::file_status  st;
    fs::path         p (path);



    outReadOnly     = false;
    outNoPermission = false;

    // A missing / empty path is writable -- there is nothing to protect.
    if (!path.empty() && fs::exists (p, ec))
    {
        st = fs::status (p, ec);

        // The read-only ATTRIBUTE is preferred over the open probe so a plain
        // read-only file reports its true cause; only when the attribute says
        // writable do we probe for an ACL denial or exclusive lock.
        if (!ec && (st.permissions() & fs::perms::owner_write) == fs::perms::none)
        {
            outReadOnly = true;
        }
        else
        {
            std::fstream  probe (p, std::ios::in | std::ios::out | std::ios::binary);

            outNoPermission = !probe.good();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyExternalWriteProtect
//
//  Re-asserts the user's per-drive write-protect preference and the
//  backing file's writability onto a freshly mounted image. The image's
//  own embedded flag (WOZ INFO chunk) is set by its loader and left
//  alone here. The protection is in the disk's state, so a change of the
//  file's is a change of the machine that reverse execution takes a keyframe
//  after.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::ApplyExternalWriteProtect (
    int                 slot,
    int                 drive,
    DiskImage         * image,
    const std::string & path)
{
    HRESULT           hrRead       = S_OK;
    bool              readOnly     = false;
    bool              noPermission = false;
    bool              userWp       = false;
    WriteProtectInfo  before;



    if (image == nullptr)
    {
        return;
    }

    before = image->GetWriteProtectInfo();

    if (slot == 6 && drive >= 0 && drive < static_cast<int> (m_userWriteProtect.size()))
    {
        userWp = m_userWriteProtect[drive];
    }

    //  Probe opens the file, which a read-only attribute makes needless.
    hrRead = m_fileSystem.GetReadOnlyAttribute (fs::path (path).wstring(), readOnly);

    if (FAILED (hrRead) || !readOnly)
    {
        ProbeFileWritability (path, readOnly, noPermission);
    }

    image->SetUserWriteProtected (userWp);
    image->SetFileWriteProtect   (readOnly, noPermission);

    if (readOnly != before.readOnlyFile || noPermission != before.noPermission)
    {
        m_diskStore.NotifyMediaChanged();
    }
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
//  Either way the function ends by re-probing the backing file and
//  re-applying the external state: the padlock, tooltip, and menu label
//  reflect what actually happened, never what was merely attempted.
//  Failures report through the shared EHM notifier; only a change that was
//  carried out in full is reported through the write-protect callback.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskManager::ToggleImageWriteProtect (int slot, int drive)
{
    HRESULT             hr        = S_OK;
    DiskImage         * image     = nullptr;
    bool                readOnly  = false;
    bool                completed = false;
    WriteProtectInfo    info;
    WriteProtectChange  plan;
    std::string         path;
    std::wstring        wide;



    CBRAEx (drive >= 0 && drive < DiskBayTable::kDriveCount, E_INVALIDARG);

    image = m_diskStore.GetImage (slot, drive);
    path  = m_diskStore.GetSourcePath (slot, drive);

    CBREx (image != nullptr, HRESULT_FROM_WIN32 (ERROR_NOT_READY));

    wide = fs::path (path).wstring();

    hr = m_fileSystem.GetReadOnlyAttribute (wide, readOnly);
    CHRN (hr, L"The disk file's attributes could not be read.");

    info = image->GetWriteProtectInfo();
    plan = WriteProtectChange::MakePlan (info.flagKind,
                                         info.imageFlag,
                                         readOnly,
                                         fs::path (path).filename().wstring());

    if (plan.changesAttribute && plan.protecting)
    {
        hr = m_diskStore.GetFlusher().Flush (slot, drive);
        CHR (hr);
    }

    if (plan.changesAttribute)
    {
        hr = m_fileSystem.SetReadOnlyAttribute (wide, plan.protecting);
        CHRN (hr, L"The disk file's read-only attribute could not be changed.");
    }

    if (plan.changesImageFlag)
    {
        hr = m_diskStore.GetFlusher().SetImageWriteProtect (slot, drive, plan.protecting);
        CHR (hr);
    }

    completed = true;

Error:
    // Truth, not intent: whatever happened above, the indicators re-read
    // the file and the effective state.
    if (image != nullptr)
    {
        ApplyExternalWriteProtect (slot, drive, image, path);
    }

    if (completed && m_onWriteProtectChanged)
    {
        m_onWriteProtectChanged (WriteProtectChange::DescribeResult (plan));
    }

    return hr;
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
    DrivePaths  resolved   = paths;
    int         driveCount = std::min (GetDriveCount(), DiskBayTable::kDriveCount);
    int         drive      = 0;
    bool        useSaved   = !m_machine.GetConfig().isTemporary && !m_currentMachineName.empty();



    // Ahead of the main card's, so a disk both cards had last goes in the main
    // card's drive.
    MountSecondCardDisks();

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
        if (fs::exists (fs::path (saved)))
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
//  A 5.25-inch mount goes through the DiskImageStore, which routes the mount through the DiskImageStore so dirty writes
//  auto-flush back to the host filesystem on Eject, SwitchMachine,
//  PowerCycle, and Shutdown. The controller's nibble engine is then
//  re-pointed at the store-owned DiskImage via SetExternalDisk so the
//  controller drives the same image bytes the store will eventually
//  serialize.
//
//  Whatever the outcome, it leaves through the completion callback: this
//  runs on the CPU thread for every user-initiated mount, so the HRESULT
//  returned here reaches nobody who can act on it. A mount that failed used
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
    HRESULT            hr        = S_OK;
    bool               isDiskIi  = medium == FloppyMedium::FiveQuarterInch;
    bool               hasDrive  = !isDiskIi || m_machine.GetStorage().FindDiskController (slot) != nullptr;
    bool               attempted = false;
    int                oldSlot   = -1;
    int                oldDrive  = -1;
    bool               isMove    = isDiskIi && TryFindMounted (path, slot, drive, oldSlot, oldDrive);
    FloppyMountReport  report;



    CBR (hasDrive);

    // Past here a mount was genuinely attempted, so its outcome is reported
    // whichever way it goes.
    attempted = true;

    // For a 5.25-inch disk, the store reports the insert to its bay-change
    // sink, so re-pointing the controller, re-applying write protection, the
    // debug event, and the door and its sound all happen in OnBayChange,
    // from inside this call. Cold-boot suppression of the sound is there too.
    hr = m_machine.GetStorage().InsertFloppy (medium, slot, drive, path, report.diagnosis, report.error);
    CHR (hr);

    // Persist this drive's mount path so the next launch / next time
    // this machine is selected auto-mounts the same disk. Don't
    // pollute hr with the registry result -- a missing key is
    // non-fatal.
    if (isDiskIi && !m_currentMachineName.empty())
    {
        std::wstring  wPath = fs::path (path).wstring();
        HRESULT       hrReg = DiskSettings::WriteSavedDiskPath (m_userConfigStore, m_fileSystem,
                                                                slot, drive, m_currentMachineName, wPath);
        IGNORE_RETURN_VALUE (hrReg, S_OK);

        // The store moves a disk that is in another drive, so that drive is
        // empty at the next launch too.
        if (isMove && !m_diskStore.IsMounted (oldSlot, oldDrive))
        {
            hrReg = DiskSettings::WriteSavedDiskPath (m_userConfigStore, m_fileSystem, oldSlot, oldDrive, m_currentMachineName, std::wstring());
            IGNORE_RETURN_VALUE (hrReg, S_OK);
        }
    }

Error:
    // Last, and on the way out of both paths, so anything the callback does
    // (raising a dialog, say) sees the drive in its settled state -- fully
    // mounted, or left as the failure left it.
    if (attempted && m_onMountCompleted)
    {
        report.medium = medium;
        report.slot   = slot;
        report.drive  = drive;
        report.path   = path;
        report.result = hr;
        m_onMountCompleted (report);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskManager::TryFindMounted
//
//  The bay other than (slot, drive) with the image at `path` in it.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskManager::TryFindMounted (const std::string & path, int slot, int drive, int & outSlot, int & outDrive) const
{
    bool  found = false;



    for (int s = 0; s < DiskBayTable::kSlotCount; s++)
    {
        for (int d = 0; d < DiskBayTable::kDriveCount; d++)
        {
            bool  isOther = s != slot || d != drive;



            if (isOther && m_diskStore.IsMounted (s, d) && MountedImageState::IsSamePath (m_diskStore.GetSourcePath (s, d), path))
            {
                outSlot  = s;
                outDrive = d;
                found    = true;
            }
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EjectDisk
//
//  Auto-flushes dirty bits via the store, which announces the eject through
//  its bay-change sink -- so detaching the controller, the debug event, the
//  door and its sound all happen in OnBayChange, not here.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::EjectDisk (int slot, int drive)
{
    m_diskStore.Eject (slot, drive);

    // Clear the per-machine remembered path so the next launch comes
    // up empty in this slot.
    if (!m_currentMachineName.empty())
    {
        HRESULT  hrReg = DiskSettings::WriteSavedDiskPath (m_userConfigStore, m_fileSystem,
                                                           slot, drive, m_currentMachineName, L"");
        IGNORE_RETURN_VALUE (hrReg, S_OK);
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
    Disk2Controller *   controller = nullptr;
    Disk2AudioSource *  audio      = FindDriveAudio (slot, drive);
    DiskImage *         image      = nullptr;
    bool                inserted   = false;
    bool                suppressFx = false;
    bool                hasWidget  = slot == 6;
    int64_t             nowMs      = 0;



    controller = m_machine.GetStorage().FindDiskController (slot);

    //  A bay with no card behind it has nothing to update.
    if ((!hasWidget && controller == nullptr) || drive < 0 || drive >= DiskBayTable::kDriveCount)
    {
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
        ApplyExternalWriteProtect (slot, drive, image, m_diskStore.GetSourcePath (slot, drive));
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

    //  Door and sound. The visual door for a plain insert or eject rides the
    //  source-path poll in UpdateDriveWidgets, which sees the file in the bay
    //  change; a swap keeps the same file, so its open-then-close door is
    //  published here as the event the poll cannot infer.
    if (audio == nullptr)
    {
        return;
    }

    //  A second card's drives have no widget and no door to animate, and their
    //  sounds are off while MountSecondCardDisks swaps the disks.
    if (!hasWidget)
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
//  Re-reads every currently mounted disk image of the Disk II cards from the
//  host filesystem so that an external regeneration of the .dsk file (e.g.
//  a developer iterating on a demo image) is picked up by the next
//  boot. Used by the Reset and Power Cycle menu commands. A power cycle
//  reconnects the drives to their mounts without this call, so a disk
//  with no file behind it is skipped and remains in its drive. So does a disk
//  with a question on screen, since the answer selects its version. Each path is
//  copied first because the re-mount path goes through Eject + Mount
//  internally, which transiently blanks the source-path slot.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::RemountDisks()
{
    HRESULT  hrMount = S_OK;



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
            bool                       isAsked = state != nullptr && state->IsAskOutstanding();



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
                m_diskStore.Eject (slot, drive);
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

            if (fs::exists (fs::path (saved)))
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
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateDriveWidgets
//
//  Per-UI-frame sync from the (CPU-thread-owned) Disk II controller
//  state into the (UI-thread-only) DriveWidgetState. Reads the
//  engine's lifetime nibble counters and treats any forward movement
//  since the previous frame as "disk active" (FR-025 active LED).
//  Motor-on tracks the controller's IsMotorOn() directly.
//
////////////////////////////////////////////////////////////////////////////////

void DiskManager::UpdateDriveWidgets()
{
    Disk2Controller                                     * controller   = FindSlot6Controller();
    const Apple3DiskController                          * apple3Disk   = m_machine.GetRefs().apple3Disk;
    int64_t                                               nowMs        = GetNowMs();
    std::vector<DriveWidgetController::DriveSyncEvent>    syncEvents   = m_driveWidgets.ConsumeSyncEvents();
    WozMachineFacts                                       machineFacts = WozCompatibility::GetMachineFacts (m_machine.GetConfig());
    int                                                   drive        = 0;



    for (drive = 0; drive < static_cast<int> (m_driveWidgetState.size()); drive++)
    {
        DriveWidgetState   & st               = m_driveWidgetState[drive];
        const std::string  & src              = m_diskStore.GetSourcePath (6, drive);
        std::wstring         wPath;
        bool                 motorOn          = false;
        int                  headQuarterTrack = -1;   // -1 == no controller, position unknown
        bool                 active           = false;
        uint64_t             reads            = 0;
        uint64_t             writes           = 0;

        for (const auto & evt : syncEvents)
        {
            if (evt.driveId == drive)
            {
                st.lastSyncEventId = evt.eventId;

                // A swap keeps the same file in the bay, so the path diff
                // below never sees it. OnBayChange publishes this instead, and
                // it is the one door transition that comes from an event
                // rather than from the store's path. Open, then close.
                if (evt.action == DriveWidgetController::SyncAction::DoorReinsert)
                {
                    st.BeginReinsert (nowMs);
                }
            }
        }

        // mountedImagePath -- single writer (UI thread), source of
        // truth is the DiskImageStore. Reflect door FSM transitions
        // when mount state changes.
        //
        // THE NARROW PATH IS DIFFED FIRST, so the wide conversion below runs
        // only on the frame a disk actually goes in or out, not on every one
        // of the ~60 frames a second this loop runs to sample drive activity.
        // A mount or eject is rare; the string it changes is not worth
        // rebuilding continuously.
        if (src != m_lastDriveSourcePath[drive])
        {
            m_lastDriveSourcePath[drive] = src;

            // Decode the store's native-narrow source path back to wide via
            // fs::path (the inverse of the fs::path(...).string() narrowing the
            // mount path used). A manual wstring(begin,end) widen would
            // sign-extend a high byte like 0xF8 ('o' with stroke) into U+FFF8
            // and render as a tofu box in the drive label.
            wPath = fs::path (src).wstring();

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

        // motorOn + diskActive sampling. The controller's engine is
        // owned by the device, which the CPU thread mutates; we read
        // the bool + monotonic counters with relaxed atomics
        // semantics (existing audio-system pattern).

        if (apple3Disk != nullptr)
        {
            Apple3DiskController::DriveActivity  activity = apple3Disk->GetDriveActivity (drive);

            motorOn          = activity.isMotorOn;
            reads            = activity.readNibbles;
            writes           = activity.writeNibbles;
            headQuarterTrack = activity.quarterTrack;
            active           = reads != m_lastReadNibbles[drive] || writes != m_lastWriteNibbles[drive];
        }
        else if (controller != nullptr && drive < Disk2Controller::kDriveCount)
        {
            auto &  engine = controller->GetDrive (drive).GetEngine();
            motorOn = engine.IsMotorOn();
            reads   = engine.GetReadNibbles();
            writes  = engine.GetWriteNibbles();
            headQuarterTrack = engine.GetCurrentTrack();

            if (reads != m_lastReadNibbles[drive] ||
                writes != m_lastWriteNibbles[drive])
            {
                active = true;
            }
        }

        m_lastReadNibbles[drive]  = reads;
        m_lastWriteNibbles[drive] = writes;

        st.motorOn.store    (motorOn,   std::memory_order_relaxed);
        st.diskActive.store (active,    std::memory_order_relaxed);
        st.headQuarterTrack.store  (headQuarterTrack, std::memory_order_relaxed);

        if (motorOn || active)
        {
            st.lastActiveMs = nowMs;
        }

        // Sample the mounted image's write-protect breakdown for the
        // padlock cue + hover tooltip, and what it declares about the machine
        // for the info icon. Empty drive -> no protection, nothing declared.
        {
            DiskImage *  image = m_diskStore.GetImage (6, drive);

            st.writeProtect    = (image != nullptr) ? image->GetWriteProtectInfo()
                                                    : WriteProtectInfo();
            st.wozRequirements = (image != nullptr) ? WozCompatibility::ReadRequirements (image->GetWozMetadata())
                                                    : WozRequirements();
            st.wozConflict     = WozCompatibility::HasConflict (st.wozRequirements, machineFacts);
            st.wozMachine      = machineFacts;

            // Copied only when it changes, which is only on a machine switch.
            if (st.wozMachineName != m_machine.GetConfig().name)
            {
                st.wozMachineName = m_machine.GetConfig().name;
            }
        }
    }

    m_driveWidgets.SyncFromStates (m_driveWidgetState);

    for (drive = 0; drive < static_cast<int> (m_driveChrome.size()); drive++)
    {
        m_driveChrome[drive].SyncFromState (m_driveWidgetState[drive]);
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
//  Hands the store the watcher and the file probe it was built with.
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

    m_diskStore.SetImageWatcher (m_imageWatcher.get());
    m_diskStore.SetFileIo       (m_imageFileIo.get());

    //  Every path that moves a disk ends at OnBayChange, so the door, its
    //  sounds and the debug event are lit from one place. Set here, before the
    //  command-line disks mount, so a cold-boot mount reaches the same handler
    //  (which suppresses its launch-time sound).
    m_diskStore.SetBayChangeSink ([this] (int slot, int drive, BayChange change)
    {
        OnBayChange (slot, drive, change);
    });
}
