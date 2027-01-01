#include "Pch.h"

#include "Shell/Components/ShellDisks.h"
#include "CassoExplorer/Model/DiskIdentity.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "Machines/Apple3/Apple3DiskController.h"
#include "Devices/Disk/WozRealSpeedTag.h"
#include "Config/UserConfigStore.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/Denibblizer.h"
#include "Shell/Components/ShellDrivePickers.h"
#include "Shell/Components/ShellAudio.h"
#include "Shell/DiskDriveCommands.h"
#include "Shell/DiskManager.h"
#include "Shell/EmulatorShell.h"
#include "Devices/Disk/DriveStatus.h"
#include "Shell/SavedImageLoader.h"
#include "Shell/WindowCommandManager.h"
#include "Ui/Dialogs/DialogDefinition.h"
#include "Shell/Components/ShellRenderer.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/EmulatorShellInternal.h"
#include "AssetBootstrap.h"
#include "Config/MonitorCatalog.h"
#include "Config/MachineInputPrefs.h"
#include "Config/CrtPresets.h"
#include "Config/CrtResolver.h"
#include "Print/PrintJobStore.h"
#include "Machines/Apple2/Common/PrinterCard.h"
#include "Ui/PrinterPanel.h"
#include "Core/PathResolver.h"
#include "Version.h"
#include "BuildInfo.h"
#include "resource.h"
#include "Devices/RamDevice.h"
#include "Devices/RomDevice.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Machines/Apple2/Common/AppleSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleGamePort.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleSpeaker.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/MockingboardCard.h"
#include "Machines/Apple2/Common/LanguageCard.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2c/Apple2cRomBank.h"
#include "Machines/MachineDefinitions.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Shell/FramePacing.h"
#include "Shell/Input/AppleKeyMapping.h"
#include "Shell/Layout/DriveRowLayout.h"
#include "Machines/Apple2/Common/AppleMouse.h"
#include "Core/Prng.h"
#include "Config/DiskSettings.h"
#include "Core/UnicodeSymbols.h"
#include "Core/MachineConfig.h"
#include "Core/JsonParser.h"
#include "Machines/Apple2/Common/AppleTextMode.h"
#include "Machines/Apple2/Common/Apple80ColTextMode.h"
#include "Machines/Apple2/Common/AppleLoResMode.h"
#include "Machines/Apple2/Common/AppleHiResMode.h"
#include "Machines/Apple2/Common/AppleDoubleHiResMode.h"
#include "Video/PixelFormat.h"
#include "Video/MonochromeTint.h"
#include "Ui/Chrome/ChromeMetrics.h"
#include "Ui/DriveWidgetController.h"
#include "Shell/DiskMru.h"
#include "Ui/Dialogs/DialogBodyContent.h"
#include "Ui/Dialogs/MessageDialog.h"
#include "Ui/Dialogs/SalvageDialogContent.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Ui/Settings/SettingsSheet.h"   // TEMP (T162 3a dev trigger)
#include "Seams/Win32IntentChannel.h"
#include "Devices/Disk/OnlyInMemoryText.h"
#include "Devices/Disk/PreservedCopy.h"
#include "CassoExplorer/Model/KnownFolderStore.h"
#include "Config/Win32FileSystem.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DamagedMountReport.h"
#include "Devices/Disk/Store/DiskStoreMessages.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/DiskSalvager.h"
#include "Devices/Disk/Store/ExternalChangeActions.h"
#include "Machines/MachineDefinition.h"
#include "Devices/Disk/IImageWatcher.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks
//
////////////////////////////////////////////////////////////////////////////////

ShellDisks::ShellDisks (EmulatorShell & shell)
    : m_shell (shell)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ~ShellDisks
//
//  Out of line so DiskManager is complete where its unique_ptr destroys it.
//  It goes first: it holds the widgets and their state by reference.
//
////////////////////////////////////////////////////////////////////////////////

ShellDisks::~ShellDisks() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::Initialize
//
//  The store owns the watch lifecycle; this only decides which watcher it
//  gets. --no-image-watch installs one that refuses every watch, so the check
//  made before every write can be measured on its own.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::Initialize (UserConfigStore & configStore, IFileSystem & fileSystem, bool imageWatchDisabled)
{
    m_diskManager = std::make_unique<DiskManager> (m_shell.m_machine,
                                                   m_shell.m_machine.GetDiskStore(),
                                                   m_shell.m_audio->GetDiskSources(),
                                                   m_shell.m_audio->GetOutput(),
                                                   m_driveWidgets,
                                                   m_driveWidgetState,
                                                   m_driveChrome,
                                                   m_shell.m_cpuManager,
                                                   m_shell.m_machine.GetCurrentMachineName(),
                                                   configStore,
                                                   fileSystem,
                                                   m_userWriteProtect,
                                                   PathResolver::GetWorkingDirectory().string());

    m_diskManager->InstallSharedImageSupport (imageWatchDisabled);

    // A bay change sets the frame event, so the window loop, which may be
    // waiting on it with nothing else to draw, runs at once.
    m_diskManager->SetStatusWake ([this] { SetEvent (m_shell.m_renderer->GetFrameReadyEvent()); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::InstallMountReporting
//
//  Every mount reports its outcome through here, not just the startup ones:
//  the recent-disks entry, the damage check, and the failure report all hang
//  off it. Installed before the command-line disks go in so those are
//  covered too.
//
//  The write-protect toggle runs on the CPU thread and the notice is Dxui, so
//  its text is posted to the window rather than shown here.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::InstallMountReporting()
{
    m_diskManager->SetMountCompletedCallback (
        [this] (const FloppyMountReport & report)
        {
            OnMountCompleted (report);
        });

    m_diskManager->SetWriteProtectChangedCallback (
        [this] (const std::wstring & text)
        {
            m_shell.m_chrome->PostNotice (text);
        });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::GetMountedImagePath
//
//  The Settings > Theme preview's basename label: whatever disk image is
//  mounted in the drive, or an empty string.
//
////////////////////////////////////////////////////////////////////////////////

const std::wstring & ShellDisks::GetMountedImagePath (int driveIndex) const
{
    static const std::wstring  s_kEmpty;



    if (driveIndex < 0 || driveIndex >= (int) m_driveWidgetState.size())
    {
        return s_kEmpty;
    }

    return m_driveWidgetState[(size_t) driveIndex].mountedImagePath;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::GetDriveWriteProtect
//
//  Write-protect breakdown for a drive, read from the live per-drive widget
//  state (refreshed each frame by DiskManager::UpdateDriveWidgets), so the
//  Settings > Theme preview's sample drive shows the padlock cue for whatever
//  is actually mounted.
//
////////////////////////////////////////////////////////////////////////////////

WriteProtectInfo ShellDisks::GetDriveWriteProtect (int driveIndex) const
{
    if (driveIndex < 0 || driveIndex >= (int) m_driveWidgetState.size())
    {
        return WriteProtectInfo();
    }

    return m_driveWidgetState[(size_t) driveIndex].writeProtect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::SampleDriveActivity
//
//  Head position and activity for the Settings > Theme preview, copied into
//  the caller's state rather than returned, because the live state holds
//  atomics and cannot be copied whole. Without it the preview's drives are
//  built from a default-constructed state, whose head position is the
//  "unknown" -1 that PaintCompactHeadBar deliberately refuses to draw a core
//  for -- so a 2D theme's activity indicator showed the bare rail and nothing
//  else.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::SampleDriveActivity (int driveIndex, DriveWidgetState & outState) const
{
    if (driveIndex < 0 || driveIndex >= (int) m_driveWidgetState.size())
    {
        return;
    }

    const DriveWidgetState &  st = m_driveWidgetState[(size_t) driveIndex];

    outState.headQuarterTrack.store (st.headQuarterTrack.load (std::memory_order_relaxed),
                                     std::memory_order_relaxed);
    outState.motorOn.store    (st.motorOn.load    (std::memory_order_relaxed),
                               std::memory_order_relaxed);
    outState.diskActive.store (st.diskActive.load (std::memory_order_relaxed),
                               std::memory_order_relaxed);
    outState.lastActiveMs = st.lastActiveMs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Mount  (IDriveCommandSink)
//
//  IDriveCommandSink override delegates straight through to the
//  DiskManager so the chrome / drag-drop entry points and the manager
//  share a single mount path.
//
//  The HRESULT it returns says only that the mount was queued, never that it
//  worked: the mount itself runs later, on the CPU thread. Recording the disk
//  here used to read that as success and put a file the loader would go on to
//  refuse into the picker's recent list. The recording moved to the mount's
//  own completion, which is the first place the answer is known.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellDisks::Mount (int slot, int drive, const std::wstring & path)
{
    HRESULT  hr = S_OK;



    hr = m_diskManager->Mount (slot, drive, path);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecordRecentDisk
//
//  Push a successfully-mounted disk image onto the recent-disks MRU
//  and persist the updated prefs. Best-effort; failures are swallowed
//  so an MRU write hiccup never blocks a successful mount.
//
//  The mount's own HRESULT goes to DiskMru rather than being tested here,
//  so the "only a mount that happened counts" rule lives with the list it
//  protects instead of with whoever remembered to check.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::RecordRecentDisk (const std::wstring & path, HRESULT mountResult)
{
    HRESULT                    hr         = S_OK;
    DiskMru                    mru;
    std::filesystem::path      fsPath;
    std::vector<std::string>   serialized;
    std::vector<std::int64_t>  loadedAt;
    std::int64_t               nowUnix    = 0;



    BAIL_OUT_IF (path.empty(), S_OK);

    nowUnix = (std::int64_t) std::chrono::duration_cast<std::chrono::seconds> (
                  std::chrono::system_clock::now().time_since_epoch()).count();

    fsPath = std::filesystem::path (path);
    mru    = DiskMru::FromUtf8 (m_shell.m_settings->GetPrefs().recentDisks, m_shell.m_settings->GetPrefs().recentDiskLoadedAt);
    mru.RecordMountResult (mountResult, fsPath, nowUnix);
    mru.ToUtf8 (serialized, loadedAt);
    m_shell.m_settings->GetPrefs().recentDisks        = std::move (serialized);
    m_shell.m_settings->GetPrefs().recentDiskLoadedAt = std::move (loadedAt);

    m_shell.m_settings->SaveGlobalPrefs();

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::OnMountCompleted
//
//  Every attempted mount ends here with its own HRESULT, and the only job
//  this half has is getting that onto the UI thread.
//
//  It posts rather than acting, in both directions. A mount the user started
//  ran on the CPU thread, and the reaction raises Dxui modals, which assert
//  UI-thread affinity. A command-line mount ran on the UI thread but did so
//  inside Initialize, before the message loop exists to service a modal, so
//  acting there would park startup behind a dialog with nothing running
//  behind it. Posting covers both, and the posted messages arrive in mount
//  order, which is what puts the boot disk at the top of the recent list.
//
//  With no window, or with the post refused, the fallback is to handle it
//  inline: ShowNotification queues rather than shows when there is nothing to
//  parent a dialog to, so the report survives either way.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::OnMountCompleted (const FloppyMountReport & report)
{
    MountCompletion *  carried  = nullptr;
    MountCompletion    fallback;
    bool               isPosted = false;



    static_cast<FloppyMountReport &> (fallback) = report;
    fallback.isUnattended                       = m_shell.IsUnattended();

    if (report.medium == FloppyMedium::FiveQuarterInch)
    {
        fallback.bay = m_shell.m_machine.GetDiskStore().GetBayStatus (report.slot, report.drive);
    }

    // On the thread that mounted, before the guest can read the disk.
    if (SUCCEEDED (report.result))
    {
        ApplyRealSpeed (report.medium, report.slot, report.drive);
    }

    if (m_shell.m_hwnd != nullptr)
    {
        carried = new (std::nothrow) MountCompletion (fallback);
    }

    if (carried != nullptr)
    {
        isPosted = (PostMessageW (m_shell.m_hwnd, (UINT) AppMessage::ShellMountCompleted, 0,
                                  reinterpret_cast<LPARAM> (carried)) != FALSE);

        if (!isPosted)
        {
            delete carried;
        }
    }

    if (!isPosted)
    {
        HandleMountCompletion (fallback);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::HandleMountCompletion
//
//  The UI-thread half. A mount that worked joins the recent-disks list and is
//  checked for a damaged image; a mount that did not is reported to the user
//  and joins nothing.
//
//  The failure report goes through EhmNotifyUser like every other user-facing
//  refusal in the tree, and for the same reason: an image the loader will not
//  take is bad input, not a bug in Casso, so it earns a sentence and not an
//  assert.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::HandleMountCompletion (const MountCompletion & completion)
{
    std::wstring  message;
    HWND          replyTo   = nullptr;
    bool          handedOff = false;
    bool          isDiskIi  = completion.medium == FloppyMedium::FiveQuarterInch;



    // The path the drive reports for its disk: a full one for a Disk II's.
    if (SUCCEEDED (completion.result))
    {
        m_floppyHistory.Observe (GetHistorySlot (completion.medium, completion.slot), completion.drive, isDiskIi ? completion.fullPath : completion.path);
    }

    // A 3.5-inch drive has no recent list, intent reply, or damage check.
    if (completion.medium == FloppyMedium::ThreePointFiveInch)
    {
        ReportFloppy35Mount (completion);
        return;
    }

    //  A request from another program is for the main card's drives.
    if (completion.slot == 6)
    {
        handedOff = m_intentReplies.TryTakeInsert (completion.drive, completion.path, replyTo);
        IGNORE_RETURN_VALUE (handedOff, true);
    }

    RecordRecentDisk (fs::path (completion.fullPath).wstring(), completion.result);

    if (SUCCEEDED (completion.result))
    {
        //  Every disk mounted adds its folder, however it arrived: Casso
        //  Explorer, a drop, the picker or the recent-disks menu.
        RecordKnownFolder (completion.fullPath);

        if (replyTo != nullptr)
        {
            SendIntentReply (replyTo, IntentReplyTracker::MakeInsertReply (completion.result, std::string()));
        }

        ReportDamagedMount (completion.slot, completion.drive, completion.bay, completion.isUnattended);
        return;
    }

    message = DiskStoreMessages::FormatMountFailureMessage (completion.path, completion.diagnosis);

    //  A tool that asked is told why instead; the dialog would sit behind the
    //  window the user is looking at.
    if (replyTo != nullptr)
    {
        SendIntentReply (replyTo, IntentReplyTracker::MakeInsertReply (completion.result,
                                                                       TextEncoding::WideToNarrow (message)));
        return;
    }

    //  A same-file remount whose save failure was already reported for this
    //  mount isn't reported a second time.
    if (completion.diagnosis.ShouldReport() && completion.isUnattended)
    {
        m_shell.m_chrome->PostNotice (message);
    }
    else if (completion.diagnosis.ShouldReport())
    {
        EhmNotifyUser (message.c_str());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::SendIntentReply
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::SendIntentReply (HWND target, const Win32IntentChannel::Reply & reply)
{
    bool  delivered = Win32IntentChannel::SendTo (target, m_shell.m_hwnd, Win32IntentChannel::GetReplyMessageId(),
                                                  Win32IntentChannel::EncodeReply (reply));



    IGNORE_RETURN_VALUE (delivered, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::PostIntentReply
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::PostIntentReply (HWND target, const Win32IntentChannel::Reply & reply)
{
    IntentReplyPost *  carried = new (std::nothrow) IntentReplyPost();



    if (carried == nullptr)
    {
        return;
    }

    carried->target = target;
    carried->reply  = reply;

    if (m_shell.m_hwnd == nullptr || !PostMessageW (m_shell.m_hwnd, (UINT) AppMessage::ShellIntentReply, 0, (LPARAM) carried))
    {
        delete carried;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::RecordKnownFolder
//
//  Best effort: a mount that worked is not undone because the list could not
//  be written.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::RecordKnownFolder (const std::string & imagePath)
{
    Win32FileSystem   fsKnown;
    KnownFolderStore  store (fsKnown, AssetBootstrap::GetAssetBaseDirectory().wstring());
    std::wstring      folder  = fs::path (imagePath).parent_path().wstring();
    int64_t           nowUnix = (int64_t) std::chrono::duration_cast<std::chrono::seconds> (
                                    std::chrono::system_clock::now().time_since_epoch()).count();
    HRESULT           hr      = S_OK;



    BAIL_OUT_IF (folder.empty(), S_OK);

    hr = store.Append (folder, nowUnix);
    IGNORE_RETURN_VALUE (hr, S_OK);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::InstallIntentReplies
//
//  A reload a tool asked for is decided on the thread that owns disk writes;
//  the answer is composed there and posted to the UI thread to be sent.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::InstallIntentReplies()
{
    m_shell.m_machine.GetDiskStore().SetDecisionSink ([this] (const std::string & path, ChangeAction action,
                                                              bool guestCopyPreserved, const std::string & preservedPath)
    {
        HWND                       replyTo = nullptr;
        Win32IntentChannel::Reply  reply;

        if (!m_intentReplies.TryTakeReload (path, replyTo) || replyTo == nullptr)
        {
            return;
        }

        if (IntentReplyTracker::TryMakeReloadReply (action, guestCopyPreserved, preservedPath, reply))
        {
            PostIntentReply (replyTo, reply);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Eject  (IDriveCommandSink)
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::Eject (int slot, int drive)
{
    m_diskManager->Eject (slot, drive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::MountInDeskDrive
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellDisks::MountInDeskDrive (const DeskDrive & drive, const std::wstring & path)
{
    HRESULT  hr = S_OK;



    if (DeskDrivePlan::IsMainDiskII (drive))
    {
        hr = Mount (drive.slot, drive.drive, path);
        CHR (hr);
    }
    else
    {
        MountCardFloppy (drive.slot, drive.drive, path);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::EjectDeskDrive
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::EjectDeskDrive (const DeskDrive & drive)
{
    if (DeskDrivePlan::IsMainDiskII (drive))
    {
        Eject (drive.slot, drive.drive);
    }
    else
    {
        m_diskManager->EjectCardFloppy (drive.slot, drive.drive);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::MountCardFloppy
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::MountCardFloppy (int slot, int drive, const std::wstring & path)
{
    m_diskManager->MountCardFloppy (slot, drive, path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::GetHistorySlot
//
////////////////////////////////////////////////////////////////////////////////

int ShellDisks::GetHistorySlot (FloppyMedium medium, int slot)
{
    return (medium == FloppyMedium::ThreePointFiveInch) ? slot + DiskBayTable::kSlotCount : slot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::GetDoorNowMs
//
//  The time base MUST match DiskManager::GetNowMs (steady_clock ms):
//  TickDoorAnimation diffs the current frame time against
//  animationStartTimeMs.
//
////////////////////////////////////////////////////////////////////////////////

int64_t ShellDisks::GetDoorNowMs()
{
    return (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::steady_clock::now().time_since_epoch()).count();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::BrowseForDisk
//
//  Opens the drive's picker, or brings it to the front when it is open.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::BrowseForDisk (int drive)
{
    if (drive >= 0 && drive < (int) m_driveWidgetState.size())
    {
        m_shell.m_drivePickers->OpenForDiskII (drive);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::OpenDoorForPicker
//
//  The door opens while the drive's picker is open. An empty drive rests
//  with its door already open, so StartDoorTransition does nothing there.
//  The picker is not modal, so the message loop draws the animation.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::OpenDoorForPicker (int drive)
{
    if (drive < 0 || drive >= (int) m_driveWidgetState.size())
    {
        return;
    }

    m_driveWidgetState[drive].StartDoorTransition (DriveWidgetState::Door::Opening, GetDoorNowMs());
    m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::RestoreDoorAfterPicker
//
//  After an insert the door is left alone: the queued mount completes on
//  the CPU thread and BeginInsert runs the close. With nothing inserted the
//  door follows the mount state: a mounted drive closes back, and an empty
//  drive rests open, as a real Disk II does.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::RestoreDoorAfterPicker (int drive, bool isInserted)
{
    if (drive < 0 || drive >= (int) m_driveWidgetState.size())
    {
        return;
    }

    if (!isInserted && m_driveWidgetState[drive].IsMounted())
    {
        m_driveWidgetState[drive].StartDoorTransition (DriveWidgetState::Door::Closing, GetDoorNowMs());
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::ShowSalvageDialog
//
//  Shows a dialog whose body is a caller-built panel instead of wrapped text
//  runs. The salvage dialog needs a figures table and a warning banner, and
//  neither survives being expressed as a string: a table spaced with padding
//  characters comes apart at any font or DPI other than the author's.
//
//  Wider than the standard dialog because the table has three columns.
//
////////////////////////////////////////////////////////////////////////////////

int ShellDisks::ShowSalvageDialog (const DialogDefinition             &  def,
                                   std::unique_ptr<SalvageDialogContent>  content)
{
    constexpr int  s_kDialogWidthDip  = 520;
    constexpr int  s_kChromeHeightDip = 108;   // caption + content pad*2 + button row
    constexpr int  s_kMinHeightDip    = 160;
    constexpr int  s_kMaxHeightDip    = 620;



    MessageDialog                       dlg;
    DxuiWindow::CreateParams            params;
    std::vector<MessageDialog::Button>  buttons;
    HRESULT                             hr        = S_OK;
    int                                 heightDip = 0;
    int                                 result    = -1;



    CBRAEx (content != nullptr, E_INVALIDARG);

    // The panel measures itself once laid out; until then its preferred
    // height is the estimate it reported for the width we are about to give
    // it, which is why the width is fixed above rather than derived.
    heightDip = std::clamp (s_kChromeHeightDip + content->GetPreferredHeightDip(),
                            s_kMinHeightDip,
                            s_kMaxHeightDip);

    for (const DialogButton & button : def.buttons)
    {
        buttons.push_back ({ button.label, button.resultCode, button.isDefault, button.isCancel });
    }

    dlg.Configure (std::move (content), std::move (buttons), def.closeBoxResult.value_or (-1));

    params.title                    = def.title;
    params.hInstance                = m_shell.m_hInstance;
    params.ownerHwnd                = m_shell.m_hwnd;
    params.initialSizeDip           = { s_kDialogWidthDip, heightDip };
    params.resizable                = false;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;

    // Centered on the emulator window rather than on the OS cascade, which
    // ignores the owner. A dialog asking what to do about the disk in the
    // machine belongs over the machine, not wherever the cascade reached.
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = dlg.Create (params);
    CHRA (hr);

    dlg.SetTheme (&m_shell.m_chrome->GetTheme());

    result = dlg.TranslateResult (dlg.ShowModalDialog (dlg.GetDefaultCommandId()));

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::IsSalvageOffered
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDisks::IsSalvageOffered (int slot, int drive)
{
    // Reads the verdict reached at mount rather than re-deriving it. This runs
    // from the menu's enable query, so it runs on every draw of that menu:
    // assessing here cost 11 ms for an ordinary disk and 154 ms for a
    // copy-protected one, per drive, on the UI thread.
    const BayStatus &  bay = m_shell.GetShownDriveStatus().GetBay (slot, drive);



    return bay.isMounted && bay.isSalvageOffered;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::RunSalvageFlow
//
//  Starts the salvage of a drive's disk. The CPU thread, which owns the disk
//  store, assesses the disk and posts the offer to the window. The payload is
//  a second Disk II card's slot, empty for the main card.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::RunSalvageFlow (int slot, int drive)
{
    m_shell.PostCommand (DiskDriveCommands::GetCommand (DiskDriveCommands::Kind::Salvage, drive), (slot == 6) ? std::string() : std::to_string (slot));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::ShowSalvageOffer
//
//  The assessment the CPU thread made, shown before anything is written: a
//  lossy copy is the user's decision to make with the numbers in front of
//  them, not one to learn about afterwards. On Salvage the write goes back to
//  the CPU thread with the media id, so it writes nothing if the drive has
//  another disk by then.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::ShowSalvageOffer (const SalvageOffer & offer)
{
    const SalvageAssessment               & assessment  = offer.assessment;
    DialogDefinition                        def;
    std::unique_ptr<SalvageDialogContent>   content;
    HRESULT                                 hr          = S_OK;
    int                                     choice      = 0;
    bool                                    isConfirmed = false;
    std::wstring                            sourcePath  = fs::path (assessment.sourcePath).wstring();
    std::wstring                            destName    = fs::path (assessment.suggestedPath).filename().wstring();



    content = std::make_unique<SalvageDialogContent>();
    content->SetAssessment (sourcePath, destName, assessment);

    def.title = L"Salvage readable sectors";
    def.buttons.push_back (DialogButton { L"Salvage", 1, true,  false, false });
    def.buttons.push_back (DialogButton { L"Cancel",  0, false, true,  false });

    choice      = ShowSalvageDialog (def, std::move (content));
    isConfirmed = choice == 1;
    BAIL_OUT_IF (!isConfirmed, S_OK);

    m_shell.PostCommand (IDM_DISK_SALVAGE_WRITE,
                         std::format ("{} {} {} {}", offer.slot, offer.drive, assessment.mediaId, assessment.suggestedPath));

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::FormatSalvageError
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ShellDisks::FormatSalvageError (const SalvageOutcome & outcome)
{
    std::wstring  body;



    if (outcome.hr == HRESULT_FROM_WIN32 (ERROR_MEDIA_CHANGED))
    {
        body = L"Casso did not write the salvaged copy, because the disk in drive " +
               std::to_wstring (outcome.drive + 1) + L" changed after it was assessed. "
               L"Salvage again to copy the disk now in the drive.";
    }
    else
    {
        body = fs::path (outcome.path).wstring() + L"\n\n"
               L"The original disk image was not changed.\n\n" +
               WindowCommandManager::FormatSystemError (outcome.hr);
    }

    return body;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::ShowSalvageOutcome
//
//  The result of writing the copy: why nothing was written, or the counts and
//  then the offer to insert the copy. The insert is posted like any other, so
//  the CPU thread mounts it and it is journaled and confirmed behind live.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::ShowSalvageOutcome (const SalvageOutcome & outcome)
{
    DialogDefinition  def;
    HRESULT           hr        = S_OK;
    HRESULT           hrInsert  = S_OK;
    int               choice    = 0;
    bool              isWritten = SUCCEEDED (outcome.hr);
    bool              isInsert  = false;
    std::wstring      copyPath  = fs::path (outcome.path).wstring();
    std::wstring      body;



    if (!isWritten)
    {
        def.title = s_kpszSalvageFailed;
        def.icon  = DialogIcon::Error;
        def.body.push_back (DialogTextRun { FormatSalvageError (outcome), false, std::wstring() });
        def.buttons.push_back (DialogButton { L"OK", 0, true, true, false });

        m_shell.ShowModalDialog (def);
    }

    BAIL_OUT_IF (!isWritten, S_OK);

    // Result first, then the question: the counts are what happened, not part
    // of the prompt.
    body = L"Salvaged copy written to:\n\n" + copyPath + L"\n\n" +
           std::to_wstring (outcome.report.sectorsRecovered) + L" sectors recovered, " +
           std::to_wstring (outcome.report.sectorsLost) + L" lost. The original disk "
           L"image was not changed.\n\n"
           L"Insert the salvaged copy into drive " + std::to_wstring (outcome.drive + 1) + L"?";

    def.title = L"Salvage complete";
    def.body.push_back (DialogTextRun { body, false, std::wstring() });
    def.buttons.push_back (DialogButton { L"Insert",  1, true,  false, false });
    def.buttons.push_back (DialogButton { L"Not now", 0, false, true,  false });

    choice   = m_shell.ShowModalDialog (def);
    isInsert = choice == 1;
    BAIL_OUT_IF (!isInsert, S_OK);

    hrInsert = InsertSalvagedCopy (*m_diskManager, outcome.slot, outcome.drive, outcome.path);
    IGNORE_RETURN_VALUE (hrInsert, S_OK);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::InsertSalvagedCopy
//
//  Puts the salvaged copy into the drive through the ordinary insert command,
//  so the CPU thread mounts it, and the insert is journaled and confirmed
//  behind live like any other.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellDisks::InsertSalvagedCopy (DiskManager & disks, int slot, int drive, const std::string & path)
{
    HRESULT  hr = S_OK;



    hr = disks.Mount (slot, drive, fs::path (path).wstring());
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::ReportDamagedMount
//
//  The damage report, with salvage offered inline so the dialog is not a dead
//  end. Reached after every mount; silent unless the image failed its stored
//  checksum or has tracks that could not be read from the file.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::ReportDamagedMount (int slot, int drive, const BayStatus & bay, bool isUnattended)
{
    DialogDefinition  def;
    int               choice = 0;



    if (!bay.isMounted || !bay.writeProtect.IsDamaged())
    {
        return;
    }

    if (isUnattended)
    {
        m_shell.m_chrome->PostNotice (DamagedMountReport::FormatBody (bay.writeProtect, fs::path (bay.path).filename().wstring()));
        return;
    }

    def.title = L"Disk image is damaged";
    def.icon  = DialogIcon::Warning;
    // The sentence leads and the path follows it: naming the file before
    // saying anything about it makes the reader hold a path in mind with no
    // reason to yet.
    def.body.push_back (DialogTextRun {
        DamagedMountReport::FormatBody (bay.writeProtect, fs::path (bay.path).filename().wstring()),
        false, std::wstring() });

    if (bay.isSalvageOffered)
    {
        def.buttons.push_back (DialogButton { L"Salvage readable sectors...", 1,
                                              false, false, false });
    }

    def.buttons.push_back (DialogButton { L"OK", 0, true, true, false });

    choice = m_shell.ShowModalDialog (def);

    if (choice == 1)
    {
        RunSalvageFlow (slot, drive);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::IsWriteProtectToggleOffered
//
//  Whether the Disk menu should offer the write-protect toggle for a drive.
//  Reads the bay in the window frame's drive status, then defers to the pure
//  predicate so the rule itself stays testable without a mounted store.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDisks::IsWriteProtectToggleOffered (int slot, int drive)
{
    const BayStatus &  bay = m_shell.GetShownDriveStatus().GetBay (slot, drive);



    return bay.isMounted && ShouldEnableWriteProtectMenuItem (true, bay.writeProtect);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::ApplyMachinePrefs
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::ApplyMachinePrefs (const JsonValue & uiPrefs)
{
    HRESULT            hrOpt        = S_OK;
    bool               fastFloppies = true;
    const JsonValue  * saved        = nullptr;



    hrOpt = uiPrefs.GetBool ("fastFloppyLoading", fastFloppies);
    IGNORE_RETURN_VALUE (hrOpt, S_OK);
    SetFastFloppyLoading (fastFloppies);

    hrOpt = uiPrefs.GetArray ("writeProtect", saved);
    IGNORE_RETURN_VALUE (hrOpt, S_OK);

    for (size_t drive = 0; drive < m_userWriteProtect.size(); drive++)
    {
        bool  hasDisk     = !m_shell.m_machine.GetDiskStore().GetSourcePath (6, (int) drive).empty();
        bool  isProtected = hasDisk && m_userWriteProtect[drive];


        if (saved != nullptr && drive < saved->GetArraySize())
        {
            const JsonValue  & entry = saved->GetArrayElement (drive);

            isProtected = isProtected || (entry.GetType() == JsonType::Bool && entry.GetBool());
        }

        m_userWriteProtect[drive] = isProtected;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetDriveUserWriteProtect
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::SetDriveUserWriteProtect (int drive, bool wp)
{
    HRESULT           hr          = S_OK;
    DiskImageStore  & store       = m_shell.m_machine.GetDiskStore();
    bool              isValid     = drive >= 0 && drive < (int) m_userWriteProtect.size();
    bool              isUnchanged = false;
    bool              isLive      = false;



    CBR (isValid);

    //  Settings sends both drives' values on every apply, changed or not, so
    //  a value equal to the drive's setting changes nothing and raises no
    //  notice, behind live or not.
    isUnchanged = m_userWriteProtect[(size_t) drive] == wp;
    BAIL_OUT_IF (isUnchanged, S_OK);

    //  A command that arrives on this thread behind live changes nothing.
    isLive = !store.IsFlushHeld() && !store.IsReplaying();
    CBRFEx (isLive, HRESULT_FROM_WIN32 (ERROR_INVALID_STATE),
            EhmNotifyUser (DiskStoreMessages::FormatBehindLiveWriteProtectMessage (drive).c_str()));

    // Applied to whatever is mounted right now so the toggle takes effect
    // without a remount; a later mount re-applies the standing preference
    // via DiskManager::MountFloppy. A protect saves the disk first, on
    // the store's I/O queue.
    //
    //  Stored only once the drive has it, in the completion, so after a
    //  declined protect the next mount does not apply a protection the save
    //  never got, and the next apply that sends a protect saves again.
    store.SetUserWriteProtect (6, drive, wp, [this, drive, wp] (HRESULT hrSet)
    {
        if (SUCCEEDED (hrSet))
        {
            m_userWriteProtect[(size_t) drive] = wp;
        }
    });

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::InstallChangeReporting
//
//  Gives the image store the two ways it has of reaching the user.
//
//  BOTH BOUNCE TO THE UI THREAD, because both are called from the thread that
//  owns disk writes -- the store decides there, at a moment with nothing in
//  flight -- and neither a panel-tree edit nor a modal may be built from it.
//
//  NEITHER SINK DECIDES ANYTHING. What to say, which answers exist and what
//  each one means all arrive composed; the shell shows them and reports which
//  was chosen.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::InstallChangeReporting()
{
    m_shell.m_machine.GetDiskStore().SetChangeReportSink ([this] (int slot, int drive, const ChangePrompt & prompt)
    {
        ChangeNotice *  carried = new ChangeNotice { slot, drive, prompt };

        if (m_shell.m_hwnd == nullptr ||
            !PostMessageW (m_shell.m_hwnd, (UINT) AppMessage::ShellChangeReport, 0, (LPARAM) carried))
        {
            delete carried;
        }
    });

    //  THE POST IS THE DELIVERY, so whether it succeeded is what the store is
    //  told. This sink is installed before the window exists and posting can
    //  fail on a full queue, and a bay left believing a question is on screen
    //  that nobody ever saw is a bay nothing acts on again until it is ejected.
    //  No message or command is handled once Casso is closing, so the store then
    //  saves the disk with no question.
    m_shell.m_machine.GetDiskStore().SetAskSink ([this] (int slot, int drive, const ChangePrompt & prompt) -> bool
    {
        ChangeNotice *  carried = nullptr;
        ChangeAction    safe    = prompt.answers.empty() ? ChangeAction::Ignore : prompt.answers[prompt.safeAnswer].action;

        if (!m_shell.m_cpuManager.IsRunning())
        {
            return false;
        }

        //  The machine has the state's disk, and no dialog opens after a
        //  debugger client's load. A disk whose file is gone has no answer
        //  without a file picker. It is in memory until it is ejected or
        //  Casso closes, and either one saves it to a new file.
        if (m_isClientLoad && prompt.found == ChangeFound::OnStateLoad && safe == ChangeAction::PreserveCopy)
        {
            m_shell.m_chrome->PostNotice (prompt.message);
            return true;
        }

        if (m_isClientLoad && prompt.found == ChangeFound::OnStateLoad)
        {
            m_shell.m_cpuManager.PostCommand (IDM_DISK_RESOLVE_CHANGE, std::format ("{} {} {} {} ", slot, drive, (int) safe, prompt.questionId), true);
            return true;
        }

        if (m_shell.IsUnattended())
        {
            return false;
        }

        carried = new ChangeNotice { slot, drive, prompt };

        if (m_shell.m_hwnd == nullptr ||
            !PostMessageW (m_shell.m_hwnd, (UINT) AppMessage::ShellChangeAsk, 0, (LPARAM) carried))
        {
            delete carried;

            return false;
        }

        return true;
    });

    m_shell.m_machine.GetDiskStore().SetQuestionOverSink ([this] (int slot, int drive)
    {
        PostHardDiskChange (AppMessage::ShellHardDiskLost, HardDiskImageChange { slot, drive, std::string(), false, false, true });
    });

    //  THE LAST-CHANCE ROUTE, and the only one the store has once the message
    //  loop has gone. It runs on this thread, inside the apartment OleInitialize
    //  set up, so the picker works exactly as it does from a question -- and
    //  unlike a question, this returns the answer rather than posting for it.
    m_shell.m_machine.GetDiskStore().SetRescueSink ([this] (const std::string & imagePath,
                                               std::string & outPath) -> bool
    {
        std::wstring  chosen;

        if (!AskWhereToSaveLostDisk (imagePath, std::string(), chosen))
        {
            return false;
        }

        outPath = fs::path (chosen).string();

        return true;
    });

    m_changeBanner.SetSeverity (DxuiInfoBar::Severity::Info);
    m_changeBanner.SetVisible  (false);

    //  EVERY BUTTON ON THE STRIP DISMISSES IT. A notice's buttons do nothing
    //  more. The buttons for a disk that is only in memory, such as Save as,
    //  run m_changeBannerAction after the strip closes. Dismissing it and its
    //  countdown running out are the same thing. Another disk's notice is next.
    m_changeBanner.SetOnAction ([this] (size_t index)
    {
        std::function<void(size_t)>  action = m_changeBannerAction;



        HideChangeBanner();

        if (action)
        {
            action (index);
        }

        ShowLostImage();
    });

    m_changeBanner.SetOnDismiss ([this] ()
    {
        LostImageQueue::Image  lost;



        if (m_isLostImageShown)
        {
            lost = m_lostImages.GetFirst();
            m_lostImages.RemoveExact (lost);

            if (lost.isDiskIi)
            {
                PostChangeAnswer (ChangeNotice { lost.slot, lost.drive, lost.prompt }, ChangeAction::Ignore, std::string());
            }
            else if (lost.lostId != 0)
            {
                m_shell.PostCommand (IDM_DISK_SAVE_LOST, std::to_string (lost.lostId));
            }
        }

        HideChangeBanner();
        ShowLostImage();
    });

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::ShowChangeBanner
//
//  Raises the non-modal notice over the running machine.
//
//  NOTHING IN THE TREE HOSTED ONE BEFORE. The banner appears inside dialogs and
//  on a settings page; over a running machine it has to be positioned against
//  the emulator viewport and left there, which is what this does.
//
//  A NOTICE WITH NOTHING TO OFFER IS NOT SHOWN. The restart-already-happened
//  report carries no action, and a strip that only says what already occurred
//  would sit over the picture until dismissed for no gain.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::ShowChangeBanner (const ChangeNotice & notice)
{
    std::vector<std::wstring>  labels;
    bool                       dismissible = false;
    size_t                     i           = 0;



    //  The Ignore answer is the strip's close box; a dialog built from the
    //  same prompt has it as a button.
    for (i = 0; i < notice.prompt.answers.size(); i++)
    {
        if (notice.prompt.answers[i].action == ChangeAction::Ignore)
        {
            dismissible = true;
        }
        else
        {
            labels.push_back (notice.prompt.answers[i].label);
        }
    }

    m_changeBanner.SetText        (notice.prompt.message);
    m_changeBanner.SetActions     (labels);
    m_changeBanner.SetDismissible (dismissible);

    m_changeBannerAction = nullptr;
    m_isLostImageShown   = false;

    //  RE-ARMED ON EVERY CHANGE, not only the first. A later change re-words
    //  the strip already on screen, and a countdown left running from the
    //  previous one would take the new wording away early.
    m_changeBannerHideAtMs = notice.prompt.selfDismisses
                                 ? (ChangeBannerNowMs() + s_kChangeBannerHoldMs)
                                 : 0;
    m_changeBannerTickMs   = ChangeBannerNowMs();

    //  Replaced rather than stacked: a standing report absorbs later changes,
    //  so a second one re-words the strip already on screen.
    m_changeBanner.SetVisible (!labels.empty() || dismissible);

    //  The band just changed height, so everything below it moves and the
    //  picture is rescaled into what is left. Nothing here positions the
    //  notice: the dock does, and this is the pass that runs it.
    m_shell.m_chrome->ReflowChromeForChangeBand();

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::GetChangeBandThicknessPx
//
//  How tall the notice's band is.
//
//  ZERO WHEN NOTHING IS BEING REPORTED, which is what makes this cost the
//  ordinary session nothing: the dock hands the Fill center the whole space and
//  every other band lands where it always did.
//
//  MEASURED AGAINST THE CLIENT WIDTH, because that is the width the band gets.
//  Measuring against the emulator viewport is what put the text off the screen:
//  the picture keeps its own aspect and can be wider than the window it is in.
//
////////////////////////////////////////////////////////////////////////////////

int ShellDisks::GetChangeBandThicknessPx (int clientWidthPx) const
{
    float  height = 0.0f;



    if (!m_changeBanner.IsVisible() || clientWidthPx <= 0)
    {
        return 0;
    }

    height = m_changeBanner.GetPreferredHeightPx ((float) clientWidthPx, m_shell.m_scaler);

    return (int) height;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::LayoutChangeBanner
//
//  Lays the notice into the band the dock gave it.
//
//  IT TAKES THE BAND'S BOUNDS RATHER THAN COMPUTING ITS OWN. The band is the
//  chrome dock's, and the shell hands its bounds in. The band already
//  spans the client and already has the height this asked for, so anything
//  computed here a second time would be a second answer to a settled question.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::LayoutChangeBanner (const RECT & bandBounds)
{
    if (!m_changeBanner.IsVisible() || bandBounds.right <= bandBounds.left)
    {
        return;
    }

    m_changeBanner.Layout (bandBounds, m_shell.m_scaler);

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::AskAboutChange
//
//  Puts the store's question to the user.
//
//  THE TEXT AND THE ANSWERS COME FROM CORE. This builds a dialog out of them
//  and nothing else -- it does not decide which answers exist, what they say,
//  or what any of them means.
//
//  A question for the infobar goes in its queue. A dialog about the same drive
//  takes the infobar's place.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::AskAboutChange (const ChangeNotice & notice)
{
    DialogDefinition  def;
    size_t            i          = 0;
    int               choice     = 0;
    ChangeAction      chosen     = ChangeAction::Ignore;
    std::string       saveTarget;



    if (notice.prompt.answers.empty())
    {
        return;
    }

    if (notice.prompt.isInfobar)
    {
        m_lostImages.Add ({ false, notice.slot, notice.drive, notice.prompt.imagePath, false, true, notice.prompt });
        ShowLostImage();
        return;
    }

    RemoveLostImage (false, notice.slot, notice.drive, true);

    def.title = notice.prompt.title;
    def.icon  = DialogIcon::Warning;
    def.body.push_back (DialogTextRun { notice.prompt.message, false, std::wstring() });

    for (i = 0; i < notice.prompt.answers.size(); i++)
    {
        bool  isSafe = (i == notice.prompt.safeAnswer);

        //  THE PROMPT CARRIES THE INDEX OF ITS OWN SAFE ANSWER, and that is
        //  the default and the close-box result: dismissing a question about a
        //  disk must not cost the user anything. Which answer that is differs
        //  by question, and taking it to be the last one threw away a disk that
        //  had no file left to go back to.
        def.buttons.push_back (DialogButton { notice.prompt.answers[i].label,
                                              (int) i, isSafe, isSafe, false });
    }

    def.closeBoxResult = (int) notice.prompt.safeAnswer;

    //  THE QUESTION STANDS UNTIL IT IS ANSWERED. Saving needs a destination,
    //  and only this thread can ask for one; but a picker the user backs out of
    //  is not an answer to the question. It used to be taken as declining --
    //  which on the lost-file notice is Discard, so cancelling a file dialog
    //  threw the disk away. Now it returns to the question, and only a
    //  completed save or an explicit other answer closes it.
    for (;;)
    {
        std::wstring  savePath;

        choice = m_shell.ShowModalDialog (def);

        if (choice < 0 || choice >= (int) notice.prompt.answers.size())
        {
            choice = (int) notice.prompt.safeAnswer;
        }

        chosen = notice.prompt.answers[choice].action;

        if (chosen != ChangeAction::PreserveCopy)
        {
            break;
        }

        if (AskWhereToSaveLostDisk (notice.prompt.imagePath,
                                    notice.prompt.suggestedSavePath,
                                    savePath))
        {
            saveTarget = fs::path (savePath).string();
            break;
        }
    }

    PostChangeAnswer (notice, chosen, saveTarget);

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::PostChangeAnswer
//
//  THE ANSWER GOES BACK BY COMMAND. It can swap an image, which happens on the
//  thread that owns disk writes, as every other mount does.
//
//  The path can contain spaces, so it goes last. With the question's id, the
//  answer is dropped when that question is over by then.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::PostChangeAnswer (const ChangeNotice & notice, ChangeAction chosen, const std::string & saveTarget)
{
    m_shell.PostCommand (IDM_DISK_RESOLVE_CHANGE,
                         std::format ("{} {} {} {} {}", notice.slot, notice.drive,
                                      (int) chosen, notice.prompt.questionId, saveTarget));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::AskWhereToSaveLostDisk
//
//  Where to put the contents of a disk whose file has gone.
//
//  SEEDED WITH THE TIMESTAMPED PRESERVED NAME, in the folder the disk came
//  from -- `work.20260831-004512-01.dsk`, the same shape every other preserved
//  version gets. It used to offer the ORIGINAL name, which is wrong twice: it
//  invites the user to recreate the very file they deleted, and it makes this
//  the one rescue in the feature whose result cannot be told from an ordinary
//  disk by looking at the folder.
//
//  THEY CAN STILL TYPE ANYTHING. This is the default, not the rule.
//
//  A QUESTION'S SUGGESTED PATH TAKES THE PLACE OF THAT NAME. A disk whose
//  format cannot store its writes is saved as WOZ, so its question suggests a
//  .woz name, and the filter lists *.woz first.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDisks::AskWhereToSaveLostDisk (const std::string & imagePath,
                                         const std::string & suggestedPath,
                                         std::wstring      & outPath,
                                         LostDiskKind        kind)
{
    HRESULT         hr          = S_OK;
    FileDialogSpec  spec;
    fs::path        original    (imagePath);
    fs::path        suggested   (suggestedPath);
    fs::path        chosen;
    bool            picked      = false;
    bool            isKnownType = true;
    bool            isWoz       = _wcsicmp (suggested.extension().c_str(), L".woz") == 0;
    std::wstring    ext         = original.extension().wstring();



    std::transform (ext.begin(), ext.end(), ext.begin(), [] (wchar_t c) { return (wchar_t) towlower (c); });

    //  Blocks are saved in ProDOS order, whatever the file was.
    if (kind == LostDiskKind::HardDisk)
    {
        spec.filters = { FileDialogFilter { L"Hard disk image", L"*.po;*.hdv" } };
        isKnownType  = ext == L".po" || ext == L".hdv";
    }
    else if (kind == LostDiskKind::Floppy35)
    {
        isKnownType  = ext == L".po" || ext == L".woz";
        spec.filters = { FileDialogFilter { L"Disk image", ext == L".woz" ? L"*.woz" : L"*.po" } };
    }
    else
    {
        spec.filters = { FileDialogFilter { L"Disk image", isWoz ? L"*.woz;*.dsk;*.do;*.po" : L"*.dsk;*.do;*.po;*.woz" } };
    }

    spec.initialFolder = original.parent_path();

    //  The picker while the machine runs. This is also the last-chance route
    //  at shutdown, after the message loop has gone, where only Windows'
    //  dialog can open.
    spec.content       = m_shell.m_cpuManager.IsRunning() ? FileDialogContent::Images : FileDialogContent::Any;

    if (!suggested.filename().empty())
    {
        spec.initialFolder   = suggested.parent_path();
        spec.defaultFileName = suggested.filename().wstring();
    }
    else if (!original.filename().empty())
    {
        std::string  suggested = PreservedCopy::MakePath (
                                     imagePath,
                                     PreservedCopy::MakeStamp (time (nullptr)),
                                     0);

        spec.defaultFileName = fs::path (suggested).filename().wstring();

        if (!isKnownType)
        {
            spec.defaultFileName = fs::path (suggested).replace_extension (L".po").filename().wstring();
        }
    }

    //  A cancelled dialog is not a problem, and leaves through the same exit
    //  as a failure: with nothing chosen.
    hr = m_shell.m_hostDialogs.PickFileToSave (m_shell.m_hwnd, spec, chosen, picked);

    if (SUCCEEDED (hr) && picked)
    {
        outPath = chosen.wstring();
    }

    return SUCCEEDED (hr) && picked;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::HideChangeBanner
//
//  Closes the change band and gives its height back to the picture.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::HideChangeBanner()
{
    m_changeBanner.SetVisible (false);
    m_changeBannerHideAtMs = 0;
    m_isLostImageShown     = false;

    m_shell.m_chrome->ReflowChromeForChangeBand();

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::ExpireChangeBannerIfDue
//
//  Closes the band once its time is up.
//
//  KEYBOARD FOCUS SUSPENDS THE COUNTDOWN as the pointer does.
//
//  HOVERING SUSPENDS THE COUNTDOWN RATHER THAN RESTARTING IT. Brushing across
//  the strip on the way to something else should not buy it another thirty
//  seconds, and reading it should not be interrupted. Moving the deadline
//  along with the clock while the pointer is on it does both.
//
//  DRIVEN OFF THE UI FRAME rather than a timer, because the band is only worth
//  taking away while there are frames to draw it in.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::ExpireChangeBannerIfDue()
{
    int64_t  now     = ChangeBannerNowMs();
    int64_t  elapsed = now - m_changeBannerTickMs;
    POINT    cursor  = {};
    RECT     bounds  = {};
    bool     hovered = false;



    m_changeBannerTickMs = now;

    if (m_changeBannerHideAtMs == 0 || !m_changeBanner.IsVisible())
    {
        return;
    }

    bounds = m_changeBanner.GetBounds();

    if (GetCursorPos (&cursor) && ScreenToClient (m_shell.m_hwnd, &cursor))
    {
        hovered = (cursor.x >= bounds.left && cursor.x < bounds.right
                && cursor.y >= bounds.top  && cursor.y < bounds.bottom);
    }

    if (hovered || m_changeBanner.GetFocusStop() >= 0)
    {
        m_changeBannerHideAtMs += elapsed;
        return;
    }

    if (now >= m_changeBannerHideAtMs)
    {
        HideChangeBanner();
        ShowLostImage();
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::OfferMouseToChangeBanner
//
//  Hands the message bar a mouse event.
//
//  IT HAS TO BE OFFERED EXPLICITLY. This shell hit-tests its chrome by name --
//  the toolbar, the joystick selector, the //c switch strip -- rather than
//  walking the host's panel tree, so a control that nobody asks is a control
//  that is painted and never pressed. Measured exactly that way: the bar drew
//  correctly, and its Dismiss did nothing.
//
//  ONLY WHILE IT IS UP, and only inside it. The band collapses to nothing when
//  no notice is showing, so there is nothing to hit the rest of the time.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDisks::OfferMouseToChangeBanner (DxuiMouseEventKind kind, int x, int y)
{
    RECT             bounds = m_changeBanner.GetBounds();
    DxuiMouseEvent   ev     = {};
    bool             inside = false;



    if (!m_changeBanner.IsVisible())
    {
        return false;
    }

    inside = (x >= bounds.left && x < bounds.right
           && y >= bounds.top  && y < bounds.bottom);

    if (!inside)
    {
        return false;
    }

    ev.kind        = kind;
    ev.button      = DxuiMouseButton::Left;
    ev.positionDip = POINT { x, y };

    return m_changeBanner.OnMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::IsSecondDriveOffered
//
//  Whether this machine has anywhere to plug a second drive: the //c's disk
//  port, or the second connector of an enabled Disk ][ card.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDisks::IsSecondDriveOffered() const
{
    const MachineConfig  & config = m_shell.m_machine.GetConfig();



    if (config.systemRom.romBankSize != 0)
    {
        return MachineHasBuiltInDrive();
    }

    for (const SlotConfig & slot : config.slots)
    {
        if (slot.enabled && slot.device == kpszDiskIiDevice)
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::ShouldShowExternalDrive
//
//  Whether the second drive is shown, from the layout's copy of the machine.
//  The rule is MachineChromeFacts::ShouldShowExternalDrive.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDisks::ShouldShowExternalDrive() const
{
    return m_shell.GetChromeFacts().ShouldShowExternalDrive();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::GetShownDriveCount
//
////////////////////////////////////////////////////////////////////////////////

int ShellDisks::GetShownDriveCount() const
{
    int  count = ShouldShowExternalDrive() ? kDiskIiPortCount : 1;



    if (GetApple3DriveCount() > 0)
    {
        count = GetApple3DriveCount();
    }

    return std::min (count, (int) m_driveChrome.size());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::HideDriveWidgets
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::HideDriveWidgets (int first)
{
    for (int drive = std::max (first, 0); drive < (int) m_driveChrome.size(); drive++)
    {
        m_driveChrome[(size_t) drive].SetVisible (false);
        m_driveChrome[(size_t) drive].Hide();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::RegisterDriveHitRects
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::RegisterDriveHitRects (DxuiHitTester & hitTester)
{
    for (int drive = 0; drive < GetShownDriveCount(); drive++)
    {
        hitTester.Register (DxuiHitRect { m_driveChrome[(size_t) drive].GetBodyRect(), DxuiHitSlot::Custom, drive });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::MachineHasBuiltInDrive
//
//  Whether the machine's drive is soldered in rather than plugged into a card,
//  which is what decides the drive the desk scene draws, from the layout's
//  copy of the machine.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDisks::MachineHasBuiltInDrive() const
{
    return m_shell.GetChromeFacts().hasBuiltInDrive;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::GetApple3DriveCount
//
////////////////////////////////////////////////////////////////////////////////

int ShellDisks::GetApple3DriveCount() const
{
    return m_shell.GetChromeFacts().apple3Drives;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::GetMenuDrive
//
////////////////////////////////////////////////////////////////////////////////

DiskMenuDrive ShellDisks::GetMenuDrive (int menuDrive) const
{
    const MachineConfig  & config = m_shell.m_machine.GetConfig();



    int  diskIiDrives = (GetApple3DriveCount() > 0) ? GetApple3DriveCount() : Disk2Controller::kDriveCount;



    return DiskMenuRule::Resolve (menuDrive, DiskMenuRule::HasBuiltIn35Drive (config), config.CountDiskPortFloppies(), diskIiDrives);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::GetMenuIndex
//
////////////////////////////////////////////////////////////////////////////////

int ShellDisks::GetMenuIndex (int diskIiDrive) const
{
    int  index = -1;



    for (int menuDrive = 0; menuDrive < DiskBayTable::kDriveCount && index < 0; menuDrive++)
    {
        index = (GetMenuDrive (menuDrive).diskIiDrive == diskIiDrive) ? menuDrive : -1;
    }

    return index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::HasDiskIicDrives
//
//  Whether the machine's 5.25-inch drives are the //c family's, on a disk
//  port, rather than Disk II drives on a card: the //c and the //c Plus.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDisks::HasDiskIicDrives() const
{
    const MachineDefinition *  definition = MachineDefinitions::Find (m_shell.m_machine.GetConfig().machineId);



    return (definition != nullptr && definition->diskPortFloppyCount > 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::GetFloppyModel
//
////////////////////////////////////////////////////////////////////////////////

DeskDriveModel ShellDisks::GetFloppyModel() const
{
    DeskDriveModel  model = DeskDriveModel::DiskII;



    if (HasDiskIicDrives())
    {
        model = DeskDriveModel::Disk2c;
    }
    else if (GetApple3DriveCount() > 0)
    {
        model = DeskDriveModel::Disk3;
    }

    return model;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::ComposeDriveInfoTooltip
//
//  Every presentation's info icon shows the same words, all from the drive's
//  sampled state: the WOZ requirements and the machine they were checked
//  against. The machine's config is not read here, because this runs on a
//  pointer move, outside the machine's lifetime lock, and a machine switch on
//  the CPU thread can be replacing that config at the same moment.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ShellDisks::ComposeDriveInfoTooltip (int drive) const
{
    const DriveWidgetState  & st = m_driveWidgetState[drive];



    return WozCompatibility::ComposeTooltip (st.wozRequirements, st.wozMachine, TextEncoding::Utf8ToWide (st.wozMachineName));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::GetWidgetTooltip
//
//  The Disk II widgets' tooltip at a point, or empty: the info icon's, and
//  one for a write-protected drive. The disk's name is on the widget's label,
//  so there is no tooltip for it. A hidden widget has empty rectangles, so no
//  point is in it.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::GetWidgetTooltip (POINT clientPx, std::wstring & outTip, RECT & outAnchor) const
{
    const DriveWidget  * wpDrive   = nullptr;
    const DriveWidget  * infoDrive = nullptr;



    outTip.clear();
    outAnchor = {};

    for (const DriveWidget & drive : m_driveChrome)
    {
        RECT  outer    = drive.GetOuterRect();
        RECT  iconRect = drive.GetInfoIconRect();

        if (drive.HasWozConflict() && PtInRect (&iconRect, clientPx))
        {
            infoDrive = &drive;
        }
        else if (PtInRect (&outer, clientPx) && drive.IsWriteProtected())
        {
            wpDrive = &drive;
        }
    }

    if (infoDrive != nullptr)
    {
        outAnchor = infoDrive->GetInfoIconRect();
        outTip    = ComposeDriveInfoTooltip (infoDrive->GetDrive());
    }
    else if (wpDrive != nullptr)
    {
        std::wstring  imageName = std::filesystem::path (
            m_shell.GetShownDriveStatus().GetBay (6, wpDrive->GetDrive()).path).filename().wstring();

        outAnchor = wpDrive->GetOuterRect();
        outTip    = ComposeWriteProtectTooltip (wpDrive->GetDrive() + 1, imageName, wpDrive->WriteProtect());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RemountDisks
//
//  A shell that was not initialized, as a test's is, has no disk manager
//  and no disks to remount.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::RemountDisks()
{
    if (m_diskManager != nullptr)
    {
        m_diskManager->RemountDisks();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountDisk
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellDisks::MountDisk (int drive, const std::string & path)
{
    return m_diskManager->MountDiskForCommand (6, drive, path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EjectDisk
//
//  For a debugger client the disk is saved before the eject, and one that
//  can't be saved stays in the drive with a notice and no question. A copy
//  written by that save is reported once the drive is empty.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::EjectDisk (int drive)
{
    constexpr int       kSlot   = 6;
    DiskImageStore    & store   = m_shell.m_machine.GetDiskStore();
    CopyReportDeferral  reports   (store.GetFlusher());
    bool                isLive  = !store.IsFlushHeld() && !store.IsReplaying();
    HRESULT             hrFlush = S_OK;
    MemoryOnly          memory  = MemoryOnly::No;
    std::string         path;



    if (m_shell.m_isUnattended && isLive && store.IsMounted (kSlot, drive))
    {
        path    = store.GetSourcePath (kSlot, drive);
        hrFlush = store.GetFlusher().FlushForClientEject (kSlot, drive);
    }

    if (FAILED (hrFlush))
    {
        memory = store.GetFlusher().GetMemoryOnly (path);

        m_shell.m_chrome->PostNotice (memory != MemoryOnly::No ? OnlyInMemoryText::FormatNotEjected (path, memory)
                                                               : ChangePrompt::FormatNotEjected (path));

        m_diskManager->RestoreDoor (kSlot, drive);
        return;
    }

    m_diskManager->EjectDisk (kSlot, drive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToggleImageWriteProtect
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellDisks::ToggleImageWriteProtect (int slot, int drive)
{
    // On the CPU thread like mount and eject, so the flush never races the
    // drive engine; failures are already reported inside.
    return m_diskManager->ToggleImageWriteProtect (slot, drive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryGetDiskKey
//
//  The disk's path, its file's bytes, their SHA-256, and its loaded image
//  when there is one. A 5.25-inch disk's bytes are its file's as last read or
//  saved, so the hash changes with a save of guest writes and not with the
//  writes themselves. The prefs' real speed list stores the hash, and it must
//  match the file at the next mount, which can be under another path. A
//  3.5-inch disk's bytes are read from its file.
//
//  On the thread with the disk store's token, since it reads the drive.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDisks::TryGetDiskKey (
    FloppyMedium         medium,
    int                  slot,
    int                  drive,
    DiskKey            & outKey)
{
    HRESULT        hr     = S_OK;
    Sony35Drive  * target = nullptr;
    bool           hasKey = false;



    if (medium == FloppyMedium::FiveQuarterInch)
    {
        outKey.image = m_shell.m_machine.GetDiskStore().GetImage (slot, drive);
        hasKey       = outKey.image != nullptr;
        CBR (hasKey);

        outKey.path  = m_shell.m_machine.GetDiskStore().GetSourcePath (slot, drive);
        outKey.bytes = outKey.image->GetSourceBytes();
        hr           = DiskIdentity::ComputeFile (outKey.bytes, outKey.sha256);
        CHR (hr);
    }
    else
    {
        target = m_shell.m_machine.GetStorage().FindFloppy35 (slot, drive);
        hasKey = target != nullptr && target->HasDisk();
        CBR (hasKey);

        outKey.image = target->GetWozImage();
        hasKey       = TryGetFileKey (target->GetImagePath(), outKey);
        CBR (hasKey);
    }

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryGetFileKey
//
//  A 3.5-inch disk's path, its file's bytes and their SHA-256. The drive isn't
//  read, so the UI thread may call this.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDisks::TryGetFileKey (const std::string & path, DiskKey & outKey)
{
    HRESULT  hr = S_OK;



    outKey.path = path;

    hr = m_shell.m_machine.GetStorage().GetBlockMediaFileIo().ReadAllBytes (outKey.path, outKey.bytes);
    CHR (hr);

    hr = DiskIdentity::ComputeFile (outKey.bytes, outKey.sha256);
    CHR (hr);

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsMarkedRealSpeed
//
//  A WOZ file's key takes precedence. Without one, the result comes from
//  the prefs list.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDisks::IsMarkedRealSpeed (const DiskKey & key)
{
    bool  isTagged = false;



    if (WozRealSpeedTag::TryRead (key.bytes, isTagged))
    {
        return isTagged;
    }

    return m_realSpeedDisks.Match (key.path, key.sha256);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteRealSpeedTag
//
//  For a 3.5-inch disk, on the CPU thread, so the write can't race the
//  drive's flush. Sets the key in a writable WOZ file and in the loaded image,
//  so the image's next save writes it too. Any other disk is in the prefs list
//  only.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::WriteRealSpeedTag (
    const std::string  & path,
    DiskImage          & image,
    bool                 isRealSpeed)
{
    HRESULT            hr          = S_OK;
    IDiskFileIo      & io          = m_shell.m_machine.GetStorage().GetBlockMediaFileIo();
    std::vector<Byte>  bytes;
    WozMetadata        meta;
    bool               isWritable  = image.GetSourceFormat() == DiskFormat::Woz && !image.IsWriteProtected();



    CBR (isWritable);

    hr = io.ReadAllBytes (path, bytes);
    CHR (hr);

    hr = WozRealSpeedTag::Write (bytes, isRealSpeed);
    CHR (hr);

    hr = io.WriteAllBytes (path, bytes);
    CHR (hr);

    meta = image.GetWozMetadata();
    hr   = WozRealSpeedTag::CopyCassTo (bytes, meta);
    CHR (hr);

    image.SetWozMetadata (meta);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetDriveRealSpeed
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::SetDriveRealSpeed (
    FloppyMedium  medium,
    int           slot,
    int           drive,
    bool          isRealSpeed)
{
    Disk2Controller       * controller = m_shell.m_machine.GetStorage().FindDiskController (slot);
    Apple3DiskController  * apple3Disk = m_shell.m_machine.GetRefs().apple3Disk;
    Sony35Drive           * target     = nullptr;
    bool                    inRange    = DiskBayTable::IsValidBay (slot, drive);



    if (medium == FloppyMedium::ThreePointFiveInch)
    {
        target = m_shell.m_machine.GetStorage().FindFloppy35 (slot, drive);

        if (target != nullptr)
        {
            target->SetRealSpeed (isRealSpeed);
        }

        return;
    }

    if (!inRange)
    {
        return;
    }

    m_isDriveRealSpeed[(size_t) slot][(size_t) drive].store (isRealSpeed);

    // The Apple ///'s external drives share the Disk II logic's second drive.
    if (apple3Disk != nullptr)
    {
        apple3Disk->SetRealSpeed (drive, isRealSpeed);
    }
    else if (controller != nullptr)
    {
        controller->SetRealSpeed (drive, isRealSpeed);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyRealSpeed
//
//  After a mount, on the thread that ran it.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::ApplyRealSpeed (
    FloppyMedium  medium,
    int           slot,
    int           drive)
{
    DiskKey  key;
    bool     isMarked = false;



    if (TryGetDiskKey (medium, slot, drive, key))
    {
        isMarked = IsMarkedRealSpeed (key);
    }

    SetDriveRealSpeed (medium, slot, drive, isMarked);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyStartupRealSpeed
//
//  After a machine build, for the 3.5-inch disks in its config.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::ApplyStartupRealSpeed()
{
    for (const StartupFloppy & floppy : m_shell.m_machine.GetRefs().startupFloppies)
    {
        ApplyRealSpeed (FloppyMedium::ThreePointFiveInch, floppy.slot, floppy.drive);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetDiskRealSpeed
//
//  CPU thread, from the menu toggle. A 5.25-inch disk's path and contents are
//  the disk store's, so its list entry changes here, and the UI thread saves
//  the prefs. A 3.5-inch disk's entry is already changed.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::SetDiskRealSpeed (
    FloppyMedium  medium,
    int           slot,
    int           drive,
    bool          isRealSpeed)
{
    DiskKey  key;
    bool     hasKey = TryGetDiskKey (medium, slot, drive, key);



    //  A 5.25-inch disk's file is watched for outside changes, so the disk
    //  store writes it, on its I/O queue. A file that can't take the key is
    //  in the prefs list only.
    if (medium == FloppyMedium::FiveQuarterInch && hasKey)
    {
        m_realSpeedDisks.SetMarked (key.path, key.sha256, isRealSpeed);
        PostRealSpeedDisks();

        m_shell.m_machine.GetDiskStore().GetFlusher().SetImageRealSpeed (slot, drive, isRealSpeed, [] (HRESULT hrSet)
        {
            IGNORE_RETURN_VALUE (hrSet, S_OK);
        });
    }
    else if (hasKey && key.image != nullptr)
    {
        WriteRealSpeedTag (key.path, *key.image, isRealSpeed);
    }

    SetDriveRealSpeed (medium, slot, drive, isRealSpeed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToggleRealSpeed
//
//  UI thread. Posts the change to the CPU thread for the file and the drive.
//  A 3.5-inch disk's list entry changes here, and SetDiskRealSpeed changes a
//  5.25-inch disk's. The disk is the one in the window frame's drive status.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::ToggleRealSpeed (
    FloppyMedium  medium,
    int           slot,
    int           drive)
{
    HRESULT                 hr       = S_OK;
    DiskKey                 key;
    const Floppy35Status  & floppy35 = m_shell.GetShownDriveStatus().GetFloppy35 (slot, drive);
    bool                    isDiskIi = medium == FloppyMedium::FiveQuarterInch;
    bool                    isMarked = !IsRealSpeed (medium, slot, drive);
    bool                    hasDisk  = false;



    if (isDiskIi)
    {
        hasDisk = DiskBayTable::IsValidBay (slot, drive) && m_diskManager->GetShownDriveStatus().GetBay (slot, drive).isMounted;
        CBR (hasDisk);

        m_isDriveRealSpeed[(size_t) slot][(size_t) drive].store (isMarked);
    }
    else
    {
        hasDisk = floppy35.hasDisk && TryGetFileKey (floppy35.path, key);
        CBR (hasDisk);

        m_realSpeedDisks.SetMarked (key.path, key.sha256, isMarked);
        SaveRealSpeedDisks();
    }

    m_shell.PostCommand (IDM_FLOPPY_REALSPEED, std::format ("{} {} {} {}", (int) medium, slot, drive, isMarked ? 1 : 0));

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PostRealSpeedDisks
//
//  CPU thread. The prefs are the UI thread's, so it saves them. Without a
//  window the list is saved with the next change.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::PostRealSpeedDisks()
{
    if (m_shell.m_hwnd != nullptr)
    {
        PostMessageW (m_shell.m_hwnd, (UINT) AppMessage::ShellRealSpeedChanged, 0, 0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveRealSpeedDisks
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::SaveRealSpeedDisks()
{
    HRESULT  hr = S_OK;



    m_shell.m_settings->GetPrefs().realSpeedDisks = m_realSpeedDisks.GetEntries();
    hr = m_shell.m_settings->GetConfigStore()->SaveAll (m_shell.m_settings->GetPrefs(), m_shell.m_settings->GetFileSystem());
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsRealSpeed
//
//  UI thread. A 3.5-inch drive's setting is in the window frame's drive status.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDisks::IsRealSpeed (
    FloppyMedium  medium,
    int           slot,
    int           drive)
{
    bool  inRange = DiskBayTable::IsValidBay (slot, drive);



    if (medium == FloppyMedium::FiveQuarterInch)
    {
        return inRange && m_isDriveRealSpeed[(size_t) slot][(size_t) drive].load();
    }

    return m_shell.GetShownDriveStatus().GetFloppy35 (slot, drive).isRealSpeed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReportFloppy35Mount
//
//  UI thread. A 3.5-inch disk that went in adds its folder to the Casso
//  list. One that didn't is reported in a notice, and the drive is empty.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::ReportFloppy35Mount (const FloppyMountReport & report)
{
    if (SUCCEEDED (report.result))
    {
        RemoveLostImage   (false, report.slot, report.drive);
        RecordKnownFolder (report.fullPath);
        return;
    }

    m_shell.m_chrome->PostNotice (report.error.empty() ? std::wstring (L"The disk could not be inserted.") : report.error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResolvePendingChange
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::ResolvePendingChange (int slot, int drive, int action, uint64_t questionId, const std::string & savePath)
{
    m_shell.m_machine.GetDiskStore().GetChangeActions().ResolvePendingChange (slot, drive, questionId, (ChangeAction) action, savePath);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::IsSecondCardSlot
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDisks::IsSecondCardSlot (int slot) const
{
    constexpr int  kMainBay = 6;



    return slot != kMainBay && m_shell.m_machine.GetStorage().FindDiskController (slot) != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InsertFloppy35
//
//  CPU thread. A disk that doesn't go in is reported in a notice, and the
//  drive is empty. A disk that goes in adds its folder to the Casso list.
//  A slot with a second Disk II card takes a 5.25-inch disk. The commands'
//  paths are UTF-8, and the disk store's are in the process code page.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::InsertFloppy35 (int slot, int drive, const std::string & path)
{
    HRESULT  hr = S_OK;



    if (IsSecondCardSlot (slot))
    {
        hr = m_diskManager->MountDiskForCommand (slot, drive, fs::path (TextEncoding::Utf8ToWide (path)).string());
    }
    else
    {
        hr = m_diskManager->InsertFloppy35 (slot, drive, path);
    }

    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EjectFloppy35
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::EjectFloppy35 (int slot, int drive)
{
    HRESULT  hr = S_OK;



    if (IsSecondCardSlot (slot))
    {
        m_diskManager->EjectDisk (slot, drive);
        return;
    }

    //  A failure is reported through the image listener.
    hr = m_diskManager->EjectFloppy35 (slot, drive);

    if (SUCCEEDED (hr))
    {
        ReportImageSaved (false, slot, drive);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnHardDiskReturned
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::OnHardDiskReturned (int slot, int drive, const std::string & path, HRESULT hr)
{
    if (FAILED (hr))
    {
        RestoredImage  image;

        image.slot       = slot;
        image.drive      = drive;
        image.path       = path;
        image.file       = (hr == STG_E_NOTCURRENT) ? RestoredImageFile::Changed : RestoredImageFile::Unavailable;
        image.isInMemory = true;
        image.found      = ChangeFound::WhileRunning;

        ReportImage (image);
    }
    else
    {
        PostHardDiskImage (slot, drive, path);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PostHardDiskImage
//
//  CPU thread. The message handler deletes the change once it is saved, so
//  the change is released only when the post succeeds. No message is handled
//  once Casso is closing, so the image is saved here. The window thread is
//  waiting for this one to end then.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::PostHardDiskImage (int slot, int drive, const std::string & path)
{
    if (m_shell.m_cpuManager.IsRunning())
    {
        PostHardDiskChange (AppMessage::ShellHardDiskImage, HardDiskImageChange { slot, drive, path });
    }
    else
    {
        m_shell.SaveHardDiskImage (slot, drive, path);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PostHardDiskChange
//
//  CPU thread. The message handler deletes the change, so the change is
//  released only when the post succeeds.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::PostHardDiskChange (AppMessage message, const HardDiskImageChange & posted)
{
    std::unique_ptr<HardDiskImageChange>  change;



    if (m_shell.m_hwnd != nullptr)
    {
        change = std::make_unique<HardDiskImageChange> (posted);

        if (PostMessageW (m_shell.m_hwnd, (UINT) message, 0, reinterpret_cast<LPARAM> (change.get())))
        {
            (void) change.release();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AttachHardDisk
//
//  CPU thread. An image that doesn't attach is reported in a notice, and the
//  drive has its image from before. An attached one adds its folder to the
//  Casso list, and is posted to the UI thread to be saved with the machine.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellDisks::AttachHardDisk (int slot, int drive, const std::string & path)
{
    std::wstring  error;
    HRESULT       hr    = m_shell.m_machine.GetStorage().AttachHardDisk (slot, drive, path, error);



    if (FAILED (hr))
    {
        m_shell.m_chrome->PostNotice (error.empty() ? std::wstring (L"The hard disk image could not be attached.") : error);
    }
    else
    {
        RecordKnownFolder (path);
        PostHardDiskImage (slot, drive, path);

        //  A Sider image of the other model's size changes the drive model,
        //  and the notice for that is in `error`.
        if (!error.empty())
        {
            m_shell.m_chrome->PostNotice (error);
        }
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::AssessSalvage
//
//  Reads the damaged disk on the CPU thread, which owns the disk store, and
//  posts the assessment to the window, which shows it. A drive with nothing
//  to salvage posts nothing.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::AssessSalvage (int slot, int drive)
{
    HRESULT         hr       = S_OK;
    SalvageOffer *  offer    = nullptr;
    bool            hasHwnd  = m_shell.m_hwnd != nullptr;
    bool            isPosted = false;



    BAIL_OUT_IF (!hasHwnd, S_OK);

    offer = new (std::nothrow) SalvageOffer();
    CPR (offer);

    offer->slot  = slot;
    offer->drive = drive;

    hr = m_shell.m_machine.GetDiskStore().GetSalvager().AssessSalvage (slot, drive, offer->assessment);
    CHR (hr);

    BAIL_OUT_IF (!offer->assessment.isOffered, S_OK);

    isPosted = PostMessageW (m_shell.m_hwnd, (UINT) AppMessage::ShellSalvageOffer, 0, reinterpret_cast<LPARAM> (offer)) != FALSE;
    CWR (isPosted);

Error:
    if (!isPosted)
    {
        delete offer;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveImageAs
//
//  CPU thread. An image that isn't saved is reported in a notice, and the
//  infobar about it is up again. A saved hard disk is posted to the UI thread
//  to be saved with the machine. The user can pick the file after another disk
//  went in the drive, and that disk isn't written to it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellDisks::SaveImageAs (bool isHardDisk, int slot, int drive, uint64_t imageId, const std::string & path)
{
    MachineStorage    & storage    = m_shell.m_machine.GetStorage();
    ISavedImageDrive  * lost       = storage.FindImageDrive (isHardDisk, slot, drive);
    bool                isSameDisk = storage.GetImageId (isHardDisk, slot, drive) == imageId;
    std::wstring        error;
    HRESULT             hr         = HRESULT_FROM_WIN32 (ERROR_MEDIA_CHANGED);



    if (isSameDisk)
    {
        hr = storage.SaveImageAs (isHardDisk, slot, drive, path, error);
    }

    if (FAILED (hr))
    {
        m_shell.m_chrome->PostNotice (error.empty() ? std::format (L"\"{}\" couldn't be saved.", GetUtf8FileName (path)) : error);

        if (isSameDisk && lost != nullptr && lost->IsInMemory())
        {
            ReportImageInMemory (isHardDisk, slot, drive, lost->GetImagePath());
        }
    }
    else
    {
        RecordKnownFolder (path);

        if (isHardDisk)
        {
            PostHardDiskImage (slot, drive, path);
        }
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::GetLostDiskKind
//
////////////////////////////////////////////////////////////////////////////////

ShellDisks::LostDiskKind ShellDisks::GetLostDiskKind (const LostImageQueue::Image & lost)
{
    return lost.isHardDisk ? LostDiskKind::HardDisk : (lost.isFloppy525 ? LostDiskKind::Floppy525 : LostDiskKind::Floppy35);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::GetLostDiskSavePath
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDisks::GetLostDiskSavePath (const std::string & imagePath, bool isWoz)
{
    std::string  path;



    if (isWoz)
    {
        path = fs::path (PreservedCopy::MakePath (imagePath, PreservedCopy::MakeStamp (time (nullptr)), 0)).replace_extension (".woz").string();
    }

    return path;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::SaveLostDisk
//
//  CPU thread. The disk in the drive isn't changed. With no path the user closed
//  the infobar, and the changes are dropped. After a save that fails the infobar
//  is up again.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellDisks::SaveLostDisk (uint64_t id, const std::string & path)
{
    HRESULT           hr      = S_OK;
    MachineStorage  & storage = m_shell.m_machine.GetStorage();
    std::string       saved;
    std::wstring      error;



    if (path.empty())
    {
        storage.DropLostDisk (id);
        return hr;
    }

    hr = storage.SaveLostDisk (id, path, saved, error);

    if (FAILED (hr))
    {
        m_shell.m_chrome->PostNotice (error.empty() ? std::format (L"\"{}\" couldn't be saved.", GetUtf8FileName (path)) : error);
        ReportLostDisk (id);
    }
    else
    {
        RecordKnownFolder (saved);

        //  The file has the extension of its format.
        if (GetUtf8FileName (saved) != GetUtf8FileName (path))
        {
            m_shell.m_chrome->PostNotice (DiskStoreMessages::FormatLaterChangesSaved (path, saved));
        }
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::WriteSalvagedCopy
//
//  Writes the copy the user confirmed, while the drive has the medium that
//  was assessed, on the store's I/O queue. The result is posted to the
//  window, which reports it and offers to insert the copy.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::WriteSalvagedCopy (int slot, int drive, uint64_t mediaId, const std::string & path)
{
    m_shell.m_machine.GetDiskStore().GetSalvager().SalvageToFile (slot, drive, mediaId, path, [this, slot, drive, path] (HRESULT hr, const DenibblizeReport & report)
    {
        PostSalvageDone (slot, drive, path, hr, report);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::OnLostImage
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::OnLostImage (const HardDiskImageChange & lost)
{
    if (lost.slot < 0)
    {
        m_lostImages.Clear();

        if (m_isLostImageShown)
        {
            HideChangeBanner();
        }

        ShowLostImage();
    }
    else if (lost.path.empty())
    {
        RemoveLostImage (lost.isHardDisk, lost.slot, lost.drive, lost.isDiskIi);
    }
    else
    {
        LostImageQueue::Image  image { lost.isHardDisk, lost.slot, lost.drive, lost.path, lost.isFileNewer };

        image.isCut       = lost.isCut;
        image.imageId     = lost.imageId;
        image.lostId      = lost.lostId;
        image.isWoz       = lost.isWoz;
        image.isFloppy525 = lost.isFloppy525;
        m_lostImages.Add (image);
        ShowLostImage();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::RemoveLostImage
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::RemoveLostImage (bool isHardDisk, int slot, int drive, bool isDiskIi)
{
    bool  isRemoved = m_lostImages.Remove (isHardDisk, slot, drive, isDiskIi);



    if (isRemoved && m_isLostImageShown)
    {
        HideChangeBanner();
        ShowLostImage();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::ShowLostImage
//
//  The band is about the first disk in the queue until it is dismissed or one
//  of its buttons is pressed.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::ShowLostImage()
{
    LostImageQueue::Image      lost;
    std::wstring               text;
    std::vector<std::wstring>  labels = { L"Save as..." };



    if (m_lostImages.IsEmpty())
    {
        return;
    }

    lost = m_lostImages.GetFirst();

    text = lost.isFileNewer ? ChangePrompt::FormatNewerInMemory (lost.path, lost.isCut)
                            : std::format (L"\"{}\" couldn't be reopened, so changes to it are in memory only. Save it to a new file to keep them.", GetUtf8FileName (lost.path));

    if (lost.lostId != 0)
    {
        text = std::format (L"\"{}\" doesn't have the disk's latest changes, and they couldn't be saved to a new file in its folder. Save them to another file to keep them.", GetUtf8FileName (lost.path));
    }

    if (lost.isDiskIi)
    {
        text = lost.prompt.message;
        labels.clear();

        for (const PromptAnswer & answer : lost.prompt.answers)
        {
            if (answer.action != ChangeAction::Ignore)
            {
                labels.push_back (answer.label);
            }
        }
    }

    m_changeBanner.SetText        (text);
    m_changeBanner.SetActions     (labels);
    m_changeBanner.SetDismissible (true);

    m_changeBannerAction = [this, lost] (size_t index)
    {
        if (lost.isDiskIi)
        {
            AnswerLostDisk (lost, index);
        }
        else
        {
            SaveLostImage (lost);
        }
    };

    m_changeBannerHideAtMs = 0;
    m_changeBannerTickMs   = ChangeBannerNowMs();
    m_isLostImageShown     = true;

    m_changeBanner.SetVisible (true);
    m_shell.m_chrome->ReflowChromeForChangeBand();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::AnswerLostDisk
//
//  The infobar's buttons are the prompt's answers in order, up to its close
//  box. When the picker is canceled the question is open, and the disk isn't
//  removed from the queue.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::AnswerLostDisk (const LostImageQueue::Image & lost, size_t index)
{
    ChangeAction  chosen  = index < lost.prompt.answers.size() ? lost.prompt.answers[index].action : ChangeAction::Ignore;
    bool          isSave  = chosen == ChangeAction::PreserveCopy;
    std::wstring  path;



    if (!isSave || AskWhereToSaveLostDisk (lost.path, lost.prompt.suggestedSavePath, path))
    {
        m_lostImages.RemoveExact (lost);
        PostChangeAnswer         (ChangeNotice { lost.slot, lost.drive, lost.prompt }, chosen, fs::path (path).string());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::PostSalvageDone
//
//  The salvaged copy's result, posted to the window from the copy's
//  completion. No message is handled once Casso is closing, so a failure is
//  then in the exit report.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::PostSalvageDone (int slot, int drive, const std::string & path, HRESULT hrCopy, const DenibblizeReport & report)
{
    HRESULT           hr       = S_OK;
    SalvageOutcome *  outcome  = nullptr;
    bool              hasHwnd  = m_shell.m_hwnd != nullptr;
    bool              isPosted = false;



    outcome = new (std::nothrow) SalvageOutcome();
    CPR (outcome);

    outcome->slot   = slot;
    outcome->drive  = drive;
    outcome->path   = path;
    outcome->hr     = hrCopy;
    outcome->report = report;

    if (!m_shell.m_cpuManager.IsRunning() && FAILED (hrCopy))
    {
        m_shell.CollectNotice (std::format (L"{}\n\n{}", s_kpszSalvageFailed, FormatSalvageError (*outcome)));
    }

    BAIL_OUT_IF (!hasHwnd, S_OK);

    isPosted = PostMessageW (m_shell.m_hwnd, (UINT) AppMessage::ShellSalvageDone, 0, reinterpret_cast<LPARAM> (outcome)) != FALSE;
    CWR (isPosted);

Error:
    if (!isPosted)
    {
        delete outcome;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::SaveLostImage
//
//  When the picker is canceled, nothing is written, and the disk isn't removed
//  from the queue. A failed save reports the disk again.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::SaveLostImage (const LostImageQueue::Image & lost)
{
    std::wstring  chosen;
    bool          isPicked = AskWhereToSaveLostDisk (lost.path, GetLostDiskSavePath (lost.path, lost.isWoz), chosen, GetLostDiskKind (lost));



    if (isPicked)
    {
        m_lostImages.RemoveExact (lost);
    }

    if (isPicked && lost.lostId != 0)
    {
        m_shell.PostCommand (IDM_DISK_SAVE_LOST, std::format ("{} {}", lost.lostId, TextEncoding::WideToUtf8 (chosen)));
    }
    else if (isPicked)
    {
        m_shell.PostCommand (IDM_HARDDISK_SAVE_AS,
                             std::format ("{} {} {} {} {}", lost.isHardDisk ? 1 : 0, lost.slot, lost.drive, lost.imageId, TextEncoding::WideToUtf8 (chosen)));
    }
}
