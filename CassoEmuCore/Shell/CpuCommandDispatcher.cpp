#include "Pch.h"

#include "Shell/CpuCommandDispatcher.h"

#include "Debugger/DebugCommandPayload.h"
#include "Debugger/HeatMapRangeSets.h"
#include "resource.h"
#include "Shell/DiskDriveCommands.h"
#include "Core/TextEncoding.h"
#include "Shell/CpuManager.h"
#include "Shell/DeploySave.h"
#include "Shell/MachineStorage.h"
#include "Devices/Disk/ChangePrompt.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Core/JsonParser.h"
#include "Core/JsonValue.h"
#include "Config/NetworkCardSettings.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Dispatch
//
//  The reset paths read the disks back from the host first, so an image
//  regenerated outside the emulator (hack on a demo, rebuild the disk, hit
//  Reset) is what the boot ROM finds. Each disk is saved before its file is
//  read back, and a disk whose save fails is in the drive afterward, with
//  its writes. A power cycle remounts AFTER, because
//  Disk2Controller::PowerCycle points each engine back at its empty internal
//  sentinel and the drives would otherwise come up empty.
//
////////////////////////////////////////////////////////////////////////////////

void CpuCommandDispatcher::Dispatch (const EmulatorCommand & cmd, const CpuCommandTargets & targets)
{
    HRESULT  hr = S_OK;



    switch (cmd.id)
    {
        case IDM_FILE_OPEN:
            targets.machine.CancelInstall();
            hr = targets.machine.SwitchMachine (TextEncoding::NarrowToWide (cmd.payload));
            if (FAILED (hr))
            {
                DEBUGMSG (L"SwitchMachine failed: 0x%08X\n", hr);
            }

            break;

        case IDM_MACHINE_RESET:
            // The payload names the Apple keys down when the reset was asked
            // for: "open", "closed", both, or nothing. They are held through
            // the reset so the firmware sees them however the host's key
            // state moves around the click.
            targets.machine.HoldAppleKeysThroughReset (cmd.payload.find ("open")   != std::string::npos,
                                                       cmd.payload.find ("closed") != std::string::npos);
            if (cmd.payload.find ("escape") != std::string::npos)
            {
                targets.machine.HoldEscapeThroughReset();
            }

            targets.machine.CancelInstall();
            targets.disks.RemountDisks();
            targets.machine.SoftReset();
            break;

        case IDM_MACHINE_RESET_KEY:
            if (!targets.machine.DoesResetNeedControl())
            {
                targets.machine.CancelInstall();
                targets.disks.RemountDisks();
            }

            targets.machine.PressResetKey();
            break;

        case IDM_MACHINE_REBOOT:
            targets.disks.RemountDisks();
            targets.machine.Reboot();
            break;

        case IDM_MACHINE_POWERCYCLE:
            if (cmd.payload.find ("escape") != std::string::npos)
            {
                targets.machine.HoldEscapeThroughReset();
            }

            targets.machine.CancelInstall();
            targets.machine.PowerCycle();
            targets.disks.RemountDisks();
            break;

        case IDM_MACHINE_STEP:
            targets.machine.StepInstruction();
            break;

        case IDM_DEBUG_SAVE_TRACE:
            targets.machine.SaveTrace();
            break;

        case IDM_NETWORK_CONFIGURE:
            DispatchNetworkConfigure (cmd.payload, targets.machine);
            break;


        case IDM_FLOPPY35_INSERT:
        case IDM_FLOPPY35_EJECT:
            DispatchFloppy35 (cmd, targets.disks);
            break;

        case IDM_HARDDISK_ATTACH:
            DispatchHardDiskAttach (cmd, targets);
            break;

        case IDM_HARDDISK_SAVE_AS:
            DispatchImageSaveAs (cmd.payload, targets.disks);
            break;

        case IDM_DISK_SAVE_LOST:
            DispatchSaveLostDisk (cmd.payload, targets.disks);
            break;

        case IDM_START_FROM_SLOT_ONCE:
            DispatchStartFromSlotOnce (cmd.payload, targets.machine);
            break;

        case IDM_SSC_SWITCHES:
            DispatchSerialCardSwitches (cmd.payload, targets.machine);
            break;

        case IDM_FLOPPY_REALSPEED:
            DispatchRealSpeed (cmd.payload, targets.disks);
            break;

        case IDM_DISK_RESOLVE_CHANGE:
            DispatchResolveChange (cmd.payload, targets.disks);
            break;

        case IDM_DISK_SALVAGE1:
        case IDM_DISK_SALVAGE2:
        case IDM_DISK_SALVAGE3:
        case IDM_DISK_SALVAGE4:
            // The payload is a second Disk II card's slot, empty for slot 6.
            targets.disks.AssessSalvage (cmd.payload.empty() ? 6 : std::atoi (cmd.payload.c_str()), DiskDriveCommands::GetMenuDrive (cmd.id));
            break;

        case IDM_DISK_SALVAGE_WRITE:
            DispatchSalvageWrite (cmd.payload, targets.disks);
            break;

        case IDM_DISK_RESOLVE_SAVED:
            DispatchResolveSaved (cmd.payload, targets);
            break;

        case IDM_AUDIO_DRIVE_ENABLE:
        case IDM_AUDIO_DRIVE_DISABLE:
            targets.driveAudio.SetDriveAudioEnabled (cmd.id == IDM_AUDIO_DRIVE_ENABLE);
            break;

        case IDM_AUDIO_DRIVE_MECHANISM:
            // "shugart" or "alps", canonical lower-case from the settings
            // state; the mixer matches case-insensitively anyway.
            hr = targets.driveAudio.SetDriveAudioMechanism (TextEncoding::NarrowToWide (cmd.payload));
            IGNORE_RETURN_VALUE (hr, S_OK);
            break;

        case IDM_AUDIO_DRIVE_VOLUMES:
            DispatchDriveVolumes (cmd.payload, targets.driveAudio);
            break;

        case IDM_AUDIO_DRIVE_PAN:
            DispatchDrivePan (cmd.payload, targets.driveAudio);
            break;

        case IDM_AUDIO_DRIVE_TEST:
            DispatchDriveTest (cmd.payload, targets.driveAudio);
            break;

        case IDM_DEBUG_COMMAND:
        {
            //  A payload that cannot be read names no client to answer, so it
            //  is dropped rather than run with its reply sent nowhere.
            DebugCommandPayload  decoded;

            if (DebugCommandPayload::TryDecode (cmd.payload, decoded))
            {
                targets.debug.RunDebugCommand (decoded.clientId, decoded.line, decoded.mode);
            }

            break;
        }

        //  A debugger request is the call it was posted with. One posted
        //  with no call does nothing.
        case IDM_DEBUG_PAUSE_CHANGED:
        case IDM_DEBUG_CLOSE:
        case IDM_DEBUG_VIEW:
        case IDM_DEBUG_REVERSE:
        case IDM_DEBUG_REVERSE_OPTIONS:
            if (cmd.call)
            {
                cmd.call (targets.debug);
            }

            break;

        case IDM_DEBUG_OPEN:
            targets.debug.OpenDebugChannel();
            break;

        case IDM_DEBUG_PAUSE:
            targets.debug.PauseDebugRun();
            break;

        case IDM_DEBUG_ACTION:
            targets.debug.RunDebugActions();
            break;

        case IDM_DEBUG_DIVERGE:
            hr = targets.debug.DivergeHistory();
            IGNORE_RETURN_VALUE (hr, S_OK);
            break;

        case IDM_DEPLOY_GO_LIVE:
        {
            uint64_t  serial = 0;

            if (DeploySave::TryParseSerial (cmd.payload, serial))
            {
                targets.debug.GoLiveForDeploy (serial);
            }

            break;
        }

        case IDM_FILE_SAVE_STATE:
            targets.machine.SaveMachineState (PayloadToPath (cmd.payload));
            break;

        case IDM_FILE_LOAD_STATE:
            targets.machine.LoadMachineState (PayloadToPath (cmd.payload));
            break;

        case IDM_BASIC_LOAD:
            DispatchBasicLoad (cmd.payload, targets.machine);
            break;

        case IDM_TAPE_INSERT:
            targets.tape.ControlTape (TapeCommand::Insert);
            break;

        case IDM_TAPE_EJECT:
            // "keep" unloads without forgetting, for a machine switch.
            targets.tape.ControlTape (cmd.payload == "keep" ? TapeCommand::Unload : TapeCommand::Eject);
            break;

        case IDM_TAPE_PLAY:
            targets.tape.ControlTape (TapeCommand::Play);
            break;

        case IDM_TAPE_STOP:
            targets.tape.ControlTape (TapeCommand::Stop);
            break;

        case IDM_TAPE_REWIND:
            targets.tape.ControlTape (TapeCommand::Rewind);
            break;

        case IDM_TAPE_RECORD:
            // "1" arms record, anything else releases it.
            targets.tape.ControlTape (cmd.payload == "1" ? TapeCommand::ArmRecord : TapeCommand::ReleaseRecord);
            break;

        case IDM_TAPE_SEEK:
            targets.tape.ControlTape (TapeCommand::Seek);
            break;

        case IDM_TAPE_FASTFORWARD:
            targets.tape.ControlTape (TapeCommand::FastForward);
            break;

        case IDM_SERIAL_CONNECT:
            DispatchSerialConnect (cmd.payload, targets.machine);
            break;

        case IDM_PRINTER_PARALLEL:
            DispatchParallelPrinter (cmd.payload, targets.machine);
            break;

        case IDM_DISK_INSPECTOR_SERVICE:
            targets.machine.ServiceInspectorRequests();
            break;

        default:
            DispatchDiskDrive (cmd, targets.disks);
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchDiskDrive
//
//  A Disk II drive's insert, eject or write-protect command, for any of the
//  drives DiskDriveCommands lists. Anything else does nothing.
//
////////////////////////////////////////////////////////////////////////////////

void CpuCommandDispatcher::DispatchDiskDrive (const EmulatorCommand & cmd, ICpuDiskCommands & disks)
{
    HRESULT                  hr    = S_OK;
    DiskDriveCommands::Kind  kind  = DiskDriveCommands::Kind::Insert;
    int                      drive = 0;



    if (DiskDriveCommands::TryGetDrive (cmd.id, kind, drive))
    {
        switch (kind)
        {
            case DiskDriveCommands::Kind::Insert:
                hr = disks.MountDisk (drive, cmd.payload);
                IGNORE_RETURN_VALUE (hr, S_OK);
                break;

            case DiskDriveCommands::Kind::Eject:
                disks.EjectDisk (drive);
                break;

            case DiskDriveCommands::Kind::ImageWriteProtect:
                // The payload is a second Disk II card's slot, empty for slot 6.
                hr = disks.ToggleImageWriteProtect (cmd.payload.empty() ? InputRecord::kMainDiskBay : std::atoi (cmd.payload.c_str()), drive);
                IGNORE_RETURN_VALUE (hr, S_OK);
                break;

            case DiskDriveCommands::Kind::UserWriteProtect:
                disks.SetDriveUserWriteProtect (drive, !cmd.payload.empty() && cmd.payload[0] == '1');
                break;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsRunAtStop
//
//  An answer has the id of its question or disk, so it is safe after the
//  commands ahead of it are dropped. Those are for a machine that is going
//  away: an insert, an eject, a reset, another machine or state, a debugger
//  request or a setting. The disks in the drives are saved after this, so no
//  write is lost with them.
//
////////////////////////////////////////////////////////////////////////////////

bool CpuCommandDispatcher::IsRunAtStop (WORD id)
{
    switch (id)
    {
        case IDM_DISK_RESOLVE_CHANGE:
        case IDM_DISK_RESOLVE_SAVED:
        case IDM_DISK_SALVAGE_WRITE:
        case IDM_DISK_SAVE_LOST:
        case IDM_HARDDISK_SAVE_AS:
        case IDM_FILE_SAVE_STATE:
            return true;

        default:
            return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryGetJournalInput
//
//  The commands that change what the machine computes: reset, reboot, power
//  cycle, a disk mount, eject or write-protect change, and a hard disk image
//  change. Each is journaled with the drive in value, and a reset with the
//  Apple keys that are down in detail, so a replay can make the same call.
//  A reboot is a reset with kResetReboots in detail, since memory survives
//  it. The Reset key alone is a reset, or, on a machine whose reset needs
//  Control, the Apple ///'s NMI. Everything else --
//  audio, the debugger, a machine switch, which replaces the whole machine --
//  is not an input.
//
////////////////////////////////////////////////////////////////////////////////

bool CpuCommandDispatcher::TryGetJournalInput (
    const EmulatorCommand  & cmd,
    InputRecord            & input,
    const MachineStorage   * storage,
    bool                     resetNeedsControl)
{
    bool  isInput = true;



    input = InputRecord();

    switch (cmd.id)
    {
        case IDM_MACHINE_RESET:
            input.kind = InputKind::Reset;

            if (cmd.payload.find ("open") != std::string::npos)
            {
                input.detail |= kResetHoldsOpenApple;
            }

            if (cmd.payload.find ("closed") != std::string::npos)
            {
                input.detail |= kResetHoldsClosedApple;
            }

            if (cmd.payload.find ("escape") != std::string::npos)
            {
                input.detail |= kResetHoldsEscape;
            }

            break;

        case IDM_MACHINE_RESET_KEY:
            input.kind = resetNeedsControl ? InputKind::ResetKey : InputKind::Reset;
            break;

        case IDM_MACHINE_REBOOT:
            input.kind   = InputKind::Reset;
            input.detail = kResetReboots;
            break;

        case IDM_MACHINE_POWERCYCLE:
            input.kind   = InputKind::PowerCycle;
            input.detail = (cmd.payload.find ("escape") != std::string::npos) ? kResetHoldsEscape : 0;
            break;

        case IDM_HARDDISK_ATTACH:
            input.kind    = InputKind::HardDiskAttach;
            input.payload = cmd.payload;
            break;

        case IDM_FLOPPY35_INSERT:
        case IDM_FLOPPY35_EJECT:
            isInput = TryGetSlotDisk (cmd, storage, input);
            break;

        default:
            isInput = TryGetDiskDriveInput (cmd, input);
            break;
    }

    return isInput;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryGetDiskDriveInput
//
//  A Disk II drive's insert, eject or write-protect command as a journal
//  input, with the drive in value. A write-protect command's payload is a
//  second Disk II card's slot, empty for slot 6.
//
////////////////////////////////////////////////////////////////////////////////

bool CpuCommandDispatcher::TryGetDiskDriveInput (const EmulatorCommand & cmd, InputRecord & input)
{
    DiskDriveCommands::Kind  kind    = DiskDriveCommands::Kind::Insert;
    int                      drive   = 0;
    bool                     isInput = DiskDriveCommands::TryGetDrive (cmd.id, kind, drive);



    if (isInput)
    {
        input.value = static_cast<decltype (input.value)> (drive);

        switch (kind)
        {
            case DiskDriveCommands::Kind::Insert:
                input.kind    = InputKind::DiskMount;
                input.payload = cmd.payload;
                break;

            case DiskDriveCommands::Kind::Eject:
                input.kind = InputKind::DiskEject;
                break;

            case DiskDriveCommands::Kind::ImageWriteProtect:
                input.kind = InputKind::ImageWriteProtect;
                input.SetDiskBay (cmd.payload.empty() ? InputRecord::kMainDiskBay : std::atoi (cmd.payload.c_str()));
                break;

            case DiskDriveCommands::Kind::UserWriteProtect:
                input.kind   = InputKind::DriveWriteProtect;
                input.detail = (!cmd.payload.empty() && cmd.payload[0] == '1') ? 1 : 0;
                break;
        }
    }

    return isInput;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryGetSlotDisk
//
//  "<slot> <drive> <path>" for an insert and "<slot> <drive>" for an eject,
//  of a second Disk II card's drive or a 3.5-inch drive. Slot 0 is a //c's
//  disk port. A slot and drive the machine doesn't have is not an input.
//
////////////////////////////////////////////////////////////////////////////////

bool CpuCommandDispatcher::TryGetSlotDisk (
    const EmulatorCommand  & cmd,
    const MachineStorage   * storage,
    InputRecord            & input)
{
    int   slot     = 0;
    int   drive    = 0;
    int   consumed = 0;
    int   fields   = sscanf_s (cmd.payload.c_str(), "%d %d %n", &slot, &drive, &consumed);
    bool  isInsert = cmd.id == IDM_FLOPPY35_INSERT;
    bool  isKnown  = fields == 2 && storage != nullptr;
    bool  isSecond = isKnown && slot != InputRecord::kMainDiskBay && storage->FindDiskController (slot) != nullptr;
    bool  is35     = isKnown && !isSecond && storage->FindFloppy35 (slot, drive) != nullptr;



    if (isSecond)
    {
        input.kind = isInsert ? InputKind::DiskMount : InputKind::DiskEject;
        input.SetDiskBay (slot);
    }
    else if (is35)
    {
        input.kind   = isInsert ? InputKind::Floppy35Mount : InputKind::Floppy35Eject;
        input.detail = static_cast<uint16_t> (slot << InputRecord::kDiskBayShift);
    }

    if (isSecond || is35)
    {
        input.value = static_cast<Byte> (drive);
    }

    if ((isSecond || is35) && isInsert)
    {
        input.payload = cmd.payload.substr ((size_t) consumed);
    }

    return isSecond || is35;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchResolveChange
//
//  "<slot> <drive> <action> <question id> <save path>", chosen on the UI
//  thread and applied here. The path takes the rest of the line, since it may
//  contain spaces, and it is empty for an answer with no file.
//
////////////////////////////////////////////////////////////////////////////////

void CpuCommandDispatcher::DispatchResolveChange (const std::string & payload, ICpuDiskCommands & disks)
{
    std::istringstream  reader (payload);
    int                 slot       = 0;
    int                 drive      = 0;
    int                 action     = 0;
    uint64_t            questionId = 0;
    std::string         savePath;



    reader >> slot >> drive >> action >> questionId;

    if (reader.fail())
    {
        return;
    }

    std::getline (reader, savePath);

    while (!savePath.empty() && savePath.front() == ' ')
    {
        savePath.erase (savePath.begin());
    }

    disks.ResolvePendingChange (slot, drive, action, questionId, savePath);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchBasicLoad
//
//  The payload is MakeBasicPayload's.
//
////////////////////////////////////////////////////////////////////////////////

void CpuCommandDispatcher::DispatchBasicLoad (const std::string & payload, ICpuMachineCommands & machine)
{
    size_t  pathEnd = payload.find ('\0');



    if (pathEnd == std::string::npos)
    {
        return;
    }

    machine.LoadBasicProgram (PayloadToPath (payload.substr (0, pathEnd)), std::vector<Byte> (payload.begin() + (std::ptrdiff_t) pathEnd + 1, payload.end()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchSalvageWrite
//
//  "<slot> <drive> <mediaId> <path>", confirmed in the salvage dialog and
//  written here. The path is last and takes the rest of the line, since it may
//  contain spaces; a payload with no path writes nothing.
//
////////////////////////////////////////////////////////////////////////////////

void CpuCommandDispatcher::DispatchSalvageWrite (const std::string & payload, ICpuDiskCommands & disks)
{
    std::istringstream  reader (payload);
    int                 slot    = 0;
    int                 drive   = 0;
    uint64_t            mediaId = 0;
    std::string         path;



    reader >> slot >> drive >> mediaId;

    if (reader.fail())
    {
        return;
    }

    std::getline (reader, path);

    while (!path.empty() && path.front() == ' ')
    {
        path.erase (path.begin());
    }

    if (path.empty())
    {
        return;
    }

    disks.WriteSalvagedCopy (slot, drive, mediaId, path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchResolveSaved
//
//  "<0|1> <slot> <drive> <action> <image id> <path>", 1 for a hard disk. The machine
//  reboots once a hard disk's changed file is attached, as for any other new
//  image.
//
////////////////////////////////////////////////////////////////////////////////

void CpuCommandDispatcher::DispatchResolveSaved (const std::string & payload, const CpuCommandTargets & targets)
{
    constexpr int  kFields    = 5;
    HRESULT        hr         = S_OK;
    int            isHardDisk = 0;
    int            slot       = 0;
    int            drive      = 0;
    int            action     = 0;
    uint64_t       imageId    = 0;
    int            consumed   = 0;
    int            fields     = sscanf_s (payload.c_str(), "%d %d %d %d %llu %n", &isHardDisk, &slot, &drive, &action, &imageId, &consumed);



    BAIL_OUT_IF (fields != kFields, S_OK);

    hr = targets.disks.ResolveSavedChange (isHardDisk != 0, slot, drive, action, imageId, payload.substr ((size_t) consumed));

    if (SUCCEEDED (hr) && isHardDisk != 0 && action == (int) ChangeAction::ReloadInPlace)
    {
        targets.machine.Reboot();
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchSerialCardSwitches
//
//  "<slot>|<sw1>|<sw2>": the card's slot digit, then each bank as the card's
//  "on off ..." text. A payload without both separators is ignored.
//
////////////////////////////////////////////////////////////////////////////////

void CpuCommandDispatcher::DispatchSerialCardSwitches (const std::string & payload, ICpuMachineCommands & machine)
{
    constexpr size_t  kBanksAt = 2;
    bool              hasSlot  = payload.size() > kBanksAt && payload[0] >= '1' && payload[0] <= '7' && payload[1] == '|';
    size_t            split    = hasSlot ? payload.find ('|', kBanksAt) : std::string::npos;



    if (split != std::string::npos)
    {
        machine.SetSerialCardSwitches (payload[0] - '0', payload.substr (kBanksAt, split - kBanksAt), payload.substr (split + 1));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchDriveVolumes
//
//  Percents on the wire, unit values at the target: "motor,head,door" in
//  0..100, "pan0,pan1" in -100..100, and "drive,kind" with kind 0 motor, 1
//  head, 2 door.
//
////////////////////////////////////////////////////////////////////////////////

void CpuCommandDispatcher::DispatchDriveVolumes (const std::string & payload, ICpuDriveAudioCommands & driveAudio)
{
    int  motorPct = 0;
    int  headPct  = 0;
    int  doorPct  = 0;



    if (sscanf_s (payload.c_str(), "%d,%d,%d", &motorPct, &headPct, &doorPct) == 3)
    {
        driveAudio.SetDriveAudioVolumes ((float) motorPct / 100.0f,
                                         (float) headPct  / 100.0f,
                                         (float) doorPct  / 100.0f);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchDrivePan
//
//  "pan0,pan1" in -100..100, hard left to hard right.
//
////////////////////////////////////////////////////////////////////////////////

void CpuCommandDispatcher::DispatchDrivePan (const std::string & payload, ICpuDriveAudioCommands & driveAudio)
{
    int  pan0 = 0;
    int  pan1 = 0;



    if (sscanf_s (payload.c_str(), "%d,%d", &pan0, &pan1) == 2)
    {
        driveAudio.SetDriveAudioPan (0, (float) pan0 / 100.0f);
        driveAudio.SetDriveAudioPan (1, (float) pan1 / 100.0f);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchDriveTest
//
//  "drive,kind" with kind 0 motor, 1 head, 2 door: one sound auditioned
//  at the current settings.
//
////////////////////////////////////////////////////////////////////////////////

void CpuCommandDispatcher::DispatchDriveTest (const std::string & payload, ICpuDriveAudioCommands & driveAudio)
{
    int  drive = 0;
    int  kind  = 0;



    if (sscanf_s (payload.c_str(), "%d,%d", &drive, &kind) == 2)
    {
        driveAudio.PlayDriveTestSound (drive, kind);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchSerialConnect
//
//  "port:device", the device as the machine's configuration has it, which
//  may itself contain colons ("2:tcp:6502"), then optionally a tab and a
//  host file's path. Only a port from 1 to 7 is passed on.
//
////////////////////////////////////////////////////////////////////////////////

void CpuCommandDispatcher::DispatchSerialConnect (const std::string & payload, ICpuMachineCommands & machine)
{
    HRESULT      hr     = S_OK;
    bool         valid  = payload.size() >= 2 && payload[0] >= '1' && payload[0] <= '7' && payload[1] == ':';
    size_t       tab    = payload.find ('\t');
    std::string  device = valid ? payload.substr (2, (tab == std::string::npos) ? std::string::npos : tab - 2) : std::string();
    std::string  path   = (valid && tab != std::string::npos) ? payload.substr (tab + 1) : std::string();



    if (valid)
    {
        hr = machine.ConnectSerialPort (payload[0] - '0', device, path);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsSeek
//
//  The reverse commands with an argument: a position, a cycle, or the
//  milliseconds back from live.
//
////////////////////////////////////////////////////////////////////////////////

bool CpuCommandDispatcher::IsSeek (ReverseCommand command)
{
    return command == ReverseCommand::Seek     || command == ReverseCommand::SeekCycle ||
           command == ReverseCommand::ScrubCycle || command == ReverseCommand::SeekBack;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchParallelPrinter
//
//  "slot:1" attaches the printer and "slot:0" takes it off.
//
////////////////////////////////////////////////////////////////////////////////

void CpuCommandDispatcher::DispatchParallelPrinter (const std::string & payload, ICpuMachineCommands & machine)
{
    HRESULT  hr    = S_OK;
    bool     valid = payload.size() == 3 && payload[0] >= '1' && payload[0] <= '7' && payload[1] == ':' && (payload[2] == '0' || payload[2] == '1');



    if (valid)
    {
        hr = machine.ConnectParallelPrinter (payload[0] - '0', payload[2] == '1');
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PathToPayload
//
//  UTF-8, so a path the active code page cannot hold survives the queue.
//
////////////////////////////////////////////////////////////////////////////////

std::string CpuCommandDispatcher::PathToPayload (const std::filesystem::path & path)
{
    std::u8string  text = path.u8string();



    return std::string (text.begin(), text.end());
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeBasicPayload
//
//  The file's path, a zero, and the tokenized program.
//
////////////////////////////////////////////////////////////////////////////////

std::string CpuCommandDispatcher::MakeBasicPayload (const std::filesystem::path & path, const std::vector<Byte> & tokenized)
{
    std::string  payload = PathToPayload (path) + '\0';



    payload.append (tokenized.begin(), tokenized.end());
    return payload;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PayloadToPath
//
////////////////////////////////////////////////////////////////////////////////

std::filesystem::path CpuCommandDispatcher::PayloadToPath (const std::string & payload)
{
    std::u8string  text (payload.begin(), payload.end());



    return std::filesystem::path (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchNetworkConfigure
//
//  The Uthernet II's settings as JSON. A payload that does not parse changes
//  nothing.
//
////////////////////////////////////////////////////////////////////////////////

void CpuCommandDispatcher::DispatchNetworkConfigure (const std::string & payload, ICpuMachineCommands & machine)
{
    HRESULT                   hr       = S_OK;
    JsonValue                 json;
    JsonParseError            error;
    NetworkCardSettings       settings;
    std::vector<std::string>  warnings;



    hr = JsonParser::Parse (payload, json, error);
    CHR (hr);

    hr = NetworkCardSettings::FromJson (json, settings, warnings);
    CHR (hr);

    machine.ConfigureNetworkCard (settings);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchRealSpeed
//
//  The payload is "medium slot drive 0|1".
//
////////////////////////////////////////////////////////////////////////////////

void CpuCommandDispatcher::DispatchRealSpeed (const std::string & payload, ICpuDiskCommands & disks)
{
    int  medium = 0;
    int  slot   = 0;
    int  drive  = 0;
    int  isOn   = 0;
    int  fields = sscanf_s (payload.c_str(), "%d %d %d %d", &medium, &slot, &drive, &isOn);



    if (fields != 4)
    {
        return;
    }

    disks.SetDiskRealSpeed (static_cast<FloppyMedium> (medium), slot, drive, isOn != 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchFloppy35
//
//  The payload is "slot drive" for an eject and "slot drive path" for an
//  insert.
//
////////////////////////////////////////////////////////////////////////////////

void CpuCommandDispatcher::DispatchFloppy35 (const EmulatorCommand & cmd, ICpuDiskCommands & disks)
{
    int     slot     = 0;
    int     drive    = 0;
    int     consumed = 0;
    int     fields   = sscanf_s (cmd.payload.c_str(), "%d %d %n", &slot, &drive, &consumed);



    if (fields != 2)
    {
        return;
    }

    if (cmd.id == IDM_FLOPPY35_INSERT)
    {
        disks.InsertFloppy35 (slot, drive, cmd.payload.substr ((size_t) consumed));
    }
    else
    {
        disks.EjectFloppy35 (slot, drive);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchStartFromSlotOnce
//
//  The payload is the slot, 1 to 7.
//
////////////////////////////////////////////////////////////////////////////////

void CpuCommandDispatcher::DispatchStartFromSlotOnce (const std::string & payload, ICpuMachineCommands & machine)
{
    int  slot = 0;



    if (sscanf_s (payload.c_str(), "%d", &slot) == 1 && slot >= 1 && slot <= 7)
    {
        machine.StartFromSlotOnce (slot);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchHardDiskAttach
//
//  The payload is "slot drive path". The guest registered the drive and read
//  its volume when it booted, so an attached image reboots the machine, as
//  IDM_MACHINE_REBOOT does: a media change is not a power cycle. When the
//  image doesn't attach, the machine runs on.
//
////////////////////////////////////////////////////////////////////////////////

void CpuCommandDispatcher::DispatchHardDiskAttach (const EmulatorCommand & cmd, const CpuCommandTargets & targets)
{
    HRESULT  hr       = S_OK;
    int      slot     = 0;
    int      drive    = 0;
    int      consumed = 0;
    int      fields   = sscanf_s (cmd.payload.c_str(), "%d %d %n", &slot, &drive, &consumed);



    BAIL_OUT_IF (fields != 2, S_OK);

    hr = targets.disks.AttachHardDisk (slot, drive, cmd.payload.substr ((size_t) consumed));
    BAIL_OUT_IF (FAILED (hr), S_OK);

    targets.disks.RemountDisks();
    targets.machine.Reboot();

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchSaveLostDisk
//
//  The payload is "id path", and "id" for changes the user let go.
//
////////////////////////////////////////////////////////////////////////////////

void CpuCommandDispatcher::DispatchSaveLostDisk (const std::string & payload, ICpuDiskCommands & disks)
{
    HRESULT      hr     = S_OK;
    size_t       space  = payload.find (' ');
    std::string  path   = (space == std::string::npos) ? std::string() : payload.substr (space + 1);
    uint64_t     id     = 0;
    int          fields = sscanf_s (payload.c_str(), "%llu", &id);



    BAIL_OUT_IF (fields != 1, S_OK);

    hr = disks.SaveLostDisk (id, path);
    IGNORE_RETURN_VALUE (hr, S_OK);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchImageSaveAs
//
//  The payload is "0|1 slot drive image-id path", with 1 for a hard disk. The
//  machine runs on: the guest reads the same blocks.
//
////////////////////////////////////////////////////////////////////////////////

void CpuCommandDispatcher::DispatchImageSaveAs (const std::string & payload, ICpuDiskCommands & disks)
{
    constexpr int  kFields    = 4;
    HRESULT        hr         = S_OK;
    int            isHardDisk = 0;
    int            slot       = 0;
    int            drive      = 0;
    uint64_t       imageId    = 0;
    int            consumed   = 0;
    int            fields     = sscanf_s (payload.c_str(), "%d %d %d %llu %n", &isHardDisk, &slot, &drive, &imageId, &consumed);



    BAIL_OUT_IF (fields != kFields, S_OK);

    hr = disks.SaveImageAs (isHardDisk != 0, slot, drive, imageId, payload.substr ((size_t) consumed));
    IGNORE_RETURN_VALUE (hr, S_OK);

Error:
    return;
}
