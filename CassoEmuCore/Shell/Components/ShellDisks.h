#pragma once

#include "Pch.h"

#include "Core/AppMessages.h"
#include "Devices/Disk/ChangePrompt.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/FloppyDiskHistory.h"
#include "Devices/Disk/Store/DiskBayTable.h"
#include "Devices/Disk/MountDiagnosis.h"
#include "Seams/IntentReplyTracker.h"
#include "Seams/Win32IntentChannel.h"
#include "Shell/CpuCommandTargets.h"
#include "Shell/DiskMenuRule.h"
#include "Shell/FloppyTurboGovernor.h"
#include "Shell/LostImageQueue.h"
#include "Shell/MachineStorage.h"
#include "Config/RealSpeedDiskList.h"
#include "Ui/Chrome/DriveWidget.h"
#include "Ui/DriveWidgetController.h"
#include "Ui/DriveWidgetState.h"
#include "Ui/IDriveCommandSink.h"
#include "Ui/Scene/DeskDrivePlan.h"



class DiskManager;
class DxuiHitTester;
class EmulatorShell;
class IFileSystem;
class SalvageDialogContent;
class UserConfigStore;
struct DialogDefinition;
struct UnsavedDiskReport;
enum class ImageFlush;
enum class UnsavedDisksChoice;





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks
//
//  The Disk II drives as the emulator presents them: the DiskManager that
//  mounts and ejects through the CPU thread, the two drive widgets and the
//  state they share with it, the recent-disks list, salvage, the write-
//  protect preference, the second drive's connection, and the notice raised
//  when an image changes outside Casso. The drives themselves -- the
//  controller and the image store -- are the machine's.
//
//  It is the drive widgets' command sink: a drop, a click to browse or the
//  eject affordance arrives here and is queued to the CPU thread. The queued
//  disk commands come back here too, on the CPU thread, to be carried out.
//
////////////////////////////////////////////////////////////////////////////////

class ShellDisks : public IDriveCommandSink,
                   public ICpuDiskCommands
{
public:
    explicit ShellDisks (EmulatorShell & shell);
    ~ShellDisks();

    // Startup, once the asset base directory and the config store exist.
    // `imageWatchDisabled` is --no-image-watch, which installs a watcher that
    // refuses every watch so the check before each write can be measured.
    void  Initialize (UserConfigStore & configStore, IFileSystem & fileSystem, bool imageWatchDisabled);

    // Every mount reports its outcome through here, not just the startup
    // ones: the recent-disks entry, the damage check, and the failure report
    // all hang off it.
    void  InstallMountReporting  ();

    // Installs the two sinks the image store reports through: the
    // non-blocking banner, and the question. Both bounce to the UI thread.
    void  InstallChangeReporting ();

    // Null before Initialize.
    DiskManager                                                * GetManager          () const { return m_diskManager.get(); }
    std::array<DriveWidget, DiskBayTable::kDriveCount>         & GetDriveChrome      ()       { return m_driveChrome; }
    std::array<DriveWidgetState, DiskBayTable::kDriveCount>    & GetDriveWidgetState ()       { return m_driveWidgetState; }
    DriveWidgetController                                      & GetDriveWidgets     ()       { return m_driveWidgets; }

    // Live per-drive user write-protect preference (the Storage
    // menu's Write-protect items). Seeded from $cassoUiPrefs at
    // startup and re-applied to each freshly mounted image so the guest
    // sees the disk as protected and dirty writes never flush. Distinct
    // from the image's own embedded flag and from the backing file's
    // read-only state; all three are surfaced independently in the UI.
    std::array<bool, DiskBayTable::kDriveCount>    & GetUserWriteProtect () { return m_userWriteProtect; }

    // Seeds fast floppy loading and the drives' write protection from the
    // machine's saved $cassoUiPrefs block, before its disks are mounted. A key
    // that is absent gets its default. On a machine switch a protected disk
    // moves to the new machine, so its drive stays protected there even when
    // that machine's saved setting is off.
    void                   ApplyMachinePrefs   (const JsonValue & uiPrefs);

    // Applies the user's per-drive write-protect preference to the mounted
    // image, saving the disk first for a protect, and stores the preference
    // once the drive has it, or at once for an empty drive. A value equal to
    // the preference changes nothing, and behind live nothing changes. CPU
    // thread.
    void  SetDriveUserWriteProtect (int drive, bool wp) override;

    // ICpuDiskCommands: the queued mounts, ejects and image changes, carried
    // out on the CPU thread so they never race the drive engine.
    void     RemountDisks            () override;
    HRESULT  MountDisk               (int drive, const std::string & path) override;
    void     EjectDisk               (int drive) override;
    HRESULT  ToggleImageWriteProtect (int slot, int drive) override;
    void     SetDiskRealSpeed        (FloppyMedium medium, int slot, int drive, bool isRealSpeed) override;
    void     ResolvePendingChange    (int slot, int drive, int action, uint64_t questionId, const std::string & savePath) override;
    void     AssessSalvage           (int slot, int drive) override;
    void     WriteSalvagedCopy       (int slot, int drive, uint64_t mediaId, const std::string & path) override;
    void     PostSalvageDone         (int slot, int drive, const std::string & path, HRESULT hrCopy, const DenibblizeReport & report);
    void     InsertFloppy35          (int slot, int drive, const std::string & path) override;
    void     EjectFloppy35           (int slot, int drive) override;
    HRESULT  AttachHardDisk          (int slot, int drive, const std::string & path) override;
    HRESULT  SaveImageAs             (bool isHardDisk, int slot, int drive, uint64_t imageId, const std::string & path) override;
    HRESULT  SaveLostDisk            (uint64_t id, const std::string & path) override;

    // A hard disk's image back on its file after the machine went on from
    // before an image change: saved with the machine, or an infobar that
    // offers to save the image to a new file when the file didn't reopen.
    // CPU thread.
    void     OnHardDiskReturned      (int slot, int drive, const std::string & path, HRESULT hr);

    // The hard disks and 3.5-inch disks after a state is loaded, on the thread
    // that loaded it, and one whose file changed while the machine ran. A disk
    // whose file changed is posted to the UI thread for its prompt, and the
    // answer comes back as IDM_DISK_RESOLVE_SAVED. One in memory or in a new
    // file is reported in an infobar.
    void     ReportRestoredImages    (const std::vector<struct RestoredImage> & images);
    void     ReportImage             (const struct RestoredImage & image);

    // Closes the infobars about disks that are only in memory, once a state or
    // another machine replaced the disks.
    void     ForgetLostImages        ();

    // Writes the hard disks and 3.5-inch disks to their files before a machine
    // switch or at exit, and reports one that couldn't be saved. A disk that
    // is only in memory is saved to a new file too, unless a state with it was
    // saved. At exit the window is being destroyed, so a system box has the
    // report. FlushImages fails when a disk couldn't be saved, and the first
    // one's path is in outUnsavedPath. At exit, SaveUnsavedImagesAtExit has the
    // user pick a file for each one.
    HRESULT  FlushImages             (bool isStateSaved, std::string & outUnsavedPath);
    //  CPU thread. Whether a debugger client loaded the machine's state.
    void     SetIsClientLoad         (bool isClientLoad) { m_isClientLoad = isClientLoad; }

    //  Saves every disk as Casso closes for a debugger client, with no dialog
    //  or notice. Each disk that couldn't be saved to its file is in outDisks.
    void     SaveForClientClose      (UnsavedDisksChoice choice, std::vector<UnsavedDiskReport> & outDisks);
    void     FlushImagesAtExit       (ImageFlush flush, std::vector<MachineStorage::UnsavedImage> & outUnsaved);
    HRESULT  SaveImagesForDeploy     ();

    // The notice for a 5.25-inch disk saved to a new file at exit.
    static std::wstring  FormatMoved (const UnsavedDiskReport & disk);

    void     ReportUnsavedAtExit     (const std::vector<MachineStorage::UnsavedImage> & unsaved);
    HRESULT  SaveUnsavedImagesAtExit (const std::vector<MachineStorage::UnsavedImage> & unsaved);

    // At exit, the disks whose later changes are in no file. Each is saved to
    // a new file in the same folder, or, when that fails, to one the user
    // picks. For a debugger client there is no dialog.
    void     SaveLostDisksAtExit     (bool isAskAllowed);

    void     AskAboutSavedChange     (const struct RestoredImage & image);
    HRESULT  ResolveSavedChange      (bool isHardDisk, int slot, int drive, int action, uint64_t imageId, const std::string & path) override;

    // A hard disk's new image, posted from the CPU thread to the UI thread
    // as AppMessage::ShellHardDiskImage, which saves it with the machine.
    struct HardDiskImageChange
    {
        int          slot        = 0;
        int          drive       = 0;
        std::string  path;
        bool         isHardDisk  = true;
        bool         isFileNewer = false;
        bool         isDiskIi    = false;
        bool         isCut       = true;
        uint64_t     imageId     = 0;
        uint64_t     lostId      = 0;
        bool         isWoz       = false;
        bool         isFloppy525 = false;
    };

    // IDriveCommandSink
    // UI-thread entry points the drive widgets call into when the user
    // drops a file, clicks-to-browse, or clicks the eject affordance.
    // Both forms route through the existing IDM_DISK_* command queue so
    // the actual mount/eject runs on the CPU thread same as the menu
    // path. `Mount` accepts only slot 6 (the integrated Disk II);
    // unknown slots are E_INVALIDARG and the mount is dropped.
    HRESULT  Mount (int slot, int drive, const std::wstring & path) override;
    void     Eject (int slot, int drive) override;

    // The same for a floppy drive on the desk or the drive bar, and a drive
    // on a card other than the main Disk II.
    HRESULT  MountInDeskDrive (const DeskDrive & drive, const std::wstring & path);
    void     EjectDeskDrive   (const DeskDrive & drive);
    void     MountCardFloppy  (int slot, int drive, const std::wstring & path);

    // The slot for a floppy drive's disks in the history. A
    // storage card in slot 6 with 3.5-inch drives doesn't share the main Disk
    // II's.
    static int  GetHistorySlot (FloppyMedium medium, int slot);

    // Opens the drive's picker, or brings it to the front when it is open.
    void  BrowseForDisk (int drive);

    // The door while the drive's picker is open: opened with the picker,
    // and on its close left to the insert or put back to the mount state.
    void            OpenDoorForPicker      (int drive);
    void            RestoreDoorAfterPicker (int drive, bool isInserted);
    static int64_t  GetDoorNowMs           ();

    // Push a freshly mounted disk image onto the recent-disks MRU
    // and persist user prefs. Best-effort; never propagates failures
    // back into the mount path. Takes the mount's own HRESULT and hands
    // it to DiskMru, which drops anything that did not actually mount.
    void  RecordRecentDisk (const std::wstring & path, HRESULT mountResult);

    //  Whether `slot` has a Disk II card other than the main one, whose drives
    //  are slot 6's.
    bool  IsSecondCardSlot (int slot) const;

    // Whether the Disk menu offers the write-protect toggle for a drive, and
    // salvage: only a damaged image with ordinary 16-sector structure can be
    // rebuilt from its sectors.
    bool  IsWriteProtectToggleOffered (int slot, int drive);
    bool  IsSalvageOffered            (int slot, int drive);

    // Starts the salvage of a drive's disk: posts the command to the CPU
    // thread, which owns the disk store.
    void  RunSalvageFlow (int slot, int drive);

    // Salvage's two results, posted from the CPU thread, which reads the
    // damaged disk, to the UI thread, which asks the user: the assessment to
    // offer, and then the result of writing the copy.
    struct SalvageOffer
    {
        int                slot  = 6;
        int                drive = 0;
        SalvageAssessment  assessment;
    };

    struct SalvageOutcome
    {
        int               slot  = 6;
        int               drive = 0;
        HRESULT           hr    = S_OK;
        DenibblizeReport  report;
        std::string       path;
    };

    // The salvage interaction on the UI thread: show the assessment and post
    // the write on confirmation, then show the result of the write and post
    // the insert of the copy if the user wants it.
    void  ShowSalvageOffer   (const SalvageOffer   & offer);
    void  ShowSalvageOutcome (const SalvageOutcome & outcome);

    // Why the copy wasn't written.
    static std::wstring  FormatSalvageError (const SalvageOutcome & outcome);

    // Puts the salvaged copy into the drive through the ordinary insert
    // command. Static, so a test can call it with a DiskManager and no shell.
    static HRESULT  InsertSalvagedCopy (DiskManager & disks, int slot, int drive, const std::string & path);

    // Reports a freshly mounted image that failed its stored checksum, with
    // salvage offered inline. Raised here rather than by the loader because a
    // dialog with an action on it is the shell's business, and EhmNotifyUser
    // carries a string and nothing else.
    void  ReportDamagedMount (int slot, int drive, const BayStatus & bay, bool isUnattended = false);

    // Whether the second drive is shown, and whether this machine has anywhere
    // to plug one. The //c's external drive is an optional add-on, shown only
    // while connected; everywhere else the second drive is whatever is on the
    // Disk ][ card's second connector.
    bool  ShouldShowExternalDrive   () const;

    // How many drive widgets are on screen: one for each of the Apple ///'s
    // drives, or drive 1, and drive 2 when it is connected. The widgets past
    // them are hidden, and the bodies of the others are drop targets.
    int   GetShownDriveCount        () const;
    void  HideDriveWidgets          (int first = 0);
    void  RegisterDriveHitRects     (DxuiHitTester & hitTester);
    bool  IsSecondDriveOffered      () const;
    bool  IsExternalDriveConnected  () const         { return m_externalDriveConnected; }
    void  SetExternalDriveConnected (bool connected) { m_externalDriveConnected = connected; }

    //  The flag itself, for MachineChromeFacts::TryCapture to read under the
    //  machine's lifetime lock.
    const bool &  GetExternalDriveConnectedFlag () const { return m_externalDriveConnected; }

    // Whether the machine's drive is soldered in rather than plugged into a
    // card, which decides the drive the desk scene draws.
    bool  MachineHasBuiltInDrive () const;
    bool  HasDiskIicDrives       () const;

    // The model of the machine's 5.25-inch drives: the Disk II, the //c
    // family's drive or the Apple ///'s.
    DeskDriveModel  GetFloppyModel () const;

    // On the Apple ///, the built-in drive and the external drives plugged
    // in; 0 on every other machine.
    int   GetApple3DriveCount    () const;

    // The drive the Storage menu's drive 1 (0), drive 2 (1) or drive 3 (2)
    // commands act on, and the reverse: which commands act on a Disk II
    // drive, or -1 for none.
    DiskMenuDrive  GetMenuDrive (int menuDrive)   const;
    int            GetMenuIndex (int diskIiDrive) const;

    // The info icon's tooltip for a drive: what its WOZ image declares about
    // the machine, and what conflicts with the one running. Empty when nothing
    // does.
    std::wstring  ComposeDriveInfoTooltip (int drive) const;

    // The tooltip of the Disk II widget at a point in the client area, or
    // empty: the info icon's, or the write-protect one.
    void          GetWidgetTooltip        (POINT clientPx, std::wstring & outTip, RECT & outAnchor) const;

    // For the Settings > Theme preview: each drive's mounted image, its
    // write-protect breakdown, and its head position and activity, read from
    // the live widget state. Index 0 is drive 1.
    const std::wstring &  GetMountedImagePath  (int driveIndex) const;
    WriteProtectInfo      GetDriveWriteProtect (int driveIndex) const;
    void                  SampleDriveActivity  (int driveIndex, DriveWidgetState & outState) const;

    // One attempted mount's outcome, posted from the thread that ran the
    // mount to the UI thread that reacts to it.
    struct MountCompletion : FloppyMountReport
    {
        // A 5.25-inch bay as the mount left it, copied on the thread that ran
        // the mount, so the report has the medium this mount produced.
        BayStatus  bay;
    };

    // The UI-thread half: a successful mount enters the recent-disks list and
    // is checked for damage, a failed one is reported to the user. Posting to
    // get here is also what keeps a failed --disk1 from raising a modal inside
    // Initialize, before the message loop that would service it is running.
    void  HandleMountCompletion (const MountCompletion & completion);

    // An answer to a tool that asked, posted to the UI thread when the
    // outcome was known on another one.
    struct IntentReplyPost
    {
        HWND                       target = nullptr;
        Win32IntentChannel::Reply  reply;
    };

    // Sends one answer, from the UI thread. A tool that has gone away is
    // not an error: the send simply finds no window.
    void  SendIntentReply (HWND target, const Win32IntentChannel::Reply & reply);

    // Posts one answer to the UI thread from whichever thread knows it.
    void  PostIntentReply (HWND target, const Win32IntentChannel::Reply & reply);

    // Records a mounted disk's folder in the known-folder list Casso
    // Explorer and the picker share.
    static void  RecordKnownFolder (const std::string & imagePath);

    // Wires the store's decision report to the tools waiting on a reload.
    void  InstallIntentReplies ();

    // Tools waiting on an insert or a reload.
    IntentReplyTracker &  GetIntentReplies () { return m_intentReplies; }

    // What one bay's external change wants said, carried from the thread that
    // owns disk writes to the one that owns the screen.
    struct ChangeNotice
    {
        int           slot  = 0;
        int           drive = 0;
        ChangePrompt  prompt;
    };

    // Raises the non-modal banner over the running machine for a bay, and
    // puts the store's question to the user, routing the answer back to the
    // thread that owns disk writes.
    void  ShowChangeBanner (const ChangeNotice & notice);
    void  AskAboutChange   (const ChangeNotice & notice);

    // UI thread. OnLostImage puts up the infobar for a disk that is only in
    // memory, with a Save as button. A second disk's infobar is up once the
    // first disk is saved or its infobar is closed. With no path, the disk was
    // saved or is out of its drive. With no slot, so is every disk.
    void  OnLostImage     (const HardDiskImageChange & lost);
    void  RemoveLostImage (bool isHardDisk, int slot, int drive, bool isDiskIi = false);

    // Non-modal notice over the running machine: a disk changed outside Casso.
    //
    // IT DOES NOT CLEAR ITSELF, and that is the design rather than an
    // oversight: the action it carries is the restart, which is what the user
    // reaches for once the program starts misbehaving, and a notice that faded
    // would take that action with it.
    DxuiInfoBar &  GetChangeBanner () { return m_changeBanner; }

    // How tall the notice's band is right now: zero when nothing is being
    // reported, and the height its wrapped text needs when something is.
    int   GetChangeBandThicknessPx (int clientWidthPx) const;

    // Lays the notice into the band the dock gave it.
    void  LayoutChangeBanner (const RECT & bandBounds);

    //  Closes it once its time is up, unless the pointer is resting on it.
    void  ExpireChangeBannerIfDue ();

    //  Fast floppies: the preference, set from Settings on the UI thread and
    //  read on the CPU thread, and the governor, used on the CPU thread only.
    void                   SetFastFloppyLoading (bool enabled) { m_fastFloppyLoading.store (enabled, std::memory_order_relaxed); }
    bool                   IsFastFloppyLoading  () const       { return m_fastFloppyLoading.load (std::memory_order_relaxed); }
    FloppyTurboGovernor  & GetFloppyTurbo       ()             { return m_floppyTurbo; }

    //  The disks set to load at real speed. Seeded once the prefs load;
    //  toggled from the drive menu on the UI thread, which posts
    //  SetDiskRealSpeed for the drive. A 3.5-inch disk's list entry changes in
    //  ToggleRealSpeed. A 5.25-inch disk's changes in SetDiskRealSpeed, on the
    //  CPU thread, which owns the disk store. SaveRealSpeedDisks saves the
    //  list to the prefs, on the UI thread.
    void  SeedRealSpeedDisks    (const std::vector<RealSpeedDiskEntry> & entries) { m_realSpeedDisks.SetEntries (entries); }
    void  ToggleRealSpeed       (FloppyMedium medium, int slot, int drive);
    bool  IsRealSpeed           (FloppyMedium medium, int slot, int drive);
    void  ApplyStartupRealSpeed ();
    void  SaveRealSpeedDisks    ();

    //  The disks each floppy drive had, for the drive menu's swap row. Kept
    //  on the UI thread.
    FloppyDiskHistory  & GetFloppyHistory () { return m_floppyHistory; }

    // Offers a mouse event to the message bar, if one is up.
    //
    // THE SHELL HIT-TESTS ITS CHROME BY NAME rather than walking the panel
    // tree -- the toolbar, the joystick selector and the //c switch strip are
    // each asked in turn -- so a control that is not on that list is painted
    // and never clicked. Measured: the bar drew correctly and its button could
    // not be pressed.
    bool  OfferMouseToChangeBanner (DxuiMouseEventKind kind, int x, int y);

    // The DiskManager mount-completion hook. Runs on whichever thread ran the
    // mount -- the CPU thread for anything the user started, the UI thread for
    // the command-line disks -- and does nothing but get the outcome onto the
    // UI thread, where the MRU and the dialogs live.
    void  OnMountCompleted (const FloppyMountReport & report);

private:
    // Posts a hard disk's image to the UI thread, which saves it with the
    // machine, as AppMessage::ShellHardDiskImage. CPU thread.
    void  PostHardDiskImage     (int slot, int drive, const std::string & path);
    void  PostSavedChangeAnswer (const struct RestoredImage & image, ChangeAction action, bool isUnattended = false);
    void  PostHardDiskChange    (AppMessage message, const HardDiskImageChange & posted);

    // Reports a disk that is in memory, whose file is the one at `path`.
    void  ReportImageInMemory (bool isHardDisk, int slot, int drive, const std::string & path, bool isFileNewer = false, bool isCut = true);

    // The infobar that offers to save a disk's later changes, which are in no
    // file.
    void  ReportLostDisk      (uint64_t id);

    // Closes the infobar about a disk that was saved or is out of its drive.
    void  ReportImageSaved    (bool isHardDisk, int slot, int drive);

    // The drive's title for a prompt, from its address in the storage cards.
    std::wstring  GetImageDriveTitle (int slot, int drive) const;

    static std::wstring  GetUtf8FileName (const std::string & path);

    // Opens the save dialog for a disk whose file didn't reopen, and posts
    // IDM_HARDDISK_SAVE_AS with the file picked. UI thread.
    void  SaveLostImage (const LostImageQueue::Image & lost);

    // Applies the infobar's button at `index` to a 5.25-inch disk, and posts
    // an answer to a question about one.
    void  AnswerLostDisk   (const LostImageQueue::Image & lost, size_t index);
    void  PostChangeAnswer (const ChangeNotice & notice, ChangeAction chosen, const std::string & saveTarget);
    void  ShowLostImage    ();

    // The notice for a disk saved to a new file.
    static std::wstring  FormatMoved (const struct RestoredImage & image);

    // Shows a dialog whose body is a caller-built panel rather than text runs,
    // for content a string cannot carry (here: an aligned figures table and a
    // warning banner).
    int   ShowSalvageDialog (const DialogDefinition & def,
                             std::unique_ptr<SalvageDialogContent> content);

    //  What a disk without a file is saved as.
    enum class LostDiskKind
    {
        Floppy525,
        Floppy35,
        HardDisk,
    };

    static LostDiskKind  GetLostDiskKind     (const LostImageQueue::Image & lost);

    // The file name the save dialog opens on for a disk that is saved as WOZ,
    // and empty for one in its file's format.
    static std::string   GetLostDiskSavePath (const std::string & imagePath, bool isWoz);

    // Asks where to save the contents of a disk whose file has gone.
    //
    // THE SAVE DIALOG, NOT THE DISK PICKER. The user is saving a disk here,
    // not choosing one to mount, and the two look similar enough that reaching
    // for the wrong one would be easy and baffling.
    //
    // Returns false where the user cancelled, which is the same outcome as
    // declining: the drive is emptied either way and nothing is written.
    //
    //  `suggestedPath`, when not empty, is the file the picker opens on.
    bool  AskWhereToSaveLostDisk (const std::string & imagePath, const std::string & suggestedPath,
                                  std::wstring & outPath, LostDiskKind kind = LostDiskKind::Floppy525);

    //  Closes the change band and gives its height back to the picture.
    void  HideChangeBanner ();

    //  The disk in a floppy drive, for the real speed lookup.
    struct DiskKey
    {
        std::string        path;
        std::vector<Byte>  bytes;
        std::string        sha256;
        DiskImage        * image = nullptr;
    };

    bool  TryGetDiskKey       (FloppyMedium medium, int slot, int drive, DiskKey & outKey);
    bool  TryGetFileKey       (const std::string & path, DiskKey & outKey);
    bool  IsMarkedRealSpeed   (const DiskKey & key);
    void  WriteRealSpeedTag   (const std::string & path, DiskImage & image, bool isRealSpeed);
    void  SetDriveRealSpeed   (FloppyMedium medium, int slot, int drive, bool isRealSpeed);
    void  ApplyRealSpeed      (FloppyMedium medium, int slot, int drive);
    void  PostRealSpeedDisks  ();
    void  ReportFloppy35Mount (const FloppyMountReport & report);

    EmulatorShell                    & m_shell;

    std::array<DriveWidget, DiskBayTable::kDriveCount>           m_driveChrome;

    std::atomic<bool>                  m_fastFloppyLoading { true };
    FloppyTurboGovernor                m_floppyTurbo;
    RealSpeedDiskList                  m_realSpeedDisks;
    FloppyDiskHistory                  m_floppyHistory;

    // By the drive's bay in the disk store.
    std::array<std::array<std::atomic<bool>, DiskBayTable::kDriveCount>, DiskBayTable::kSlotCount>  m_isDriveRealSpeed {};

    // Live per-drive user write-protect preference; see GetUserWriteProtect.
    std::array<bool, DiskBayTable::kDriveCount>                  m_userWriteProtect {};

    // Drive widget state pump. The controller channel publishes
    // per-drive door/spin sync events the chrome painter consumes. Per-drive
    // UI/CPU bridge state lives in m_driveWidgetState; the CPU thread's
    // motor + nibble counters are sampled once per UI frame and pushed
    // through the controller.
    DriveWidgetController                                        m_driveWidgets;
    std::array<DriveWidgetState, DiskBayTable::kDriveCount>      m_driveWidgetState;

    // //c only: whether the optional external drive is "connected". Mirrors
    // the per-machine $cassoUiPrefs.externalDriveConnected pref; seeded at
    // machine build and flipped live by IDM_DRIVE_EXTERNAL_CONNECT/DISCONNECT.
    // Gates the second drive-mount widget (m_driveChrome[1]) via
    // ShouldShowExternalDrive(). No effect on machines whose second drive is
    // fixed hardware (they have no banked ROM, so the gate is always open).
    bool                               m_externalDriveConnected = false;

    //  CPU thread: a debugger client loaded the machine's state, so a disk
    //  whose file changed since the save stays, with no question.
    bool                               m_isClientLoad = false;

    DxuiInfoBar                        m_changeBanner;

    //  What the change band's buttons do, by index: nothing more than close
    //  the band when this is empty.
    std::function<void(size_t)>        m_changeBannerAction;

    //  The disks that are only in memory, and whether the change band is about
    //  the first of them. After another report closes, it is again.
    LostImageQueue                     m_lostImages;
    bool                               m_isLostImageShown = false;

    //  When the change band closes itself, and the frame that last looked.
    //  Zero means it stands until dismissed. Hovering does not extend the
    //  wait, it suspends it: the deadline moves with the clock while the
    //  pointer is over the band, so what is left when the pointer leaves is
    //  what was left when it arrived.
    int64_t                            m_changeBannerHideAtMs = 0;
    int64_t                            m_changeBannerTickMs   = 0;

    std::unique_ptr<DiskManager>       m_diskManager;

    // Tools waiting on an insert or a reload.
    IntentReplyTracker                 m_intentReplies;
};
