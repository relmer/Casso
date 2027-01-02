#include "Pch.h"
#include "Shell/Components/ShellInput.h"

#include "Devices/Tape/TapeTurboGovernor.h"
#include "Machines/Apple3/Apple3System.h"

#include "Shell/EmulatorShell.h"
#include "Shell/ShellDebugger.h"
#include "Shell/ClipboardManager.h"
#include "Shell/Components/ShellRenderer.h"
#include "Shell/Components/ShellSerialCard.h"
#include "Shell/Components/ShellNetworkCard.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/DiskManager.h"
#include "Shell/Components/ShellTapeDeck.h"
#include "Shell/TapeManager.h"
#include "Shell/Components/ShellAudio.h"
#include "Shell/Components/ShellDeskScene.h"
#include "Shell/EmulatorShellInternal.h"
#include "Shell/CpuCommandDispatcher.h"
#include "Debugger/Reverse/DivergenceGate.h"
#include "Debugger/CpuManagerRunDriver.h"
#include "Debugger/DebugSession.h"
#include "Debugger/DebuggerController.h"
#include "Debugger/Reverse/ReverseHost.h"
#include "Core/TextEncoding.h"
#include "Debugger/Channel/PipeSecurity.h"
#include "Debugger/Channel/Win32NamedPipeApi.h"
#include "Debugger/Channel/Win32PipeTransport.h"
#include "AssetBootstrap.h"
#include "Config/MonitorCatalog.h"
#include "Config/MachineInputPrefs.h"
#include "Config/CrtPresets.h"
#include "Config/CrtResolver.h"
#include "Print/PrintJobStore.h"
#include "Machines/Apple2/Common/PrinterCard.h"
#include "Machines/Apple2/Common/SscSwitches.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"
#include "Machines/Apple2/Common/UthernetCard.h"
#include "Net/FirewallText.h"
#include "Shell/Components/ShellChrome.h"
#include "Core/TextEncoding.h"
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
#include "Machines/Apple3/Apple3System.h"
#include "Machines/MachineDefinitions.h"
#include "Shell/FloppyTurboGovernor.h"
#include "Shell/FrameCycleBudget.h"
#include "Shell/TextInterlaceSwitch.h"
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
#include "Devices/Disk/HistoryEnd.h"
#include "Devices/Disk/PreservedCopy.h"
#include "Core/TextEncoding.h"
#include "Shell/DiskManager.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyPersistedMachinePrefs
//
//  Seeds the input mapping, the //c default pointer, the drive sounds, the
//  tape settings and the case switches from the per-machine
//  $cassoUiPrefs JSON, before the audio thread first opens the output.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ApplyPersistedMachinePrefs()
{
    JsonValue          doc;
    const JsonValue  * uiPrefs = nullptr;



    m_settings->LoadMachineUiPrefs (doc, uiPrefs);

    // Here rather than with the chrome prefs because both read state that is
    // seeded earlier: the mouse device exists by now, and
    // ApplyPersistedChromePrefs has already applied mouseConnected.
    m_input->AdoptInputModeForMachine (uiPrefs, m_machine.GetConfig().machineId);
    m_input->ApplyDefaultPointerForMachine();
    m_input->GetControllers().SyncPaddleSourceList();

    m_scene->RestoreProFilePlacement (uiPrefs);

    ApplyMachineDevicePrefs (uiPrefs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyMachineDevicePrefs
//
//  A key that is absent gets its default. On a machine switch the settings of
//  the machine switched from are in effect until this runs.
//
//  The //c case switches are only in the //c's saved settings, so on every
//  other machine they get the hardware default, which is out. The switch strip
//  reads the keyboard on its next SyncSwitchBarState.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ApplyMachineDevicePrefs (const JsonValue * uiPrefs)
{
    HRESULT            hrOpt    = S_OK;
    JsonValue          none (std::vector<std::pair<std::string, JsonValue>> {});
    const JsonValue  & prefs    = (uiPrefs != nullptr) ? *uiPrefs : none;
    Apple2eKeyboard  * iieKbd   = m_machine.GetRefs().iieKeyboard;
    bool               eightyIn = false;
    bool               dvorak   = false;



    m_audio->ApplyMachinePrefs (prefs);
    m_tapeDeck->ApplyMachinePrefs (prefs);

    if (iieKbd != nullptr)
    {
        hrOpt = prefs.GetBool ("eightyColumnSwitch", eightyIn);
        IGNORE_RETURN_VALUE (hrOpt, S_OK);
        hrOpt = prefs.GetBool ("keyboardDvorak", dvorak);
        IGNORE_RETURN_VALUE (hrOpt, S_OK);

        iieKbd->SetEightyColumnSwitchIn (eightyIn);
        iieKbd->SetKeyboardSwitchDvorak (dvorak);
    }

    TextInterlaceSwitch::Restore (m_machine, uiPrefs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnCpuThreadStart
//
//  CPU-thread-side initialization callback invoked by CpuManager once
//  the worker thread is alive and COM is initialized. Brings up the
//  audio output, which has to open on this thread.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::OnCpuThreadStart()
{
    HRESULT  hr = S_OK;



    // The disk store's token moves to this thread here and back to the window
    // thread at OnCpuThreadStop. The window thread calls ReleaseDiskOwnership
    // just before the start.
    m_machine.ClaimDiskOwnership();

    m_audio->Start (m_machine.GetRefs().mockingboards);

    // Reverse execution records from here, on the thread that runs the
    // machine, which is built and power cycled by now. The settings are read
    // once, here, and hold for every machine built after.
    m_debugger->GetHistory().LoadSettings();
    m_debugger->GetHistory().StartRecording();

    // On the CPU thread, which is where the debugger lives from here on.
    if (m_openDebuggerAtStart)
    {
        hr = m_debugger->OpenDebugger();
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnCpuThreadStop
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::OnCpuThreadStop()
{
    bool  isFinished = false;



    // First, so the disks' unsaved writes are in their files at shutdown.
    StopHistoryAtExit();

    // The machine is live by now. Half a sector can't be saved.
    isFinished = m_machine.FinishDiskWrites();
    IGNORE_RETURN_VALUE (isFinished, true);

    m_debugger->CloseDebugger();
    m_audio->Stop();

    // Last, so the shutdown flush on the window thread can claim the disk
    // store's token once this thread has exited.
    m_machine.ReleaseDiskOwnership();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::StopHistoryAtExit
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::StopHistoryAtExit()
{
    HRESULT  hr = m_debugger->GetHistory().StopRecordingAtLive();



    m_isLiveLostAtExit = FAILED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunQueuedCommand
//
//  The notices of a debugger client's command aren't collected, because the
//  exit report is a box.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::RunQueuedCommand (const EmulatorCommand & cmd)
{
    bool  isAtStop = !m_cpuManager.IsRunning() && !cmd.isUnattended && CpuCommandDispatcher::IsRunAtStop (cmd.id);



    SetCollectingNotices (isAtStop);
    DispatchCpuCommand   (cmd);
    SetCollectingNotices (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchCpuCommand
//
//  Invoked by CpuManager once per drained EmulatorCommand, on the CPU
//  thread, where it is safe to touch CPU, bus and device state. The command
//  ids and the payload grammar live in CpuCommandDispatcher. The shell takes
//  the machine-wide commands, and the drives, the drive sounds and the
//  recorder take their own.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::DispatchCpuCommand (const EmulatorCommand & cmd)
{
    HRESULT      hr        = S_OK;
    InputRecord  input;
    bool         isDiscard = cmd.id == IDM_MACHINE_POWERCYCLE && cmd.payload.starts_with (kDiscardHistoryPayload);
    bool         isSaved   = cmd.id == IDM_DISK_RESOLVE_SAVED;
    HRESULT      hrCut     = S_OK;
    HRESULT      hrLive    = S_OK;



    // Posted for a machine whose Reset key works without Control. A machine
    // switch ahead of it in the queue can put in one whose key doesn't, with
    // nothing to journal.
    if (cmd.id == IDM_MACHINE_RESET_KEY && !m_machine.DoesResetKeyWorkAlone())
    {
        return;
    }

    // A change posted while the machine was live can arrive behind a reverse
    // command queued ahead of it, with the machine then behind live and the
    // question never put. The history after this point is dropped first, as
    // a yes to the question drops it, so the journal matches the machine. A
    // state load drops it only after the state's checks pass, so a declined
    // load changes nothing, and a machine switch only after its disks are saved.
    if (DivergenceGate::IsCutFirst (cmd.id, cmd.payload) && m_debugger->GetHistory().IsBehindLive())
    {
        hrCut = m_debugger->DivergeHistory();
    }

    //  The machine is behind live, so the command is dropped. Its disk
    //  could replace a newer file.
    if (FAILED (hrCut))
    {
        m_chrome->PostNotice (DivergenceGate::FormatNotCut (cmd.id));
        return;
    }

    // The disks' files get the writes at live, since the history with the
    // disks at this point ends.
    if (isDiscard)
    {
        std::optional<uint64_t>  position;

        hrLive = m_debugger->GetHistory().MoveToLive (position);
    }

    if (FAILED (hrLive))
    {
        (void) m_machine.GetStorage().LeaveNewerFiles (HistoryEnd::NotReplayed);
    }

    // Journaled before it is applied, so the stamp is the boundary the
    // machine was at when the reset, power cycle or disk change landed. A
    // power cycle that discards history is not part of it.
    if (!isDiscard && m_machine.GetHostInput().GetJournal().IsOn() && CpuCommandDispatcher::TryGetJournalInput (cmd, input, &m_machine.GetStorage(), m_machine.DoesResetNeedControl()))
    {
        m_machine.GetHostInput().Record (input.kind, input.value, input.detail, input.payload);
    }

    // The state's disk and the changed file have one path, and a disk change in
    // history is found by its path. History starts again after the change.
    if (isSaved)
    {
        m_machine.GetHostInput().DeferFileChanges();
        m_debugger->GetHistory().StopRecording();
    }

    m_isUnattended = cmd.isUnattended;

    CpuCommandDispatcher::Dispatch (cmd, { *this, *m_disks, *m_audio, *m_tapeDeck, *m_debugger });

    // An insert, an eject and a reset save disks on the store's I/O queue. The
    // completions run here, so the client's next command runs after this one's
    // disk is in the drive or out of it. A completion after a wait that ran out
    // reports a failure in an infobar too (ClientWorkQueue).
    if (cmd.isUnattended)
    {
        hr = m_machine.GetDiskStore().GetIoQueue().WaitUntilIdle (kUnattendedIoTimeoutMs);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    m_isUnattended = false;

    // The machine starts fresh after a power cycle that discards history: recording
    // begins again at the new power-on, which drops the keyframes, the input
    // journal and the timeline's pictures of the history before it.
    if (isDiscard)
    {
        m_debugger->GetHistory().StopRecording();
    }

    if (isDiscard || isSaved)
    {
        m_debugger->GetHistory().StartRecording();
    }

    if (isSaved)
    {
        m_machine.GetHostInput().RecordDeferredFileChanges();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepInstruction
//
//  The first of the ICpuMachineCommands overrides: each one outcome, over the
//  machine.
//
//  With the debugger attached this is the debugger's own step into, so the
//  session starts it, the frame loop runs it as it runs any other step, and
//  the stop is announced and drawn like one. Without it, one instruction runs
//  here and the screen is redrawn, since a paused machine runs no frame that
//  would draw it.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::StepInstruction()
{
    if (m_debugger->StepSession())
    {
        return;
    }

    if (m_machine.GetCpu() == nullptr)
    {
        return;
    }

    m_machine.GetHostInput().Sample();
    m_machine.GetRunner().StepOne();

    m_renderer->RenderFramebuffer();
    m_renderer->PublishFramebuffer();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PressResetKey
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::PressResetKey()
{
    m_machine.PressResetKey();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DoesResetNeedControl
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::DoesResetNeedControl()
{
    return m_machine.DoesResetNeedControl();
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartFromSlotOnce
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::StartFromSlotOnce (int slot)
{
    m_machine.StartFromSlotOnce (slot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CancelInstall
//
//  A reset, a power cycle or another machine ends the SiderWare installer,
//  so its closing text never appears. The install's speed and remaining
//  typing steps are cleared here instead.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::CancelInstall()
{
    m_isInstallTurbo.store (false, std::memory_order_release);
    m_clipboardManager->CancelTypingSteps();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigureNetworkCard
//
//  LAN access and port forwards apply to the running card; a forward whose
//  host port cannot be opened is reported as a notice. The MAC address is a
//  label the chip doesn't read, so the running config gets every setting.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ConfigureNetworkCard (const NetworkCardSettings & settings)
{
    UthernetCard *  card = m_machine.GetRefs().uthernet;



    if (card == nullptr)
    {
        return;
    }

    UpdateRunningConfig ([&] (MachineConfig & config) { return config.SetNetworkCard (card->GetSlot(), settings); });

    card->ApplySettings (settings);

    for (const std::string & error : card->GetNetworkErrors())
    {
        m_chrome->PostNotice (TextEncoding::NarrowToWide (error));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReportListenProblems
//
//  The network infobar's text: the Uthernet II's and the serial attachments'
//  ports deferred until the firewall admits them, the listeners moved to a later port, and the ports the guest
//  cannot listen on, with the machine's serial connector when that connector
//  has the port. Passed to the infobar only when it changes.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ReportListenProblems()
{
    UthernetCard *                                 card           = m_machine.GetRefs().uthernet;
    std::vector<W5100SocketBridge::ListenFailure>  failures;
    std::vector<W5100SocketBridge::MovedListen>    moved;
    std::vector<FirewallPort>                      deferred;
    std::vector<FirewallPort>                      serialDeferred = m_machine.GetConnectors().GetDeferredPorts();
    std::wstring                                   text;
    std::wstring                                   serialText;
    std::wstring                                   sentence;
    int                                            serial         = 0;



    if (card != nullptr)
    {
        failures = card->GetBridge().GetFailedListens();
        moved    = card->GetBridge().GetMovedListens();
        deferred = card->GetDeferredPorts();
    }

    m_machine.GetConnectors().PublishOpenedPorts();
    deferred.insert (deferred.end(), serialDeferred.begin(), serialDeferred.end());

    text       = FirewallText::DescribeBlocked (ShellNetworkCard::kFirewallTitle, deferred);
    serialText = FirewallText::DescribeBlocked (ShellNetworkCard::kFirewallTitle, serialDeferred);

    for (const W5100SocketBridge::MovedListen & listen : moved)
    {
        text += (text.empty() ? L"" : L"\n") + TextEncoding::NarrowToWide (W5100SocketBridge::DescribeMovedListen (listen));
    }

    for (const W5100SocketBridge::ListenFailure & failure : failures)
    {
        serial   = m_machine.GetConnectors().GetSerialPortOnTcp (failure.port);
        sentence = TextEncoding::NarrowToWide (W5100SocketBridge::DescribeListenFailure (failure, serial, m_machine.GetConnectors().IsSerialPortOnCard (serial)));
        text    += (text.empty() ? L"" : L"\n") + sentence;

        if (serial != 0)
        {
            serialText += (serialText.empty() ? L"" : L"\n") + sentence;
        }
    }

    if (text != m_lastListenProblem)
    {
        m_lastListenProblem = text;
        m_networkCard->NoteListenProblem (text, serialText, deferred);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetGuestInboundPorts
//
////////////////////////////////////////////////////////////////////////////////

std::vector<FirewallPort> EmulatorShell::GetGuestInboundPorts()
{
    UthernetCard *  card = m_machine.GetRefs().uthernet;



    return (card != nullptr) ? card->GetInboundPorts() : std::vector<FirewallPort>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HoldAppleKeysThroughReset
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::HoldAppleKeysThroughReset (bool openApple, bool closedApple)
{
    if (m_machine.GetRefs().iieKeyboard != nullptr)
    {
        m_machine.GetRefs().iieKeyboard->HoldAppleKeysThroughReset (openApple, closedApple);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HoldEscapeThroughReset
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::HoldEscapeThroughReset()
{
    m_machine.HoldEscapeThroughReset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConnectSerialPort
//
//  A machine without the port returns an error the dispatcher ignores. A
//  Super Serial Card's connector reports a device that cannot be attached,
//  as it does when the machine is built. MachineConnectors reports one that
//  cannot be attached to a built-in port. Either way the running config gets
//  the device, as a machine built with it has, so that it matches settings
//  and a saved state has it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::ConnectSerialPort (int port, const std::string & device, const std::string & path)
{
    HRESULT            hr   = S_OK;
    SuperSerialCard  * card = m_machine.GetConnectors().GetSerialCard (port);



    UpdateRunningConfig ([&] (MachineConfig & config) { return config.SetSerialDevice (port, device, path); });

    hr = m_machine.GetConnectors().ConnectSerialPort (port, device, path);

    if (card != nullptr)
    {
        card->SetAttachmentProblem (FAILED (hr) ? MachineConnectors::DescribeAttachmentFailure (device, path) : std::string());
        m_serialCard->NoteMachineBuilt();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConnectParallelPrinter
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::ConnectParallelPrinter (int slot, bool attached)
{
    UpdateRunningConfig ([&] (MachineConfig & config) { return config.SetParallelPrinter (slot, attached); });

    return m_machine.GetConnectors().ConnectParallelPrinter (slot, attached);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateRunningConfig
//
//  CPU thread. The UI thread reads the running cards under the shared side of
//  the machine's lifetime lock.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::UpdateRunningConfig (const std::function<bool (MachineConfig &)> & update)
{
    std::unique_lock<std::shared_mutex>  lifetime (m_machine.GetLifetimeLock());
    bool                                 found    = update (m_machine.GetConfig());



    IGNORE_RETURN_VALUE (found, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSerialCardSwitches
//
//  On the CPU thread, where the card reads its switches. A bank that does not
//  parse does not change the card's current positions. A slot with no Super
//  Serial Card is ignored.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SetSerialCardSwitches (int slot, const std::string & sw1, const std::string & sw2)
{
    SuperSerialCard  * card     = m_machine.GetConnectors().GetSerialCard (slot);
    SscSwitches        switches;
    bool               parsed   = false;



    UpdateRunningConfig ([&] (MachineConfig & config) { return config.SetSerialCardSwitches (slot, sw1, sw2); });

    if (card != nullptr)
    {
        switches = card->GetSwitches();

        parsed = switches.TryParseBankText (SscBank::Sw1, sw1);
        IGNORE_RETURN_VALUE (parsed, false);
        parsed = switches.TryParseBankText (SscBank::Sw2, sw2);
        IGNORE_RETURN_VALUE (parsed, false);

        m_machine.GetConnectors().SetSerialCardSwitches (slot, switches);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RequestReset
//
//  UI thread. The keys are read here because GetKeyState answers for the
//  calling thread's queue, and the CPU thread has no queue. They are read
//  with any of the app's windows in front, so Ctrl+Alt+F12 in the
//  debugger reboots as it does in the emulator window.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShell::RequestReset()
{
    DWORD        processId   = 0;
    bool         foreground  = false;
    bool         openApple   = false;
    bool         closedApple = false;
    bool         escape      = false;
    std::string  payload;



    GetWindowThreadProcessId (GetForegroundWindow(), &processId);
    foreground  = processId == GetCurrentProcessId();
    openApple   = foreground && m_input->IsAppleKeyDown (AppleKeyId::Open);
    closedApple = foreground && m_input->IsAppleKeyDown (AppleKeyId::Closed);
    escape      = foreground && DxuiInputState::IsKeyDown (VK_ESCAPE);

    if (openApple)
    {
        payload += "open ";
    }

    if (closedApple)
    {
        payload += "closed";
    }

    if (escape)
    {
        payload += " escape";
    }

    return PostCommand (IDM_MACHINE_RESET, payload);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyLoadTurbo
//
//  Runs a floppy or tape load at Maximum speed while its governor returns
//  true, or a SiderWare install while m_isInstallTurbo is set, and
//  restores the user's speed when all of them end. Only a change is written.
//  The clock is the CPU's cycle count, not the bus cycle, which advances only
//  on an I/O access and stops in a loop that doesn't touch I/O.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ApplyLoadTurbo()
{
    MachineRefs          & refs        = m_machine.GetRefs();
    FloppyTurboGovernor  & floppyTurbo = m_disks->GetFloppyTurbo();
    uint64_t               now         = *m_machine.GetCpu()->GetCycleCounterPtr();
    double                 clockHz     = (double) m_machine.GetConfig().clockSpeed;
    bool                   isEnabled   = m_disks->IsFastFloppyLoading() && m_machine.GetConfig().fastFloppies;
    bool                   hadActivity = FloppyTurboGovernor::ConsumeActivity (refs.diskControllers, refs.floppy35Drives);
    bool                   isFloppy    = false;
    bool                   isTape      = false;
    TurboReason            reason      = TurboReason::None;



    floppyTurbo.Observe (hadActivity, now);

    isFloppy = floppyTurbo.ShouldRunAtMaximum (isEnabled, now, clockHz);
    isTape   = TapeTurboGovernor::ShouldRunAtMaximum (m_tapeDeck->IsFastTapeLoading(), m_machine.GetTape().GetDeck(), now, clockHz);
    reason   = ChooseTurboReason (m_cpuManager.GetSpeedMode() == SpeedMode::Maximum, m_isInstallTurbo.load (std::memory_order_acquire), isFloppy, isTape);

    // Not silenced. At Maximum speed the audio path keeps only what fits in
    // real time and drops the rest, faded at each cut, so the sound of a load
    // is slices of the tape or the drive at true pitch, not a chirp.
    if (reason != m_cpuManager.GetTurboReason())
    {
        m_cpuManager.SetTurboReason (reason);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateAcceleratorSlowdown
//
//  A frame is slow when most of its cycles ran at the machine's clock. An
//  Apple /// frame is slow when it ends in the 1 MHz mode. The shown turbo
//  reason is updated here too, since both set the status bar's speed.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::UpdateAcceleratorSlowdown()
{
    ICpuClockScaler         * accelerator = m_machine.GetAccelerator();
    Apple3System            * apple3      = m_machine.GetApple3();
    const void              * source      = (accelerator != nullptr) ? static_cast<const void *> (accelerator) : apple3;
    AcceleratorSpeedSample    sample;



    //  A new machine starts with a new governor. An accelerator turned off in
    //  the settings is reported as off from the first frame.
    if (source != m_governedSource)
    {
        m_governedSource = source;
        m_slowdownGovernor.Reset ((accelerator != nullptr && !m_machine.GetConfig().accelerator) ? SlowdownReason::Off
                                                                                                 : SlowdownReason::None);
    }

    if (accelerator != nullptr)
    {
        sample = accelerator->TakeSpeedSample();
        m_slowdownGovernor.Observe (sample.slowCycles * 2 > sample.cycles, sample.reason);
    }
    else if (apple3 != nullptr)
    {
        m_slowdownGovernor.Observe (apple3->GetTimeBase().IsOneMhz(), SlowdownReason::SlowClock);
    }

    m_cpuManager.SetSlowdownReason (m_slowdownGovernor.GetShownReason());

    m_turboDisplay.Observe (m_cpuManager.GetTurboReason());
    m_cpuManager.SetShownTurboReason (m_turboDisplay.GetShownReason());
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunOneFrame
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::RunOneFrame()
{
    ExecuteCpuSlices();
    m_renderer->RenderFramebuffer();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ServiceCpuThread
//
//  The CPU thread's service pass, on every pass through its loop, paused or
//  running: the debug channel, the history thumbnails, the results of the
//  disk store's file work, and then the drive status, with activity due on
//  every pass while paused.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ServiceCpuThread()
{
    m_debugger->ServiceDebugger();
    m_debugger->GetHistory().ServiceThumbnails();

    m_machine.GetDiskStore().DrainIo();

    (void) m_disks->GetManager()->PublishDriveStatus (m_cpuManager.IsPaused());
    PublishInspectorWhilePaused();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PublishInspectorWhilePaused
//
//  The disk inspector's drive state while the machine is paused. No frame
//  publishes it then, and moving through history can change the disk.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::PublishInspectorWhilePaused()
{
    if (m_cpuManager.IsPaused())
    {
        m_inspectorHost.PublishStatus();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunCpuThreadFrame
//
//  The CPU thread's per-frame callback. Always advances the emulation
//  (ExecuteCpuSlices). Then, at most ~60 Hz (ShouldPublishFrame throttles
//  Maximum speed), it renders + publishes ONLY when the picture can have
//  changed: the bus raised video-dirty (a write into a display page or a
//  banking change), or the video mode / flash phase / color signature moved.
//  A steady screen re-rasterizes nothing -- just a few cheap comparisons.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::RunCpuThreadFrame()
{
    bool  isPublishDue = false;



    // Running the machine from the past makes it live again.
    m_debugger->GetHistory().RecordFrame();

    // Emulation always advances; only the publish is throttled and gated.
    ExecuteCpuSlices();
    UpdateAcceleratorSlowdown();
    ReportListenProblems();
    CheckImageFiles();

    isPublishDue = m_renderer->PublishFrameIfChanged();

    // The drives' activity publishes at the picture's cadence; a bay change
    // made in the frame publishes regardless.
    (void) m_disks->GetManager()->PublishDriveStatus (isPublishDue);

    //  Publish each drive's head and counts for a visible disk inspector, and
    //  check any apply that waits for a safe point again.
    m_inspectorHost.PublishStatus();
    m_inspectorHost.ServiceWaiting();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CheckImageFiles
//
//  The hard disks' and 3.5-inch disks' files. Not while the machine is behind
//  live or in a replay, where the disks are history's.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::CheckImageFiles()
{
    if (m_debugger->GetHistory().IsBehindLive() || m_machine.GetDiskStore().IsReplaying())
    {
        return;
    }

    m_imageMonitor.SetPendingOnly (m_imageWatchDisabled);
    m_imageMonitor.Check          ((int64_t) GetTickCount64());
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunWatchedSlice
//
//  One slice. Behind live, with input held back, the devices report a read
//  the held input would change for this slice only, so neither a reverse
//  command's replay nor a debugger's look at the machine between slices can
//  count as the guest reading it.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t EmulatorShell::RunWatchedSlice (uint32_t sliceTarget, const DebuggerSliceHooks & hooks)
{
    bool      isWatching = hooks.isBehindLive && hooks.heldInputWatch->Refresh();
    uint32_t  actual     = 0;



    if (isWatching)
    {
        m_machine.SetHeldInputWatch (hooks.heldInputWatch);
    }

    actual = static_cast<uint32_t> (m_machine.GetRunner().RunCycles (sliceTarget));

    if (isWatching)
    {
        m_machine.SetHeldInputWatch (nullptr);
    }

    return actual;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteCpuSlices
//
//  One emulated frame's worth of CPU time, cut into ~1023-cycle slices.
//
//  The slice exists for audio, not for the CPU. Samples are generated per
//  slice, so the slice length sets how finely speaker toggles are resolved:
//  one slice per frame would quantize the speaker to 60 Hz and turn Apple II
//  square-wave tones into buzzing. A prime-ish length also keeps the slice
//  boundary from landing on the same instruction every frame.
//
//  Device ticking is deliberately NOT per slice. The Disk II engine is
//  advanced by EACH instruction's cycle count, because the boot ROM sits in a
//  tight LDA $C0EC / BPL loop reading the data latch: at slice granularity it
//  would see roughly one valid nibble per thousand cycles instead of one per
//  thirty-two, never accumulate enough sync bytes to match a sector header,
//  and hang forever on a disk that reads fine.
//
//  StepOne is the whole step -- it polls the interrupt lines itself and
//  substitutes an NMI / IRQ vector for the opcode fetch when one is pending,
//  reporting the cost through GetLastInstructionCycles either way. An outer
//  interrupt poll used to wrap this and was simply a second, redundant poll
//  on every instruction.
//
//  The fractional sample the AudioSampleBudget carries is what keeps audio
//  from drifting: cycles per sample is rarely integral, and truncating it
//  every slice would lose a sample every few frames and slowly desync.
//
//  Double speed doubles the cycle target rather than shortening the frame, so
//  the audio and video cadence stay at their real rates and only the guest
//  runs faster.
//
//  The target runs the cycle count to the next frame boundary rather than a
//  fixed frame's worth past wherever the last pass ended. FrameCycleBudget
//  says why: the last instruction's overshoot is repaid, and a pass a stop
//  cut short is finished rather than restarted.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ExecuteCpuSlices()
{
    HRESULT                   hr              = S_OK;
    uint32_t                  nominalCycles   = m_cyclesPerFrame;
    uint32_t                  targetCycles    = 0;
    uint32_t                  executed        = 0;
    SpeedMode                 speed           = m_cpuManager.GetEffectiveSpeedMode();
    bool                      audioActive     = false;
    bool                      isSilent        = false;
    double                    cyclesPerSample = 0.0;
    uint32_t                  sliceTarget     = 0;
    uint32_t                  sliceActual     = 0;
    uint32_t                  numSamples      = 0;
    Byte                      pasted          = 0;
    bool                      isPauseLanding  = false;
    bool                      hasRunEnded     = false;
    const DebuggerSliceHooks  hooks           = m_debugger->GetSliceHooks();   // the slices touch the debugger only through these
    const bool                isBehindLive    = hooks.isBehindLive;



    // Service the endpoint before anything reads it. A lost endpoint and a
    // change of the default output device are both torn down and reopened
    // here, on the one thread allowed to do it. This runs ahead of the
    // audioActive gate rather than inside SubmitFrame: a teardown clears
    // IsInitialized, so the gate below would otherwise keep the reopen from
    // ever running (GH #137).
    m_audio->ServiceEndpointChanges();

    // Real time, not the cycle budget below: the keyboard's repeat cadence is
    // the one thing in this frame that must not follow the emulated clock.
    // Behind live the keyboard holds a recorded position, whose repeats the
    // replay applies from the journal.
    if (!isBehindLive)
    {
        m_input->TickKeyboardAutoRepeat();
    }

    audioActive = (m_machine.GetRefs().speaker != nullptr && m_audio->IsOutputUp());

    // A reopen can land on a device with a different mix format, and every
    // drive, printer and PSG sound was decoded to the rate of the device that
    // is gone. Re-decode before this frame's samples are generated.
    if (audioActive && m_audio->HasDeviceRateChanged())
    {
        m_audio->LoadAssetsForDeviceRate (m_machine.GetRefs().mockingboards);
    }

    if (speed == SpeedMode::Double)
    {
        nominalCycles *= 2;
    }

    if (m_machine.GetCpu() != nullptr)
    {
        targetCycles = FrameCycleBudget::GetTarget (nominalCycles, m_machine.GetCpu()->GetTotalCycles());

        // A pending pause shortens this pass to the share of the frame that
        // matches how far through the host tick it was asked for.
        isPauseLanding = hooks.runDriver != nullptr && hooks.runDriver->IsPausePending();

        if (isPauseLanding)
        {
            targetCycles = FrameCycleBudget::GetPauseTarget (nominalCycles,
                                                             m_machine.GetCpu()->GetTotalCycles(),
                                                             hooks.runDriver->GetPauseFraction());
        }
    }

    if (audioActive)
    {
        cyclesPerSample = static_cast<double> (m_machine.GetConfig().clockSpeed) /
                          static_cast<double> (m_audio->GetSampleRate());
        m_machine.GetRefs().speaker->BeginFrame();
    }

    while (executed < targetCycles)
    {
        // A pause asked for while this pass runs ends it here, on the
        // instruction boundary RunCycles stopped the last slice at, rather
        // than at the end of the frame. The pass after the resume runs the
        // rest of the frame.
        if (m_cpuManager.IsPaused())
        {
            break;
        }

        sliceTarget = targetCycles - executed;

        if (sliceTarget > FrameCycleBudget::kSliceCycles)
        {
            sliceTarget = FrameCycleBudget::kSliceCycles;
        }

        if (hooks.runDriver != nullptr)
        {
            sliceTarget = hooks.runDriver->LimitSlice (sliceTarget);
        }

        // Feed the next paste character if available; the slice budget is
        // the guest-time currency the settle pacing is measured in.
        if (!isBehindLive && m_clipboardManager->AdvanceTypingSteps (GetMainRamBuffer(), GetAuxRamBuffer(), sliceTarget, GetApple3Video()) == ClipboardManager::TypingStepAction::ClearInstallTurbo)
        {
            m_isInstallTurbo.store (false, std::memory_order_release);
        }

        pasted = isBehindLive ? 0 : m_clipboardManager->DrainPasteBuffer (sliceTarget);

        if (pasted != 0)
        {
            m_machine.GetHostInput().Record (InputKind::PasteChar, pasted, 0, {});
        }

        // Recording history: journal what the UI thread wrote since the last
        // slice, here where the machine first holds it. Off, one bool test.
        m_machine.GetHostInput().Sample();

        sliceActual = RunWatchedSlice (sliceTarget, hooks);
        executed   += sliceActual;

        m_debugger->NotifyDebugSliceEnded();

        // Behind live, the slice ended after a read that input held back
        // would change: the machine stops there and the user is asked.
        if (hooks.heldInputWatch->HasHit())
        {
            m_debugger->GetDivergence().StopForHeldInputRead();
            hasRunEnded = true;
            break;
        }

        // A debugger run ends HERE, on the thread that ran it, because this is
        // where a stop becomes observable: the hook stopped the CPU partway
        // through the slice above, which is why RunCycles came back short.
        // Carrying on with the rest of the frame would run the guest past the
        // instruction the client was told it stopped on.
        //
        // AHEAD OF THE ZERO TEST BELOW: a stop before the slice's first
        // instruction runs nothing, and a run told nothing of it never ends.
        // The machine then stays running at the breakpoint.
        //
        // A debugger step is silent: whether this slice belonged to one is
        // read before the run can end, and its speaker toggles are dropped
        // rather than played, here or with the next run's first slice.
        isSilent = hooks.runDriver != nullptr && hooks.runDriver->IsSilent();

        if (audioActive && isSilent)
        {
            m_machine.GetRefs().speaker->ClearTimestamps();
            m_machine.GetRefs().speaker->BeginFrame();
        }

        if (hooks.runDriver != nullptr && hooks.runDriver->OnSliceExecuted (sliceActual))
        {
            hasRunEnded = true;
            break;
        }

        // No CPU (a rebuild failed after teardown): nothing advances, so
        // leave rather than spin on a budget no one can consume.
        if (sliceActual == 0)
        {
            break;
        }

        // The recorder stops itself at the end of the tape and refreshes what
        // the deck shows, on emulated time like everything else here.
        m_machine.GetTape().GetDeck().Update (*m_machine.GetCpu()->GetBusCyclePtr());
        ApplyLoadTurbo();

        if (m_machine.GetTape().GetDeck().HasPendingRecording())
        {
            hr = m_tapeDeck->GetManager()->CommitPendingRecording (m_machine.GetTape().GetDeck());
            IGNORE_RETURN_VALUE (hr, S_OK);
        }

        if (audioActive && !isSilent)
        {
            numSamples = m_audio->TakeSamplesFor (sliceActual, cyclesPerSample);

            hr = m_audio->SubmitFrame (m_machine.GetRefs().speaker->GetToggleTimestamps(),
                                       sliceActual,
                                       m_machine.GetRefs().speaker->GetFrameInitialState(),
                                       numSamples,
                                       cyclesPerSample,
                                       m_machine.GetCpu()->GetTotalCycles());
            IGNORE_RETURN_VALUE (hr, S_OK);

            m_machine.GetRefs().speaker->ClearTimestamps();
            m_machine.GetRefs().speaker->BeginFrame();
        }
    }

    // The shortened pass reached its landing point. A stop on the way, such
    // as a breakpoint, ended the pass and the pause along with it.
    if (isPauseLanding && !hasRunEnded)
    {
        hooks.runDriver->OnPausePointReached (executed);
    }
}
