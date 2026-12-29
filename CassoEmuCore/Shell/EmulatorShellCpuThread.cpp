#include "Pch.h"

#include "Devices/Tape/TapeTurboGovernor.h"

#include "Shell/EmulatorShell.h"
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
#include "Shell/EmulatorShellInternal.h"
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
#include "Machines/MachineDefinitions.h"
#include "Shell/FloppyTurboGovernor.h"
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
#include "Devices/Disk/PreservedCopy.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyPersistedMachinePrefs
//
//  Seeds the input mapping, the //c default pointer, the drive sounds, the
//  tape settings and the //c case switches from the per-machine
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
    AdoptInputModeForMachine (uiPrefs, m_machine.GetConfig().machineId);
    ApplyDefaultPointerForMachine();
    SyncSelectorState();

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
    m_audio->Start (m_machine.GetRefs().mockingboards);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnCpuThreadStop
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::OnCpuThreadStop()
{
    m_audio->Stop();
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
    CpuCommandDispatcher::Dispatch (cmd, { *this, *m_disks, *m_audio, *m_tapeDeck });
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepInstruction
//
//  The first of the ICpuMachineCommands overrides: each one outcome, over the
//  machine.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::StepInstruction()
{
    if (m_machine.GetCpu() != nullptr)
    {
        m_machine.StepOne();
    }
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
//  host port cannot be opened is reported as a notice.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ConfigureNetworkCard (const NetworkCardSettings & settings)
{
    UthernetCard *  card = m_machine.GetRefs().uthernet;



    if (card == nullptr)
    {
        return;
    }

    card->ApplySettings (settings);

    for (const std::string & error : card->GetNetworkErrors())
    {
        m_chrome->PostNotice (TextEncoding::NarrowToWide (error));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReportUthernetListenFailures
//
//  The network card's infobar text: the ports deferred until the firewall
//  admits them, the listeners moved to a later port, and the ports the guest
//  cannot listen on, with the machine's serial connector when that connector
//  has the port. Passed to the infobar only when it changes.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ReportUthernetListenFailures()
{
    UthernetCard *                                 card     = m_machine.GetRefs().uthernet;
    std::vector<W5100SocketBridge::ListenFailure>  failures;
    std::vector<W5100SocketBridge::MovedListen>    moved;
    std::vector<FirewallPort>                      deferred;
    std::wstring                                   text;
    std::wstring                                   serialText;
    std::wstring                                   sentence;
    int                                            serial   = 0;



    if (card != nullptr)
    {
        failures = card->GetBridge().GetFailedListens();
        moved    = card->GetBridge().GetMovedListens();
        deferred = card->GetDeferredPorts();
    }

    text = FirewallText::DescribeBlocked (ShellNetworkCard::kFirewallTitle, deferred);

    for (const W5100SocketBridge::MovedListen & listen : moved)
    {
        text += (text.empty() ? L"" : L"\n") + TextEncoding::NarrowToWide (W5100SocketBridge::DescribeMovedListen (listen));
    }

    for (const W5100SocketBridge::ListenFailure & failure : failures)
    {
        serial   = m_machine.GetSerialPortOnTcp (failure.port);
        sentence = TextEncoding::NarrowToWide (W5100SocketBridge::DescribeListenFailure (failure, serial, m_machine.IsSerialPortOnCard (serial)));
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
//  as it does when the machine is built.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::ConnectSerialPort (int port, const std::string & device, const std::string & path)
{
    HRESULT            hr   = S_OK;
    SuperSerialCard  * card = m_machine.GetRefs().superSerialCard;



    hr = m_machine.ConnectSerialPort (port, device, m_streamFactory.get(), m_serialLog.get(), path);

    if (card != nullptr && card->GetSlot() == port)
    {
        card->SetAttachmentProblem (FAILED (hr) ? MachineHost::DescribeAttachmentFailure (device, path) : std::string());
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
    return m_machine.ConnectParallelPrinter (slot, attached);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSerialCardSwitches
//
//  On the CPU thread, where the card reads its switches. A bank that does not
//  parse does not change the card's current positions.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::SetSerialCardSwitches (const std::string & sw1, const std::string & sw2)
{
    SuperSerialCard  * card     = m_machine.GetRefs().superSerialCard;
    SscSwitches        switches;
    bool               parsed   = false;



    if (card != nullptr)
    {
        switches = card->GetSwitches();

        parsed = switches.TryParseBankText (SscBank::Sw1, sw1);
        IGNORE_RETURN_VALUE (parsed, false);
        parsed = switches.TryParseBankText (SscBank::Sw2, sw2);
        IGNORE_RETURN_VALUE (parsed, false);

        card->SetSwitches (switches);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RequestReset
//
//  UI thread. The keys are read here because GetKeyState answers for the
//  calling thread's queue; the CPU thread has no queue to ask.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::RequestReset()
{
    bool         foreground  = (GetForegroundWindow() == m_hwnd);
    bool         openApple   = foreground && (GetKeyState (VK_LMENU) & 0x8000) != 0;
    bool         closedApple = foreground && (GetKeyState (VK_RMENU) & 0x8000) != 0;
    bool         escape      = foreground && (GetKeyState (VK_ESCAPE) & 0x8000) != 0;
    std::string  payload;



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

    PostCommand (IDM_MACHINE_RESET, payload);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RequestPowerCycle
//
//  Power-cycles the machine, with Esc down if the user is holding it.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::RequestPowerCycle()
{
    bool  escape = GetForegroundWindow() == m_hwnd && (GetKeyState (VK_ESCAPE) & 0x8000) != 0;



    PostCommand (IDM_MACHINE_POWERCYCLE, escape ? "escape" : "");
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
    isTape   = TapeTurboGovernor::ShouldRunAtMaximum (m_tapeDeck->IsFastTapeLoading(), m_machine.GetTapeDeck(), now, clockHz);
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
//  A frame is slow when most of its cycles ran at the machine's clock. The
//  shown turbo reason is updated here too, since both set the status bar's
//  speed.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::UpdateAcceleratorSlowdown()
{
    Apple2cPlusAccelerator  * accelerator = m_machine.GetAccelerator();
    AcceleratorSpeedSample    sample;



    //  A new machine starts with a new governor. An accelerator turned off in
    //  the settings is reported as off from the first frame.
    if (accelerator != m_governedAccelerator)
    {
        m_governedAccelerator = accelerator;
        m_slowdownGovernor.Reset ((accelerator != nullptr && !m_machine.GetConfig().accelerator) ? SlowdownReason::Off
                                                                                                 : SlowdownReason::None);
    }

    if (accelerator != nullptr)
    {
        sample = accelerator->TakeSpeedSample();
        m_slowdownGovernor.Observe (sample.slowCycles * 2 > sample.cycles, sample.reason);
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
    FrameSignature  current;
    FrameSignature  lastRendered;
    bool            needsRender = false;



    // Emulation always advances; only the publish is throttled and gated.
    ExecuteCpuSlices();
    UpdateAcceleratorSlowdown();
    ReportUthernetListenFailures();

    if (m_renderer->ShouldPublishFrame())
    {
        current.videoDirty = m_machine.GetMemoryBus().IsVideoDirty();
        current.modeSig    = m_renderer->ComputeVideoModeSig();
        current.flashOn    = m_renderer->ComputeFlashOn();
        current.colorSig   = m_renderer->ComputeColorSig();

        lastRendered.modeSig  = m_renderer->m_lastRenderModeSig;
        lastRendered.flashOn  = m_renderer->m_lastRenderFlashOn;
        lastRendered.colorSig = m_renderer->m_lastRenderColorSig;

        needsRender = FramePacing::NeedsRender (current, lastRendered);
    }

    if (needsRender)
    {
        m_renderer->RenderFramebuffer();
        m_renderer->PublishFramebuffer();

        m_machine.GetMemoryBus().ClearVideoDirty();
        m_renderer->m_lastRenderModeSig  = current.modeSig;
        m_renderer->m_lastRenderFlashOn  = current.flashOn;
        m_renderer->m_lastRenderColorSig = current.colorSig;
    }

    //  Publish each drive's head and counts for a visible disk inspector, and
    //  check any apply that waits for a safe point again.
    m_inspectorHost.PublishStatus();
    m_inspectorHost.ServiceWaiting();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TickKeyboardAutoRepeat
//
//  Advances the //e keyboard's auto-repeat cadence by the real time since the
//  previous CPU-thread frame.
//
//  The cadence used to be counted in guest cycles, ticked once per
//  instruction. That reads as authentic and is not: the //e's repeat is
//  generated in the keyboard encoder, off an oscillator that knows nothing
//  about the 6502, and a typist's finger rests in real seconds either way. So
//  the guest clock dragged it along -- Double repeated at twice the rate off
//  half the delay, and Maximum, which runs uncapped at tens of times real,
//  turned a held key into hundreds of characters a second and made the
//  machine impossible to type on.
//
//  Once a frame is resolution enough for a 500 ms delay and a 15 cps rate,
//  and the clock read replaces one call per instruction. The stamp is
//  advanced by the whole microseconds handed over rather than set to now, so
//  the sub-microsecond remainder is carried instead of being dropped every
//  frame -- at Maximum speed the frames are short enough for that to matter.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::TickKeyboardAutoRepeat()
{
    uint32_t  elapsed = 0;



    if (m_machine.GetRefs().keyboard == nullptr)
    {
        return;
    }

    // The first frame since the machine came up starts the interval rather
    // than reporting the whole time since the epoch, and a stall is charged
    // once at the device's initial delay: the device caps anything past it at
    // one repeat anyway. Both rules are the clock's, and tested there.
    elapsed = m_renderer->m_frameClock.TakeKeyRepeatElapsedUs (AppleKeyboard::kKeyRepeatDelayUs);

    if (elapsed == 0)
    {
        return;
    }

    m_machine.GetRefs().keyboard->TickAutoRepeat (static_cast<uint32_t> (elapsed));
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
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ExecuteCpuSlices()
{
    static constexpr uint32_t kSliceCycles = 1023;



    HRESULT   hr              = S_OK;
    uint32_t  targetCycles    = m_cyclesPerFrame;
    SpeedMode speed           = m_cpuManager.GetEffectiveSpeedMode();
    bool      audioActive     = false;
    double    cyclesPerSample = 0.0;
    uint32_t  sliceTarget     = 0;
    uint32_t  sliceActual     = 0;
    uint32_t  numSamples      = 0;



    // Service the endpoint before anything reads it. A lost endpoint and a
    // change of the default output device are both torn down and reopened
    // here, on the one thread allowed to do it. This runs ahead of the
    // audioActive gate rather than inside SubmitFrame: a teardown clears
    // IsInitialized, so the gate below would otherwise keep the reopen from
    // ever running (GH #137).
    m_audio->ServiceEndpointChanges();

    // Real time, not the cycle budget below: the keyboard's repeat cadence is
    // the one thing in this frame that must not follow the emulated clock.
    TickKeyboardAutoRepeat();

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
        targetCycles *= 2;
    }

    if (audioActive)
    {
        cyclesPerSample = static_cast<double> (m_machine.GetConfig().clockSpeed) /
                          static_cast<double> (m_audio->GetSampleRate());
        m_machine.GetRefs().speaker->BeginFrame();
    }

    for (uint32_t executed = 0; executed < targetCycles; )
    {
        sliceTarget = targetCycles - executed;

        if (sliceTarget > kSliceCycles)
        {
            sliceTarget = kSliceCycles;
        }

        // Feed the next paste character if available; the slice budget is
        // the guest-time currency the settle pacing is measured in.
        if (m_clipboardManager->AdvanceTypingSteps (GetMainRamBuffer(), GetAuxRamBuffer(), sliceTarget) == ClipboardManager::TypingStepAction::ClearInstallTurbo)
        {
            m_isInstallTurbo.store (false, std::memory_order_release);
        }

        m_clipboardManager->DrainPasteBuffer (sliceTarget);

        sliceActual = static_cast<uint32_t> (m_machine.RunCycles (sliceTarget));

        // No CPU (a rebuild failed after teardown): nothing advances, so
        // leave rather than spin on a budget no one can consume.
        if (sliceActual == 0)
        {
            break;
        }

        executed += sliceActual;

        // The Apple keys held through a reset are held for a count of
        // emulated cycles, the firmware's own timeline.
        if (m_machine.GetRefs().iieKeyboard != nullptr)
        {
            m_machine.GetRefs().iieKeyboard->TickResetHold (sliceActual);
        }

        // The recorder stops itself at the end of the tape and refreshes what
        // the deck shows, on emulated time like everything else here.
        m_machine.GetTapeDeck().Update (*m_machine.GetCpu()->GetBusCyclePtr());
        ApplyLoadTurbo();

        if (m_machine.GetTapeDeck().HasPendingRecording())
        {
            hr = m_tapeDeck->GetManager()->CommitPendingRecording (m_machine.GetTapeDeck());
            IGNORE_RETURN_VALUE (hr, S_OK);
        }

        if (audioActive)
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
}
