#include "Pch.h"

#include "../EhmTestHelper.h"
#include "DiskManagerRig.h"
#include "GuestRun.h"
#include "GuestSectorRig.h"
#include "OpenQuestionAnswer.h"
#include "RewoundShellRig.h"
#include "SharedImageRig.h"
#include "TestMachine.h"
#include "Devices/Disk/MountedImageState.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/ExternalChangeMonitor.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Shell/DiskManager.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  GuestSharedImageTests
//
//  What a 6502 reads from a disk whose file was rewritten while it was in the
//  drive.
//
//  SharedImageReloadTests checks the store's side of a reload. The controller
//  has a raw pointer to the mounted image, so the store could report a reload
//  while the drive has the old disk, or freed memory. A test finds that only by
//  reading the disk from a guest.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (GuestSharedImageTests)
{
public:

    TEST_METHOD (AProgramRebuiltOutsideTheEmulatorIsReadByTheRunningGuest)
    {
        constexpr const char *  kName       = "PROG";
        constexpr Byte          kFirstSeed  = 0x21;
        constexpr Byte          kSecondSeed = 0x5C;

        TestMachine                      machine ("Apple2e");
        DiskImageStore                 & store   = machine.GetDiskStore();
        std::unique_ptr<GuestSectorRig>  guest;
        std::vector<Byte>                empty   = GuestSectorRig::MakeEmptyDisk();
        std::vector<Byte>                first   = GuestSectorRig::AddBinary (empty, kName, GuestSectorRig::MakePattern (kFirstSeed));
        std::vector<Byte>                second  = GuestSectorRig::AddBinary (empty, kName, GuestSectorRig::MakePattern (kSecondSeed));
        ImageIdentity                    identity;
        int64_t                          nowMs   = 0;



        machine.PowerCycle();
        AssertSucceeded (store.MountFromBytes (GuestSectorRig::kSlot, GuestSectorRig::kDrive, SharedImageRig::kImagePath, DiskFormat::Dsk, first));
        guest = std::make_unique<GuestSectorRig> (machine);

        Assert::IsTrue (guest->ReadBinary (kName) == GuestSectorRig::MakePattern (kFirstSeed), L"the guest reads the first build");

        //  The build step runs again, over the mounted image.
        identity.recorded           = true;
        identity.stamp.sizeBytes    = second.size();
        identity.stamp.modifiedUnix = 999;

        store.SetImageReader    ([&second]   (const std::string &, std::vector<Byte> & bytes) { bytes = second; return S_OK; });
        store.SetIdentityReader ([&identity] (const std::string &) { return identity; });
        store.SetClock          ([&nowMs] () { return nowMs; });

        //  The intent of a build step with --on-change reload, which takes the
        //  new contents with the machine running.
        store.GetChangeMonitor().NoteExternalChange (SharedImageRig::kImagePath, ExternalChangeIntent::ReloadInPlace);
        nowMs += MountedImageState::kQuietPeriodMs;
        store.GetChangeMonitor().ApplyPendingReload();

        Assert::IsTrue (guest->ReadBinary (kName) == GuestSectorRig::MakePattern (kSecondSeed), L"the guest reads the second build, with no eject");
    }



    //  Casso closes, or installs an update, in the middle of a write.
    TEST_METHOD (AnExitDuringAGuestWriteSavesTheWholeSector)
    {
        CheckWholeSectorIsSaved ([] (MachineHost & machine)
        {
            Assert::IsTrue  (machine.FinishDiskWrites());
            AssertSucceeded (machine.GetDiskStore().GetFlusher().FlushAllForShutdown());
        });
    }



    TEST_METHOD (AnEjectDuringAGuestWriteSavesTheWholeSector)
    {
        CheckWholeSectorIsSaved ([] (MachineHost & machine)
        {
            DiskManagerRig  rig;
            DiskManager     manager = MakeManager (machine, rig);



            manager.EjectDisk (GuestSectorRig::kSlot, GuestSectorRig::kDrive);
            Assert::IsFalse   (machine.GetDiskStore().IsMounted (GuestSectorRig::kSlot, GuestSectorRig::kDrive), L"the disk is out of the drive");
        });
    }



    TEST_METHOD (AnInsertDuringAGuestWriteSavesTheWholeSector)
    {
        constexpr const char *  kOtherPath = "C:\\disks\\other.dsk";

        CheckWholeSectorIsSaved ([kOtherPath] (MachineHost & machine)
        {
            DiskImageStore  & store   = machine.GetDiskStore();
            DiskManagerRig    rig;
            DiskManager       manager = MakeManager (machine, rig);



            store.SetImageReader ([] (const std::string &, std::vector<Byte> & bytes) { bytes = GuestSectorRig::MakeEmptyDisk(); return S_OK; });
            AssertSucceeded      (manager.MountDiskForCommand (GuestSectorRig::kSlot, GuestSectorRig::kDrive, kOtherPath));
            Assert::AreEqual     (std::string (kOtherPath), store.GetSourcePath (GuestSectorRig::kSlot, GuestSectorRig::kDrive));
        });
    }



    //  A state load saves the disks in the drives before it replaces them.
    TEST_METHOD (AStateLoadDuringAGuestWriteSavesTheWholeSector)
    {
        CheckWholeSectorIsSaved ([] (MachineHost & machine)
        {
            MachineStateError  error;



            AssertSucceeded (MachineStateFile::SaveDisksFirst (machine, error), L"SaveDisksFirst");
        });
    }



    //  A debugger client closes Casso. The close fails when a disk isn't saved.
    TEST_METHOD (AClientsCloseDuringAGuestWriteSavesTheWholeSector)
    {
        constexpr Byte  kGuestSeed = 0x93;

        RewoundShellRig::Rig        rig        (RewoundShellRig::Drive::Floppy525);
        MachineHost               & machine    = rig.shell->GetMachine();
        Disk2Controller           * controller = machine.GetRefs().diskController;
        GuestSectorRig              guest      (machine);
        GuestSectorRig::Address     sector     = { 1, 5 };
        std::vector<Byte>           written    = GuestSectorRig::MakePattern (kGuestSeed);
        ExitOutcome                 outcome;



        written.resize (GuestSectorRig::kSectorBytes, kGuestSeed);

        guest.StartWriteLoop (sector, written);
        GuestRun::RunUntil   (machine, [&] () { return controller->IsWriting (GuestSectorRig::kDrive); }, kWriteCap, L"the guest starts a write", kStepCycles);

        outcome = rig.shell->RequestExitForTest ({ SavedStateChoice::Keep, UnsavedDisksChoice::Fail });

        Assert::IsTrue (outcome.IsClosing(), TextEncoding::Utf8ToWide (outcome.problem).c_str());
        Assert::IsTrue (GuestSectorRig::GetSector (rig.io.files.at (rig.GetPath (0)), sector) == written, L"the file has the whole sector");
    }



    //  An insert is declined because the disk in the drive can't be saved. The
    //  user discards that disk in the middle of a write. The rest of the
    //  sector must not go on the new disk.
    TEST_METHOD (AnInsertAfterADiscardWaitsForTheEndOfAWrite)
    {
        constexpr const char *  kOtherPath = "C:\\disks\\other.dsk";
        constexpr const char *  kName      = "PROG";
        constexpr Byte          kSeed      = 0x93;
        constexpr int           kMostSteps = 200'000;

        TestMachine                      machine    ("Apple2e");
        DiskImageStore                 & store      = machine.GetDiskStore();
        Disk2Controller                * controller = machine.GetRefs().diskController;
        std::unique_ptr<GuestSectorRig>  guest;
        std::vector<Byte>                empty      = GuestSectorRig::MakeEmptyDisk();
        std::vector<Byte>                changed    = GuestSectorRig::AddBinary (empty, kName, GuestSectorRig::MakePattern (kSeed));
        GuestSectorRig::Address          sector     = GuestSectorRig::FindChanges (empty, changed)[0];
        HRESULT                          hr         = S_OK;
        int                              steps      = 0;



        machine.PowerCycle();
        AssertSucceeded (store.MountFromBytes (GuestSectorRig::kSlot, GuestSectorRig::kDrive, SharedImageRig::kImagePath, DiskFormat::Dsk, empty));
        guest = std::make_unique<GuestSectorRig> (machine);
        store.SetTimestampSource ([] () { return (time_t) 1700000000; });
        store.SetImageReader     ([&empty] (const std::string &, std::vector<Byte> & bytes) { bytes = empty; return S_OK; });
        store.SetFlushSink       ([] (const std::string &, const std::vector<Byte> &) { return HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED); });
        store.SetAskSink         ([] (int, int, const ChangePrompt &) { return true; });

        guest->StartWriteLoop (sector, GuestSectorRig::GetSector (changed, sector));
        GuestRun::RunUntil    (machine, [&] () { return controller->IsWriting (GuestSectorRig::kDrive); }, kWriteCap, L"the guest starts a write", kStepCycles);
        Assert::IsTrue        (machine.FinishDiskWrites());

        hr = store.Mount (GuestSectorRig::kSlot, GuestSectorRig::kDrive, kOtherPath);
        Assert::IsTrue   (FAILED (hr), L"the disk in the drive has changes that can't be saved");
        Assert::AreEqual (std::string (SharedImageRig::kImagePath), store.GetSourcePath (GuestSectorRig::kSlot, GuestSectorRig::kDrive));

        GuestRun::RunUntil (machine, [&] () { return controller->IsWriting (GuestSectorRig::kDrive); }, kWriteCap, L"the guest starts another write", kStepCycles);

        OpenQuestionAnswer::Give (store, GuestSectorRig::kSlot, GuestSectorRig::kDrive, ChangeAction::Discard);
        Assert::AreEqual (std::string (SharedImageRig::kImagePath), store.GetSourcePath (GuestSectorRig::kSlot, GuestSectorRig::kDrive), L"the discarded disk is in the drive during the write");

        for (steps = 0; steps < kMostSteps && store.GetSourcePath (GuestSectorRig::kSlot, GuestSectorRig::kDrive) != kOtherPath; steps++)
        {
            machine.GetRunner().StepOne();
        }

        Assert::AreEqual (std::string (kOtherPath), store.GetSourcePath (GuestSectorRig::kSlot, GuestSectorRig::kDrive), L"the new disk is in the drive after the write");
        Assert::IsFalse  (controller->IsWriting (GuestSectorRig::kDrive), L"and it is put in between two writes");
    }



    TEST_METHOD (AWriteThatNeverEndsDoesNotStopTheExit)
    {
        constexpr Word  kProgram   = 0x6000;
        constexpr Byte  kWriting[] = { 0xAD, 0xE9, 0xC0,     // LDA $C0E9  motor on
                                       0xAD, 0xED, 0xC0,     // LDA $C0ED
                                       0xAD, 0xEF, 0xC0,     // LDA $C0EF  write mode
                                       0x4C, 0x09, 0x60 };   // JMP itself

        TestMachine        machine    ("Apple2e");
        Disk2Controller  * controller = machine.GetRefs().diskController;



        StartWriting (machine, kProgram, kWriting);
        Assert::IsTrue  (controller->IsWriting (GuestSectorRig::kDrive), L"the drive is in write mode");

        Assert::IsFalse (machine.FinishDiskWrites());
        Assert::IsTrue  (controller->IsWriting (GuestSectorRig::kDrive));
    }



    //  A write at an earlier point of the history isn't finished, since the
    //  machine there isn't the one that is saved.
    TEST_METHOD (AWriteBehindLiveIsNotFinished)
    {
        constexpr Word  kProgram   = 0x6000;
        constexpr Byte  kWriting[] = { 0xAD, 0xE9, 0xC0,     // LDA $C0E9  motor on
                                       0xAD, 0xED, 0xC0,     // LDA $C0ED
                                       0xAD, 0xEF, 0xC0,     // LDA $C0EF  write mode
                                       0xAD, 0xEE, 0xC0,     // LDA $C0EE  read mode
                                       0x4C, 0x0C, 0x60 };   // JMP itself

        TestMachine  machine ("Apple2e");
        uint64_t     before  = 0;



        StartWriting (machine, kProgram, kWriting, 3);
        machine.GetDiskStore().GetFlusher().NoteBehindLive();
        before = machine.GetCpu()->GetTotalCycles();

        Assert::IsFalse (machine.FinishDiskWrites());
        Assert::IsTrue  (before == machine.GetCpu()->GetTotalCycles(), L"the machine didn't run");

        machine.GetDiskStore().GetFlusher().ReturnToLive();
        Assert::IsTrue  (machine.FinishDiskWrites());
    }


private:

    static constexpr uint64_t  kWriteCap   = 8'000'000ULL;
    static constexpr uint64_t  kStepCycles = 1000;


    static DiskManager MakeManager (MachineHost & machine, DiskManagerRig & rig)
    {
        return DiskManager (machine, machine.GetDiskStore(), rig.audioSources, rig.audio, rig.widgets, rig.widgetState, rig.chrome,
                            rig.cpuManager, rig.machineName, rig.config, rig.fs, rig.writeProtect, rig.workingDirectory);
    }



    //  A program in memory that puts the drive in write mode, run for a few
    //  instructions, or until its last loop.
    static void StartWriting (TestMachine & machine, Word program, std::span<const Byte> code, int instructions = 20)
    {
        machine.PowerCycle();
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (GuestSectorRig::kSlot, GuestSectorRig::kDrive, SharedImageRig::kImagePath, DiskFormat::Dsk, GuestSectorRig::MakeEmptyDisk()));

        for (size_t i = 0; i < code.size(); i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (program + i), code[i]);
        }

        machine.GetCpu()->SetPC (program);

        for (int i = 0; i < instructions; i++)
        {
            machine.GetRunner().StepOne();
        }
    }



    //  Runs `act` in the middle of a guest's write of one sector, and checks
    //  that the disk's file has the whole sector.
    static void CheckWholeSectorIsSaved (const std::function<void (MachineHost &)> & act)
    {
        constexpr const char *  kName      = "PROG";
        constexpr Byte          kFirstSeed = 0x21;
        constexpr Byte          kGuestSeed = 0x93;

        TestMachine                               machine    ("Apple2e");
        DiskImageStore                          & store      = machine.GetDiskStore();
        Disk2Controller                         * controller = machine.GetRefs().diskController;
        std::unique_ptr<GuestSectorRig>           guest;
        std::vector<Byte>                         empty      = GuestSectorRig::MakeEmptyDisk();
        std::vector<Byte>                         first      = GuestSectorRig::AddBinary (empty, kName, GuestSectorRig::MakePattern (kFirstSeed));
        std::vector<Byte>                         second     = GuestSectorRig::AddBinary (empty, kName, GuestSectorRig::MakePattern (kGuestSeed));
        GuestSectorRig::Address                   sector     = GuestSectorRig::FindChanges (first, second)[0];
        std::vector<Byte>                         written    = GuestSectorRig::GetSector (second, sector);
        std::map<std::string, std::vector<Byte>>  saved;



        machine.PowerCycle();
        AssertSucceeded (store.MountFromBytes (GuestSectorRig::kSlot, GuestSectorRig::kDrive, SharedImageRig::kImagePath, DiskFormat::Dsk, first));
        guest = std::make_unique<GuestSectorRig> (machine);
        store.SetTimestampSource ([] () { return (time_t) 1700000000; });
        store.SetFlushSink       ([&saved] (const std::string & path, const std::vector<Byte> & bytes) { saved[path] = bytes; return S_OK; });

        guest->StartWriteLoop (sector, written);
        GuestRun::RunUntil    (machine, [&] () { return controller->IsWriting (GuestSectorRig::kDrive); }, kWriteCap, L"the guest starts a write", kStepCycles);

        act (machine);

        Assert::AreEqual ((size_t) 1, saved.size(), L"one file");
        Assert::AreEqual (std::string (SharedImageRig::kImagePath), saved.begin()->first);
        Assert::AreEqual (first.size(), saved.begin()->second.size(), L"in the disk's format");
        Assert::IsTrue   (GuestSectorRig::GetSector (saved.begin()->second, sector) == written, L"with the whole sector");
    }
};
