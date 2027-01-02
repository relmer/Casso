#include "Pch.h"

#include "Devices/Disk/ChangePrompt.h"
#include "Debugger/CommandModeNames.h"
#include "Debugger/DebugCommandPayload.h"
#include "Debugger/Reverse/DivergenceGate.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Shell/CpuCommandDispatcher.h"
#include "Config/NetworkCardSettings.h"

#include "resource.h"
#include "Shell/CpuManager.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CpuCommandDispatcherTests
//
//  What each command asks the CPU thread for, read off a target that only
//  writes down what it was told.
//
//  The dispatcher is the one place the UI thread's intent becomes a call:
//  which drive a command id means, what a comma-separated payload is a
//  triple of, in which order a reset remounts and resets. Each of those was
//  a line in a switch statement inside the shell, reachable only by running
//  the emulator; here each is one assertion.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CpuCommandDispatcherTests)
{
public:

    TEST_METHOD (InsertMountsTheDriveTheIdNames)
    {
        Notebook  target;

        Dispatch (IDM_DISK_INSERT1, "C:\\Disks\\one.woz", target);
        Dispatch (IDM_DISK_INSERT2, "C:\\Disks\\two.dsk", target);

        Assert::AreEqual ((size_t) 2, target.calls.size());
        Assert::AreEqual (std::string ("MountDisk 0 C:\\Disks\\one.woz"), target.calls[0]);
        Assert::AreEqual (std::string ("MountDisk 1 C:\\Disks\\two.dsk"), target.calls[1]);
    }


    TEST_METHOD (SerialCardSwitchesSplitAtTheBars)
    {
        Notebook  target;

        Dispatch (IDM_SSC_SWITCHES, "2|on on off off on on off|off off on on off off on", target);
        Dispatch (IDM_SSC_SWITCHES, "no separator", target);
        Dispatch (IDM_SSC_SWITCHES, "on on off off on on off|off off on on off off on", target);
        Dispatch (IDM_SSC_SWITCHES, "2|on on off off on on off", target);

        Assert::AreEqual ((size_t) 1, target.calls.size(), L"a payload without the slot and both banks is ignored");
        Assert::AreEqual (std::string ("SetSerialCardSwitches 2: on on off off on on off / off off on on off off on"), target.calls[0]);
    }


    TEST_METHOD (EjectEmptiesTheDriveTheIdNames)
    {
        Notebook  target;

        Dispatch (IDM_DISK_EJECT2, "", target);
        Dispatch (IDM_DISK_EJECT1, "", target);

        Assert::AreEqual (std::string ("EjectDisk 1"), target.calls[0]);
        Assert::AreEqual (std::string ("EjectDisk 0"), target.calls[1]);
    }


    //  The Apple ///'s drives 3 and 4.
    TEST_METHOD (TheThirdAndFourthDrivesHaveTheirOwnCommands)
    {
        Notebook     target;
        InputRecord  input;

        Dispatch (IDM_DISK_INSERT3, "C:\\Disks\\three.dsk", target);
        Dispatch (IDM_DISK_EJECT4,  "",                     target);
        Dispatch (IDM_DISK_WP4,     "",                     target);

        Assert::AreEqual ((size_t) 3, target.calls.size());
        Assert::AreEqual (std::string ("MountDisk 2 C:\\Disks\\three.dsk"), target.calls[0]);
        Assert::AreEqual (std::string ("EjectDisk 3"),                       target.calls[1]);
        Assert::AreEqual (std::string ("ToggleImageWriteProtect 6 3"),       target.calls[2]);

        Assert::IsTrue   (CpuCommandDispatcher::TryGetJournalInput (EmulatorCommand { IDM_DISK_INSERT4, "four.dsk" }, input));
        Assert::IsTrue   (input.kind == InputKind::DiskMount);
        Assert::AreEqual (3, (int) input.value);
    }


    //  The device after the port is passed whole, colons and all, with the
    //  path after a tab, and a payload with no port from 1 to 7 in front
    //  connects nothing.
    TEST_METHOD (SerialConnectPassesThePortAndTheWholeDevice)
    {
        Notebook  target;

        Dispatch (IDM_SERIAL_CONNECT, "2:tcp:6502", target);
        Dispatch (IDM_SERIAL_CONNECT, "1:", target);
        Dispatch (IDM_SERIAL_CONNECT, "3:serial-file-out\tC:\\out.txt", target);
        Dispatch (IDM_SERIAL_CONNECT, "8:tcp:6508", target);
        Dispatch (IDM_SERIAL_CONNECT, "tcp:6502", target);

        Assert::AreEqual ((size_t) 3, target.calls.size());
        Assert::AreEqual (std::string ("ConnectSerialPort 2 tcp:6502"), target.calls[0]);
        Assert::AreEqual (std::string ("ConnectSerialPort 1 "), target.calls[1]);
        Assert::AreEqual (std::string ("ConnectSerialPort 3 serial-file-out C:\\out.txt"), target.calls[2]);
    }


    TEST_METHOD (ParallelPrinterPassesTheSlotAndWhetherItIsAttached)
    {
        Notebook  target;

        Dispatch (IDM_PRINTER_PARALLEL, "1:1", target);
        Dispatch (IDM_PRINTER_PARALLEL, "1:0", target);
        Dispatch (IDM_PRINTER_PARALLEL, "1:2", target);
        Dispatch (IDM_PRINTER_PARALLEL, "9:1", target);

        Assert::AreEqual ((size_t) 2, target.calls.size());
        Assert::AreEqual (std::string ("ConnectParallelPrinter 1 true"), target.calls[0]);
        Assert::AreEqual (std::string ("ConnectParallelPrinter 1 false"), target.calls[1]);
    }


    TEST_METHOD (ResetRemountsBeforeItResets_AndPowerCycleRemountsAfter)
    {
        Notebook  target;

        //  A reset reads the disks back first so a regenerated image is what
        //  boots. A power cycle points the drives at their empty sentinels,
        //  so its remount has to come after or the drives come up empty.
        Dispatch (IDM_MACHINE_RESET, "", target);
        Dispatch (IDM_MACHINE_POWERCYCLE, "", target);

        Assert::AreEqual (std::string ("RemountDisks"), target.calls[0]);
        Assert::AreEqual (std::string ("SoftReset"),    target.calls[1]);
        Assert::AreEqual (std::string ("PowerCycle"),   target.calls[2]);
        Assert::AreEqual (std::string ("RemountDisks"), target.calls[3]);
    }


    TEST_METHOD (RebootRemountsTheDisksAndRebootsWithoutAPowerCycle)
    {
        Notebook  target;

        Dispatch (IDM_MACHINE_REBOOT, "", target);

        Assert::AreEqual ((size_t) 2, target.calls.size(), L"a reboot is a remount and a reboot, nothing else");
        Assert::AreEqual (std::string ("RemountDisks"), target.calls[0]);
        Assert::AreEqual (std::string ("Reboot"),       target.calls[1]);
    }


    //  Where the Reset key alone resets, the disks are read back first and an
    //  install is canceled, as for Control-Reset.
    TEST_METHOD (ResetKeyThatResets_RemountsThenPressesTheKey)
    {
        Notebook  target;

        target.resetNeedsControl = false;
        Dispatch (IDM_MACHINE_RESET_KEY, "", target);

        Assert::AreEqual ((size_t) 2,                    target.calls.size());
        Assert::AreEqual (std::string ("RemountDisks"),  target.calls[0]);
        Assert::AreEqual (std::string ("PressResetKey"), target.calls[1]);
        Assert::AreEqual (1,                             target.installCancels);
    }


    TEST_METHOD (ResetKeyThatNeedsControl_LeavesDisksAndInstallAlone)
    {
        Notebook  target;

        target.resetNeedsControl = true;
        Dispatch (IDM_MACHINE_RESET_KEY, "", target);

        Assert::AreEqual ((size_t) 1,                    target.calls.size());
        Assert::AreEqual (std::string ("PressResetKey"), target.calls[0]);
        Assert::AreEqual (0,                             target.installCancels);
    }


    TEST_METHOD (AResetPowerCycleOrMachineSwitchCancelsAnInstall)
    {
        Notebook  target;

        //  Each one ends the SiderWare installer before its closing text
        //  appears, so the install's speed is cleared here.
        Dispatch (IDM_MACHINE_RESET, "", target);
        Assert::AreEqual (1, target.installCancels);

        Dispatch (IDM_MACHINE_POWERCYCLE, "", target);
        Assert::AreEqual (2, target.installCancels);

        Dispatch (IDM_FILE_OPEN, "Apple2eEnhanced", target);
        Assert::AreEqual (3, target.installCancels);

        Dispatch (IDM_START_FROM_SLOT_ONCE, "6", target);
        Assert::AreEqual (3, target.installCancels);
    }


    TEST_METHOD (AResetCarriesTheAppleKeysThatWereDownWhenItWasAskedFor)
    {
        Notebook  target;

        //  The keys are held before the reset, so the firmware's read of them
        //  a few hundred cycles after /RESET sees what the person was holding
        //  at the click, not whatever the host reports by the time the CPU
        //  thread gets there.
        Dispatch (IDM_MACHINE_RESET, "open ", target);

        Assert::AreEqual (std::string ("HoldAppleKeys open "), target.calls[0]);
        Assert::AreEqual (std::string ("RemountDisks"),        target.calls[1]);
        Assert::AreEqual (std::string ("SoftReset"),           target.calls[2]);

        target.calls.clear();
        Dispatch (IDM_MACHINE_RESET, "open closed", target);
        Assert::AreEqual (std::string ("HoldAppleKeys open closed"), target.calls[0]);
    }


    TEST_METHOD (OpenSwitchesToTheMachineInThePayload)
    {
        Notebook  target;

        Dispatch (IDM_FILE_OPEN, "Apple2c", target);

        Assert::AreEqual (std::string ("SwitchMachine Apple2c"), target.calls[0]);
    }


    TEST_METHOD (StepRetiresOneInstruction)
    {
        Notebook  target;

        Dispatch (IDM_MACHINE_STEP, "", target);

        Assert::AreEqual ((size_t) 1, target.calls.size());
        Assert::AreEqual (std::string ("StepInstruction"), target.calls[0]);
    }


    //  The trace is written on the CPU thread, the ring's owner, so the menu
    //  command has to arrive through this queue.
    TEST_METHOD (SaveTraceReachesTheTarget)
    {
        Notebook  target;

        Dispatch (IDM_DEBUG_SAVE_TRACE, "", target);

        Assert::AreEqual ((size_t) 1, target.calls.size());
        Assert::AreEqual (std::string ("SaveTrace"), target.calls[0]);
    }


    //  The path rides the queue as UTF-8, so a name outside the code page
    //  arrives as it was picked.
    TEST_METHOD (SaveAndLoadStateCarryThePathInTheirPayload)
    {
        Notebook     target;
        std::string  payload = CpuCommandDispatcher::PathToPayload (std::filesystem::path (L"C:\\States\\caf\u00E9.cassostate"));

        Dispatch (IDM_FILE_SAVE_STATE, payload.c_str(), target);
        Dispatch (IDM_FILE_LOAD_STATE, payload.c_str(), target);

        Assert::AreEqual ((size_t) 2, target.calls.size());
        Assert::AreEqual ("SaveMachineState " + payload, target.calls[0]);
        Assert::AreEqual ("LoadMachineState " + payload, target.calls[1]);
        Assert::IsTrue   (CpuCommandDispatcher::PayloadToPath (payload) == std::filesystem::path (L"C:\\States\\caf\u00E9.cassostate"));
    }


    TEST_METHOD (NetworkConfigureParsesTheSettings)
    {
        Notebook  target;

        Dispatch (IDM_NETWORK_CONFIGURE,
                  R"({"lanAccess":true,"portForwards":[{"protocol":"tcp","hostPort":8080,"guestPort":80}]})",
                  target);

        Assert::AreEqual ((size_t) 1, target.calls.size());
        Assert::AreEqual (std::string ("ConfigureNetworkCard lan=on forwards=1"), target.calls[0]);
    }


    TEST_METHOD (NetworkConfigureIgnoresAPayloadThatDoesNotParse)
    {
        Notebook  target;

        Dispatch (IDM_NETWORK_CONFIGURE, "{not json", target);

        Assert::AreEqual ((size_t) 0, target.calls.size());
    }

    TEST_METHOD (WriteProtectReadsAOneAsOnAndAnythingElseAsOff)
    {
        Notebook  target;

        Dispatch (IDM_DISK_WRITEPROTECT1, "1", target);
        Dispatch (IDM_DISK_WRITEPROTECT2, "0", target);
        Dispatch (IDM_DISK_WRITEPROTECT2, "",  target);

        Assert::AreEqual (std::string ("SetDriveUserWriteProtect 0 on"),  target.calls[0]);
        Assert::AreEqual (std::string ("SetDriveUserWriteProtect 1 off"), target.calls[1]);
        Assert::AreEqual (std::string ("SetDriveUserWriteProtect 1 off"), target.calls[2]);
    }


    TEST_METHOD (TheImageWriteProtectToggleNamesItsDrive)
    {
        Notebook  target;

        Dispatch (IDM_DISK_WP2, "", target);
        Dispatch (IDM_DISK_WP1, "", target);
        Dispatch (IDM_DISK_WP2, "5", target);

        Assert::AreEqual (std::string ("ToggleImageWriteProtect 6 1"), target.calls[0]);
        Assert::AreEqual (std::string ("ToggleImageWriteProtect 6 0"), target.calls[1]);
        Assert::AreEqual (std::string ("ToggleImageWriteProtect 5 1"), target.calls[2], L"a second Disk II card");
    }


    TEST_METHOD (AChangeResolutionPassesItsPathWithTheSpaces)
    {
        Notebook  target;

        //  "<slot> <drive> <action> <question id> <save path>"
        Dispatch (IDM_DISK_RESOLVE_CHANGE, "6 1 2 57 C:\\My Disks\\lost copy.dsk", target);

        Assert::AreEqual (std::string ("ResolvePendingChange 6 1 2 57 [C:\\My Disks\\lost copy.dsk]"),
                          target.calls[0]);
    }


    TEST_METHOD (AChangeResolutionWithNoSavePathPassesAnEmptyOne)
    {
        Notebook  target;

        Dispatch (IDM_DISK_RESOLVE_CHANGE, "6 0 1 57 ", target);

        Assert::AreEqual (std::string ("ResolvePendingChange 6 0 1 57 []"), target.calls[0]);
    }


    //  A 3.5-inch drive's insert has its slot, drive and a path with
    //  spaces; an eject has the slot and drive.
    TEST_METHOD (Floppy35InsertAndEjectReachTheDisks)
    {
        Notebook  target;



        Dispatch (IDM_FLOPPY35_INSERT, "5 1 C:\\My Disks\\800k disk.po", target);
        Dispatch (IDM_FLOPPY35_EJECT,  "0 0", target);
        Dispatch (IDM_FLOPPY35_EJECT,  "junk", target);

        Assert::AreEqual ((size_t) 2, target.calls.size());
        Assert::AreEqual (std::string ("InsertFloppy35 5 1 C:\\My Disks\\800k disk.po"), target.calls[0]);
        Assert::AreEqual (std::string ("EjectFloppy35 0 0"), target.calls[1]);
    }


    //  ONCE A HARD DISK'S NEW IMAGE IS ATTACHED, the machine reboots, as
    //  Reboot does: a media change is not a power cycle. When the image
    //  doesn't attach, the machine runs on.
    TEST_METHOD (HardDiskAttachRebootsTheMachine)
    {
        Notebook  attached;
        Notebook  failed;



        Dispatch (IDM_HARDDISK_ATTACH, "7 2 C:\\My Disks\\big disk.hdv", attached);

        Assert::AreEqual ((size_t) 3, attached.calls.size());
        Assert::AreEqual (std::string ("AttachHardDisk 7 2 C:\\My Disks\\big disk.hdv"), attached.calls[0]);
        Assert::AreEqual (std::string ("RemountDisks"), attached.calls[1]);
        Assert::AreEqual (std::string ("Reboot"),       attached.calls[2]);

        failed.attachResult = HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
        Dispatch (IDM_HARDDISK_ATTACH, "7 2 C:\\gone.hdv", failed);
        Dispatch (IDM_HARDDISK_ATTACH, "junk", failed);

        Assert::AreEqual ((size_t) 1, failed.calls.size(), L"no reboot, and garbage is dropped");
    }


    TEST_METHOD (AnImageSaveAsSavesWithoutARebootAndDropsGarbage)
    {
        Notebook  target;

        Dispatch (IDM_HARDDISK_SAVE_AS, "1 7 0 12 C:\\My Disks\\saved disk.po", target);
        Dispatch (IDM_HARDDISK_SAVE_AS, "junk", target);

        Assert::AreEqual ((size_t) 1, target.calls.size(), L"no reboot, and garbage is dropped");
        Assert::AreEqual (std::string ("SaveImageAs 1 7 0 12 C:\\My Disks\\saved disk.po"), target.calls[0]);
    }


    TEST_METHOD (ASaveOfLostChangesHasItsPathAndADropHasNone)
    {
        Notebook  target;

        Dispatch (IDM_DISK_SAVE_LOST, "3 C:\\My Disks\\saved disk.po", target);
        Dispatch (IDM_DISK_SAVE_LOST, "4", target);
        Dispatch (IDM_DISK_SAVE_LOST, "junk", target);

        Assert::AreEqual ((size_t) 2, target.calls.size(), L"garbage is dropped");
        Assert::AreEqual (std::string ("SaveLostDisk 3 C:\\My Disks\\saved disk.po"), target.calls[0]);
        Assert::AreEqual (std::string ("SaveLostDisk 4 "), target.calls[1]);
    }


    //  Only a hard disk's changed file reboots the machine, and only once it
    //  is attached. The other disks aren't read again, since one can have a
    //  question on screen.
    TEST_METHOD (ASavedHardDisksChangedFileRebootsTheMachine)
    {
        std::string  use    = std::format ("{} 34 C:\\My Disks\\big disk.hdv", (int) ChangeAction::ReloadInPlace);
        std::string  keep   = std::format ("{} 34 C:\\My Disks\\big disk.hdv", (int) ChangeAction::KeepHeld);
        Notebook     hard;
        Notebook     others;



        Dispatch (IDM_DISK_RESOLVE_SAVED, ("1 7 2 " + use).c_str(), hard);

        Assert::AreEqual ((size_t) 2, hard.calls.size());
        Assert::AreEqual ("ResolveSavedChange hard 7 2 " + use, hard.calls[0]);
        Assert::AreEqual (std::string ("Reboot"), hard.calls[1]);

        Dispatch (IDM_DISK_RESOLVE_SAVED, ("1 7 2 " + keep).c_str(), others);
        Dispatch (IDM_DISK_RESOLVE_SAVED, ("0 5 1 " + use).c_str(),  others);
        Dispatch (IDM_DISK_RESOLVE_SAVED, "junk",          others);

        others.resolveResult = E_FAIL;
        Dispatch (IDM_DISK_RESOLVE_SAVED, ("1 7 2 " + use).c_str(),  others);

        Assert::AreEqual ((size_t) 3, others.calls.size(), L"no reboot, and garbage is dropped");
        Assert::AreEqual ("ResolveSavedChange 3.5 5 1 " + use, others.calls[1]);
    }


    //  A START FROM A SLOT ONCE goes to the machine with its slot; a slot
    //  outside 1 to 7, or garbage, is dropped.
    TEST_METHOD (StartFromSlotOnce_GoesToTheMachine)
    {
        Notebook  target;



        Dispatch (IDM_START_FROM_SLOT_ONCE, "6", target);
        Dispatch (IDM_START_FROM_SLOT_ONCE, "9", target);
        Dispatch (IDM_START_FROM_SLOT_ONCE, "junk", target);

        Assert::AreEqual ((size_t) 1, target.calls.size());
        Assert::AreEqual (std::string ("StartFromSlotOnce 6"), target.calls[0]);
    }


    TEST_METHOD (AChangeResolutionThatDoesNotParseAsksForNothing)
    {
        Notebook  target;

        Dispatch (IDM_DISK_RESOLVE_CHANGE, "six one two 57 ", target);
        Dispatch (IDM_DISK_RESOLVE_CHANGE, "6 1 2 C:\\x.dsk", target);
        Dispatch (IDM_DISK_RESOLVE_CHANGE, "", target);

        Assert::IsTrue (target.calls.empty(), L"garbage is dropped, not guessed at");
    }


    TEST_METHOD (SalvageAssessesTheDriveItsIdSelects)
    {
        Notebook  target;

        Dispatch (IDM_DISK_SALVAGE1, "", target);
        Dispatch (IDM_DISK_SALVAGE2, "", target);
        Dispatch (IDM_DISK_SALVAGE2, "5", target);
        Dispatch (IDM_DISK_SALVAGE3, "", target);
        Dispatch (IDM_DISK_SALVAGE4, "", target);

        Assert::AreEqual ((size_t) 5, target.calls.size());
        Assert::AreEqual (std::string ("AssessSalvage 6 0"), target.calls[0]);
        Assert::AreEqual (std::string ("AssessSalvage 6 1"), target.calls[1]);
        Assert::AreEqual (std::string ("AssessSalvage 5 1"), target.calls[2], L"a second card's drive");
        Assert::AreEqual (std::string ("AssessSalvage 6 2"), target.calls[3], L"an Apple ///'s drive 3");
        Assert::AreEqual (std::string ("AssessSalvage 6 3"), target.calls[4]);
    }


    TEST_METHOD (ASalvageWriteKeepsTheMediaIdAndThePathWithItsSpaces)
    {
        Notebook  target;

        //  "<slot> <drive> <mediaId> <path>": the path is last and takes the rest
        //  of the line, and the media id keeps all 64 bits.
        Dispatch (IDM_DISK_SALVAGE_WRITE, "5 1 18446744073709551615 C:\\My Disks\\lost copy.salvaged.woz", target);

        Assert::AreEqual ((size_t) 1, target.calls.size());
        Assert::AreEqual (std::string ("WriteSalvagedCopy 5 1 18446744073709551615 C:\\My Disks\\lost copy.salvaged.woz"),
                          target.calls[0]);
    }


    TEST_METHOD (ASalvageWriteThatDoesNotParseDispatchesNothing)
    {
        Notebook  target;

        Dispatch (IDM_DISK_SALVAGE_WRITE, "6 one 7 C:\\x.woz", target);
        Dispatch (IDM_DISK_SALVAGE_WRITE, "6 0 seven C:\\x.woz", target);
        Dispatch (IDM_DISK_SALVAGE_WRITE, "6 0 7", target);
        Dispatch (IDM_DISK_SALVAGE_WRITE, "", target);

        Assert::IsTrue (target.calls.empty(), L"garbage is dropped, not guessed at");
    }


    TEST_METHOD (DriveAudioSettingsArriveAsUnitValues)
    {
        Notebook  target;

        Dispatch (IDM_AUDIO_DRIVE_ENABLE,    "",          target);
        Dispatch (IDM_AUDIO_DRIVE_DISABLE,   "",          target);
        Dispatch (IDM_AUDIO_DRIVE_MECHANISM, "alps",      target);
        Dispatch (IDM_AUDIO_DRIVE_VOLUMES,   "50,25,100", target);
        Dispatch (IDM_AUDIO_DRIVE_PAN,       "-100,50",   target);
        Dispatch (IDM_AUDIO_DRIVE_TEST,      "1,2",       target);

        Assert::AreEqual (std::string ("SetDriveAudioEnabled on"),         target.calls[0]);
        Assert::AreEqual (std::string ("SetDriveAudioEnabled off"),        target.calls[1]);
        Assert::AreEqual (std::string ("SetDriveAudioMechanism alps"),     target.calls[2]);
        Assert::AreEqual (std::string ("SetDriveAudioVolumes 0.5 0.25 1"), target.calls[3]);
        Assert::AreEqual (std::string ("SetDriveAudioPan 0 -1"),           target.calls[4]);
        Assert::AreEqual (std::string ("SetDriveAudioPan 1 0.5"),          target.calls[5]);
        Assert::AreEqual (std::string ("PlayDriveTestSound 1 2"),          target.calls[6]);
    }


    TEST_METHOD (AMalformedAudioPayloadAsksForNothing)
    {
        Notebook  target;

        Dispatch (IDM_AUDIO_DRIVE_VOLUMES, "50,25",  target);   // one short
        Dispatch (IDM_AUDIO_DRIVE_PAN,     "left",   target);
        Dispatch (IDM_AUDIO_DRIVE_TEST,    "",       target);

        Assert::IsTrue (target.calls.empty());
    }


    TEST_METHOD (TapeCommandsReachTheDeck)
    {
        Notebook  target;

        Dispatch (IDM_TAPE_INSERT, "",  target);
        Dispatch (IDM_TAPE_PLAY,   "",  target);
        Dispatch (IDM_TAPE_STOP,   "",  target);
        Dispatch (IDM_TAPE_REWIND, "",  target);
        Dispatch (IDM_TAPE_RECORD, "1", target);
        Dispatch (IDM_TAPE_RECORD, "0", target);
        Dispatch (IDM_TAPE_EJECT,  "",  target);
        Dispatch (IDM_TAPE_EJECT,  "keep", target);
        Dispatch (IDM_TAPE_NEW,    "",  target);

        Assert::AreEqual (size_t (8), target.calls.size(), L"New blank tape is the UI thread's, not the deck's");
        Assert::AreEqual (std::string ("ControlTape 0"), target.calls[0]);
        Assert::AreEqual (std::string ("ControlTape 2"), target.calls[1]);
        Assert::AreEqual (std::string ("ControlTape 3"), target.calls[2]);
        Assert::AreEqual (std::string ("ControlTape 4"), target.calls[3]);
        Assert::AreEqual (std::string ("ControlTape 5"), target.calls[4]);
        Assert::AreEqual (std::string ("ControlTape 6"), target.calls[5]);
        Assert::AreEqual (std::string ("ControlTape 1"), target.calls[6]);
        Assert::AreEqual (std::string ("ControlTape 7"), target.calls[7], L"keep unloads without forgetting");
    }


    TEST_METHOD (TheInspectorsRequestsAreServiced)
    {
        Notebook  target;

        Dispatch (IDM_DISK_INSPECTOR_SERVICE, "", target);

        Assert::AreEqual (size_t (1), target.calls.size());
        Assert::AreEqual (std::string ("ServiceInspectorRequests"), target.calls[0]);
    }


    TEST_METHOD (AnIdTheCpuThreadDoesNotHandleAsksForNothing)
    {
        Notebook  target;

        Dispatch (IDM_EDIT_COPY_SCREENSHOT, "", target);

        Assert::IsTrue (target.calls.empty(), L"a UI-thread command reaching here is ignored, not acted on");
    }


    TEST_METHOD (ADebugCommandReachesTheTargetWithItsClient)
    {
        Notebook  target;

        //  The line keeps its spaces and its case: it is what the client typed.
        Dispatch (IDM_DEBUG_COMMAND, "7\nBP C000 , Stop Here", target);

        Assert::AreEqual ((size_t) 1, target.calls.size());
        Assert::AreEqual (std::string ("RunDebugCommand 7 [BP C000 , Stop Here]"), target.calls[0]);
    }


    TEST_METHOD (ADebugCommandCarriesItsMode)
    {
        Notebook  target;

        Dispatch (IDM_DEBUG_COMMAND, DebugCommandPayload::Encode (1, "G 0302", CommandMode::Casso).c_str(), target);

        Assert::AreEqual ((size_t) 1, target.calls.size());
        Assert::AreEqual (std::string ("RunDebugCommand 1 [G 0302] casso"), target.calls[0]);
    }


    TEST_METHOD (ADebugCommandNamingNoClientIsDropped)
    {
        Notebook  target;

        //  No client to answer, so running it would send the reply nowhere.
        Dispatch (IDM_DEBUG_COMMAND, "R",       target);
        Dispatch (IDM_DEBUG_COMMAND, "\nR",     target);
        Dispatch (IDM_DEBUG_COMMAND, "seven\nR", target);

        Assert::IsTrue (target.calls.empty());
    }


    TEST_METHOD (TheDebuggerWindowsRequestsReachTheTarget)
    {
        Notebook  target;

        Dispatch (IDM_DEBUG_OPEN,  "", target);
        Dispatch (IDM_DEBUG_PAUSE, "", target);
        Dispatch (IDM_DEBUG_CLOSE, [] (IDebugCommandTarget & debug) { debug.CloseDebugChannel (false); }, target);

        Assert::AreEqual (std::string ("OpenDebugChannel"),  target.calls[0]);
        Assert::AreEqual (std::string ("PauseDebugRun"),     target.calls[1]);
        Assert::AreEqual (std::string ("CloseDebugChannel"), target.calls[2]);
    }


    //  A request from the debugger window is queued as the call to make on
    //  the debugger, with its arguments as values; no text is parsed.
    TEST_METHOD (ADebuggerRequestIsTheCallItWasPostedWith)
    {
        for (WORD id : { IDM_DEBUG_VIEW, IDM_DEBUG_REVERSE, IDM_DEBUG_REVERSE_OPTIONS, IDM_DEBUG_CLOSE, IDM_DEBUG_PAUSE_CHANGED })
        {
            Notebook  target;

            Dispatch (id, [] (IDebugCommandTarget & debug) { debug.GoToDebugMemory (2, "($3E),Y"); }, target);

            Assert::AreEqual ((size_t) 1, target.calls.size());
            Assert::AreEqual (std::string ("GoToDebugMemory 2 ($3E),Y"), target.calls[0]);
        }
    }


    TEST_METHOD (ADebuggerRequestWithNoCallAsksForNothing)
    {
        for (WORD id : { IDM_DEBUG_VIEW, IDM_DEBUG_REVERSE, IDM_DEBUG_REVERSE_OPTIONS, IDM_DEBUG_CLOSE, IDM_DEBUG_PAUSE_CHANGED })
        {
            Notebook  target;

            Dispatch (id, "code 0300", target);

            Assert::IsTrue (target.calls.empty(), L"a payload is not read");
        }
    }


    TEST_METHOD (ADivergeDropsTheHistoryAhead)
    {
        Notebook  target;

        Dispatch (IDM_DEBUG_DIVERGE, "", target);

        Assert::AreEqual ((size_t) 1, target.calls.size());
        Assert::AreEqual (std::string ("DivergeHistory"), target.calls[0]);
    }


    //  The update installer's Go live passes its serial, and a payload that
    //  is not one dispatches nothing.
    TEST_METHOD (ADeployGoLivePassesItsSerial)
    {
        Notebook  target;



        Dispatch (IDM_DEPLOY_GO_LIVE, "42",  target);
        Dispatch (IDM_DEPLOY_GO_LIVE, "4x2", target);
        Dispatch (IDM_DEPLOY_GO_LIVE, "",    target);

        Assert::AreEqual ((size_t) 1, target.calls.size());
        Assert::AreEqual (std::string ("GoLiveForDeploy 42"), target.calls[0]);
        Assert::IsFalse  (DivergenceGate::IsStateChangingCommand (IDM_DEPLOY_GO_LIVE), L"the divergence gate passes it behind live");
    }


private:

    //  Every target at once, writing down what it was asked, one line per
    //  call, so the order across the five is on the record too.
    class Notebook : public ICpuMachineCommands,
                     public ICpuDiskCommands,
                     public ICpuDriveAudioCommands,
                     public ICpuTapeCommands,
                     public IDebugCommandTarget
    {
    public:

        std::vector<std::string>  calls;
        int                       installCancels    = 0;
        bool                      resetNeedsControl = false;

        HRESULT  SwitchMachine (const std::wstring & name) override
        {
            calls.push_back ("SwitchMachine " + Narrow (name));
            return S_OK;
        }

        void     SoftReset() override       { calls.push_back ("SoftReset"); }
        void     PressResetKey() override   { calls.push_back ("PressResetKey"); }

        bool     DoesResetNeedControl() override { return resetNeedsControl; }

        void     HoldAppleKeysThroughReset (bool openApple, bool closedApple) override
        {
            if (openApple || closedApple)
            {
                calls.push_back (std::format ("HoldAppleKeys {}{}", openApple ? "open " : "", closedApple ? "closed" : ""));
            }
        }

        void     HoldEscapeThroughReset() override { calls.push_back ("HoldEscape"); }
        void     PowerCycle() override      { calls.push_back ("PowerCycle"); }
        void     Reboot() override          { calls.push_back ("Reboot"); }
        void     CancelInstall() override   { installCancels++; }
        void     StartFromSlotOnce (int slot) override { calls.push_back (std::format ("StartFromSlotOnce {}", slot)); }
        void     StepInstruction() override { calls.push_back ("StepInstruction"); }
        void     SaveTrace() override       { calls.push_back ("SaveTrace"); }

        HRESULT  ConnectSerialPort (int port, const std::string & device, const std::string & path) override
        {
            calls.push_back (std::format ("ConnectSerialPort {} {}{}", port, device, path.empty() ? std::string() : " " + path));
            return S_OK;
        }

        HRESULT  ConnectParallelPrinter (int slot, bool attached) override
        {
            calls.push_back (std::format ("ConnectParallelPrinter {} {}", slot, attached));
            return S_OK;
        }

        void     SetSerialCardSwitches (int slot, const std::string & sw1, const std::string & sw2) override
        {
            calls.push_back (std::format ("SetSerialCardSwitches {}: {} / {}", slot, sw1, sw2));
        }

        void     ConfigureNetworkCard (const NetworkCardSettings & settings) override
        {
            calls.push_back (std::format ("ConfigureNetworkCard lan={} forwards={}", settings.lanAccess ? "on" : "off", settings.portForwards.size()));
        }

        void     RemountDisks() override    { calls.push_back ("RemountDisks"); }

        HRESULT  MountDisk (int drive, const std::string & path) override
        {
            calls.push_back (std::format ("MountDisk {} {}", drive, path));
            return S_OK;
        }

        void     EjectDisk (int drive) override { calls.push_back (std::format ("EjectDisk {}", drive)); }

        void     SetDriveUserWriteProtect (int drive, bool wp) override
        {
            calls.push_back (std::format ("SetDriveUserWriteProtect {} {}", drive, wp ? "on" : "off"));
        }

        HRESULT  ToggleImageWriteProtect (int slot, int drive) override
        {
            calls.push_back (std::format ("ToggleImageWriteProtect {} {}", slot, drive));
            return S_OK;
        }

        void  SetDiskRealSpeed (FloppyMedium medium, int slot, int drive, bool isRealSpeed) override
        {
            calls.push_back (std::format ("SetDiskRealSpeed {} {} {} {}", (int) medium, slot, drive, isRealSpeed));
        }

        void     ResolvePendingChange (int slot, int drive, int action, uint64_t questionId,
                                       const std::string & savePath) override
        {
            calls.push_back (std::format ("ResolvePendingChange {} {} {} {} [{}]", slot, drive, action, questionId, savePath));
        }

        void     AssessSalvage (int slot, int drive) override { calls.push_back (std::format ("AssessSalvage {} {}", slot, drive)); }

        void     WriteSalvagedCopy (int slot, int drive, uint64_t mediaId, const std::string & path) override
        {
            calls.push_back (std::format ("WriteSalvagedCopy {} {} {} {}", slot, drive, mediaId, path));
        }

        void     InsertFloppy35 (int slot, int drive, const std::string & path) override
        {
            calls.push_back (std::format ("InsertFloppy35 {} {} {}", slot, drive, path));
        }

        void     EjectFloppy35 (int slot, int drive) override
        {
            calls.push_back (std::format ("EjectFloppy35 {} {}", slot, drive));
        }

        HRESULT  attachResult = S_OK;

        HRESULT  AttachHardDisk (int slot, int drive, const std::string & path) override
        {
            calls.push_back (std::format ("AttachHardDisk {} {} {}", slot, drive, path));
            return attachResult;
        }

        HRESULT  SaveImageAs (bool isHardDisk, int slot, int drive, uint64_t imageId, const std::string & path) override
        {
            calls.push_back (std::format ("SaveImageAs {} {} {} {} {}", isHardDisk ? 1 : 0, slot, drive, imageId, path));
            return S_OK;
        }

        HRESULT  SaveLostDisk (uint64_t id, const std::string & path) override
        {
            calls.push_back (std::format ("SaveLostDisk {} {}", id, path));
            return S_OK;
        }

        HRESULT  resolveResult = S_OK;

        HRESULT  ResolveSavedChange (bool isHardDisk, int slot, int drive, int action, uint64_t imageId, const std::string & path) override
        {
            calls.push_back (std::format ("ResolveSavedChange {} {} {} {} {} {}", isHardDisk ? "hard" : "3.5", slot, drive, action, imageId, path));
            return resolveResult;
        }

        void     SetDriveAudioEnabled (bool enabled) override
        {
            calls.push_back (std::format ("SetDriveAudioEnabled {}", enabled ? "on" : "off"));
        }

        HRESULT  SetDriveAudioMechanism (const std::wstring & mechanism) override
        {
            calls.push_back ("SetDriveAudioMechanism " + Narrow (mechanism));
            return S_OK;
        }


        //  The payloads here are ASCII machine ids and mechanism tokens, so
        //  narrowing loses nothing and says so.
        static std::string Narrow (const std::wstring & wide)
        {
            std::string  narrow;

            for (wchar_t ch : wide)
            {
                narrow += static_cast<char> (ch);
            }

            return narrow;
        }

        void     SetDriveAudioVolumes (float motor, float head, float door) override
        {
            calls.push_back (std::format ("SetDriveAudioVolumes {} {} {}", motor, head, door));
        }

        void     SetDriveAudioPan (int drive, float pan) override
        {
            calls.push_back (std::format ("SetDriveAudioPan {} {}", drive, pan));
        }

        void     PlayDriveTestSound (int drive, int kind) override
        {
            calls.push_back (std::format ("PlayDriveTestSound {} {}", drive, kind));
        }

        void     RunDebugCommand (uint32_t clientId, const std::string & line, std::optional<CommandMode> mode) override
        {
            calls.push_back (std::format ("RunDebugCommand {} [{}]{}", clientId, line, mode.has_value() ? std::string (" ") + CommandModeNames::GetName (*mode) : std::string()));
        }

        void     NotifyDebugPauseChanged (bool paused) override
        {
            calls.push_back (std::format ("NotifyDebugPauseChanged {}", paused ? "paused" : "resumed"));
        }

        void     OpenDebugChannel()  override { calls.push_back ("OpenDebugChannel"); }
        void     CloseDebugChannel (bool isDetach) override { calls.push_back (isDetach ? "DetachDebugChannel" : "CloseDebugChannel"); }
        void     PauseDebugRun()     override { calls.push_back ("PauseDebugRun"); }
        void     RunDebugActions()   override { calls.push_back ("RunDebugActions"); }

        void     SetDebugSoundMuted (int slot, int channel, bool isMuted) override
        {
            calls.push_back (std::format ("SetDebugSoundMuted {} {} {}", slot, channel, isMuted ? "on" : "off"));
        }

        void     SetDebugHeatMapHover (std::optional<Word> address) override
        {
            calls.push_back (address.has_value() ? std::format ("SetDebugHeatMapHover {:04X}", *address) : std::string ("SetDebugHeatMapHover none"));
        }

        void     RunDebugHeatMapAccess (const HeatAccessRequest & request) override
        {
            calls.push_back ("RunDebugHeatMapAccess " + HeatAccessJump::FormatWords (request));
        }

        void     SetDebugFollowView   (int) override {}
        void     CloseDebugCodeView   (int) override {}
        void     OpenDebugCodeViewAt  (int, Word) override {}
        void     SetDebugCodeLines    (int, int) override {}
        void     SetDebugCodeShown    (int, int) override {}
        void     ShowDebugCode        (int, std::optional<Word>) override {}
        void     SetDebugMemoryWindow (int, std::optional<Word>) override {}

        void     SetDebugTraceView (std::optional<uint64_t> first) override
        {
            calls.push_back (first.has_value() ? std::format ("SetDebugTraceView {}", *first) : std::string ("SetDebugTraceView end"));
        }

        void     SelectDebugCode (int view, Word address) override
        {
            calls.push_back (std::format ("SelectDebugCode {} {:04X}", view, address));
        }

        void     SetDebugCodeSpace (int view, const std::string & space, Word address, bool isTop) override
        {
            calls.push_back (std::format ("SetDebugCodeSpace {} {} {:04X} {}", view, space, address, isTop));
        }

        void     GoToDebugMemory (int window, const std::string & text) override
        {
            calls.push_back (std::format ("GoToDebugMemory {} {}", window, text));
        }

        void     ScrollDebugCode (int lines, int view) override
        {
            calls.push_back (std::format ("ScrollDebugCode {} {}", lines, view));
        }

        void     HoldDebugCode (bool isHeld, int view) override
        {
            calls.push_back (std::format ("HoldDebugCode {} {}", isHeld ? 1 : 0, view));
        }

        void     RunReverseCommand (ReverseCommand command, uint64_t argument) override
        {
            calls.push_back (std::format ("RunReverseCommand {} {}", static_cast<int> (command), argument));
        }

        void     SaveMachineState (const std::filesystem::path & path) override
        {
            calls.push_back ("SaveMachineState " + CpuCommandDispatcher::PathToPayload (path));
        }

        void     LoadMachineState (const std::filesystem::path & path) override
        {
            calls.push_back ("LoadMachineState " + CpuCommandDispatcher::PathToPayload (path));
        }

        void     LoadBasicProgram (const std::filesystem::path & path, const std::vector<Byte> & tokenized) override
        {
            calls.push_back (std::format ("LoadBasicProgram {}, {} bytes", path.string(), tokenized.size()));
        }

        void     RedrawDebugFrame() override
        {
            calls.push_back ("RedrawDebugFrame");
        }

        HRESULT  DivergeHistory() override
        {
            calls.push_back ("DivergeHistory");
            return S_OK;
        }

        void     GoLiveForDeploy (uint64_t serial) override
        {
            calls.push_back (std::format ("GoLiveForDeploy {}", serial));
        }

        void     ControlTape (TapeCommand command) override
        {
            calls.push_back (std::format ("ControlTape {}", (int) command));
        }

        void     ServiceInspectorRequests() override
        {
            calls.push_back ("ServiceInspectorRequests");
        }
    };


    static void Dispatch (WORD id, DebugCall call, Notebook & target)
    {
        EmulatorCommand  cmd;

        cmd.id   = id;
        cmd.call = std::move (call);

        CpuCommandDispatcher::Dispatch (cmd, { target, target, target, target, target });
    }


    static void Dispatch (WORD id, const char * payload, Notebook & target)
    {
        EmulatorCommand  cmd;

        cmd.id      = id;
        cmd.payload = payload;

        CpuCommandDispatcher::Dispatch (cmd, { target, target, target, target, target });
    }
};
