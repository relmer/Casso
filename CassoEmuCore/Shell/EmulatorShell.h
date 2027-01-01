#pragma once

#include "Pch.h"

#include "Seams/Win32Apple3KeyHook.h"
#include "Seams/Win32Clipboard.h"
#include "Seams/Win32HostDialogs.h"
#include "Seams/CassoHostDialogs.h"
#include "Seams/Win32HostNetwork.h"
#include "Seams/Win32HostSerialPorts.h"
#include "Seams/Win32HostFirewall.h"
#include "Seams/Win32NetworkChanges.h"
#include "Seams/Win32FirewallChanges.h"
#include "Net/FirewallMonitor.h"
#include "Net/ListenGate.h"
#include "Shell/Input/CapsLockTracker.h"
#include "Shell/Input/ChromeFocusOrder.h"
#include "Shell/ImageChangeMonitor.h"
#include "Shell/Input/ShellKeyRouting.h"
#include "Shell/CpuCommandDispatcher.h"
#include "Shell/CpuManager.h"
#include "Shell/AcceleratorSlowdownGovernor.h"
#include "Shell/DeploySave.h"
#include "Shell/TurboDisplayHold.h"
#include "Shell/ShellInspectorHost.h"
#include "Shell/MachineHost.h"
#include "Shell/MachineChromeFacts.h"
#include "Shell/PendingExitChoice.h"
#include "CommandLineOptions.h"
#include "Debugger/Reverse/DivergenceGate.h"
#include "Ui/UiShell.h"
#include "Ui/UiCommandTypes.h"



class Apple3Video;
class ClipboardManager;
struct DeskDrive;
struct DriveAddress;
enum class ReceivingDriveKind;
struct ImageClass;
struct ReceivingDrive;
class DxuiHwndSource;
class DxuiInfoBar;
class MachineBuilder;
class MachineManager;
class WindowCommandManager;
struct DialogDefinition;
struct DxuiPopupMenuItem;
struct MachineConfig;
class MachineConfigSheet;
class SettingsSheet;
class SettingsPanelState;
class DriveWidget;
class ShellAudio;
class ShellChrome;
class ShellRenderer;
class ShellWindow;
class ShellDeskScene;
class ShellDisks;
class ShellDrivePickers;
class ShellPrinter;
class ShellSettings;
class ShellStateSave;
class ShellSerialCard;
class ShellNetworkCard;
class ShellTapeDeck;
class EmulatorUpdaterHost;
class ShellUpdater;
struct MonitorSpec;
struct ScreenshotFacts;
class DiskManager;
class ThemeManager;


// A change to the //c Plus's disk port chain: a drive plugged in, unplugged,
// or swapped for the other size.
enum class PortDriveChange
{
    PlugIn,
    Unplug,
    Swap,
};





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell
//
//  The application: window, chrome, devices, and the CPU thread that runs the
//  emulated machine.
//
//  It implements two framework interfaces rather than owning two
//  collaborators, and each is a different conversation. IDxuiHostClient is the
//  window's message and paint lifecycle; IDxuiViewportInputSink is where guest
//  keystrokes arrive after the framework has routed them. What the drive
//  chrome calls to mount and eject is the disks component's.
//
//  TWO THREADS run against this object. The CPU thread executes instructions
//  and publishes frames; the UI thread drains messages, renders, and presents.
//  Everything shared between them is atomic or mutex-guarded, and several
//  methods exist purely to marshal work to the right one -- the rule is that
//  UI state is UI-thread-only and device state belongs to the CPU thread.
//
//  Devices are held in an owned list with a separate struct of observer
//  pointers into it, so a machine switch can tear the whole graph down and
//  rebuild it while the window, the chrome, and the renderer survive.
//
//  Much of the class is delegated to managers -- machine, disk, window,
//  clipboard, command -- so this header is largely the seam between them
//  rather than the implementation of any of it.
//
////////////////////////////////////////////////////////////////////////////////

class ShellDebugger;
class ShellInput;
struct DebuggerSliceHooks;

class DriveStatus;





class EmulatorShell : public IDxuiHostClient,
                      public IDxuiViewportInputSink,
                      private ICpuMachineCommands
{
public:
    // The input component, for Machine configuration's Controllers page.
    ShellInput       &  GetInput ()       { return *m_input; }
    const ShellInput &  GetInput () const { return *m_input; }


    EmulatorShell();
    ~EmulatorShell();

    // An image for each slot 6 drive from the command line; empty for none.
    using DiskPaths = std::array<std::string, DiskBayTable::kDriveCount>;

    HRESULT Initialize (
        HINSTANCE              hInstance,
        const wstring        & machineName,
        const MachineConfig  & config,
        const DiskPaths      & diskPaths,
        const string         & tapePath = {});

    int RunMessageLoop();

    //  For the Network settings page: the firewall's verdicts, and the PC
    //  ports the running Uthernet II's guest has open, empty with no card.
    FirewallMonitor &          GetFirewall          () { return m_firewall; }
    std::vector<FirewallPort>  GetGuestInboundPorts ();

    void HandleCommand (WORD commandId);

    // State
    bool  IsRunning () const { return m_cpuManager.IsRunning(); }
    bool  IsPaused  () const { return m_cpuManager.IsPaused(); }

    // The emulated machine. Everything about the hardware -- bus, CPU,
    // devices, video modes, which machine this is -- is reached through
    // here rather than off the shell.
    MachineHost & GetMachine() { return m_machine; }

    // The debugger the shell holds.
    ShellDebugger & GetDebugger() { return *m_debugger; }

    // The CPU thread, for a debugger run that has to un-pause it and pause it
    // again from the inside.
    CpuManager & GetCpuManager() { return m_cpuManager; }

    // The CPU thread's handling of one command drained from the queue.
    void DispatchCpuCommand (const EmulatorCommand & cmd);

    // The same, on the CPU thread. The notices of an answer or a save that
    // runs as Casso closes are collected for ReportCollectedNotices, since no
    // message is handled by then.
    void RunQueuedCommand   (const EmulatorCommand & cmd);

    // Access bus for test wiring
    MemoryBus & GetBus() { return m_machine.GetMemoryBus(); }

    // Main window HWND. Owned by m_host (DxuiHwndSource in full-
    // ownership mode); EmulatorShell caches it after Create for
    // hot-path callers like the dialog primitive owner-window
    // handoff and the settings panel.
    HWND  GetHwnd () const { return m_hwnd; }

    // The window thread's copy of the drive status for the current frame,
    // or an empty one before the disks are set up.
    const DriveStatus &  GetShownDriveStatus () const;

    // Execution trace (--trace switch). SetTraceCapacity must be called
    // before Initialize so the CPU's ring is allocated when the machine
    // is built. The ring is written to a timestamped text file on the
    // desktop by Debug > Save CPU trace (SaveTrace) or by the crash handler
    // (DumpTrace, one-shot); both are no-ops when tracing is off.
    void SetTraceCapacity (size_t capacityEntries) { m_traceCapacity = capacityEntries; }

    // Power-on DRAM seed (--seed). Replaces the one the constructor drew
    // from the clock; must be called before Initialize.
    void     SetPrngSeed (uint64_t seed);
    uint64_t GetPrngSeed () const { return m_prngSeed; }

    // Runs with change notification deliberately broken, so the check made
    // before every write can be measured on its own. Undocumented; set from
    // --no-image-watch and read by the two places that install notification.
    void                        SetImageWatchDisabled (bool disabled) { m_imageWatchDisabled = disabled; }
    bool                        IsImageWatchDisabled  () const        { return m_imageWatchDisabled; }

    // --debugger: open the debug channel as the CPU thread starts. The machine
    // is not paused, so a client can attach to a program already running.
    void SetOpenDebuggerAtStart (bool open)   { m_openDebuggerAtStart = open; }

    // --saved-state, and EXIT KEEP or EXIT REPLACE from the debug channel:
    // whether closing replaces an earlier automatic state that a launch with
    // media from the command line didn't resume. Any thread.
    void              SetSavedStateChoice (SavedStateChoice choice) { m_savedStateChoice = choice; }
    SavedStateChoice  GetSavedStateChoice () const       { return m_savedStateChoice.load(); }

    // --serial-log: every byte on a bridged serial port is written to the file,
    // for protocol captures. Called before Initialize builds the machine.
    HRESULT OpenSerialLog (const std::filesystem::path & path);

    // The file a bare --serial-log writes: SerialLogs\serial-<local time>.txt
    // under Casso's data directory, a new one for each launch.
    static std::filesystem::path GetDefaultSerialLogPath (const std::filesystem::path & dataDir, const SYSTEMTIME & now);

    // Update notification and self-update, including the launch-by-update
    // flags and the Settings > General update toggles.
    ShellUpdater &  GetUpdater();

    // The cassette recorder: its tape manager, flat widget, key latches and
    // tape settings.
    ShellTapeDeck &  GetTapeDeck();

    // The audio output and everything mixed into it.
    ShellAudio &  GetAudio();

    // The printer drain, print preview, status light and print dialog.
    ShellPrinter      & GetPrinter     ();
    ShellSerialCard   & GetSerialCard  () { return *m_serialCard; }
    ShellNetworkCard  & GetNetworkCard () { return *m_networkCard; }

    // The Disk II drives: the DiskManager, the drive widgets and their state,
    // the recent-disks list, salvage and the external-change notice.
    ShellDisks &  GetDisks();

    // The 3D desk: the scene, the fullscreen strip, the baked labels, the
    // compass, the recorder's animation and the scene's framing.
    ShellDeskScene &  GetDeskScene();

    // The menu, toolbar, chrome bands, tooltips, notices and switch strip.
    ShellChrome &  GetChrome();

    // The picture: the framebuffer renderer, the framebuffers, the present,
    // the color mode and screenshots.
    ShellRenderer &  GetRenderer();

    // The main window's placement and size, title, icon, accelerators and
    // drag-drop target.
    ShellWindow &  GetWindow();

    // The show state Windows handed wWinMain. Set before Initialize; the
    // first ShowWindow honors it when the launcher asked for something
    // particular, and falls back to the saved placement when it did not.
    void  SetStartupShowCommand (int nCmdShow);

    // Text put in front of the window caption, so one of several open windows
    // can be told from the others at a glance. Undocumented; set from --title
    // and read by UpdateWindowTitle. Set before the window exists, so it does
    // not refresh the caption itself.
    void  SetWindowTitlePrefix (const wstring & prefix);

    //  The --hd and --smartport images, applied to the first machine built.
    void  SetRunBlockAttachments (const std::vector<CommandLineOptions::EmulatorOptions::BlockAttachment> & hd,
                                  const std::vector<CommandLineOptions::EmulatorOptions::BlockAttachment> & smartPort);

    // The preferences and the windows that edit them: the global
    // preferences, the config store, the theme catalog, and the Settings
    // and Machine configuration sheets.
    ShellSettings &  GetSettings();

    bool                 IsTracing      () const { return m_traceCapacity > 0; }
    void                 DumpTrace      (const wstring & reason);
    HRESULT              WriteTrace     (const wstring & reason, std::wstring & path);
    static std::wstring  GetTraceFolder ();

    // / FR-034 / FR-035: split-reset entry points exposed for the
    // menu commands (IDM_MACHINE_RESET / IDM_MACHINE_POWERCYCLE) and any
    // future programmatic callers. SoftReset preserves user RAM and
    // re-runs the 6502 /RESET sequence. PowerCycle re-seeds every DRAM-
    // owning device from the shared Prng before SoftReset (audit S10).
    void  SoftReset  ();
    void  PowerCycle ();

    // The Reboot button: a cold start of the software. Memory and cards stay.
    // MachineHost::Reboot contains the steps for each model.
    void  Reboot     () override;

    // The disk inspector window for the disk in a drive: the window that
    // inspects that disk, or a new one.
    void OpenDiskInspector (int drive);

    // The screen as it is now, as the thumbnail of the drive's image, marked
    // as set by the user.
    void SetDiskThumbnail (int drive);

    // The confirmation that changing a hard disk's image reboots the
    // machine: its text and buttons. Reboot returns kHardDiskChangeReboot
    // and Cancel 0.
    static constexpr int  kHardDiskChangeReboot = 1;

    static DialogDefinition  MakeHardDiskChangeDialog (const std::wstring & driveTitle, const std::wstring & fileName);

    // The payload of the power cycle command, which discards the saved
    // history: the machine's history begins again at the new power-on.
    static constexpr const char  * kDiscardHistoryPayload = DivergenceGate::kDiscardHistoryPayload;

    //  The longest wait for the disk saves of a debugger client's command.
    static constexpr DWORD  kUnattendedIoTimeoutMs = 30000;

    // For the disk work in progress as Casso closes, ahead of the saves. A
    // network folder that doesn't respond can't stop the state's save.
    static constexpr DWORD  kExitIoTimeoutMs       = 30000;

    // UI thread. Each posts its command with no question about the history it
    // discards, at live and behind live. RequestPowerCycle deletes the automatic
    // state and starts the machine fresh with the cards in settings.
    // RequestSwitchMachine, for the running machine, rebuilds it.
    void  RequestPowerCycle    ();
    void  RequestSwitchMachine (const std::string & machineName);
    void  RequestLoadState     (const std::filesystem::path & path);

    // Deletes the running machine's automatic state, unless the machine is
    // temporary.
    void  DeleteAutoState      ();

    // Plugs a drive of `device` into the disk port's chain, unplugs the
    // `nth` one or swaps it for the other size, and rebuilds the machine with
    // the new chain.
    void  ChangePortDrive      (PortDriveChange change, const std::string & device, size_t nth);

private:

    //  The shell the EHM notification sink forwards to. One per process; set
    //  by Initialize and cleared by the destructor so a late report cannot
    //  reach a dead object.
    static EmulatorShell *  s_pNotifyShell;
    DxuiMessageResult  OnChar          (WPARAM ch, LPARAM lParam) override;
    DxuiMessageResult  OnSysChar       (WPARAM ch, LPARAM lParam) override;
    DxuiMessageResult  OnCommand       (WORD commandId) override;

    //  One disk inspector window and the host for its disk.
    struct DiskInspectorEntry
    {
        DiskInspectorEntry  ();
        ~DiskInspectorEntry ();

        std::unique_ptr<class ShellInspectorWindowHost>  host;
        std::unique_ptr<class DiskInspectorWindow>       window;
        bool                                             isClosed = false;
    };

    //  True when no disk inspector window has unsaved changes, or the user
    //  confirms quitting for each one that has them.
    bool               ConfirmInspectorDiscard (std::function<void()> afterSave);

    // Whether a disk inspector has edits that aren't saved. The first is for
    // the UI thread; the second is for any other thread.
    bool               HasInspectorEdits       () const;
    bool               QueryInspectorEdits     () const;

    // Disables the disk inspectors' windows for an update install, with any
    // dialog of theirs that is open, and enables the same ones after it.
    void               DisableInspectors       ();
    void               EnableInspectors        ();

    //  Open the disk inspector on a drive's disk, in the foreground only
    //  when `activate`; save the windows' state for the next launch; at
    //  launch, reopen a window for each drive that had one open at exit
    //  (FR-080).
    void                 ShowDiskInspector        (int drive, bool activate);
    void                 SaveInspectorPrefs       (const DiskInspectorEntry * from);
    void                 ReopenDiskInspector      ();
    DiskInspectorEntry * FindDiskInspector        (int drive, const std::wstring & path);
    int                  FindDiskDrive            (const std::wstring & path) const;
    void                 RenderDiskInspectors     ();
    bool                 IsDiskInspectorWindow    (HWND hwnd) const;
    void                 ReleaseClosedInspectors  ();

    //  The image in one of the inspector host's drives, or empty, and whether
    //  the drive is attached.
    std::wstring       GetInspectorDrivePath    (int drive) const;
    bool               IsInspectorDriveAttached (int drive) const;

    DxuiMessageResult  OnKeyDown              (WPARAM vk, LPARAM lParam) override;
    DxuiMessageResult  OnKeyUp                (WPARAM vk, LPARAM lParam) override;

    // IDxuiViewportInputSink -- the emulator viewport routes its raw
    // keyboard input here (SetWantsAllKeys(true) so even Esc/Tab/arrows
    // arrive). The chrome / settings / meta pre-checks run in OnKeyDown /
    // OnChar before the event reaches the viewport, so these apply the
    // keystroke straight to the Apple ][ keyboard + game port.
    bool               OnViewportKey   (const DxuiKeyEvent   & ev) override;
    bool               OnViewportMouse (const DxuiMouseEvent & ev) override;
    DxuiMessageResult  OnMouseWheel    (WPARAM wParam, LPARAM lParam, bool horizontal) override;
    DxuiMessageResult  OnGesture       (WPARAM wParam, LPARAM lParam) override;
    DxuiMessageResult  OnMouseMove     (WPARAM wParam, LPARAM lParam) override;
    DxuiMessageResult  OnMouseLeave    () override;

    //  The drives' tip at a point in the client area, for the chrome's hit test.
    bool               TryGetDriveTip        (POINT clientPx, DxuiTip & tip);
    DxuiMessageResult  OnLButtonDown         (WPARAM wParam, LPARAM lParam) override;
    DxuiMessageResult  OnLButtonUp           (WPARAM wParam, LPARAM lParam) override;
    DxuiMessageResult  OnRButtonDown         (WPARAM wParam, LPARAM lParam) override;
    DxuiMessageResult  OnRButtonUp           (WPARAM wParam, LPARAM lParam) override;
    DxuiMessageResult  OnAppMessage          (UINT msg, WPARAM wParam, LPARAM lParam) override;
    DxuiMessageResult  OnSetCursor           (WORD hitTest) override;
    DxuiMessageResult  OnActivateApp         (bool active) override;
    DxuiMessageResult  OnSetFocus            () override;
    DxuiMessageResult  OnInputLanguageChange () override;
    DxuiMessageResult  OnKillFocus           () override;

    DxuiMessageResult  OnCancelMode             () override;
    DxuiMessageResult  OnMove                   (int x, int y) override;
    void               OnEnterSizeMove          () override;
    void               OnExitSizeMove           () override;
    void               OnUserWindowStateCommand () override;
    DxuiMessageResult  OnNotify                 (WPARAM wParam, LPARAM lParam) override;
    DxuiMessageResult  OnSize                   (UINT widthPx, UINT heightPx) override;
    DxuiMessageResult  OnGetMinMax              (MINMAXINFO * info) override;
    DxuiMessageResult  OnTimer                  (UINT_PTR timerId) override;
    void               OnModalLoopTick          () override;
    DxuiMessageResult  OnInitMenuPopup          (HMENU hMenu, UINT itemIndex, bool isWindowMenu) override;
    DxuiMessageResult  OnNcMouseMove            (LRESULT hitTest, int xScreen, int yScreen) override;
    DxuiMessageResult  OnNcMouseLeave           () override;
    DxuiMessageResult  OnNcLButtonDown          (LRESULT hitTest, int xScreen, int yScreen) override;
    DxuiMessageResult  OnNcLButtonUp            (LRESULT hitTest, int xScreen, int yScreen) override;
    LRESULT            OnDrawItem               (HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) override;

    // A writing tool stating what its change to a mounted image meant.
    DxuiMessageResult  OnCopyData      (WPARAM sender, LPARAM data) override;
    DxuiMessageResult  OnClose         () override;
    void               OnDestroy       () override;
    DxuiMessageResult  OnEndSession    (bool ending) override;
    void               OnDpiChanged    (UINT newDpi) override;

    // CPU thread entry point and helpers
    void  RunOneFrame                  ();
    void  RunCpuThreadFrame            ();

    // The CPU manager's service function: the debugger's service work, then
    // the drive status.
    void  ServiceCpuThread             ();
    void  ExecuteCpuSlices             ();
    void  ReportListenProblems         ();
    void  CheckImageFiles              ();

    // One slice of a frame, watching input held back behind live.
    uint32_t  RunWatchedSlice (uint32_t sliceTarget, const DebuggerSliceHooks & hooks);


    // ICpuMachineCommands: the queued machine-wide commands. SwitchMachine,
    // SoftReset and PowerCycle are members of long standing that already have
    // the interface's signature; these were inline in the dispatch switch
    // before it became CpuCommandDispatcher. The disk, drive-sound and tape
    // commands go to ShellDisks, ShellAudio and ShellTapeDeck.
    void     StepInstruction           () override;
    void     ServiceInspectorRequests  () override;
    void     StartFromSlotOnce         (int slot) override;
    void     CancelInstall             () override;
    void     SaveTrace                 () override;
    void     ConfigureNetworkCard      (const NetworkCardSettings & settings) override;
    void     HoldAppleKeysThroughReset (bool openApple, bool closedApple) override;
    void     HoldEscapeThroughReset    () override;
    void     PressResetKey             () override;
    bool     DoesResetNeedControl      () override;
    HRESULT  ConnectSerialPort         (int port, const std::string & device, const std::string & path) override;
    HRESULT  ConnectParallelPrinter    (int slot, bool attached) override;
    void     SetSerialCardSwitches     (int slot, const std::string & sw1, const std::string & sw2) override;

    // Posts a reset with the Apple keys as they are at this moment, read on
    // the UI thread where the key state is valid. The strip, the toolbar and
    // the menu all come through here so a Ctrl-Open-Apple-Reset cold starts
    // from any of them.
    bool     RequestReset ();       // false when a No dropped the reset
    // Machine state files. The two dialogs run on the UI thread and post the
    // chosen path; the save and the load run on the CPU thread. A load of a
    // state another machine saved opens that machine first, and history
    // starts again at the loaded point.
    void  ShowSaveStateDialog ();
    void  ShowLoadStateDialog ();
    void  SaveMachineState    (const std::filesystem::path & path) override;
    void  LoadMachineState    (const std::filesystem::path & path) override;
    void  LoadBasicProgram    (const std::filesystem::path & path, const std::vector<Byte> & tokenized) override;

    static HRESULT       ReadStateFile    (const std::filesystem::path & path, std::vector<Byte> & outBytes);
    static std::wstring  FormatStateError (const wchar_t * verb, const struct MachineStateError & error);

public:

    // A state file's bytes loaded into the machine, the error when they are
    // not, and each slot or port whose card the load changed to the one the
    // state was saved with. LoadMachineState reads the file and reports the
    // outcome.
    HRESULT  LoadMachineStateBytes (const std::vector<Byte> & bytes, struct MachineStateError & outError, std::vector<struct MachineCardChange> & outChanges);

    // An automatic state applied to the machine it was saved from, with the
    // disk files that changed since then in their drives.
    HRESULT  ResumeMachineState    (const struct MachineStateContents & contents, struct MachineStateError & outError);

    // Automatic machine states: the machine's own state file in the state
    // folder, written at exit and on a switch away from the machine, and
    // resumed at startup and on a switch to it. SaveAutoState and
    // ResumeAutoState run on the thread that owns the machine;
    // PromptToReplaceAutoState runs on the UI thread before an exit or a
    // switch away from a machine a command-line launch started.
    // ReconcileCards runs on the UI thread before a switch to another
    // machine (MachineManager::ReconcileCards).
    std::filesystem::path  GetAutoStatePath         () const;

    //  Whether the running machine's automatic state is saved and resumed: the
    //  setting, except for a temporary machine.
    bool                   IsAutoStateEnabled       () const;
    // True when the state was saved.
    bool                   SaveAutoState            (bool isExiting = false);

    // Writes the disks to their files and saves the automatic state, at exit.
    // A disk that is only in memory is saved to a new file when no state with
    // it is saved, and the user picks the file for one that can't be saved
    // beside its old one.
    void                   SaveAtExit               ();

    // CPU thread, as it stops: history ends with the machine at live, so
    // SaveAtExit has the newest disks to save.
    void                   StopHistoryAtExit        ();

    // The machine's state and disks, once, as Windows signs out or shuts down.
    void                   SaveAtSessionEnd         ();


    // Saves the automatic state, unless the switch is a rebuild, and writes
    // the disks to their files, before the state, so it has the file of a disk
    // that was only in memory. After a
    // failure the machine runs on, and the first unsaved disk's path is in
    // GetUnsavedAtSwitch.
    HRESULT                SaveBeforeSwitch         (bool isRebuild);
    HRESULT                SaveDisksBeforeSwitch    (bool isStateSaved, bool areDisksFlushed = false);
    const std::string    & GetUnsavedAtSwitch       () const { return m_unsavedAtSwitch; }
    std::wstring           FormatUnsavedAtSwitch    ();

    // The disk saves before a debugger client closes Casso, and whether the
    // close goes ahead.
    ExitOutcome            SaveBeforeClientClose    (UnsavedDisksChoice choice);
    void                   ReportAtExit             (const std::wstring & text);

    void                   SetCollectingNotices     (bool isCollecting);

    // Any thread. True when the notice was collected, so it isn't posted.
    bool                   TryCollectNotice         (const std::wstring & text);

    // Any thread, as Casso closes. Collects the notice.
    void                   CollectNotice            (const std::wstring & text);

    // Window thread, once the CPU thread has stopped.
    void                   ReportCollectedNotices   ();

    // Window thread, once the CPU thread has stopped. Waits for the disk
    // store's file work and runs its completions, so an insert or a save that
    // was in progress takes effect or is reported.
    void                   FinishDiskWork           (DWORD timeoutMs);
    void                   ResumeAutoState          (bool isStartup);
    void                   PromptToReplaceAutoState ();

    // Moves the running machine's automatic state, which didn't load, to a
    // file the next exit doesn't replace. The result is that file, or
    // GetAutoStatePath when it couldn't be moved.
    std::filesystem::path  SetAutoStateAside        ();

    // Any thread. Queues the question about a damaged state for the UI
    // thread. A launch or a command with no one to answer gets a notice.
    void                   ReportDamagedState       (const std::filesystem::path & path);

    // UI thread. Deletes the file only when the user picks Delete.
    void                   AskAboutDamagedState     (const std::filesystem::path & path);
    void                   ReconcileCards           (const std::wstring & machineName);

    // UI thread. Each slot or port whose running card differs from the one
    // in settings, the running card as saved and the one in settings as
    // current. Empty when the machine runs on the cards in settings.
    virtual std::vector<struct MachineCardChange>  GetRunningCardChanges();

    // At exit, on the window thread: stop the CPU thread, claim the disk
    // store's token, which OnCpuThreadStop released, and save the automatic
    // state, which reads every drive.
    void  StopCpuThreadAndSaveState();

    // The folder of the automatic states, the user's state folder when
    // empty, what reports a save that failed at exit, a system box when
    // empty, and what picks a file at exit for a disk that couldn't be saved,
    // a file dialog when empty. Tests set all of them, so they write none of
    // the user's states and open no box.
    using ExitReport = std::function<void (const std::wstring & text)>;
    using ExitPicker = std::function<bool (const std::string & imagePath, std::wstring & outPath)>;

    void  SetStateFolder (const std::filesystem::path & folder) { m_stateFolder = folder; }
    void  SetExitReport  (ExitReport report)                    { m_exitReport  = std::move (report); }
    void  SetExitPicker  (ExitPicker picker)                    { m_exitPicker  = std::move (picker); }

    const ExitPicker  & GetExitPicker () const { return m_exitPicker; }

private:

    static std::wstring  FormatAutoStateTime (uint64_t savedAtUtc, const std::filesystem::path & path);
    static SYSTEMTIME    GetLocalFileTime    (const std::filesystem::path & path);


    // Engages or releases the fast-load override from the floppy and tape
    // governors.
    void  ApplyLoadTurbo            ();
    void  UpdateAcceleratorSlowdown ();

    // Set while the SiderWare installer runs, from its restart until its
    // partitions are formatted, to run it at Maximum speed.
    std::atomic<bool>              m_isInstallTurbo      { false };
    AcceleratorSlowdownGovernor    m_slowdownGovernor;   // CPU thread only
    TurboDisplayHold               m_turboDisplay;       // CPU thread only
    const void                   * m_governedSource      = nullptr;   // the accelerator or Apple /// m_slowdownGovernor was reset for

    void  OnCpuThreadStart       ();
    void  OnCpuThreadStop        ();
    void  WaitForFrameOrMessage  ();
    void  DestroyFrameReadyEvent ();

    // Initialization helpers
    HRESULT CreateEmulatorWindow (HINSTANCE hInstance);

    // Initialize() decomposition -- one single-purpose step each, called
    // in order from Initialize. HRESULT-returning steps propagate genuine
    // infrastructure failure and abort startup via CHR; the void ones have
    // no failable work, or recover in place -- asserting in debug so a dev
    // catches it -- (e.g. corrupt user prefs reset to defaults) rather than
    // abort.
    void    InitAssetPathsAndStores         ();
    void    PrimeChromeThemeEarly           ();

    HRESULT BuildMachineDevices             (const MachineConfig & config);
    void    QueueUthernetNotices            ();
    void    QueueNotice                     (std::wstring text);
    void    QueueBlockMediaNotices          ();
    void    QueueImageNotices               ();
    void    AttachMissingHardDisk           (int slot, int drive, const std::string & path);
    HRESULT InitializeUiShell               ();
    HRESULT WireUiShellChromeAndThemes      ();
    void    RestoreColorTextPref            ();
    void    SubscribeAndActivateTheme       ();
    HRESULT FinishUiShellLayout             ();

    void    ApplyPersistedChromePrefs     ();
    void    ApplyPersistedMachinePrefs    ();

    // Truncating wide->narrow of the machine's name (machine config
    // names are ASCII): the config-store key + lastSelectedMachine pref.
    std::string GetCurrentMachineNameNarrow () const;

    // Connecting and disconnecting storage devices, from the Storage menu and
    // the devices' right-click menus. Both are live, and saved with the
    // machine as Settings saves them.
    void          SetSecondDriveConnected  (bool connected);
    void          SetTapeRecorderConnected (bool connected);
    void          SaveStorageDevices       ();
    HRESULT       EditSavedMachine         (const std::function<HRESULT (class SettingsPanelState & state)> & edit);
    void          SaveHardDiskImage        (int slot, int drive, const std::string & path);
    virtual void  SaveMachineSettings      (const std::function<void (SettingsPanelState &)> & edit);

    //  Inserts an image in a drive: mounted in a floppy drive, loaded in
    //  the recorder, or, for a hard disk, attached after a confirmed restart.
    bool    InsertInDrive             (const DriveAddress & address, ReceivingDriveKind kind, const std::wstring & label, const std::wstring & path);

    //  A hard disk's capacity in blocks, from the drive on the card's port;
    //  0 for a port without one.
    uint32_t  GetHardDiskBlocks       (int slot, int port) const;

    //  A modal picker over owner, for a caller that waits for a path.
    HRESULT RunModalPicker            (HWND owner, PickerRequest request, PickerOutcome & outOutcome);

    // A hard disk's new image, dropped on the drive or chosen in its picker.
    // Changing it restarts the machine, so the change is confirmed first. On
    // Cancel the drive has its image from before, and the machine runs on.
    void    ChangeHardDiskImage       (const DeskDrive & drive, const std::wstring & path);
    void    ChangeHardDiskImage       (int slot, int drive, const std::wstring & driveTitle, const std::wstring & path);
    void    BrowseHardDisk            (const DeskDrive & drive);

    // The rows add to a drive's menu, for a drive on the chain (`nth` not
    // negative), the commands that unplug and swap it, then the Disk menu's
    // plug-in commands, which are hidden while the port has no room for their
    // kind.
    void    AddPortDriveRows          (const std::string & device, int nth, std::vector<DxuiPopupMenuItem> & items);

    // A copy of a Disk menu command with the label a drive's menu uses,
    // where the drive's name heads the menu: "Insert disk..." for "Insert
    // drive 1...".
    static std::shared_ptr<const DxuiCommand>  MakeRelabeled (const std::shared_ptr<const DxuiCommand> & command, const wchar_t * label);

    // The window's context menus. ShowContextMenu opens the one for a
    // right-click, or for the Menu key or Shift+F10 on a focused drive, and
    // returns false without one.
    // A storage device is a drive (0 to 3) or the recorder
    // (kStorageMenuRecorder).
    // A 3.5-inch drive or hard disk on the desk is kStorageMenuDeskExtra plus
    // its index; one on the drive bar is kStorageMenuBar plus its class times
    // ShellDeskScene::kBarDropClassStride plus its place in the class.
    static constexpr int  kStorageMenuRecorder  = DiskBayTable::kDriveCount;
    static constexpr int  kStorageMenuDeskExtra = 32;
    static constexpr int  kStorageMenuBar       = 64;
    bool    ShowContextMenu           (const DxuiContextMenuRequest & request, bool isOnDesk);
    bool    TryGetContextMenu         (const DxuiContextMenuRequest & request, bool isOnDesk, std::vector<DxuiPopupMenuItem> & outItems, POINT & outAt);
    int     GetFocusedStorageDevice   () const;
    POINT   GetStorageMenuAnchor      (int drive) const;
    void    AddStorageMenuRows        (int device, std::vector<DxuiPopupMenuItem> & items);
    void    AddDriveBarMenuRows       (std::vector<DxuiPopupMenuItem> & items);
    void    AddViewMenuRows           (std::vector<DxuiPopupMenuItem> & items);
    bool    IsOnSwitchBar             (int x, int y) const;
    bool    IsOnDriveBar              (int x, int y) const;
    void    AddDriveMenuRows          (const DeskDrive & drive, std::vector<DxuiPopupMenuItem> & items);

    // The commands for one drive, which are its submenu of the Storage menu.
    // Its right-click menu has the rows of AddSharedDriveRows after them.
    std::vector<DxuiPopupMenuItem>  BuildDriveMenuRows (const DeskDrive & drive);

    // Every floppy drive's menu, 5.25-inch and 3.5-inch alike: one list of
    // rows, less the ones that don't apply to the drive. `outDevice` and
    // `outNth` specify the drive's place on the //c Plus's disk port chain,
    // empty and -1 for a drive that can't be unplugged.
    void    AddFloppyRows             (const DeskDrive & drive, std::vector<DxuiPopupMenuItem> & items);
    void    AddSharedDriveRows        (const DeskDrive & drive, std::vector<DxuiPopupMenuItem> & items);
    void    AddSwapDiskRow            (const DeskDrive & drive, std::vector<DxuiPopupMenuItem> & items);
    void    AddSecondDiskIiRows       (const DeskDrive & drive, std::vector<DxuiPopupMenuItem> & items);
    void    FindPortDrive             (const DeskDrive & drive, std::string & outDevice, int & outNth) const;
    int     StorageDeviceAt           (int x, int y) const;

    // Bounds-changed callback wired onto m_viewport. Stores the new
    // pixel rectangle and forwards it to m_d3dRenderer.SetTargetBounds
    // so the framebuffer compositor can track where to draw once the
    // swap-chain restructure completes later in Phase 11d.
    void    OnViewportBoundsChanged       (const RECT & boundsPx);

    // WM_KEYDOWN/WM_KEYUP helpers. HandleHostMetaShortcut consumes host-meta
    // keys (menu navigation); ApplyAppleModifierKeys mirrors the host
    // Alt/Shift state onto the //e Open/Closed-Apple and Shift soft switches;
    // The pure VK classifiers moved to AppleKeyMapping, where a test can
    // reach them without a window to press keys into.
    bool        HandleHostMetaShortcut       (WPARAM vk, bool ctrlHeld, bool altHeld);


private:


    // Apple //c case-switch strip. IsApple2c gates its chrome band + input;
    // LayoutSwitchBar positions the strip in its band rect; SyncSwitchBarState
    // pushes the live switch / indicator state onto the control each layout.
    // HandleSwitchBarClick actions a release over one of its parts.
    // Two presentation questions the shell used to answer by asking whether
    // the machine was a //c. It never was a question about the //c: it was
    // about whether the case has switches on it and whether the drive is built
    // in, and the machine is who knows that. Asking the model directly meant
    // every new machine with a switch panel would need another arm added here.
    bool    MachineHasCaseSwitches () const;
    bool    IsSwitchBarShown       () const;

    // The layout's copy of the machine, and taking it again. The UI thread
    // reads the copy rather than the machine, whose config and devices a
    // switch rewrites on the CPU thread; see MachineChromeFacts.
    const MachineChromeFacts  & GetChromeFacts            () const { return m_chromeFacts; }
    void                        RefreshMachineChromeFacts ();

    // Turns the keyboard hook on while the main window has the focus and Windows
    // would act on one of the machine's keys, and off otherwise.
    void                        UpdateApple3KeyHook       ();


public:


    // Queue a command for the CPU thread. Public so non-friend
    // adapters (e.g. SettingsPanel's internal apply sink) can post
    // without needing friend status -- this is already a thin
    // wrapper over the CpuManager queue.
public:
    // False when the user answered No to the question about discarding
    // history, which drops the command.
    bool PostCommand (WORD id, const string & payload = "");

    // Posts a command past the queue's gate, so no question about the history
    // opens behind live.
    void PostUngatedCommand (WORD id, const string & payload = "");

    //  Whether the CPU thread is doing work for a debugger client, whose
    //  reports go to an infobar: a client's command, or the end of a disk save
    //  or an insert that a client's command started.
    bool IsUnattended () const;


    // The failure-path counterpart of FlushPendingNotifications. Only
    // CreateEmulatorWindow drains the queue, and a startup that fails before
    // it never gets there. wCassoMain calls this on its failure exit; a system
    // box is the only surface left. Static because it runs after the shell
    // has given up.
    static void  ShowPendingNotificationsWithoutWindow ();


private:
    // Machine switching delegated to MachineManager. Kept as a
    // public delegator so the existing IDM_FILE_OPEN command-queue
    // path can call the shell without learning the manager.
    HRESULT               SwitchMachine         (const std::wstring & machineName);
    void                  ShowMachinePicker     ();
    const std::wstring  & GetCurrentMachineName () const { return m_machine.GetCurrentMachineName(); }


    // //e/c auxiliary 64 KiB RAM bank (nullptr on ][/][+). Used by the clipboard
    // text scrape to read the aux half of an 80-column screen.
    const Byte *  GetAuxRamBuffer() const;

    // //e/c main RAM as the display sees it, whatever the CPU's banking
    // (nullptr on ][/][+, where the bus serves it). Used by the clipboard text
    // scrape to read the main half.
    const Byte *  GetMainRamBuffer() const;

    // The Apple ///'s display, or nullptr on an Apple II.
    const Apple3Video *  GetApple3Video() const;

    // Base directory for user preferences. SettingsPanel.CommitApply
    // uses this as the fallback save path when the unified store is not
    // available.
    const std::wstring &  GetAssetBaseDir () const { return m_machine.GetAssetBaseDir(); }

    // Per-machine pending-strip directory (FR-026):
    // <assetBase>/Machines/<current machine>/PendingPrint.
    fs::path  GetPendingPrintDir () const
    {
        return m_machine.GetPendingPrintDir();
    }

    // The 3D scene renders whenever a skeuo theme is active and the models
    // loaded. The DRIVES are not optional -- they are 3D objects in every
    // skeuo presentation; compact themes keep their flat widgets.
    bool    DeskSceneActive      () const;

    // ...and the monitor on top of that, which the user CAN turn off: the
    // picture then sits on a flat rect at classic sizes with the 3D drive
    // row still composed in the band below it. Everything keyed off the
    // curved glass -- the glass-fill fullscreen, the inverse-projected
    // pointer mapping, the Ctrl+0 solve -- follows this, not DeskSceneActive.
    bool    CrtMonitorActive     () const;

    // The drives collapse out of view until summoned: always in fullscreen,
    // and windowed when auto-hide is on.
    bool    AreDrivesAutoHidden  () const;

    // Auto-hidden on the desk with the monitor, windowed or fullscreen: the
    // drives are real scene objects that rise in front of the monitor.
    bool    IsDeskSlideActive    () const;

    // The drives are on the slide-up strip at the bottom edge: auto-hidden
    // anywhere but the desk with the monitor.
    bool    AreDrivesOnStrip     () const;

    // The pointer in client pixels, when Casso is the active app and the
    // pointer is over this window rather than one covering it.
    bool    TryGetHoverPoint     (POINT & outPt) const;

public:
    // A file dropped on a drive, the recorder or the rest of the window.
    // The rest of the window is a drop target registered under the drives
    // and the recorder, for BASIC programs alone.
    enum class DropAction
    {
        MountDisk,
        InsertTape,
        LoadBasic,
        None,
    };

    // Past the tags of every drive: the Disk II drives, the recorder, the
    // desk's other drives and the drive bar's (DriveDropRule).
    static constexpr int  kScreenDropTag = 0x7FFF;

    static DropAction  GetDropAction           (int tag, const std::wstring & path);

private:
    void          OnFileDropped              (int tag, const std::wstring & path);
    void          LoadDroppedBasic           (const std::wstring & path);
    bool          TryGetDroppedBusinessBasic (const std::vector<Byte> & bytes, std::vector<Byte> & tokenized, std::string & error);
    bool          IsBusinessBasicMachine     ();
    void          RegisterScreenDropTarget   ();
    std::wstring  GetDropDriveLabel          (int tag);

    // The drive under a drop tag, when it takes a disk while the machine
    // runs, and whether it takes the image.
    bool               TryGetDropDrive         (int tag, ReceivingDrive & outDrive, DriveAddress & outAddress);
    bool               IsDropAccepted          (int tag, const ImageClass & image);

    // The operating system's pickers, behind their seam. The shell owns the
    // Win32 implementation; whoever needs to put one up asks for the
    // interface, and a test hands its own in.
    IHostDialogs &  GetHostDialogs () noexcept { return m_hostDialogs; }

    //  The PC's COM ports, which the serial pages list.
    IHostSerialPorts &  GetHostSerialPorts () noexcept { return m_hostSerialPorts; }

    // Keyboard chrome-focus ring (see m_chromeFocusIndex). SetChromeFocusIndex
    // updates the index and refreshes which widget paints its focus visual;
    // HandleChromeFocusKey owns all keydown handling while the ring is active
    // (returns true when the key was consumed); UpdateChromeFocusVisuals
    // pushes the current index into the MainMenu / button / drive widgets.
    void  SetChromeFocusIndex      (int index);
    void  UpdateChromeFocusVisuals ();
    bool  HandleChromeFocusKey     (WPARAM vk);
    bool  IsDriveRowFocused        () const;
    void  MoveFocusOffClosedFan    ();

    // The infobar at a ring index, or null for an index of anything else. Tab
    // passes over one that is hidden or has no button.
    DxuiInfoBar *  GetInfobarAtFocusIndex (int index) const;
    void           StepChromeFocus        (bool isForward);
    bool           TryInfobarFocusKey     (WPARAM vk);
    void           DropHiddenInfobarFocus ();

    // The chrome state a keydown's owner is decided over, and the hand-off to
    // whichever part of the chrome that owner names. Keeping the decision in
    // ShellKeyRouting is what lets OnChar suppress exactly what OnKeyDown
    // claimed without asking the same question a second time.
    ShellKeyRouting::State  GetKeyRoutingState () const;
    void                    DispatchShellKey   (ShellKeyOwner owner, WPARAM vk);

public:

    //  How a keydown's owner is decided. Defaults to the real classifier; a
    //  test substitutes its own to drive a verdict the chrome would be
    //  laborious to arrange, and to see that OnKeyDown asks at all. Same
    //  shape as DxuiToolbar::SetClock.
    using KeyOwnerFn = std::function<ShellKeyOwner (const ShellKeyRouting::State &, WPARAM)>;

    void  SetKeyOwnerFn (KeyOwnerFn fn)  { m_keyOwnerFn = std::move (fn); }

    //  The window a modal goes over: the top-level window that owns the
    //  foreground window when that is an enabled window of this thread, such
    //  as the debugger window, else the fallback, the emulator window.
    //  DescribeDialogOwner reads those facts about the foreground window
    //  from the system, so the choice is made from them alone.
    struct DialogOwnerCandidate
    {
        HWND  rootOwner    = nullptr;
        bool  isThisThread = false;
        bool  isEnabled    = false;
    };

    static DialogOwnerCandidate  DescribeDialogOwner (HWND foreground);
    static HWND                  ChooseDialogOwner   (const DialogOwnerCandidate & foreground, HWND fallback);


    // The EHM user-notification sink, installed with SetNotifyFunction so
    // every CHRN / CBRN in the tree reports through Casso's own themed
    // dialog. Nothing had ever installed one, so they all fell through to
    // EhmNotifyUser's built-in path and became raw Win32 message boxes.
    //
    // Static because SetNotifyFunction takes a plain function pointer; it
    // forwards to the one live shell. Public because GuiMain installs it.
    static void  NotifyUser (const wchar_t * message);

    // Holds a report raised before there is a window to show it in. Public
    // and static because wCassoMain installs the sink before the shell exists.
    static void  QueueNotification (const std::wstring & message);

private:

    // The posted messages OnAppMessage passes on by kind: the disk messages,
    // the input messages and the game-port input among them, and the window's
    // side of a machine switch.
    DxuiMessageResult  OnDiskAppMessage         (UINT msg, LPARAM lParam);
    DxuiMessageResult  OnInputAppMessage        (UINT msg);
    void               ApplyPostedGamePortInput ();
    void               ReflectMachineChange     ();

    // Changes the running machine's config to match a setting that took effect
    // with no power cycle.
    void               UpdateRunningConfig      (const std::function<bool (MachineConfig &)> & update);

    // Shows the supplied dialog modally as a MessageDialog (a DxuiWindow
    // shown via ShowModalDialog). Returns the resultCode of the chosen button,
    // or -1 on close-gesture.
    virtual int  ShowModalDialog (const DialogDefinition & def);

    // Shows one notification, marshaling as needed. Callable from any
    // thread: a flush that fails on the CPU thread reports through here.
    void         ShowNotification (const std::wstring & message);

    // Hands a notification to the message pump instead of showing it here.
    // For callers that are themselves inside a message being handled -- a
    // dialog's OK handler, say -- where a modal opened inline would run a
    // nested loop against a window still mid-commit.
    void         PostNotification (const std::wstring & message);

    // Replays notifications raised before the window existed. Startup reports
    // a bad prefs file before there is anything to parent a dialog to, and a
    // queued message that appears a moment later beats a bare Win32 box.
    void         FlushPendingNotifications ();

    // Render a "simple" dialog (text + buttons + an optional Info /
    // Warning / Error glyph icon -- no custom body, tick, hyperlinks,
    // app-bitmap icon, or resizable mode) as a MessageDialog (DxuiWindow
    // shown via ShowModalDialog). Returns the chosen button's resultCode (or
    // def.closeBoxResult / -1 on a close gesture).
    int          ShowSimpleDialogViaDxui (const DialogDefinition & def);

    // The shell's components, each owned here and reached through its
    // getter. Held by pointer so this header needs only their names.
    std::unique_ptr<EmulatorUpdaterHost>  m_updaterHost;
    std::unique_ptr<ShellUpdater>         m_updater;

    // MachineManager, WindowCommandManager and the shell's components touch
    // enough shell state during construction and command dispatch that
    // friend declarations are the pragmatic seam; no new global state is
    // introduced.
    friend class ShellChrome;
    friend class ShellFrameRateReadout;
    friend class ShellNotices;
    friend class ShellStandInBar;
    friend class ShellToolbarEntries;
    friend class ShellRenderer;
    friend class ShellWindow;
    friend class ShellDeskScene;
    friend class ShellDisks;
    friend class ShellDrivePickers;
    friend class ShellPrinter;
    friend class ShellSettings;
    friend class ShellStateSave;
    friend class ShellStatusBar;
    friend class ShellSerialCard;
    friend class ShellNetworkCard;
    friend class ShellTapeDeck;
    friend class EmulatorUpdaterHost;
    friend class MachineManager;
    friend class WindowCommandManager;
    friend class MachineConfigSheet;
    friend class SettingsSheet;
    friend class SettingsApplyHost;
    friend class SettingsDisplayCrtBridge;
    friend class SettingsMachineCatalog;

    HINSTANCE  m_hInstance             = nullptr;
    HWND       m_hwnd                  = nullptr;

    // Whether OnModalLoopTick can draw: from the end of InitializeUiShell until
    // the window is destroyed. A dialog can open before and after that.
    bool       m_canDrawFrames         = false;

    // Authoritative per-window DPI scaler. Mirrors the one inside
    // DxuiHwndSource; updated from OnDpiChanged and seeded after
    // m_host->Create() returns. The chrome-band dock scales its band
    // thicknesses through this member.
    DxuiDpiScaler       m_scaler;

    //  Winsock for the Uthernet II and the serial attachments, and the PC's
    //  COM ports. Declared ahead of the machine so they are destroyed after
    //  it: the host sockets close before WSACleanup.
    Win32HostNetwork        m_hostNetwork;
    Win32HostSerialPorts    m_hostSerialPorts;

    //  Windows Firewall's verdicts for this program, for the Network
    //  settings page. Read on the UI thread, which is OLE initialized.
    Win32NetworkChanges     m_networkChanges;
    Win32FirewallChanges    m_firewallChanges;
    Win32HostFirewall       m_hostFirewall;
    FirewallMonitor         m_firewall;
    ListenGate              m_listenGate;   // the firewall's verdicts, for the CPU thread's listens

    //  Notices raised before the window exists, displayed once it does.
    std::vector<std::wstring>                                          m_pendingNotices;
    std::vector<CommandLineOptions::EmulatorOptions::BlockAttachment>  m_runHdAttachments;
    std::vector<CommandLineOptions::EmulatorOptions::BlockAttachment>  m_runSmartPortAttachments;

    //  The running machine's config with the --hd and --smartport images, when
    //  it was built with any.
    std::unique_ptr<MachineConfig>                                     m_attachedConfig;

    //  The emulated machine: bus, CPU, devices, video modes, and the
    //  configuration and identity that say which machine this is. Everything
    //  the emulator wraps around a machine stays on this class and reaches
    //  the machine through here.
    MachineHost             m_machine;

    size_t                 m_traceCapacity = 0;       // --trace ring size (entries); 0 = off
    uint64_t               m_prngSeed      = 0;       // power-on DRAM seed; --seed overrides
    bool                   m_imageWatchDisabled = false;  // --no-image-watch (undocumented)
    bool                                         m_openDebuggerAtStart = false; // --debugger
    std::unique_ptr<class SerialTrafficLog>    m_serialLog;       // --serial-log; null without it

    //  The files through which Casso Explorer finds this Casso's serial ports
    //  on TCP.
    std::unique_ptr<class IFileSystem>           m_linkFileSystem;
    std::unique_ptr<class IProcessProbe>         m_processProbe;
    std::unique_ptr<class RunningCassoRegistry>  m_runningRegistry;
    std::atomic<bool>                            m_traceDumped     { false };   // one-shot guard for DumpTrace
   

    // The host audio output and every source mixed into it.
    std::unique_ptr<ShellAudio>  m_audio;

    // The preferences, the store that keeps them, the UI thread's file system,
    // the theme catalog and both settings sheets. Declared early so it outlives
    // every component and manager that holds a reference into it.
    std::unique_ptr<ShellSettings>  m_settings;

    // The menu, toolbar, chrome bands, tooltips, notices and switch strip,
    // and the chrome theme they are painted in.
    std::unique_ptr<ShellChrome>  m_chrome;

    // The framebuffer renderer, the CPU and UI framebuffers, the render-skip
    // gate and frame clock, the color mode, the present and screenshots.
    // Declared ahead of the host and the CPU manager, so it outlives both.
    std::unique_ptr<ShellRenderer>  m_renderer;

    // The window's placement and size, title, icon, accelerators, OLE and
    // drag-drop target.
    std::unique_ptr<ShellWindow>  m_window;

    // Open Apple+Escape for the Apple ///. Windows switches windows for
    // Alt+Escape otherwise.
    Win32Apple3KeyHook            m_apple3KeyHook;


protected:

    //  Reachable by a test subclass, the way TestCpu reaches Cpu's. These two
    //  are the whole observable surface of the keystroke path: whether a
    //  claimed key armed the swallow, and whether a character reached the
    //  guest. Everything else here stays private.

    // Set when OnKeyDown claims a keydown whose synthesized WM_CHAR must not
    // reach the guest keyboard latch -- an open picker, the focus ring, or
    // Esc leaving paddle mode. One shot: OnChar
    // consumes it, and OnKeyDown clears it on the way in.
    bool                       m_swallowMetaChar = false;

    // What the layout reads about the machine, taken under the machine's
    // lifetime lock on the UI thread (RefreshMachineChromeFacts).
    MachineChromeFacts         m_chromeFacts;

    // The classifier OnKeyDown routes through. A member rather than a direct
    // call so a test can substitute one; see SetKeyOwnerFn.
    KeyOwnerFn                 m_keyOwnerFn      = &ShellKeyRouting::GetKeyOwner;

    // Apple ][ framebuffer viewport inside the host's root panel. Sized by
    // EmulatorShell whenever chrome layout changes; the bounds-changed
    // callback forwards the new rectangle to m_d3dRenderer.SetTargetBounds so
    // the renderer knows where to composite the framebuffer. Non-owning
    // pointer; the panel tree owns the DxuiViewport instance. Every key and
    // character the guest receives travels through it, which is why a test
    // needs to see it.
    DxuiViewport             * m_viewport        = nullptr;

    // Applies the saved settings that the running machine's devices and sounds
    // use: the drive sounds, the tape settings and the //c case switches. The
    // one path for startup and for a machine switch. Null for a machine with
    // no saved $cassoUiPrefs block, which gets the defaults.
    void  ApplyMachineDevicePrefs    (const JsonValue * uiPrefs);

    // The keyboard focus ring's stops, and the one Tab moves to.
    ChromeFocusOrder  GetChromeFocusOrder    () const;
    int               GetNextChromeFocusStop (int index, bool isForward) const;

    // The Storage menu's rows, with a submenu for each drive the machine has.
    std::vector<DxuiPopupMenuItem>  BuildStorageMenuRows ();

    // The flat drive band's row, for the band layout tests: lay the row out
    // in a client of the given size with no band below it, and read back
    // where the drives and the recorder landed.
    void  LayoutDriveRowForTest      (int clientW, int clientH, UINT dpi, int visibleCount);
    RECT  GetDriveRectForTest        (size_t drive) const;
    RECT  GetTapeAnchorForTest       () const;
    void  SetRecorderAttachedForTest (bool attached);

    // For the exit choice tests: a debugger EXIT request, and a function that
    // replaces the disk inspector's unsaved-changes confirmation. The function
    // returns whether the close goes ahead, and may call afterSave first, as
    // a Save in the confirmation does.
    ExitOutcome  RequestExitForTest (const ExitRequest & request);

    std::function<bool (std::function<void()> afterSave)>  m_inspectorDiscardFn;

    // Makes a thread the UI thread: the one the window belongs to.
    void         SetMainWindowForTest (HWND hwnd) { m_hwnd = hwnd; }

    // Whether a command for the CPU thread is queued.
    bool         HasPendingCommandsForTest () { return m_cpuManager.HasPendingCommands(); }

    // The part of the CPU thread's service pass for the disk inspector.
    void                  PublishInspectorWhilePaused ();
    ShellInspectorHost  & GetInspectorHostForTest     () { return m_inspectorHost; }

    // Replaces the test for unsaved edits in a disk inspector.
    std::function<bool ()>                                 m_inspectorEditsFn;

    // Called when the disk inspectors are disabled, and enabled again.
    std::function<void (bool isEnabled)>                   m_inspectorEnableFn;

private:

    // The 3D desk, its fullscreen strip, labels, compass and framing.
    std::unique_ptr<ShellDeskScene>  m_scene;

    // DxuiHwndSource running in full-ownership mode. Owns the main
    // HWND (registers WNDCLASS "CassoWindow", calls CreateWindowExW,
    // and applies DwM rounded-corners / immersive-dark / extended
    // frame). Created with `createSwapChain = true` so the host owns
    // the D3D11 device + DXGI swap chain and runs the panel-tree paint
    // pump; the Apple ][ framebuffer renderer composites into that back
    // buffer via the host's before-present hook, and chrome paints on
    // top via the adopted controls. The host owns the caption (title +
    // icon + min/max/close) itself and classifies caption / system-button
    // / resize-edge NC hits, so no SetHitTestDelegate is installed.
    // EmulatorShell is the IDxuiHostClient so all consumer-side Win32
    // messages (WM_KEYDOWN, WM_COMMAND, WM_SIZE, ...) dispatch through the
    // OnXxx overrides above.
    std::unique_ptr<DxuiHwndSource>  m_host;

    RECT                             m_viewportBoundsPx  = {};


    // Native UI shell. Owns the painter, text renderer, hit-tester,
    // focus manager, animation broker, and input translator. Wired
    // onto D3DRenderer's after-blit hook so chrome composites every
    // frame between the emulator blit and Present.
    UiShell                    m_uiShell;


    // The printer drain, the print preview, the status light and the print
    // dialog. Declared after the machine so the drain thread is torn down
    // (joined) before the card it drains.
    std::unique_ptr<ShellPrinter> m_printer;

    // CPU-thread lifecycle, run/pause/step transitions, the UI -> CPU
    // command queue, and the paste buffer all live on CpuManager. The
    // shell wires its per-frame and per-command callbacks at startup
    // and otherwise reads the manager's transition state through the
    // IsRunning() / IsPaused() / GetSpeedMode() accessors.
    CpuManager                    m_cpuManager;

    // The update installer's save: the window thread's request to return to
    // the live end and the CPU thread's answer.
    DeploySave                    m_deploySave;

    // The debugger: its window and session, reverse execution and the
    // replays of history, and the debug channel. Declared after the CPU
    // manager it drives, so it is destroyed before it.
    class                           DebuggerHost;
    std::unique_ptr<DebuggerHost>   m_debuggerHost;   // what the debugger asks of the shell; outlives it
    std::unique_ptr<ShellDebugger>  m_debugger;

    // Host input to the guest. Declared after the debugger, whose gate it
    // asks behind live, so it is destroyed first.
    class                           InputHost;
    std::unique_ptr<InputHost>      m_inputHost;      // what the input component asks of the shell; outlives it
    std::unique_ptr<ShellInput>     m_input;

    uint32_t                      m_cyclesPerFrame  = 17050;

    // Automatic machine states: whether this launch's command line mounted a
    // disk or a tape (true until the user switches away from its machine), the
    // user's choice in the prompt that protects the earlier automatic state,
    // whether to keep or replace that state with no prompt, whether the switch in progress is loading a state file, and the folder
    // and exit report a test sets.
    bool                           m_isCommandLineMediaSession  = false;
    std::atomic<bool>              m_isAutoStateReplaceApproved { false };

    // The automatic state didn't load and couldn't be moved aside.
    std::atomic<bool>              m_isAutoStateUnresumed       { false };
    std::atomic<SavedStateChoice>  m_savedStateChoice           { SavedStateChoice::Ask };
    PendingExitChoice              m_exitChoice;

    // The choice of the debugger client that is closing Casso, or Copy when
    // Windows is signing out or shutting down. While it is set, no dialog or
    // box about a disk opens.
    std::optional<UnsavedDisksChoice>  m_clientClose;
    bool                               m_isSavedAtSessionEnd    = false;
    bool                               m_areDisksSavedAtExit    = false;

    // CPU thread: the command running came from a debugger client, so what it
    // reports goes to an infobar.
    std::atomic<bool>              m_isUnattended               { false };
    bool                           m_isLoadingStateSwitch       = false;
    std::filesystem::path          m_stateFolder;
    ExitReport                     m_exitReport;
    ExitPicker                     m_exitPicker;
    std::string                    m_unsavedAtSwitch;

    //  The machine was behind live when the CPU thread stopped, and couldn't
    //  be moved to live. Set on that thread, and read once it has stopped.
    bool                           m_isLiveLostAtExit = false;

    // The notices of the commands that ran as the CPU thread stopped.
    std::mutex                     m_collectedMutex;
    std::vector<std::wstring>      m_collectedNotices;
    bool                           m_isCollectingNotices = false;


    // Keyboard focus ring across the painted chrome ("Z" Tab order, left
    // to right, top to bottom): -1 = guest (//e has focus), 0..6 = the
    // seven menu titles File..Help, 7 = joystick-mode button, 8/9 = drive
    // widgets 1/2. Entered via F10 or a mouse click on a chrome element;
    // exited via Esc/F10 or a click in the emulator viewport. While active
    // (>= 0) every keydown is consumed so letters never leak to the //e.
    int             m_chromeFocusIndex      = -1;

    // The disk inspector windows, one per disk, and the host through which
    // the CPU thread services their requests.
    vector<std::unique_ptr<DiskInspectorEntry>>  m_diskInspectors;
    vector<HWND>                                 m_disabledInspectors;   // for an update install
    ShellInspectorHost                           m_inspectorHost { m_cpuManager, m_machine };

    // The hard disks' and 3.5-inch disks' files. CPU thread only.
    ImageChangeMonitor  m_imageMonitor { m_machine.GetStorage() };

    // The host services the clipboard manager and the dialogs go through.
    // Declared ahead of the manager, which holds a reference to the clipboard.
    Win32Clipboard                            m_hostClipboard;
    // An image request opens the Casso Explorer picker, and any other
    // opens Windows' dialog.
    Win32HostDialogs                          m_win32Dialogs;
    CassoHostDialogs                          m_hostDialogs { m_win32Dialogs, [this] (HWND owner, PickerRequest request, PickerOutcome & outOutcome) { return RunModalPicker (owner, std::move (request), outOutcome); } };


    std::unique_ptr<ClipboardManager>         m_clipboardManager;
    std::unique_ptr<ShellDisks>               m_disks;
    std::unique_ptr<ShellStateSave>           m_stateSave;
    std::unique_ptr<ShellTapeDeck>            m_tapeDeck;
    std::unique_ptr<ShellDrivePickers>        m_drivePickers;
    std::unique_ptr<ShellSerialCard>          m_serialCard;
    std::unique_ptr<ShellNetworkCard>         m_networkCard;
    std::wstring                              m_lastListenProblem;   // CPU thread: the sentence last passed to m_networkCard
    std::unique_ptr<MachineBuilder>           m_machineBuilder;
    std::unique_ptr<MachineManager>           m_machineManager;
    std::unique_ptr<WindowCommandManager>     m_windowCommandManager;
};




