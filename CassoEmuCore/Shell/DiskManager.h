#pragma once

#include "Pch.h"

#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/DiskIoQueue.h"
#include "Devices/Disk/WriteProtectChange.h"
#include "Shell/FloppyMedium.h"
#include "Devices/Disk/BayChange.h"
#include "Shell/DriveStatusPublisher.h"
#include "Ui/DriveWidgetController.h"


class CpuManager;
class Disk2AudioSource;
class Disk2Controller;
class DiskImage;
class DiskImageStore;
class DriveWidget;
class DriveWidgetController;
struct DiskAction;
struct DriveWidgetState;
class MemoryDevice;
class WasapiAudio;
class IDiskFileIo;
class MountDiagnosis;
class IImageWatcher;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskManager
//
//  Owner of the Disk II glue: scans the shell's owned-device
//  list for the active controller, mounts/ejects through the
//  DiskImageStore (which auto-flushes dirty images on Eject /
//  SwitchMachine / PowerCycle / Shutdown), persists the per-machine
//  last-mounted disk path, fires the drive-audio door FX, publishes the
//  drive status on the CPU thread, and syncs the UI-thread drive widgets
//  from that status each frame.
//
//  Holds back-references to every shared collection it operates on
//  (owned-device vector, audio sources, chrome widgets, image store)
//  plus the CpuManager (for IDriveCommandSink-routed PostCommand into
//  the CPU-thread mount/eject path) and the current machine name
//  (for DiskSettings registry keys). No new global state is added.
//
////////////////////////////////////////////////////////////////////////////////

class UserConfigStore;
class IFileSystem;


class DiskManager
{
public:
    DiskManager (class MachineHost                                        & machine,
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
                 const std::string                                        & workingDirectory);

    Disk2Controller *   FindSlot6Controller    ();
    bool                HasSlot6Controller     () { return FindSlot6Controller() != nullptr; }

    //  The one floppy mount, for either medium. A 5.25-inch drive is in slot 6,
    //  or in a second Disk II card's slot.
    //  CPU thread, or the UI thread during Initialize before the CPU thread
    //  starts (MountCommandLineDisks); any other UI-thread caller goes
    //  through Mount.
    HRESULT  MountFloppy            (FloppyMedium medium, int slot, int drive, const std::string & path);

    //  A 5.25-inch mount with its file work on the disk store's I/O queue.
    HRESULT  StartFloppyMount       (int slot, int drive, const std::string & path);

    //  An insert command's mount: declined while the machine is behind live,
    //  and otherwise StartFloppyMount.
    HRESULT  MountDiskForCommand    (int slot, int drive, const std::string & path);

    //  Called after any attempted mount, whatever started it: the command
    //  line, the picker, a machine switch, session restore. Every mount funnels
    //  through MountFloppy, so hooking it here is what makes "report a
    //  damaged image" cover all of them rather than the one path someone
    //  remembered. DiskManager owns no UI, so the shell supplies the reaction.
    //
    //  The mount's own HRESULT rides along, because the mount runs on the CPU
    //  thread and this callback is the only way its outcome gets back to the
    //  shell that asked for it. Fires on failure too: a mount that could not
    //  happen is exactly what the user needs told about.
    //
    //  The diagnosis rides with it for the same reason and one more: by the
    //  time the shell has the outcome, the bytes and the loader that judged
    //  them are gone, so a reason not carried here is a reason nothing can
    //  reconstruct.
    void     SetMountCompletedCallback (std::function<void (const FloppyMountReport &)> cb)
    {
        m_onMountCompleted = std::move (cb);
    }

    //  Builds the platform pieces a shared image needs and hands them to the
    //  image store: the directory watcher, and the file probe that answers
    //  whether something else is writing the image right now.
    //
    //  HANDING IT OVER IS ALL THIS DOES. Which directory to watch, when to
    //  take a watch up and when to drop it are orchestration, and orchestration
    //  is the store's, where a fake watcher can assert it. Everything here is
    //  the choice of implementation.
    //
    //  `disabled` INSTALLS A WATCHER THAT REFUSES EVERY WATCH rather than
    //  installing none. That is the measurement seam: the emulator runs with
    //  notification broken exactly as an unwatchable share leaves it, and the
    //  check made before every write is what has to carry the guarantee.
    void     InstallSharedImageSupport (bool watchDisabled);

    void     EjectDisk              (int slot, int drive);

    //  An insert or eject command for a 3.5-inch drive.
    HRESULT  InsertFloppy35         (int slot, int drive, const std::string & path);
    HRESULT  EjectFloppy35          (int slot, int drive);

    //  After a declined insert or eject, the window closes the door it opened
    //  when the disk is in the drive.
    void     RestoreDoor            (int slot, int drive);

    //  The one reaction to a disk changing in a bay, whoever caused it: a user
    //  mount or eject, a pick-up of an external change, a file that vanished.
    //  Re-points the controller, re-applies write protection, logs the debug
    //  event, and drives the drive door and its sounds. The store calls this
    //  through its bay-change sink, so no path lights the door itself.
    //
    //  WHY THE DOOR IS SPLIT. A plain insert or eject changes the file in the
    //  bay, and the source-path poll in UpdateDriveWidgets animates the door
    //  from that. A swap leaves the same file with new contents, so the poll
    //  cannot see it -- the open-then-close door for a swap is published from
    //  here as the one event the poll misses. Sound is driven here in all
    //  three cases.
    void     OnBayChange            (int slot, int drive, BayChange change);
    void     OnBayMoved             (int slot, int drive, const std::string & path);

    // An image path for each slot 6 drive; empty for none.
    using DrivePaths = std::array<std::string, DiskBayTable::kDriveCount>;

    void     RemountDisks           ();
    void     MountCommandLineDisks  (const DrivePaths & paths);
    void     SaveDrivePaths         ();

    // The slot 6 drives the machine has.
    int      GetDriveCount          ();

    // IDriveCommandSink-style entry points routed through the CPU
    // command queue so the actual mount/eject runs on the CPU thread.
    HRESULT  Mount (int slot, int drive, const std::wstring & path);
    void     Eject (int slot, int drive);

    // A drive on a card other than the main Disk II.
    void     MountCardFloppy (int slot, int drive, const std::wstring & path);
    void     EjectCardFloppy (int slot, int drive);

    void     UpdateDriveWidgets ();

    //  The drive status for the window. PublishDriveStatus runs on the thread
    //  that has the disk store's token and returns what the publish changed;
    //  TakeLatestDriveStatus may run on any thread; GetShownDriveStatus is the
    //  window thread's copy for the frame. SetStatusWake installs the call
    //  made when a publish changes a bay.
    DriveStatusChange                   PublishDriveStatus    (bool isActivityDue);
    void                                SetStatusWake         (std::function<void ()> wake) { m_statusWake = std::move (wake); }
    std::shared_ptr<const DriveStatus>  TakeLatestDriveStatus () const { return m_statusPublisher.Take(); }
    const DriveStatus &                 GetShownDriveStatus   () const { return *m_shownStatus; }

    //  Window thread: whether creating a disk into this drive replaces one.
    bool     IsReplacePromptNeeded (int drive) const;
    // Cold-boot mount window (FR-013): suppress door-close FX while
    // command-line / autoload mounts are running at app launch.
    void     SetColdBootMountWindow (bool value) noexcept { m_coldBootMountWindow = value; }

    // Steady-clock millisecond timestamp used by the drive-widget door
    // animation FSM and the audio drive-door sync recorder.
    static int64_t  GetNowMs ();

    // Applies the user's per-drive write-protect preference to a freshly
    // mounted image. The preference is for the main card's drives. The backing
    // file's writability is probed by the store's mount and reload jobs, and
    // the image's embedded flag is set by its loader.
    void     ApplyExternalWriteProtect (int slot, int drive);

    // Write-protects the mounted image (the WOZ flag, or the read-only
    // attribute for formats with no flag), or write-enables it by clearing
    // whichever of the two are set. Ends by re-probing the file and
    // re-applying the external state, so every indicator reflects reality
    // whether the change stuck or failed.
    HRESULT  ToggleImageWriteProtect (int slot, int drive);

    //  Called on the CPU thread with the notice text once a write-protect
    //  change has been carried out in full. DiskManager owns no UI, so the
    //  shell supplies the reaction.
    void     SetWriteProtectChangedCallback (std::function<void (const std::wstring &)> cb)
    {
        m_onWriteProtectChanged = std::move (cb);
    }

    std::function<void (const FloppyMountReport &)>  m_onMountCompleted;
    std::function<void (const std::wstring &)>       m_onWriteProtectChanged;


private:
    void     ApplySyncEvents   (DriveWidgetState & st, int drive,
                                const std::vector<DriveWidgetController::DriveSyncEvent> & events, int64_t nowMs);
    void     SyncDoorFromBay   (DriveWidgetState & st, int drive, const BayStatus & bay, int64_t nowMs);
    void     SyncDriveActivity (DriveWidgetState & st, int drive, const DriveActivity & activity,
                                bool hasController, int64_t nowMs);

    //  OnBayChange's door and sound.
    void     PlayBayChangeEffects (int slot, int drive, BayChange change, bool suppressFx);

    //  Swaps the disks in a second Disk II card's drives for the ones the
    //  machine had last.
    void                MountSecondCardDisks           ();

    //  The sound source for a drive: the drive's for the main card, and the
    //  card's for a second one. Null without audio.
    Disk2AudioSource *  FindDriveAudio                 (int slot, int drive);

    std::string         ReadSavedDrivePath             (int drive);
    void                ClearSavedDrivePathUnlessGiven (int drive, const std::string & given);

    //  Runs the guest to the end of a sector it is writing, ahead of an eject
    //  or insert. Half a sector can't be saved to a sector format. A paused
    //  machine doesn't run.
    void     FinishGuestWrite        ();

    //  MountDiskForCommand's report of an insert declined behind live.
    void     DeclineBehindLiveInsert (int slot, int drive, const std::string & path);

    //  A write-protect toggle's state from step to step while its file work
    //  is posted.
    struct WriteProtectToggle
    {
        int                   slot        = 6;
        int                   drive       = 0;
        uint64_t              imageId     = 0;
        std::string           path;
        std::wstring          wide;
        WriteProtectFlagKind  flagKind    = WriteProtectFlagKind::None;
        bool                  imageFlag   = false;
        bool                  isReadOnly  = false;
        bool                  isDenied    = false;
        bool                  isCompleted = false;
        HRESULT               hr          = S_OK;
        WriteProtectChange    plan;

        std::shared_ptr<DiskAction>  change;
    };

    //  ToggleImageWriteProtect's steps after the attribute's read.
    void     PlanWriteProtectToggle   (const std::shared_ptr<WriteProtectToggle> & job);
    void     SetWriteProtectAttribute (const std::shared_ptr<WriteProtectToggle> & job);
    void     SetWriteProtectFlag      (const std::shared_ptr<WriteProtectToggle> & job);
    void     FinishWriteProtectToggle (const std::shared_ptr<WriteProtectToggle> & job);
    void     ApplyToggledProtection   (const WriteProtectToggle & job);
    bool     IsToggledDiskInDrive     (const WriteProtectToggle & job);
    bool     IsToggleCanceled         (const WriteProtectToggle & job);

    //  What follows an attempted mount, whichever way it went.
    void     CompleteMount (FloppyMountReport report);

    class MachineHost                                          & m_machine;
    DiskImageStore                                             & m_diskStore;
    std::vector<std::unique_ptr<Disk2AudioSource>>             & m_diskAudioSources;
    WasapiAudio                                                & m_wasapiAudio;
    DriveWidgetController                                      & m_driveWidgets;
    std::array<DriveWidgetState, DiskBayTable::kDriveCount>    & m_driveWidgetState;
    std::array<DriveWidget, DiskBayTable::kDriveCount>         & m_driveChrome;
    CpuManager                                                 & m_cpuManager;
    const std::wstring                                         & m_currentMachineName;
    UserConfigStore                                            & m_userConfigStore;
    IFileSystem                                                & m_fileSystem;
    std::array<bool, DiskBayTable::kDriveCount>                & m_userWriteProtect;

    //  What a relative command-line disk path is resolved against.
    std::string                                       m_workingDirectory;

    //  Both outlive every mount, because the store holds bare pointers to them
    //  and a watch may be started at any mount.
    std::unique_ptr<IImageWatcher>        m_imageWatcher;
    std::unique_ptr<IDiskFileIo>          m_imageFileIo;
    std::unique_ptr<ThreadedDiskIoQueue>  m_ioQueue;

    std::array<uint64_t, DiskBayTable::kDriveCount>      m_lastReadNibbles      {};
    std::array<uint64_t, DiskBayTable::kDriveCount>      m_lastWriteNibbles     {};

    //  The narrow source path each drive showed last frame, so UpdateDriveWidgets
    //  can tell whether the file in the bay changed with a cheap std::string
    //  compare and skip the wide-path conversion when it did not. Without this
    //  every frame built a fresh fs::path(src).wstring() for a value that
    //  changes only on a mount or eject.
    std::array<std::string, DiskBayTable::kDriveCount>    m_lastDriveSourcePath  {};

    bool                     m_coldBootMountWindow  = true;
    bool                     m_programmaticRemount  = false;
    bool                     m_isSwitchEject        = false;

    DriveStatusPublisher                m_statusPublisher;
    std::function<void ()>              m_statusWake;
    std::shared_ptr<const DriveStatus>  m_shownStatus        = m_statusPublisher.Take();
    uint64_t                            m_shownBayGeneration = 0;
};
