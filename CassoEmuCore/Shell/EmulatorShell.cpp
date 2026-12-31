#include "Pch.h"
#include "Shell/Components/ShellInput.h"

#include "Shell/EmulatorShell.h"
#include "Shell/ShellDebugger.h"
#include "Shell/EmulatorShellDebuggerHost.h"
#include "Shell/EmulatorShellInputHost.h"
#include "Shell/MachineManager.h"
#include "Shell/MachineBuilder.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellRenderer.h"
#include "Shell/Components/ShellWindow.h"
#include "Shell/ClipboardManager.h"
#include "Shell/WindowCommandManager.h"
#include "Shell/Components/ShellDeskScene.h"
#include "Config/UserConfigStore.h"
#include "Ui/ThemeManager.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/WindowManager.h"
#include "Devices/Disk/UnsavedDiskReport.h"
#include "Shell/DiskManager.h"
#include "Shell/EmulatorShellInternal.h"
#include "Shell/Components/ShellAudio.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/Components/ShellStateSave.h"
#include "Shell/Components/ShellDrivePickers.h"
#include "Shell/Components/ShellPrinter.h"
#include "Shell/Components/ShellSerialCard.h"
#include "Shell/Components/ShellNetworkCard.h"
#include "Shell/Components/ShellTapeDeck.h"
#include "Shell/Components/EmulatorUpdaterHost.h"
#include "Shell/Components/ShellUpdater.h"
#include "AssetBootstrap.h"
#include "Config/MonitorCatalog.h"
#include "Config/LaunchPlacement.h"
#include "Config/MachineInputPrefs.h"
#include "Controllers/ControllerProfileStore.h"
#include "Config/CrtPresets.h"
#include "Config/CrtResolver.h"
#include "Print/PrintJobStore.h"
#include "Machines/Apple2/Common/PrinterCard.h"
#include "Ui/PrinterPanel.h"
#include "Ui/DiskInspector/DiskInspectorWindow.h"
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
#include "Shell/FramePacing.h"
#include "Shell/Input/AppleKeyMapping.h"
#include "Shell/Layout/DriveRowLayout.h"
#include "Machines/Apple2/Common/AppleMouse.h"
#include "Core/Prng.h"
#include "Config/DiskSettings.h"
#include "Core/UnicodeSymbols.h"
#include "Core/MachineConfig.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/UthernetCard.h"
#include "Machines/Apple3/Apple3System.h"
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
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Seams/Win32IntentChannel.h"
#include "Devices/Disk/PreservedCopy.h"
#include "Shell/DiskManager.h"
#include "Shell/ControllerInputThread.h"
#include "Ui/ThemeManager.h"
#include "Machines/MachineDefinition.h"
#include "Shell/MachineGamePortSink.h"
#include "Seams/Win32ControllerBackend.h"
#include "Devices/BlockDevice/BlockDeviceAttachments.h"
#include "Seams/Win32DiskFileIo.h"
#include "Seams/IProcessProbe.h"
#include "CassoLink/RunningCassoRegistry.h"
#include "Config/Win32FileSystem.h"
#include "Devices/SerialTrafficLog.h"

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "shcore.lib")





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell
//
//  Builds only what needs no configuration. Anything that depends on the
//  resolved asset directory or the chosen machine waits for Initialize --
//  DiskManager in particular, because it needs a UserConfigStore that does
//  not exist until the asset base dir is known.
//
//  The Prng is the deterministic stand-in for indeterminate //e DRAM at
//  power-on (FR-035), shared by every device that re-seeds in PowerCycle. Its
//  seed mixes two weakly-correlated host sources so consecutive launches land
//  on different power-on patterns instead of the same one every time; tests
//  pin the seed through the harness rather than coming through this path.
//
//  Debug builds log that seed, because a fault caused by uninitialized DRAM
//  is otherwise unreproducible. Re-running with the same seed reproduces
//  byte-identical DRAM at every PowerCycle, which is the first thing needed
//  to chase a flaky illegal-opcode fault.
//
//  The machine host creates its VideoTiming, and the shell has one host
//  for every machine switch, so all three machine kinds share one
//  17,030-cycle frame counter behind $C019 (RDVBLBAR) and a switch doesn't
//  restart the beam (FR-033 / T055).
//
////////////////////////////////////////////////////////////////////////////////

EmulatorShell::EmulatorShell() :
    m_firewallChanges (m_networkChanges),
    m_firewall (m_hostFirewall, &m_firewallChanges, Win32HostFirewall::ReadThisProgram())
{
    // / FR-035. The Prng is the deterministic stand-in for
    // indeterminate //e DRAM at power-on, shared across every device that
    // re-seeds in PowerCycle. The seed is derived from a couple of
    // weakly-correlated host sources so consecutive launches hit
    // different patterns; tests pin the seed directly via the test
    // harness instead of going through this path.
    uint64_t    seed = static_cast<uint64_t> (time (nullptr));



    seed ^= static_cast<uint64_t> (GetCurrentProcessId()) << 32;

    SetPrngSeed (seed);

    m_machine.GetDiskStore().GetClientWork().SetCommandTest ([this] { return m_isUnattended.load(); });

    m_settings      = std::make_unique<ShellSettings> (*this);
    m_window        = std::make_unique<ShellWindow> (*this);
    m_updaterHost   = std::make_unique<EmulatorUpdaterHost> (*this);
    m_updater       = std::make_unique<ShellUpdater> (*m_updaterHost);
    m_audio         = std::make_unique<ShellAudio>();
    m_tapeDeck      = std::make_unique<ShellTapeDeck> (*this);
    m_printer       = std::make_unique<ShellPrinter> (*this);
    m_disks         = std::make_unique<ShellDisks> (*this);
    m_stateSave     = std::make_unique<ShellStateSave> (*this);
    m_drivePickers  = std::make_unique<ShellDrivePickers> (*this);
    m_serialCard    = std::make_unique<ShellSerialCard> (*this);
    m_networkCard   = std::make_unique<ShellNetworkCard> (*this);
    m_scene         = std::make_unique<ShellDeskScene> (*this);
    m_chrome        = std::make_unique<ShellChrome> (*this);
    m_chrome->SetDriveTipFn ([this] (POINT clientPx, DxuiTip & tip) { return TryGetDriveTip (clientPx, tip); });
    m_renderer      = std::make_unique<ShellRenderer> (*this);

    m_debuggerHost = std::make_unique<DebuggerHost> (*this);
    m_debugger     = std::make_unique<ShellDebugger> (*m_debuggerHost, m_machine, m_cpuManager, m_settings->GetPrefs().debugger);
    m_inputHost    = std::make_unique<InputHost> (*this);
    m_input        = std::make_unique<ShellInput> (*m_inputHost, m_machine, *m_debugger);

    // A pause stops the machine on the instruction boundary after it is asked
    // for, rather than at the end of the frame the CPU thread is running.
    m_machine.GetRunner().SetStopFlag (&m_cpuManager.GetPauseFlag());

    m_clipboardManager = std::make_unique<ClipboardManager> (m_hostClipboard,
                                                              m_machine.GetMemoryBus(),
                                                              m_cpuManager.GetCommandMutex(),
                                                              m_cpuManager.GetPasteBuffer(),
                                                              m_renderer->GetFramebufferMutex(),
                                                              m_renderer->GetUiFramebuffer(),
                                                              kFramebufferWidth,
                                                              kFramebufferHeight,
                                                              &m_machine.GetRefs().keyboard);

    // DiskManager construction is deferred to Initialize -- it needs
    // a UserConfigStore reference and that's created at Initialize
    // time once the asset base dir is resolved.

    MachineBuildServices  services;

    m_linkFileSystem  = std::make_unique<Win32FileSystem>();
    m_processProbe    = std::make_unique<Win32ProcessProbe>();
    m_runningRegistry = std::make_unique<RunningCassoRegistry> (*m_linkFileSystem, *m_processProbe, RunningCassoRegistry::GetDefaultFolder());
    m_machine.GetConnectors().SetRunningRegistry (m_runningRegistry.get());

    m_audio->BindBuildServices (services);

    m_printer->BindBuildServices (services);

    services.hostNetwork            = &m_hostNetwork;
    services.hostSerialPorts        = &m_hostSerialPorts;
    services.listenGate             = &m_listenGate;
    services.traceCapacity          = &m_traceCapacity;
    services.imageWatchDisabled     = &m_imageWatchDisabled;
    services.serialLog              = &m_serialLog;
    services.requestPowerCycle      = [this] () { m_machineManager->PowerCycle(); };

    m_machineBuilder = std::make_unique<MachineBuilder> (m_machine, services);

    m_machineManager = std::make_unique<MachineManager> (*this);

    m_windowCommandManager = std::make_unique<WindowCommandManager> (*this);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::GetShownDriveStatus
//
////////////////////////////////////////////////////////////////////////////////

const DriveStatus & EmulatorShell::GetShownDriveStatus() const
{
    static const DriveStatus  s_noDrives;
    DiskManager             * manager = (m_disks != nullptr) ? m_disks->GetManager() : nullptr;



    return (manager != nullptr) ? manager->GetShownDriveStatus() : s_noDrives;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ~EmulatorShell
//
//  Teardown is ordered by who points at whom, and every step below is placed
//  against a dangling reference it would otherwise create.
//
//  The CPU thread stops first: nothing can be safely destroyed while it is
//  still executing instructions against these devices.
//
//  Dirty disks are flushed before anything owning them unwinds, so a clean
//  quit never loses user writes (T097 / FR-025).
//
//  Adopted chrome is released explicitly. m_mainMenu and m_driveChrome
//  are registered into m_host->GetRoot() as RAW pointers via
//  DxuiPanel::Adopt, and they are members of this object -- so field-by-field
//  destruction below would leave the host's panel tree holding pointers into
//  a partially destroyed shell. ClearAdopted cuts those links while every
//  member is still whole. (The caption bar is host-owned, not adopted, and is
//  deliberately not in that set.)
//
//  OLE is uninitialized last, and only if this object initialized it.
//
////////////////////////////////////////////////////////////////////////////////

EmulatorShell::~EmulatorShell()
{
    HRESULT                         hrFlush = S_OK;
    std::vector<UnsavedDiskReport>  unsaved;



    // Before anything else tears down: a notification arriving mid-teardown
    // must not reach a half-destroyed shell.
    SetNotifyFunction (nullptr);
    s_pNotifyShell = nullptr;

    // The update workers next: a download in flight is canceled, and every
    // worker is joined before anything it posts to or reads from goes.
    m_updater->StopUpdateService();

    // The window posts to the CPU thread through this shell, so it is cut off
    // before either goes.
    m_debugger->DestroyWindow();

    //  THE CONTROLLER STACK GOES BY HAND, HERE, for the same reason. Its
    //  members are declared after the window, so member-order destruction
    //  leaves the HWND alive and dispatching messages after the service is
    //  gone -- and WM_ACTIVATEAPP is exactly the kind that arrives while a
    //  window is being torn down. OnActivateApp guards on the pointer, but a
    //  unique_ptr does not null itself as it destroys, so the guard reads a
    //  stale non-null pointer and calls into freed memory. The crash lands
    //  on the service's mutex, which is the first thing it touches.
    m_input->Stop();

    m_cpuManager.Stop();

    // The CPU thread released the disk store's token as it stopped. Where it
    // never started, the token is this thread's already, and claiming again
    // changes nothing.
    m_machine.ClaimDiskOwnership();

    m_diskInspectors.clear();
    m_drivePickers.reset();

    // The printer panel holds no machine sinks -- just close its window.
    m_printer->ClosePrinterPanel();

    // Both settings windows use the chrome's theme, and the chrome is
    // destroyed before m_settings is.
    m_settings->DestroyWindows();

    // / T097 / FR-025. Final auto-flush of any dirty disks on
    // process shutdown — matches the "graceful exit" requirement from
    // audit §7 so a crash-free quit never loses user writes.
    //
    // THE SHUTDOWN VARIANT, because this runs after the message loop has
    // exited and the CPU thread has stopped, so a posted question would never
    // be delivered and its answer would never be acted on. It runs on this
    // thread, which claimed the disks after the stop, with OLE still
    // initialized -- OleUninitialize is below -- so the store asks through a
    // blocking file dialog instead.
    //
    // SaveAtExit did this already unless OnClose didn't run. A second flush
    // would open a canceled dialog again.
    //
    // After a debugger client's EXIT, no dialog opens, also when OnClose
    // didn't run.
    if (!m_clientClose.has_value())
    {
        m_clientClose = m_exitChoice.Take().unsavedDisks;
    }

    if (m_clientClose.has_value())
    {
        SetNotifyFunction ([] (const wchar_t *) {});
        FinishDiskWork (kExitIoTimeoutMs);
        m_machine.GetDiskStore().GetFlusher().FlushAllForClose (*m_clientClose == UnsavedDisksChoice::Copy, unsaved);
    }
    else if (!m_areDisksSavedAtExit)
    {
        FinishDiskWork (kExitIoTimeoutMs);
        hrFlush = m_machine.GetDiskStore().GetFlusher().FlushAllForShutdown();
        IGNORE_RETURN_VALUE (hrFlush, S_OK);
    }

    // The store's completions are about to go with it. One is a save that
    // timed out above, and its failure opens the file dialog or a notice. The
    // queue's destructor waits for the file work with no limit too.
    FinishDiskWork (INFINITE);

    // Same idea for a preference change still inside its debounce window:
    // quitting right after a volume nudge would otherwise lose it.
    m_settings->FlushDeferredGlobalPrefs();

    // An update applied when Casso closes, now that the disks and the
    // preferences are written.
    m_updater->CommitPendingUpdateAtExit();

    // Native-only ownership teardown.
    if (m_host)
    {
        m_host->SetDeviceHooks (nullptr, nullptr);
    }

    m_uiShell.Shutdown();
    m_window->ShutdownDragDrop();
    m_disks->GetDriveWidgets().UnloadDocument();
    m_chrome->GetMainMenu().Hide();
    m_chrome->GetMainMenu().SetPopupHost (nullptr);

    // Drop the host's adopted-chrome references before the chrome
    // members or m_host itself go out of scope. The chrome controls
    // (m_mainMenu, m_driveChrome) are raw-pointer-
    // registered into m_host->GetRoot() via DxuiPanel::Adopt; releasing
    // the adoption here keeps the panel from ever holding a dangling
    // pointer during the field-by-field destruction below. (The caption
    // is host-owned, not adopted, so it is not in this set.)
    if (m_host)
    {
        m_chrome->GetDriveWidgetPanel().ClearAdopted();
        m_host->GetRoot().ClearAdopted();
    }

    m_renderer->GetD3D().Shutdown();

    //  This Casso's ports are no longer for Casso Explorer to find, and the
    //  registry goes before the machine does.
    m_machine.GetConnectors().WithdrawSerialPorts();
    m_machine.GetConnectors().SetRunningRegistry (nullptr);

    m_window->UninitializeOle();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetUpdater
//
////////////////////////////////////////////////////////////////////////////////

ShellUpdater & EmulatorShell::GetUpdater()
{
    return *m_updater;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTapeDeck
//
////////////////////////////////////////////////////////////////////////////////

ShellTapeDeck & EmulatorShell::GetTapeDeck()
{
    return *m_tapeDeck;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetAudio
//
////////////////////////////////////////////////////////////////////////////////

ShellAudio & EmulatorShell::GetAudio()
{
    return *m_audio;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPrinter
//
////////////////////////////////////////////////////////////////////////////////

ShellPrinter & EmulatorShell::GetPrinter()
{
    return *m_printer;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDisks
//
////////////////////////////////////////////////////////////////////////////////

ShellDisks & EmulatorShell::GetDisks()
{
    return *m_disks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDeskScene
//
////////////////////////////////////////////////////////////////////////////////

ShellDeskScene & EmulatorShell::GetDeskScene()
{
    return *m_scene;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetChrome
//
////////////////////////////////////////////////////////////////////////////////

ShellChrome & EmulatorShell::GetChrome()
{
    return *m_chrome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRenderer
//
////////////////////////////////////////////////////////////////////////////////

ShellRenderer & EmulatorShell::GetRenderer()
{
    return *m_renderer;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetWindow
//
////////////////////////////////////////////////////////////////////////////////

ShellWindow & EmulatorShell::GetWindow()
{
    return *m_window;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetStartupShowCommand
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SetStartupShowCommand (int nCmdShow)
{
    m_window->SetStartupShowCommand (nCmdShow);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetWindowTitlePrefix
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SetWindowTitlePrefix (const wstring & prefix)
{
    m_window->SetWindowTitlePrefix (prefix);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OpenSerialLog
//
//  A folder in the path that does not exist is created. Each piece is
//  flushed as it is written, so a capture that ends in a crash or a killed
//  process has every byte up to that point.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::OpenSerialLog (const std::filesystem::path & path)
{
    HRESULT                         hr     = S_OK;
    std::error_code                 ec;
    std::shared_ptr<std::ofstream>  file;
    bool                            opened = false;



    if (path.has_parent_path())
    {
        std::filesystem::create_directories (path.parent_path(), ec);
    }

    file   = std::make_shared<std::ofstream> (path, std::ios::binary | std::ios::trunc);
    opened = file->is_open();
    CBREx (opened, HRESULT_FROM_WIN32 (ERROR_OPEN_FAILED));

    m_serialLog = std::make_unique<SerialTrafficLog> ([file] (std::string_view text)
    {
        file->write (text.data(), (std::streamsize) text.size());
        file->flush();
    });

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDefaultSerialLogPath
//
////////////////////////////////////////////////////////////////////////////////

std::filesystem::path EmulatorShell::GetDefaultSerialLogPath (const std::filesystem::path & dataDir, const SYSTEMTIME & now)
{
    std::wstring  name = format (L"serial-{:04}{:02}{:02}-{:02}{:02}{:02}.txt",
                                 now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);



    return dataDir / L"SerialLogs" / name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskSceneActive
//
//  The 3D scene renders whenever a skeuo theme is active and the models
//  loaded. The DRIVES are not optional -- they are 3D objects in every skeuo
//  presentation; compact themes keep their flat widgets.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::DeskSceneActive() const
{
    return !m_chrome->GetTheme().compactDrives && m_scene->IsReady();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSettings
//
////////////////////////////////////////////////////////////////////////////////

ShellSettings & EmulatorShell::GetSettings()
{
    return *m_settings;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrtMonitorActive
//
//  The desk scene, and the monitor on top of it, which the user CAN turn off:
//  the picture then sits on a flat rect at classic sizes with the 3D drive row
//  still composed in the band below it. Everything keyed off the curved glass
//  -- the glass-fill fullscreen, the inverse-projected pointer mapping, the
//  Ctrl+0 solve -- follows this, not DeskSceneActive.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::CrtMonitorActive() const
{
    return DeskSceneActive() && m_settings->GetPrefs().crtMonitor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::AreDrivesAutoHidden
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::AreDrivesAutoHidden() const
{
    return m_renderer->GetD3D().IsFullscreen() || m_settings->GetPrefs().autoHideDrives;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::IsDeskSlideActive
//
//  Windowed with auto-hide on, and always in fullscreen. The desk without a
//  monitor has no monitor to place the drives in front of, so it uses the
//  strip.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::IsDeskSlideActive() const
{
    return AreDrivesAutoHidden() && CrtMonitorActive();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::AreDrivesOnStrip
//
//  Every path that places, draws or hit-tests the strip's drives calls this
//  instead of testing for fullscreen, so auto-hide and fullscreen use the
//  same strip.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::AreDrivesOnStrip() const
{
    return AreDrivesAutoHidden() && !IsDeskSlideActive();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::TryGetHoverPoint
//
//  Hover reveals poll the cursor, which moves over every window on the
//  screen. A pointer over Casso while another program is active, or over a
//  window in front of Casso, doesn't count. A popup Casso owns, such as a
//  menu, counts as Casso.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::TryGetHoverPoint (POINT & outPt) const
{
    HRESULT  hr            = S_OK;
    HWND     foreground    = nullptr;
    HWND     underPointer  = nullptr;
    POINT    screenPt      = {};
    bool     hasCursor     = false;
    bool     isActive      = false;
    bool     isUncovered   = false;
    bool     isConverted   = false;



    CBR (m_hwnd != nullptr);

    foreground = GetForegroundWindow();
    isActive   = foreground != nullptr && GetAncestor (foreground, GA_ROOTOWNER) == m_hwnd;
    CBR (isActive);

    hasCursor = DxuiInputState::GetCursorPos (&screenPt) != FALSE;
    CBR (hasCursor);

    underPointer = WindowFromPoint (screenPt);
    isUncovered  = underPointer != nullptr && GetAncestor (underPointer, GA_ROOTOWNER) == m_hwnd;
    CBR (isUncovered);

    outPt       = screenPt;
    isConverted = ScreenToClient (m_hwnd, &outPt) != FALSE;
    CBR (isConverted);

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LayoutDriveRowForTest
//
//  The flat drive band's row, for the band layout tests: lays the row out in
//  a client of the given size with no band below it.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::LayoutDriveRowForTest (int clientW, int clientH, UINT dpi, int visibleCount)
{
    m_scaler.SetDpi (dpi);
    m_chrome->LayoutDriveWidgetsInCommandBar (m_disks->GetDriveChrome(), 0, clientW, clientH, 1.0f, visibleCount);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDriveRectForTest
//
////////////////////////////////////////////////////////////////////////////////

RECT EmulatorShell::GetDriveRectForTest (size_t drive) const
{
    return m_disks->GetDriveChrome()[drive].GetOuterRect();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTapeAnchorForTest
//
////////////////////////////////////////////////////////////////////////////////

RECT EmulatorShell::GetTapeAnchorForTest() const
{
    return m_tapeDeck->GetAnchor();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetRecorderAttachedForTest
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SetRecorderAttachedForTest (bool attached)
{
    m_tapeDeck->SetRecorderConnected (attached);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Initialize
//
//  Full startup, in the only order that works. Most of the sequence is forced
//  by a dependency, and the ones that are not obvious are called out here.
//
//  OLE comes up early because RegisterDragDrop and IFileDialog (drive-widget
//  click-to-browse) both need the UI thread already in an STA. OleInitialize
//  implies CoInitializeEx(STA), and its S_FALSE "already initialized" result
//  still takes a reference -- which is why m_fOleInitialized is set on both
//  success codes and paired with OleUninitialize at shutdown. A hard failure
//  means something already claimed this thread's apartment with a conflicting
//  model, which is a startup-ordering bug on our side, so it asserts.
//
//  The window is created before the devices because the renderer needs an
//  HWND, and the devices need the renderer's device / context.
//
//  The video watch pages that drive the render-skip gate are not marked here:
//  MachineBuilder::Build marks them on every build, because a machine switch
//  replaces the bus and its marks with it.
//
//  ReconcileInitialClientSize runs after ShowWindow (the non-client frame is
//  not fully materialized before that) but before UpdateWindowTitle, so a
//  wrong-size window never flashes on screen.
//
//  PowerCycle MUST precede MountCommandLineDisks. It seeds DRAM from the
//  shared Prng and runs the 6502 /RESET sequence (FR-034) -- without it the
//  CPU starts at PC=0 and executes uninitialized RAM into a beep loop instead
//  of the firmware prompt. It also ejects every drive and re-binds the engine
//  to the controller's empty internal disk, so mounting first and power-
//  cycling second silently discards the user's image: the engine keeps
//  ticking but AdvanceOneBit exits immediately on an empty track.
//
//  Startup disks reach the MRU the same way every other mount does, through
//  the mount-completion hook, so a --disk1 the loader refuses is reported and
//  is not offered back by the picker next launch. Both the report and the MRU
//  write are posted rather than run here: this is before the message loop, and
//  a modal raised from it would sit in front of a machine nothing is running.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::Initialize (
    HINSTANCE             hInstance,
    const wstring       & machineName,
    const MachineConfig & config,
    const DiskPaths     & diskPaths,
    const string        & tapePath)
{
    HRESULT          hr             = S_OK;
    bool             isLaunchFloppy = false;
    Win32DiskFileIo  imageFiles;



    m_machine.SetCurrentMachineName (machineName);
    m_machine.GetConfig()             = config;
    m_cyclesPerFrame     = config.cyclesPerFrame;

    // The window's first layout reads the config's facts.
    RefreshMachineChromeFacts();

    // wCassoMain installed the sink already; this just gives it a shell to
    // forward to. Anything reported before now is sitting in the queue and
    // is replayed once the window exists.
    s_pNotifyShell = this;

    m_chrome->RegisterDock();
    InitAssetPathsAndStores();

    // Bring up OLE on the UI thread before any RegisterDragDrop / IFileDialog
    // (drive-widget click-to-browse) needs the STA apartment. OleInitialize
    // implies CoInitializeEx(STA); S_FALSE (already initialized) still owns a
    // reference we pair with OleUninitialize at shutdown. A hard failure here
    // means the UI thread's apartment was already claimed with a conflicting
    // model -- a startup-ordering bug on our side, so assert.
    hr = m_window->InitializeOle();
    CHR (hr);

    //  The firewall's verdicts, before the guest can listen on a port.
    m_networkCard->ReadFirewall (true);

    m_renderer->AllocateFramebuffers();

    PrimeChromeThemeEarly();

    hr = CreateEmulatorWindow (hInstance);
    CHR (hr);

    hr = BuildMachineDevices (config);
    CHR (hr);

    // And every later one the built machine's.
    RefreshMachineChromeFacts();

    // The game port's sink and the controller stack, once the window and the
    // machine exist.
    hr = m_input->Start();
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = m_renderer->InitializeRenderer();
    CHR (hr);

    hr = InitializeUiShell();
    CHR (hr);

    // Native-only bootstrap baseline: legacy chrome overlay retired
    // ahead of the native painter. Keep existing command/menu path active.

    // WASAPI audio is initialized on the CPU thread (COM apartment requirement)

    // The window opens in the state the launcher requested, or else in the saved
    // placement's. A window saved maximized opens maximized directly, not with
    // SW_SHOW then SW_MAXIMIZE, which would flash the restored size for a frame.
    ShowWindow (m_hwnd, m_window->GetStartupShowState());

    UpdateWindow (m_hwnd);

    // Reconcile actual client size against the desired framebuffer-sized
    // client now that the window is shown and its NC frame has fully
    // materialized. Done before UpdateWindowTitle so the user never sees
    // the wrong-size window flash.
    m_window->ReconcileInitialClientSize();

    m_window->UpdateWindowTitle();

    // / FR-034. Cold power-on: seed DRAM via the shared Prng and
    // run the 6502 /RESET sequence. Without this, the CPU starts at PC=0
    // and executes uninitialized RAM, leading to garbage on screen and
    // a beep loop instead of the firmware prompt. Mirrors what the
    // headless test harness does after BuildAppleII* construction.
    //
    // Must run BEFORE MountCommandLineDisks: PowerCycle ejects every
    // drive and re-binds the engine to the controller's empty internal
    // disk. Mounting first then power-cycling silently throws away the
    // user's freshly-mounted image (the engine ticks but AdvanceOneBit
    // exits early because trackBits[0] == 0).

    PowerCycle();

    // Every mount reports its outcome through the disks, not just these:
    // installed before the command-line disks go in so those are covered too.
    m_disks->InstallMountReporting();

    // On the //c Plus, drive 1 is the internal 3.5 drive and drive 2 is the
    // first drive on the disk port. The 5.25 drive is last on the port, so
    // it is drive 2 only when no 3.5 drive is ahead of it. It is slot 6
    // drive 1. A temporary machine opened with a 5.25-inch image has that
    // drive for it, so the image goes there.
    if (m_machine.GetRefs().apple2cPlusDiskPort != nullptr && m_machine.GetConfig().isTemporary && !diskPaths[0].empty())
    {
        isLaunchFloppy = DiskImageFacts::Read (imageFiles, diskPaths[0]).IsFloppy525();
    }

    if (isLaunchFloppy)
    {
        m_disks->GetManager()->MountCommandLineDisks ({ diskPaths[0] });
    }
    else if (m_machine.GetRefs().apple2cPlusDiskPort != nullptr)
    {
        DiskManager::DrivePaths  slot6Paths {};



        if (!diskPaths[0].empty())
        {
            m_disks->InsertFloppy35 (0, 0, diskPaths[0]);
        }

        if (m_machine.GetStorage().FindFloppy35 (0, 1) != nullptr)
        {
            if (!diskPaths[1].empty())
            {
                m_disks->InsertFloppy35 (0, 1, diskPaths[1]);
            }
        }
        else
        {
            slot6Paths[0] = diskPaths[1];
        }

        m_disks->GetManager()->MountCommandLineDisks (slot6Paths);
    }
    else
    {
        m_disks->GetManager()->MountCommandLineDisks (diskPaths);
    }

    m_tapeDeck->InsertStartupTape (tapePath);

    ApplyPersistedMachinePrefs();
    ReopenDiskInspector();

    // A launch whose command line mounts media starts cold with them; any
    // other resumes the machine's automatic state, before the CPU thread
    // starts, so the first frame is the resumed machine.
    m_isCommandLineMediaSession = std::ranges::any_of (diskPaths, [] (const string & path) { return !path.empty(); }) || !tapePath.empty();
    ResumeAutoState (true);
    QueueImageNotices();

    // The window's first frame has the disks the launch mounted. The CPU
    // thread has not started, so the store's token is the window thread's.
    (void) m_disks->GetManager()->PublishDriveStatus (true);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InitAssetPathsAndStores
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::InitAssetPathsAndStores()
{
    fs::path         assetBaseDir = AssetBootstrap::GetAssetBaseDirectory();
    fs::path         stockDir     = assetBaseDir / L"Disks";
    std::error_code  ec;



    m_machine.SetAssetBaseDir (assetBaseDir.wstring());
    m_settings->CreateConfigStore (assetBaseDir.wstring());
    m_settings->GetConfigStore()->SetRunningMachine (m_machine.GetConfig());

    // The stock hard disk image is made here the first time a machine lists
    // it. A folder that can't be made leaves those drives empty.
    fs::create_directories (stockDir, ec);

    if (!ec)
    {
        m_machine.GetStorage().SetStockImageFolder (stockDir.string());
    }

    if (!PathResolver::GetDataFolder().empty())
    {
        m_machine.GetStorage().SetCopyFolder ((PathResolver::GetDataFolder() / L"Saved Disks").string());
    }

    m_disks->Initialize (*m_settings->GetConfigStore(), m_settings->GetFileSystem(), m_imageWatchDisabled);

    m_machine.GetStorage().SetHardDiskReturnListener ([this] (int slot, int drive, const std::string & path, HRESULT hr)
    {
        m_disks->OnHardDiskReturned (slot, drive, path, hr);
    });

    m_machine.GetStorage().SetImageListener ([this] (const RestoredImage & image) { m_disks->ReportImage (image); });

    m_audio->AttachTape (&m_machine.GetTape().GetDeck(),
                         [this] () { return m_machine.GetCpu() != nullptr ? *m_machine.GetCpu()->GetBusCyclePtr() : 0; });

    m_tapeDeck->Initialize (*m_settings->GetConfigStore(), m_settings->GetFileSystem());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrimeChromeThemeEarly
//
//  Primes the chrome-affecting theme state BEFORE creating the window so
//  the initial ClientSizeForCenter inside CreateEmulatorWindow reads the
//  right drive-bar thickness. Without this, a user whose persisted
//  activeTheme is compact (DarkModern or RetroTerminal) would get a window
//  sized for the full skeuomorphic strip on first paint, then immediately
//  shrink as soon as ThemeManager::Activate fires its listener later in
//  startup. UserConfigStore needs only assetBaseDir + the UI-thread
//  filesystem, both of which are already live here.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::PrimeChromeThemeEarly()
{
    HRESULT                      hr = S_OK;
    UserConfigStore::LoadReport  report;
    std::wstring                 message;
    std::wstring                 skipped;



    // A missing UserPrefs.json (first run) is reported by LoadAll as success
    // with defaults. A corrupt one is the user's file being unreadable, so we
    // tell them where it broke and reset to defaults so Casso still boots --
    // silently starting over just reads as "Casso lost my settings".
    //
    // Two outcomes to report, and the difference matters to the reader. With a
    // preserved path, LoadAll moved every byte to that file and settings save
    // normally from here. Without one, the file is still where it was and
    // saving is refused until it reads, so the message must not suggest the
    // session will keep anything.
    //
    // Non-asserting on purpose. A malformed prefs file is bad DATA, not a
    // coding error: there is no bug for a developer to break into, and it
    // would stop the debugger every time someone hand-edits their JSON.
    // Assert or notify -- not both.
    //
    // CHRF rather than CHRN because this needs two actions, notify AND reset,
    // and the -N family is CHRF with its action fixed to one EhmNotifyUser
    // call. EhmNotifyUser rather than a themed dialog: this runs before the
    // chrome theme or main window exist, and it auto-detects GUI vs console.
    hr = m_settings->GetConfigStore()->LoadAll (m_settings->GetPrefs(), m_settings->GetFileSystem(), report);
    CHRF (hr,
          message = UserConfigStore::ComposeLoadFailureMessage (
                        m_machine.GetAssetBaseDir(), m_settings->GetConfigStore()->GetUserPrefsFilePath(), report);
          EhmNotifyUser (message.c_str());
          m_settings->GetPrefs() = GlobalUserPrefs {});

    // A migration that carried forward what it could and left the rest is the
    // one degraded outcome that reports SUCCESS, so nothing else will mention
    // it. The unified file exists from here on, which closes the gate that
    // would have retried those files, so this is the only chance to say so.
    skipped = UserConfigStore::ComposeSkippedLegacyMessage (m_machine.GetAssetBaseDir(), report);

    if (!skipped.empty())
    {
        EhmNotifyUser (skipped.c_str());
    }

Error:
    m_disks->SeedRealSpeedDisks (m_settings->GetPrefs().realSpeedDisks);
    m_scene->ApplyChromeThemeByName (m_settings->GetPrefs().activeTheme);
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildMachineDevices
//
//  Constructs one machine's device graph from its config, in wiring order:
//  memory, then the banking layers over it, then video, then the CPU that
//  reads through all of it.
//
//  WireBankedRom must follow WireLanguageCard, not replace it. The
//  language card leaves a flat bank-0 split in place; the //c layer then adds
//  the $C028 bank-switch coordinator and the no-slots $Cxxx routing on top.
//  Skipping it on the initial-launch path (SwitchMachine already did it) is
//  what left a cold-booted //c with no ROM banking and no SetNoExternalSlots,
//  so $C800 floated and the firmware derailed into a garbage screen. It is a
//  no-op on machines with no banked ROM (romBankSize == 0).
//
//  The bus is validated between the memory devices and the CPU, so an
//  overlapping address range is reported as a config error at build time
//  rather than as mysterious reads once code is running.
//
//  The page table is wired last: it caches decisions made by every layer
//  above, so building it earlier would snapshot an incomplete map.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::BuildMachineDevices (const MachineConfig & config)
{
    HRESULT        hr        = S_OK;
    HRESULT        hrAttach  = S_OK;
    MachineConfig  built     = config;
    std::string    error;



    // A temporary machine's settings aren't saved; a later machine's are.
    if (m_settings != nullptr && m_settings->GetConfigStore() != nullptr)
    {
        m_settings->GetConfigStore()->SetRunningMachine (config);

        // On the CPU thread, the preferences can't be read. A posted message
        // is handled ahead of the user's later input.
        if (m_hwnd != nullptr && GetWindowThreadProcessId (m_hwnd, nullptr) != GetCurrentThreadId())
        {
            PostMessageW (m_hwnd, (UINT) AppMessage::ShellTemporaryPrefs, 0, 0);
        }
    }

    m_attachedConfig.reset();

    // --hd and --smartport apply to the first machine only, and are never
    // saved: the copy built from has them, the config does not.
    if (!m_runHdAttachments.empty() || !m_runSmartPortAttachments.empty())
    {
        hrAttach = BlockDeviceAttachments::Apply (m_runHdAttachments, m_runSmartPortAttachments, built, error,
                                                  PathResolver::BuildSearchPaths (PathResolver::GetExecutableDirectory(), PathResolver::GetWorkingDirectory()),
                                                  PathResolver::FindFile);

        if (FAILED (hrAttach))
        {
            QueueNotice (TextEncoding::NarrowToWide (error));
        }

        m_runHdAttachments.clear();
        m_runSmartPortAttachments.clear();

        m_attachedConfig = std::make_unique<MachineConfig> (built);
    }

    hr = m_machineBuilder->Build (built);
    CHR (hr);

    QueueBlockMediaNotices();

    // The Super Serial Card's infobar reads the card's state from the build
    // just finished; the UI thread displays it on its next frame.
    if (m_serialCard != nullptr)
    {
        m_serialCard->NoteMachineBuilt();
    }

    QueueUthernetNotices();

    m_disks->ApplyStartupRealSpeed();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  QueueUthernetNotices
//
//  Port forwards whose host port could not be opened, reported as notices.
//  The first machine is built before the window exists, so its notices are
//  appended to m_pendingNotices and displayed at the end of
//  InitializeUiShell; later builds post theirs to the window directly.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::QueueUthernetNotices()
{
    if (m_machine.GetRefs().uthernet == nullptr)
    {
        return;
    }

    for (const std::string & error : m_machine.GetRefs().uthernet->GetNetworkErrors())
    {
        QueueNotice (TextEncoding::NarrowToWide (error));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  QueueNotice
//
//  Posts a notice to the window, or keeps it for the end of
//  InitializeUiShell when the window does not exist yet.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::QueueNotice (std::wstring text)
{
    if (m_hwnd != nullptr && m_chrome != nullptr)
    {
        m_chrome->PostNotice (text);
    }
    else
    {
        m_pendingNotices.push_back (std::move (text));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  QueueBlockMediaNotices
//
//  A storage card's problem, and a card that could not be installed, each as
//  a notice.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::QueueBlockMediaNotices()
{
    for (const std::wstring & problem : m_machine.GetStorage().GetCardProblems())
    {
        QueueNotice (problem);
    }

    for (const SlotConfig & slot : m_machine.GetConfig().slots)
    {
        if (!slot.deviceProblem.empty())
        {
            QueueNotice (std::format (L"Slot {}: {}", slot.slot, TextEncoding::NarrowToWide (slot.deviceProblem)));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  QueueImageNotices
//
//  An image the machine file lists that did not attach, as a notice. After the
//  machine's state is loaded, since the state can have the disk.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::QueueImageNotices()
{
    for (const std::wstring & problem : m_machine.GetStorage().GetImageProblems())
    {
        QueueNotice (problem);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetRunBlockAttachments
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SetRunBlockAttachments (
    const std::vector<CommandLineOptions::EmulatorOptions::BlockAttachment> & hd,
    const std::vector<CommandLineOptions::EmulatorOptions::BlockAttachment> & smartPort)
{
    m_runHdAttachments        = hd;
    m_runSmartPortAttachments = smartPort;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InitializeUiShell
//
//  Native UI runtime bootstrap. UiShell owns the painter, text renderer,
//  hit-tester, focus manager, and input translator; the host panel-tree
//  pump composites the chrome on top of the emulator frame. Infrastructure
//  bring-up that genuinely fails -- D2D/text, theme enumeration -- aborts
//  startup through CHR (Main surfaces it); corrupt user prefs recover to
//  defaults rather than abort.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::InitializeUiShell()
{
    HRESULT  hr = S_OK;



    hr = m_uiShell.Initialize (&m_renderer->GetD3D());
    CHR (hr);

    m_host->SetDeviceHooks ([this] ()
                            {
                                m_renderer->OnDeviceLost();
                                m_uiShell.OnDeviceLost();
                            },
                            [this] ()
                            {
                                m_renderer->OnDeviceRestored();
                                m_uiShell.OnDeviceRestored();
                            });

    //  Chrome text is measured in the face the window draws it in.
    m_uiShell.GetTextRenderer().SetTypographyWindow (m_hwnd);

    hr = WireUiShellChromeAndThemes();
    CHR (hr);

    RestoreColorTextPref();
    m_settings->RecordActiveMachineSelection();

    SubscribeAndActivateTheme();

    ApplyPersistedChromePrefs();

    // Seed the CRT override keys once the machine is settled. Done here
    // rather than inside ApplyPersistedChromePrefs, which returns early for
    // a machine carrying no $cassoUiPrefs object and would leave the keys
    // empty for it.
    m_renderer->RefreshCrtOverrideKeys();

    hr = FinishUiShellLayout();
    CHR (hr);

    for (const std::wstring & notice : m_pendingNotices)
    {
        m_chrome->ShowNotice (notice);
    }

    m_pendingNotices.clear();
    m_canDrawFrames = true;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireUiShellChromeAndThemes
//
//  Connects the chrome controls to UiShell's shared services and brings up
//  the theme manager.
//
//  UiShell no longer paints the caption or the chrome -- the host panel tree
//  does. What it still owns is input routing, hit-testing, and the theme /
//  viewport metrics the settings panel reads, which is why only those are
//  wired here.
//
//  The shared text renderer is INJECTED into each control rather than passed
//  to Layout. Chrome controls have to measure their own label strings while
//  laying out, so handing them the renderer once lets them satisfy the plain
//  IDxuiControl::Layout contract instead of forcing a renderer parameter onto
//  every Layout call in the framework.
//
//  Global prefs are deliberately NOT re-loaded here; PrimeChromeThemeEarly
//  already did that, and a second LoadAll would just re-read the same file.
//  Discover treats an empty or missing themes directory as success -- the
//  built-in themes work without any on-disk ones -- so only a real
//  enumeration failure propagates and blocks startup.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::WireUiShellChromeAndThemes()
{
    HRESULT   hr        = S_OK;
    fs::path  themesDir = fs::path (m_machine.GetAssetBaseDir()) / fs::path ("Themes");



    // The caption is host-owned now, and chrome paints through the
    // host panel tree; UiShell only routes input, hit-tests, and
    // supplies the theme / viewport metrics the settings panel reads.
    m_uiShell.SetMainMenu (&m_chrome->GetMainMenu());
    m_uiShell.SetTheme    (&m_chrome->GetTheme());

    // Inject the shared text renderer into chrome controls that
    // need to measure label strings during Layout. Mirrors the
    // UiShell-owned painter / text renderer pair so the chrome
    // controls participate in the standard IDxuiControl::Layout
    // contract without needing the renderer passed as a Layout
    // parameter on every call.
    m_chrome->SetTextRendererForMeasure (&m_uiShell.GetTextRenderer());

    // Global prefs are already loaded by PrimeChromeThemeEarly, so there is
    // no second LoadAll here. Discover scans the themes directory (an empty
    // or absent one returns S_OK -- the built-in themes still work), so only
    // a genuine enumeration failure propagates.
    m_settings->CreateThemeManager (themesDir.wstring());

    hr = m_settings->GetThemeManager()->Discover();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FinishUiShellLayout
//
//  Settles the chrome for the machine that was just built, before the window
//  is shown. This is the boot-time counterpart to what OnSize does on every
//  later resize.
//
//  The live monitor DPI is pushed into UiShell here so the FIRST D2D
//  BindBackBuffer uses it. Skipping this leaves the initial bind at the m_dpi
//  default of 0 (treated as 96), and chrome text paints tiny on a high-DPI
//  display until the user happens to resize the window and trigger a real
//  layout.
//
//  Drive widgets are collapsed rather than skipped when there is nothing to
//  show -- a stripped Apple II config with no Slot 6 controller hides both, a
//  //c with no external drive connected hides only the second. The joystick
//  button still paints in every case, since joystick input does not depend on
//  disk presence.
//
//  Hit-test rects are registered from the widgets' final geometry, and only
//  for widgets that are actually visible, so a hidden drive cannot be clicked.
//
//  Chrome no longer composites through an after-blit hook; it paints through
//  the host's panel-tree pump over the Apple ][ framebuffer. The per-frame
//  drive tick and door-animation redraw that used to live in that hook now run
//  in RunMessageLoop.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::FinishUiShellLayout()
{
    HRESULT  hr         = S_OK;
    UINT     initialDpi = DxuiDisplay::Get().GetDpiForWindow (m_hwnd);
    bool     fHasDisk   = m_chromeFacts.hasDiskController;



    // Propagate the live monitor DPI into UiShell so the first
    // D2D BindBackBuffer uses the right DPI for text. Without
    // this the initial paint binds at the m_dpi default (0->96)
    // and chrome text renders tiny on high-DPI displays until
    // the user resizes the window.
    hr = m_uiShell.OnResize (m_renderer->GetD3D().GetBackBufferWidth(),
                             m_renderer->GetD3D().GetBackBufferHeight(),
                             initialDpi);
    CHR (hr);

    // Chrome no longer composites via an after-blit hook: it
    // paints through the host's panel-tree pump (the adopted
    // chrome controls) on top of the Apple ][ framebuffer. The
    // per-frame drive-widget tick + door-animation redraw that
    // used to live in that hook now run in RunMessageLoop.
    if (DeskSceneActive() || m_scene->AreDrivesOnBar())
    {
        // The 3D scene or the drive bar has the drives: drop-target rects
        // from the composition's projected drive bounds and the bar's slots.
        m_scene->SyncSceneDriveChrome();
    }
    else if (!fHasDisk)
    {
        // No Slot 6 controller (stripped Apple II config) --
        // collapse the drive widgets so they paint nothing
        // and the bottom command bar is clear of drive UI.
        // The joystick-mode button still paints, since
        // joystick input is independent of disk presence.
        m_disks->HideDriveWidgets();
    }
    else
    {
        // //c with the optional external drive not connected: the
        // internal drive (widget 0) shows, the external (widget 1)
        // stays collapsed until the user connects it in Settings. The
        // Apple ///'s widgets past its drives are collapsed too.
        m_disks->HideDriveWidgets (m_disks->GetShownDriveCount());
    }

    if (!DeskSceneActive() && !m_scene->AreDrivesOnBar())
    {
        m_uiShell.GetHitTester().Clear();
        RegisterScreenDropTarget();

        if (fHasDisk)
        {
            m_disks->RegisterDriveHitRects (m_uiShell.GetHitTester());
        }

        m_tapeDeck->RegisterTapeDropTarget();
    }

    if (m_window->IsOleInitialized())
    {
        m_window->InstallDragDropTarget();
    }

    m_disks->InstallChangeReporting();
    m_disks->InstallIntentReplies();
    m_window->InstallIntentMessageFilter();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCurrentMachineNameNarrow
//
////////////////////////////////////////////////////////////////////////////////

std::string EmulatorShell::GetCurrentMachineNameNarrow() const
{
    std::string  narrow;



    narrow.reserve (m_machine.GetCurrentMachineName().size());
    for (wchar_t c : m_machine.GetCurrentMachineName())
    {
        narrow.push_back ((char) (unsigned char) c);
    }

    return narrow;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::MachineHasCaseSwitches
//
//  Whether this machine's case carries switches the user can reach.
//
//  The shell used to answer this by testing whether a //c ROM bank had been
//  wired, which was true and beside the point: it made the question "is this a
//  //c" when what the chrome needs to know is whether there is a switch panel
//  to lay out. The machine answers it, so a later model with a switch panel
//  needs no arm added here.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::MachineHasCaseSwitches() const
{
    return m_chromeFacts.hasCaseSwitches;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::RefreshMachineChromeFacts
//
//  Takes the layout's copy of the machine again. When a switch has the
//  machine's lifetime lock, the copy is left as it was: that switch posts
//  AppMessage::ShellUpdateTitle when it finishes, and ReflectMachineChange
//  refreshes the copy then.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::RefreshMachineChromeFacts()
{
    bool  isTaken = false;



    DXUI_ASSERT_UI_THREAD();

    isTaken = MachineChromeFacts::TryCapture (m_machine, m_disks->GetExternalDriveConnectedFlag(), m_chromeFacts);
    (void) isTaken;

    UpdateApple3KeyHook();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::UpdateApple3KeyHook
//
//  The hook is on while the window has the focus and Windows would act on a key
//  of the running machine.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::UpdateApple3KeyHook()
{
    AppleKeyFamily              family = (m_chromeFacts.apple3Drives > 0) ? AppleKeyFamily::Apple3 : AppleKeyFamily::AppleII;
    Apple3KeyFilter::TakenKeys  taken;



    if (m_chromeFacts.hasAppleKeys)
    {
        taken = Apple3KeyFilter::GetTakenKeys (m_input->GetMachineKeys().GetAppleKeys (family), family);
    }

    if (!taken.IsEmpty() && m_hwnd != nullptr && GetFocus() == m_hwnd)
    {
        m_apple3KeyHook.Start (m_hwnd, taken);
    }
    else
    {
        m_apple3KeyHook.Stop();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::IsSwitchBarShown
//
//  Whether the machine has case switches and the user hasn't hidden the
//  switch bar.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::IsSwitchBarShown() const
{
    return MachineHasCaseSwitches() && m_settings->GetPrefs().showSwitchBar;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::GetAuxRamBuffer
//
////////////////////////////////////////////////////////////////////////////////

const Byte * EmulatorShell::GetAuxRamBuffer() const
{
    return m_machineBuilder != nullptr ? m_machineBuilder->GetAuxRamBuffer() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::GetMainRamBuffer
//
////////////////////////////////////////////////////////////////////////////////

const Byte * EmulatorShell::GetMainRamBuffer() const
{
    return m_machineBuilder != nullptr ? m_machineBuilder->GetMainRamBuffer() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::GetApple3Video
//
////////////////////////////////////////////////////////////////////////////////

const Apple3Video * EmulatorShell::GetApple3Video() const
{
    const Apple3System  * apple3 = m_machine.GetApple3();



    return apple3 != nullptr ? &apple3->GetVideo() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SwitchMachine
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::SwitchMachine(const wstring & machineName)
{
    return m_machineManager->SwitchMachine(machineName);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsUnattended
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::IsUnattended() const
{
    return m_machine.GetDiskStore().GetClientWork().IsUnattended();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PostCommand
//
//  Thin wrapper that hands the command id and payload to the CpuManager
//  queue. Retained on EmulatorShell so call sites that already speak
//  the "post a menu id" idiom do not need to know the manager exists.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::PostCommand (WORD id, const string & payload)
{
    return m_cpuManager.PostCommand (id, payload);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PostUngatedCommand
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::PostUngatedCommand (WORD id, const string & payload)
{
    m_cpuManager.PostUngatedCommand (id, payload);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftReset
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SoftReset()
{
    m_machineManager->SoftReset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetPrngSeed
//
//  Replaces the power-on DRAM Prng with one seeded from `seed`. The seed is
//  kept so the trace file can record it: the same seed gives byte-identical
//  DRAM at the first power-on, which is what replaying a startup fault needs.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SetPrngSeed (uint64_t seed)
{
    m_prngSeed = seed;
    m_machine.SetPrng (make_unique<Prng> (seed));

    DEBUGMSG (L"[Casso] Cold boot seed: 0x%016llX\n", (unsigned long long) seed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PowerCycle
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::PowerCycle()
{
    m_machineManager->PowerCycle();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reboot
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::Reboot()
{
    m_machineManager->Reboot();
}
