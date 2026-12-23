#include "Pch.h"
#include "Shell/Components/ShellInput.h"

#include "MachineManager.h"

#include "Shell/AutoStatePolicy.h"
#include "Shell/CardReconciler.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/EmulatorShell.h"
#include "Shell/ShellDebugger.h"
#include "Shell/Components/ShellWindow.h"
#include "Config/UserConfigStore.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/Components/ShellTapeDeck.h"
#include "Shell/TapeManager.h"
#include "Shell/Components/ShellAudio.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/Components/ShellDeskScene.h"
#include "Shell/Components/ShellPrinter.h"
#include "../AssetBootstrap.h"
#include "Config/DiskSettings.h"
#include "../resource.h"
#include "Config/MonitorCatalog.h"
#include "Core/PathResolver.h"
#include "Core/MachineConfig.h"
#include "Core/MachineConfigSource.h"
#include "Core/CpuFactory.h"
#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Core/MachineCards.h"
#include "Core/Prng.h"
#include "Devices/RamDevice.h"
#include "Devices/RomDevice.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Machines/Apple2/Common/AppleSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleGamePort.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleSpeaker.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Devices/Acia6551.h"
#include "Devices/AciaEndpoints.h"
#include "Machines/Apple2/Common/MockingboardCard.h"
#include "Machines/Apple2/Common/LanguageCard.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2c/Apple2cRomBank.h"
#include "Machines/Apple2/Common/AppleMouse.h"
#include "Machines/Apple2/Common/ParallelFirmware.h"
#include "Machines/Apple2/Common/PrinterCard.h"
#include "Devices/Printer/PrintRaster.h"
#include "Print/PrintJobStore.h"
#include "Machines/Apple2/Common/AppleTextMode.h"
#include "Machines/Apple2/Common/Apple80ColTextMode.h"
#include "Machines/Apple2/Common/AppleLoResMode.h"
#include "Machines/Apple2/Common/AppleHiResMode.h"
#include "Machines/Apple2/Common/AppleDoubleHiResMode.h"
#include "Audio/DriveAudioMixer.h"
#include "Machines/Apple2/Common/Disk2AudioSource.h"
#include "Shell/CpuManager.h"
#include "Shell/DiskManager.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/Store/DiskFlusher.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ResolveMachineSpeedCommand
//
//  Digs the saved speed mode out of the merged config and maps it to the
//  IDM_* the command router expects. 0 means "no saved preference", which
//  every step below can produce: no object, no $cassoUiPrefs, no
//  speedMode key, or a value this build does not recognize.
//
////////////////////////////////////////////////////////////////////////////////

WORD  MachineManager::ResolveMachineSpeedCommand (const JsonValue & mergedJson)
{
    HRESULT            hr      = S_OK;
    const JsonValue *  uiPrefs = nullptr;
    std::string        speed;
    WORD               command = 0;



    if (mergedJson.GetType() == JsonType::Object)
    {
        hr = mergedJson.GetObject ("$cassoUiPrefs", uiPrefs);
    }

    if (SUCCEEDED (hr) && uiPrefs != nullptr)
    {
        hr = uiPrefs->GetString ("speedMode", speed);
    }

    if (SUCCEEDED (hr))
    {
        if      (speed == "authentic") { command = IDM_MACHINE_SPEED_1X;  }
        else if (speed == "double")    { command = IDM_MACHINE_SPEED_2X;  }
        else if (speed == "maximum")   { command = IDM_MACHINE_SPEED_MAX; }
    }

    return command;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineManager
//
////////////////////////////////////////////////////////////////////////////////

MachineManager::MachineManager (EmulatorShell & shell)
    : m_shell (shell)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShowMachinePicker
//
//  Legacy `MachinePickerDialog` is retired (FR-027). The consolidated
//  Settings panel hosts the machine selector and routes the actual
//  switch through `SwitchMachine` / `SettingsPanelState::Apply` on
//  commit. Old entry points (`IDM_FILE_OPEN`, status-bar machine cell)
//  funnel here so they keep working with no behavioral surprise to
//  the user.
//
////////////////////////////////////////////////////////////////////////////////

void MachineManager::ShowMachinePicker()
{
    OutputDebugStringA ("[MachineManager] ShowMachinePicker unavailable in native-only baseline.\n");
}





////////////////////////////////////////////////////////////////////////////////
//
//  SwitchMachine
//
//  Replaces the running machine in place: load the new config, tear the old
//  one down, rebuild, and carry forward what the user would expect to survive.
//
//  Runs on the CPU THREAD, which shapes several decisions below. Anything
//  UI-facing is posted rather than called -- the color-mode application goes
//  through PostMessage instead of the command dispatcher, because that
//  dispatcher is a UI-thread surface and today's harmless atomic store would
//  quietly inherit this thread the moment anything else were added to it.
//
//  Assets are NOT fetched here. ROM and disk-audio bootstrap happens on the UI
//  thread in ShowMachinePicker before the switch is enqueued, so by the time
//  this runs everything the new machine needs is already on disk.
//
//  The machine is built from the USER-MERGED config, not the shipped config
//  text. Without that, a machine-level edit -- a slot disabled in Settings >
//  Hardware, say -- would apply only to the live speed and color and silently
//  revert on every switch or reboot. The extra $cassoUiPrefs and version keys
//  the merge carries are ignored by the loader.
//
//  Teardown order is the delicate half, and every step is placed against a
//  reference that would otherwise dangle:
//
//    debug panels    hold raw pointers into the OLD CPU's cycle counter
//    event sinks     keyboard, //e soft switches, and game port all point at
//                    panels that outlive the devices
//    printer worker  its drain thread paces off the OLD CPU's cycle counter,
//                    and the build clears the ring it drains
//    audio mixer     borrows PSG sources owned by the Mockingboard card
//    IRQ tokens      reclaimed before their holders are destroyed
//    //c ROM bank    references the language card and the MMU
//
//  The refs are reset AS A WHOLE rather than field by field. It is a struct of
//  observer pointers into the owning collections, so resetting it wholesale
//  keeps the "every observer dies with its owner" invariant from rotting as
//  observers are added. The MMU needs its own explicit reset because it survives
//  across switches and is only reassigned when the new config carries an
//  apple2e-mmu -- otherwise a //e to ][ switch keeps a stale RamDevice pointer.
//
//  Three things deliberately CARRY ACROSS the switch:
//
//    dirty disks     flushed before teardown, so user writes are not lost
//    mounted disks   re-mounted on the new machine. The mental model is
//                    physical -- the user changed the computer, not the disk
//                    in the drive -- and re-mounting also updates the new
//                    machine's prefs so it sticks on later launches
//    pending print   persisted while the host still holds the outgoing
//                    OUTGOING machine, so the strip lands in its folder
//                    (FR-026)
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineManager::SwitchMachine (const std::wstring & machineName, const std::string & cards)
{
    HRESULT                hr                = S_OK;
    std::vector<fs::path>  searchPaths;
    fs::path               configRelPath;
    fs::path               configPath;
    std::string            jsonText;
    std::vector<fs::path>  romSearchPaths;
    std::string            error;
    MachineConfig          newConfig;
    std::string            machineNameNarrow = fs::path (machineName).string();
    JsonValue              defaultJson;
    JsonValue              mergedJson;
    JsonValue              splicedJson;
    JsonParseError         parseErr;
    WORD                   speedCmd          = 0;
    bool                   foundConfig       = false;
    HRESULT                hrParse           = S_OK;
    HRESULT                hrMerge           = S_OK;
    std::string            carryDisk1;
    std::string            carryDisk2;
    CopyReportDeferral     reports           (m_shell.m_machine.GetDiskStore().GetFlusher());
    const JsonValue *      inputUiPrefs      = nullptr;
    bool                   externalConnected = false;
    bool                   mouseConnected    = true;
    bool                   haveUiFlags       = false;
    bool                   isRebuild         = AutoStatePolicy::IsRebuild (m_shell.m_machine.GetCurrentMachineName(), machineName);



    // A rebuild of the running machine can add or remove drives.
    if (machineName == m_shell.GetCurrentMachineName())
    {
        m_shell.m_scene->ResetViewOnReplan();
    }

    // Find and load the new machine config. ROM/disk-audio asset
    // bootstrap happens on the UI thread in ShowMachinePicker before
    // the switch command is enqueued; by the time we're here, every
    // asset the new machine needs is already on disk.
    searchPaths   = PathResolver::BuildSearchPaths (PathResolver::GetExecutableDirectory(),
                                                     PathResolver::GetWorkingDirectory());
    configRelPath = fs::path ("Machines") / machineNameNarrow
                                          / (machineNameNarrow + ".json");
    configPath    = PathResolver::FindFile (searchPaths, configRelPath);

    foundConfig = !configPath.empty();
    CBRN (foundConfig,
          std::format (L"Machine config not found: {}", machineName).c_str());

    hr = MachineConfigSource::ReadConfigText (GetModuleHandleW (nullptr), machineName, configPath, jsonText);
    CHRN (hr, std::format (L"Cannot open machine config:\n{}", configPath.wstring()).c_str());

    hrParse = JsonParser::Parse (jsonText, defaultJson, parseErr);

    if (SUCCEEDED (hrParse) && m_shell.m_settings->GetConfigStore() != nullptr)
    {
        hrMerge = m_shell.m_settings->GetConfigStore()->Load (machineNameNarrow,
                                                              defaultJson,
                                                              m_shell.m_settings->GetFileSystem(),
                                                              mergedJson);

        if (SUCCEEDED (hrMerge))
        {
            speedCmd = ResolveMachineSpeedCommand (mergedJson);

            // Push the persisted colorMode into the running shell so
            // the screen actually reflects what the user saved last
            // session. Without this the live colorMode stays at its
            // default until the user opens Settings -- which then
            // makes Cancel snap the screen to the persisted value
            // because the panel reads the baseline from prefs, not
            // from the live shell state.
            if (mergedJson.GetType() == JsonType::Object)
            {
                // ALWAYS POSTED, even for a machine with no saved color mode,
                // which gets its monitor's own phosphor. Applying nothing left
                // the screen in the mode of the machine being switched AWAY
                // from -- which is how the //c came up green after an //e and
                // white after an Enhanced //e, with nothing about the //c
                // deciding either.
                WORD  colorCmd = MonitorCatalog::GetViewCommand (
                                     MonitorCatalog::GetColorModeForMachineJson (mergedJson));

                // SwitchMachine runs on the CPU thread: route through the
                // message loop, not HandleCommand directly -- the command
                // dispatcher is a UI-thread surface (today the color handler
                // is an atomic store, but anything added to it would inherit
                // this thread; see the ApplyDefaultPointerForMachine assert).
                PostMessageW (m_shell.m_hwnd, WM_COMMAND, MAKEWPARAM (colorCmd, 0), 0);

                // //c external drive: adopt the switched-to machine's persisted
                // connected state so the second drive-mount widget matches the
                // saved setting once ReflowChromeForMachineChange relays the
                // chrome. Defaults to not-connected; harmless on non-//c
                // machines (ShouldShowExternalDrive ignores it when the system
                // ROM is not banked).
                {
                    const JsonValue  * extPrefs   = nullptr;
                    const JsonValue  * portsArray = nullptr;
                    bool               connected  = false;
                    bool               mouseConn  = false;
                    bool               fFromPort  = false;

                    if (mergedJson.HasObject ("$cassoUiPrefs", extPrefs))
                    {
                        HRESULT  hrExt = extPrefs->GetBool ("externalDriveConnected", connected);
                        IGNORE_RETURN_VALUE (hrExt, S_OK);
                    }

                    // The back-panel disk port is the answer when the machine
                    // declares one; the legacy boolean above stays as the
                    // fallback for a config that has not been folded yet.
                    if (mergedJson.HasArray ("ports", portsArray))
                    {
                        for (size_t p = 0; !fFromPort && p < portsArray->GetArraySize(); p++)
                        {
                            const JsonValue  & port       = portsArray->GetArrayElement (p);
                            string             portName;
                            string             portDevice;
                            HRESULT            hrName     = S_OK;
                            HRESULT            hrDev      = S_OK;

                            if (port.GetType() != JsonType::Object)
                            {
                                continue;
                            }

                            hrName = port.GetString ("name",   portName);
                            hrDev  = port.GetString ("device", portDevice);

                            IGNORE_RETURN_VALUE (hrName, S_OK);
                            IGNORE_RETURN_VALUE (hrDev,  S_OK);

                            if (portName == "disk")
                            {
                                connected = !portDevice.empty();
                                fFromPort = true;
                            }
                        }
                    }

                    externalConnected = connected;
                    haveUiFlags       = true;

                    // //c mouse peripheral: adopt the switched-to machine's
                    // persisted connected state (default CONNECTED).
                    mouseConn = true;
                    if (extPrefs != nullptr)
                    {
                        HRESULT  hrM = extPrefs->GetBool ("mouseConnected", mouseConn);
                        IGNORE_RETURN_VALUE (hrM, S_OK);
                    }

                    mouseConnected = mouseConn;

                    // The cassette recorder: the switched-to machine's
                    // setting, disconnected unless it was connected.
                    {
                        bool  recorder = false;

                        if (extPrefs != nullptr)
                        {
                            HRESULT  hrR = extPrefs->GetBool ("tapeRecorderConnected", recorder);
                            IGNORE_RETURN_VALUE (hrR, S_OK);
                        }

                        m_shell.m_tapeDeck->SetRecorderConnected (recorder);
                    }

                    // The block the switched-to machine's input mapping is
                    // restored from. HELD, not applied: the config loader
                    // below can still refuse the switch, and the mapping
                    // belongs to whichever machine ends up running. It points
                    // into mergedJson, which outlives the adopt.
                    inputUiPrefs = extPrefs;
                }
            }
        }
    }

    romSearchPaths = GetRomSearchPaths (configPath, searchPaths);

    // Build the machine from the user-delta-merged config, not the base config
    // text, so machine-level edits -- e.g. a slot the user disabled in
    // Settings > Hardware (slots[].enabled=false) -- actually take effect on a
    // switch/reboot instead of only the live-applied speed/color. Falls back to
    // the base text when there is no merged result (no user delta). The extra
    // $cassoUiPrefs / version keys the merge carries are ignored by the loader.
    //
    // Saved cards go into a copy: the input block above points into
    // mergedJson. A card that can't be built fails the load below, before
    // anything changes.
    if (!cards.empty())
    {
        splicedJson = (mergedJson.GetType() == JsonType::Object) ? mergedJson : defaultJson;

        hr = MachineCards::Splice (cards, splicedJson);
        CHR (hr);

        jsonText = JsonWriter::Write (splicedJson);
    }
    else if (mergedJson.GetType() == JsonType::Object)
    {
        jsonText = JsonWriter::Write (mergedJson);
    }

    hr = MachineConfigLoader::Load (jsonText,
                                    machineNameNarrow,
                                    romSearchPaths,
                                    newConfig,
                                    error);
    CHRN (hr, std::format (L"Failed to load machine config:\n{}",
                           TextEncoding::NarrowToWide (error)).c_str());

    // The mapping and the //c pointer nudge are applied HERE, past the last
    // refusal. The loader above can still reject the config, and until it has
    // not, the machine that keeps running is the one being left: applying them
    // earlier handed IT the mapping of a machine it never became.
    //
    // A null block -- no prefs, no store, a merge that failed, a merged
    // document that is not an object -- seeds from the legacy global setting,
    // the same fallback a machine that has never stored a mapping gets, rather
    // than leaving the mapping of the machine being left in place. This is the
    // launch path's rule (AdoptInputModeForMachine runs ahead of the bail in
    // ApplyPersistedMachinePrefs) applied to switching.
    //
    // State only -- this runs on the CPU thread, and the selector sync asserts
    // the UI thread. The post-switch reflow (AppMessage::ShellUpdateTitle) puts it
    // on the chrome. The nudge follows the adopt, so the //c mouse default
    // sees the restored mapping rather than being overwritten by it.
    m_shell.m_input->AdoptInputModeForMachine (inputUiPrefs, newConfig.machineId);
    m_shell.m_input->ApplyDefaultPointerForMachine();

    // The machine being left saves its automatic state here, where the
    // switch can no longer fail and the machine is intact, unless the switch
    // rebuilds it. A command-line session ends with its machine, so the
    // machine switched to is an ordinary one.
    if (!isRebuild)
    {
        m_shell.SaveAutoState();
    }

    m_shell.m_isCommandLineMediaSession  = false;
    m_shell.m_isAutoStateReplaceApproved = false;

    // Reverse execution's history belongs to the machine being left, whose
    // devices are about to go; stopping it also lets the flush below write.
    m_shell.m_debugger->GetHistory().StopRecording();

    // Save every dirty disk before tearing down the previous machine, so
    // user writes survive the machine switch. A disk whose save fails is
    // in the drive after the switch, with its writes: the remount below
    // mounts the same file, and that mount is declined.
    {
        HRESULT  hrFlush = m_shell.m_machine.GetDiskStore().GetFlusher().FlushAllForReplace();
        IGNORE_RETURN_VALUE (hrFlush, S_OK);

        m_shell.m_disks->FlushImages();
    }

    // Snapshot the currently-mounted slot-6 disks so they follow the
    // user across the machine switch. The mental model is physical:
    // the user mounted a disk, changed the host machine, and expects
    // the disk to still be in the drive. Re-mounting on the new
    // machine also updates its per-machine prefs so the disk sticks
    // on subsequent launches. Empty paths fall through to the
    // per-machine prefs lookup inside MountCommandLineDisks.
    carryDisk1 = m_shell.m_machine.GetDiskStore().GetSourcePath (6, 0);
    carryDisk2 = m_shell.m_machine.GetDiskStore().GetSourcePath (6, 1);

    // Tear down ALL per-machine state in one atomic move. The refs are a
    // struct of observer pointers into the owning collections
    // (owned devices, video modes); resetting them as a whole keeps
    // the "every observer must be invalidated when its owner goes
    // away" invariant from rotting as new observers are added. The MMU
    // is a unique_ptr that survives across switches and is only
    // reassigned when the new config carries an apple2e-mmu device;
    // it must be explicitly reset here or it'll keep its stale
    // RamDevice pointer alive across a //e -> ][ switch.
    //
    // Stop the printer drain thread first: it paces off the outgoing CPU's
    // cycle counter, and the build clears the ring it drains.
    //
    // Persist the outgoing machine's pending strip before it goes.
    m_shell.m_printer->StopAndSavePendingStrip();

    {
        // The UI thread reads the machine's devices every frame under the
        // shared side of this lock. From here to the end of the build the
        // devices are gone and coming back, so the rebuild holds the
        // exclusive side and a frame that arrives meanwhile is skipped.
        std::unique_lock<std::shared_mutex>  lifetime (m_shell.m_machine.GetLifetimeLock());

        // The Mockingboard's PSG audio sources are owned by the card device
        // among the owned devices, so the mixer's borrowed pointers must be dropped
        // before that collection is cleared below (CreateMemoryDevices
        // re-registers fresh ones for the new machine).
        m_shell.m_audio->GetMockingboardMixer().UnregisterAllSources();

        // Reclaim IRQ source tokens before the devices that hold them are
        // destroyed; the rebuilt machine re-registers from a fresh pool.
        m_shell.m_machine.GetInterruptController().ResetSources();

        // The recorder outlives the machine; stop it while the old CPU's
        // cycle count is still valid. The tape stays inserted.
        m_shell.m_machine.GetTape().Stop();

        m_shell.m_machine.SetCpu (nullptr);
        // The //c ROM-bank coordinator holds references into the language card
        // (owned) + MMU; drop it before those owners are torn down.
        m_shell.m_machine.SetApple2cRomBank (nullptr);
        m_shell.m_machine.SetAccelerator (nullptr);
        m_shell.m_machine.DetachSerialPorts();
        m_shell.m_machine.GetOwnedDevices().clear();
        m_shell.m_machine.GetVideoModes().clear();
        m_shell.m_machine.ResetMemoryBus();
        m_shell.m_machine.GetRefs()      = {};
        m_shell.m_machine.SetMmu (nullptr);

        // Initialize with new config
        m_shell.m_machine.SetCurrentMachineName (machineName);
        m_shell.m_machine.GetConfig()             = newConfig;

        //  Under the lock with the config, so the layout's copy of the machine
        //  has the flags and the config of one machine.
        if (haveUiFlags)
        {
            m_shell.m_disks->SetExternalDriveConnected (externalConnected);
            m_shell.m_input->SetMouseConnected (mouseConnected);
        }

        m_shell.m_cyclesPerFrame     = newConfig.cyclesPerFrame;

        //  The same build the initial launch runs. It used to be repeated here,
        //  which is how the //c's $C028 ROM banking came to be wired on a switch
        //  and not on a cold start -- the two copies drifted, and the machine
        //  that booted to a garbage screen was the one nobody switched to.
        hr = m_shell.BuildMachineDevices (newConfig);
        CHR (hr);

        // The new machine's Joyport comes up detached; the global setting
        // attaches it where it is in effect, before the power cycle below opens
        // the reset window. The //c reads it as off and leaves it as it was.
        m_shell.m_input->GetControllers().ApplyJoyportToMachine();
    }

    // The new devices hold none of the game-port state the mixer wrote to the
    // old ones, and a write refused while the rebuild held the lock is still
    // pending. Both are delivered by this, on the UI thread.
    m_shell.m_input->OnMachineRebuilt();

    // The build unregistered the old disk-audio sources and created new
    // ones. They are registered with the mixer but hold no sample data yet
    // -- SetMechanism is what triggers LoadSamples on each registered
    // source. Without this re-poke, the new machine's drive plays in eerie
    // silence (FR-009).
    {
        std::wstring  currentMechanism = m_shell.m_audio->GetDriveMixer().GetMechanism();
        HRESULT       hrMech           = m_shell.m_audio->GetDriveMixer().SetMechanism (currentMechanism);
        IGNORE_RETURN_VALUE (hrMech, S_OK);
    }

    // A debugger attached to the old machine is told it is gone. Its
    // breakpoints named addresses on a machine that no longer exists.
    m_shell.m_debugger->NotifyDebugMachineChanged (machineNameNarrow);

    // UpdateWindowTitle posts AppMessage::ShellUpdateTitle, and its handler
    // (ReflectMachineChange) saves the new machine in GlobalUserPrefs. Only
    // the UI thread writes the prefs.
    m_shell.m_window->UpdateWindowTitle();

    // Same cold-power-on sequence as Initialize() -- seed DRAM and
    // run the 6502 /RESET sequence. Without this the newly-built
    // machine starts with a random PC into uninitialized RAM. Mounts
    // persist across the switch (they were saved above, and the remount
    // below mounts them again); aux RAM, LC RAM, and CPU registers are
    // all reseeded.
    //
    // Must run BEFORE the per-machine remount: PowerCycle points the
    // controller's engines at their empty internal disks, and after the
    // remount the drives would read nothing.
    PowerCycle();

    // Remount per-machine disks if any were saved last time this
    // machine was active. The disks that were in the drives before
    // the switch take priority (passed explicitly here) so the user's
    // physical mental model holds: the disk in the drive stays in
    // the drive across a machine swap. Empty paths fall through
    // harmlessly so a never-used machine won't try to mount anything.
    //
    // If the new machine has no Disk II controller at slot 6 (future
    // non-Apple-II family), drop the carry rather than silently relying
    // on MountFloppy's nullptr CBR. The disk in DiskImageStore
    // was saved above, or, when its save failed, is in its bay with its
    // writes.
    if (!m_shell.m_disks->GetManager()->HasSlot6Controller())
    {
        carryDisk1.clear();
        carryDisk2.clear();
    }

    // A drive 2 disk stays behind when the new configuration has no drive 2,
    // such as a //c whose port no longer has a 5.25-inch drive. Mounting it
    // fails with an error on every switch and reboot.
    if (!m_shell.m_machine.GetDiskStore().IsDriveAttached (6, 1))
    {
        carryDisk2.clear();
    }

    m_shell.m_disks->GetManager()->MountCommandLineDisks (carryDisk1, carryDisk2);
    m_shell.m_debugger->NotifyDebugDisksMounted();

    // Each machine keeps its own tape, as it keeps its own disks.
    m_shell.m_tapeDeck->GetManager()->OnMachineSwitched();

    // The machine switched to resumes its automatic state, except when the
    // switch is loading a state file, whose state replaces it, or rebuilds
    // the machine, which is a cold boot.
    if (!isRebuild)
    {
        m_shell.ResumeAutoState (false);
    }

    // A switch for a state displays these once the state is loaded.
    if (!m_shell.m_isLoadingStateSwitch)
    {
        m_shell.QueueImageNotices();
    }

    // The new machine's history starts here, built, power cycled and with
    // its disks in.
    m_shell.m_debugger->GetHistory().StartRecording();

    // Same rule as the color mode: a machine with no saved speed gets the
    // default, never the outgoing machine's.
    if (speedCmd == 0)
    {
        speedCmd = IDM_MACHINE_SPEED_1X;
    }

    if (speedCmd != 0)
    {
        // Same routing rule as the color command above: dispatch on the UI
        // thread via the message loop, never directly from the CPU thread.
        PostMessageW (m_shell.m_hwnd, WM_COMMAND, MAKEWPARAM (speedCmd, 0), 0);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CheckCards
//
//  The config SwitchMachine would load, without cards and then with them,
//  loaded the same way and discarded.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineManager::CheckCards (
    const std::wstring  & machineName,
    const std::string   & cards,
    std::string         & outCurrentCards,
    std::string         & outError)
{
    HRESULT                hr                = S_OK;
    std::vector<fs::path>  searchPaths       = PathResolver::BuildSearchPaths (PathResolver::GetExecutableDirectory(), PathResolver::GetWorkingDirectory());
    std::string            machineNameNarrow = fs::path (machineName).string();
    fs::path               configPath;
    std::string            jsonText;
    JsonValue              defaultJson;
    JsonValue              mergedJson;
    JsonParseError         parseErr;
    MachineConfig          current;
    MachineConfig          config;
    bool                   foundConfig       = false;
    HRESULT                hrMerge           = S_OK;



    outCurrentCards.clear();
    outError.clear();

    configPath  = PathResolver::FindFile (searchPaths, fs::path ("Machines") / machineNameNarrow / (machineNameNarrow + ".json"));
    foundConfig = !configPath.empty();
    CBRFEx (foundConfig, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND), outError = "The machine's config was not found.");

    hr = MachineConfigSource::ReadConfigText (GetModuleHandleW (nullptr), machineName, configPath, jsonText);
    CHRF (hr, outError = "The machine's config could not be read.");

    hr = JsonParser::Parse (jsonText, defaultJson, parseErr);
    CHRF (hr, outError = "The machine's config could not be read.");

    mergedJson = defaultJson;

    if (m_shell.m_settings->GetConfigStore() != nullptr)
    {
        hrMerge = m_shell.m_settings->GetConfigStore()->Load (machineNameNarrow, defaultJson, m_shell.m_settings->GetFileSystem(), mergedJson);

        if (FAILED (hrMerge) || mergedJson.GetType() != JsonType::Object)
        {
            mergedJson = defaultJson;
        }
    }

    hr = MachineConfigLoader::Load (JsonWriter::Write (mergedJson),
                                    machineNameNarrow,
                                    GetRomSearchPaths (configPath, searchPaths),
                                    current,
                                    outError);
    CHR (hr);

    outCurrentCards = MachineCards::Write (current);

    hr = MachineCards::Splice (cards, mergedJson);
    CHRF (hr, outError = "The state's list of cards could not be read.");

    hr = MachineConfigLoader::Load (JsonWriter::Write (mergedJson),
                                    machineNameNarrow,
                                    GetRomSearchPaths (configPath, searchPaths),
                                    config,
                                    outError);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReconcileCards
//
//  A switch to load a state file isn't made through here.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineManager::ReconcileCards (const std::wstring & machineName)
{
    HRESULT                hr                = S_OK;
    std::vector<fs::path>  searchPaths       = PathResolver::BuildSearchPaths (PathResolver::GetExecutableDirectory(), PathResolver::GetWorkingDirectory());
    std::string            machineNameNarrow = fs::path (machineName).string();
    fs::path               configPath;
    std::string            jsonText;
    JsonValue              defaultJson;
    JsonParseError         parseErr;
    UserConfigStore      * store             = m_shell.m_settings->GetConfigStore();
    bool                   foundConfig       = false;



    BAIL_OUT_IF (store == nullptr, S_OK);

    configPath  = PathResolver::FindFile (searchPaths, fs::path ("Machines") / machineNameNarrow / (machineNameNarrow + ".json"));
    foundConfig = !configPath.empty();
    BAIL_OUT_IF (!foundConfig, S_OK);

    hr = MachineConfigSource::ReadConfigText (GetModuleHandleW (nullptr), machineName, configPath, jsonText);
    CHR (hr);

    hr = JsonParser::Parse (jsonText, defaultJson, parseErr);
    CHR (hr);

    hr = CardReconciler::RunForMachine (m_shell.m_hwnd,
                                        &m_shell.m_chrome->GetTheme(),
                                        machineNameNarrow,
                                        defaultJson,
                                        *store,
                                        m_shell.m_settings->GetFileSystem());
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRunningCardChanges
//
//  UI thread. The running cards are read under the machine's lifetime lock,
//  since a rebuild on the CPU thread replaces them.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineManager::GetRunningCardChanges (std::vector<MachineCardChange> & outChanges)
{
    HRESULT       hr       = S_OK;
    std::wstring  machineName;
    std::string   running;
    std::string   settings;
    std::string   error;



    outChanges.clear();

    {
        std::shared_lock<std::shared_mutex>  lifetime (m_shell.m_machine.GetLifetimeLock());

        machineName = m_shell.m_machine.GetCurrentMachineName();
        running     = MachineCards::Write (m_shell.m_machine.GetConfig());
    }

    hr = CheckCards (machineName, running, settings, error);
    CHR (hr);

    hr = MachineCards::Compare (running, settings, outChanges);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRomSearchPaths
//
//  The data folder the config was found under, then the other search paths.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<fs::path> MachineManager::GetRomSearchPaths (
    const fs::path               & configPath,
    const std::vector<fs::path>  & searchPaths)
{
    std::vector<fs::path>  romSearchPaths;



    romSearchPaths.push_back (configPath.parent_path().parent_path().parent_path());

    for (const fs::path & p : searchPaths)
    {
        if (p != romSearchPaths[0])
        {
            romSearchPaths.push_back (p);
        }
    }

    return romSearchPaths;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftReset
//
//  Drives the //e /RESET path: every device clears its reset-sensitive
//  state (80COL/ALTCHARSET no longer survive), the MMU returns to the
//  post-reset banking flags, and the CPU re-loads PC from $FFFC. User
//  RAM is preserved.
//
////////////////////////////////////////////////////////////////////////////////

void MachineManager::SoftReset()
{
    m_shell.m_machine.SoftReset();
    m_shell.m_debugger->NotifyDebugReset (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PowerCycle
//
////////////////////////////////////////////////////////////////////////////////

void MachineManager::PowerCycle()
{
    m_shell.m_machine.PowerCycle();
    m_shell.m_debugger->NotifyDebugReset (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reboot
//
//  A reset to the debugger, since memory survives it.
//
////////////////////////////////////////////////////////////////////////////////

void MachineManager::Reboot()
{
    m_shell.m_machine.Reboot();
    m_shell.m_debugger->NotifyDebugReset (false);
}





