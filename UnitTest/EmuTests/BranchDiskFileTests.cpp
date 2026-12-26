#include "Pch.h"

#include "EmuTests/DeferredDiskIoQueue.h"
#include "EmuTests/RewoundShellRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace RewoundShellRig;





////////////////////////////////////////////////////////////////////////////////
//
//  BranchDiskFileTests
//
//  Branches of history that have different versions of one disk. Each branch's
//  saves go to that branch's file, and a switch puts the file back in the
//  drive, so no save is written over another branch's.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BranchDiskFileTests)
{
public:

    TEST_METHOD (ASwitchPutsBackA525InchDisksFile) { CheckSwitchBack (Drive::Floppy525); }
    TEST_METHOD (ASwitchPutsBackAHardDisksFile)    { CheckSwitchBack (Drive::HardDisk);  }
    TEST_METHOD (ASwitchPutsBackA35InchDisksFile)  { CheckSwitchBack (Drive::Floppy35);  }
    TEST_METHOD (ASwitchPutsBackAWozDisksFile)     { CheckSwitchBack (Drive::Woz35);     }

    TEST_METHOD (AnOlderBranchLeavesA525InchDisksSave) { CheckOlderBranch (Drive::Floppy525); }
    TEST_METHOD (AnOlderBranchLeavesAHardDisksSave)    { CheckOlderBranch (Drive::HardDisk);  }
    TEST_METHOD (AnOlderBranchLeavesA35InchDisksSave)  { CheckOlderBranch (Drive::Floppy35);  }
    TEST_METHOD (AnOlderBranchLeavesAWozDisksSave)     { CheckOlderBranch (Drive::Woz35);     }

    TEST_METHOD (ASavedHistoryHasEachBranchs525InchFile) { CheckSavedHistory (Drive::Floppy525); }
    TEST_METHOD (ASavedHistoryHasEachBranchsHardDisk)    { CheckSavedHistory (Drive::HardDisk);  }
    TEST_METHOD (ASavedHistoryHasEachBranchs35InchFile)  { CheckSavedHistory (Drive::Floppy35);  }
    TEST_METHOD (ASavedHistoryHasEachBranchsWozFile)     { CheckSavedHistory (Drive::Woz35);     }

    TEST_METHOD (AChanged525InchFileIsNotWrittenByASwitch) { CheckChangedFile (Drive::Floppy525); }
    TEST_METHOD (AChangedHardDiskFileIsNotWrittenByASwitch) { CheckChangedFile (Drive::HardDisk); }
    TEST_METHOD (AChanged35InchFileIsNotWrittenByASwitch)  { CheckChangedFile (Drive::Floppy35);  }
    TEST_METHOD (AChangedWozFileIsNotWrittenByASwitch)     { CheckChangedFile (Drive::Woz35);     }

    TEST_METHOD (ASwitchToADeleted525InchFileSavesTheDisk) { CheckDeletedFile (Drive::Floppy525); }
    TEST_METHOD (ASwitchToADeletedHardDiskFileSavesTheDisk) { CheckDeletedFile (Drive::HardDisk); }
    TEST_METHOD (ASwitchToADeleted35InchFileSavesTheDisk)  { CheckDeletedFile (Drive::Floppy35);  }
    TEST_METHOD (ASwitchToADeletedWozFileSavesTheDisk)     { CheckDeletedFile (Drive::Woz35);     }

    TEST_METHOD (ASwitchToALocked525InchFilePutsItInTheDrive) { CheckLockedFile (Drive::Floppy525); }
    TEST_METHOD (ASwitchToALockedHardDiskFilePutsItInTheDrive) { CheckLockedFile (Drive::HardDisk); }
    TEST_METHOD (ASwitchToALocked35InchFilePutsItInTheDrive)  { CheckLockedFile (Drive::Floppy35);  }
    TEST_METHOD (ASwitchToALockedWozFilePutsItInTheDrive)     { CheckLockedFile (Drive::Woz35);     }

    TEST_METHOD (Unsaved525InchWritesAreThereAfterASwitchBack) { CheckUnsavedWrites (Drive::Floppy525); }
    TEST_METHOD (UnsavedHardDiskWritesAreThereAfterASwitchBack) { CheckUnsavedWrites (Drive::HardDisk); }
    TEST_METHOD (Unsaved35InchWritesAreThereAfterASwitchBack)  { CheckUnsavedWrites (Drive::Floppy35);  }
    TEST_METHOD (UnsavedWozWritesAreThereAfterASwitchBack)     { CheckUnsavedWrites (Drive::Woz35);     }


    //  On the second branch, the first branch's file is in drive 2.
    TEST_METHOD (AFileInTheOtherDriveOnAnotherBranchIsNotWrittenForBoth)
    {
        Rig                rig    (Drive::Floppy525);
        std::string        first  = rig.GetPath (0);
        std::string        second = SaveOnTwoBranches (rig);
        std::string        other;
        std::vector<Byte>  disk;



        AssertSucceeded (rig.GetStore().Mount (Rig::kFloppy525Bay, 1, first), L"Mount");
        rig.GetStore().NotifyMediaChanged();
        rig.Run();

        SwitchBranch (rig);
        Save         (rig, kThirdMark);
        Assert::AreEqual (first, rig.GetDrivePath());
        Assert::AreEqual (kThirdMark, rig.ReadFile (first));

        SwitchBranch (rig);
        SaveAll      (rig);

        other = rig.GetStore().GetSourcePath (Rig::kFloppy525Bay, 1);
        AssertSucceeded (rig.GetStore().GetImage (Rig::kFloppy525Bay, 1)->Serialize (disk), L"Serialize");

        Assert::AreEqual (second,       rig.GetDrivePath());
        Assert::AreEqual (kLaterMark,   rig.ReadFile (second));
        Assert::AreEqual (kThirdMark,   rig.ReadFile (first), L"the first branch's write");
        Assert::AreEqual (kWrittenMark, disk.at (0),          L"the disk in drive 2");
        Assert::AreEqual (kWrittenMark, rig.ReadFile (other), L"the file of the disk in drive 2");
    }


    //  The save of the second branch's disk takes longer than the step to the
    //  first one waits for it, and ends after the switch.
    TEST_METHOD (ASaveInFlightAtASwitchIsNotWrittenToTheOtherBranchsFile)
    {
        Rig                  rig   (Drive::Floppy525);
        DeferredDiskIoQueue  queue;
        std::string          first = rig.GetPath (0);



        SaveOnTwoBranches (rig);

        rig.GetStore().SetIoQueue (&queue);
        rig.Write (kThirdMark, false);
        rig.GetStore().NotifyMediaChanged();
        queue.shortestWaitMs = 30000;
        SwitchBranch (rig);
        queue.shortestWaitMs = 0;
        queue.RunAll();

        Assert::AreEqual (kWrittenMark, rig.ReadDisk());
        Assert::AreEqual (kWrittenMark, rig.ReadFile (first), L"the first branch's file");

        Save (rig, kLaterMark);
        queue.RunAll();
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetDrivePath()));

        SwitchBranch (rig);
        SaveAll      (rig);
        Assert::AreEqual (kThirdMark, rig.ReadDisk(), L"the second branch's disk");
        Assert::AreEqual (kThirdMark, rig.ReadFile (rig.GetDrivePath()));

        rig.GetStore().SetIoQueue (nullptr);
    }


private:

    static constexpr Byte  kThirdMark   = 0x35;
    static constexpr Byte  kOutsideMark = 0x57;



    //  The machine is on the second branch, whose file is returned.
    static std::string SaveOnTwoBranches (Rig & rig)
    {
        uint64_t  fork = 0;



        rig.Run();
        fork = rig.GetPosition();
        rig.Run();
        Save (rig, kWrittenMark);
        rig.Run();

        ForkAt (rig, fork);
        Save   (rig, kLaterMark);
        rig.Run();

        return rig.GetDrivePath();
    }


    //  Another program writes the first branch's file while the machine is on
    //  the second.
    static void CheckChangedFile (Drive kind)
    {
        Rig          rig    (kind);
        std::string  first  = rig.GetPath (0);
        std::string  second = SaveOnTwoBranches (rig);



        rig.SetFile (first, kOutsideMark);
        rig.io.stamps[first].modifiedUnix = ++rig.io.now;

        SwitchBranch (rig);
        SaveAll      (rig);
        Assert::AreEqual (kWrittenMark, rig.ReadDisk());
        Assert::AreEqual (kOutsideMark, rig.ReadFile (first), L"the other program's file");

        Save (rig, kThirdMark);
        Assert::AreEqual (kOutsideMark, rig.ReadFile (first), L"the other program's file after a save");
        Assert::AreEqual (kLaterMark,   rig.ReadFile (second));
        Assert::AreEqual (kThirdMark,   rig.ReadFile (rig.GetDrivePath()));
    }


    static void CheckDeletedFile (Drive kind)
    {
        Rig          rig    (kind);
        std::string  first  = rig.GetPath (0);
        std::string  second = SaveOnTwoBranches (rig);



        rig.io.files.erase  (first);
        rig.io.stamps.erase (first);

        SwitchBranch (rig);
        SaveAll      (rig);
        Assert::AreEqual (kWrittenMark, rig.ReadDisk());
        Assert::AreEqual (kWrittenMark, rig.ReadFile (rig.GetDrivePath()), L"the disk is in a file again");
        Assert::AreEqual (kLaterMark,   rig.ReadFile (second));
    }


    //  Nothing is written to the file by the switch, so a locked one is no
    //  failure.
    static void CheckLockedFile (Drive kind)
    {
        Rig          rig    (kind);
        std::string  first  = rig.GetPath (0);
        std::string  second = SaveOnTwoBranches (rig);



        rig.io.lockedPath = first;

        SwitchBranch (rig);
        SaveAll      (rig);
        Assert::AreEqual (first, rig.GetDrivePath());
        Assert::AreEqual (kWrittenMark, rig.ReadDisk());
        Assert::AreEqual (kLaterMark, rig.ReadFile (second));
    }


    //  No save works while the machine goes from the second branch to the first.
    static void CheckUnsavedWrites (Drive kind)
    {
        Rig          rig    (kind);
        std::string  first  = rig.GetPath (0);
        std::string  second = SaveOnTwoBranches (rig);



        rig.Write (kThirdMark, false);
        rig.io.isFull = true;
        SwitchBranch (rig);
        rig.io.isFull = false;
        SaveAll (rig);
        Assert::AreEqual (kWrittenMark, rig.ReadDisk());
        Assert::AreEqual (kWrittenMark, rig.ReadFile (first));

        SwitchBranch (rig);
        SaveAll      (rig);
        Assert::AreEqual (kThirdMark, rig.ReadDisk(), L"the unsaved write");
        Assert::AreEqual (kThirdMark, rig.ReadFile (rig.GetDrivePath()));
        Assert::AreEqual (kWrittenMark, rig.ReadFile (first));
    }



    //  The history has one branch other than the active path.
    static void SwitchBranch (Rig & rig)
    {
        std::vector<KeyframeBranch>  branches;



        rig.GetKeyframes().GetArena().GetBranches (branches);
        Assert::AreEqual ((size_t) 1, branches.size());

        rig.GetHistory().RunCommand (ReverseCommand::SwitchBranch, branches[0].id);
        Assert::IsFalse (rig.GetHistory().IsBehindLive());
    }


    static void ForkAt (Rig & rig, uint64_t position)
    {
        rig.Seek        (position);
        AssertSucceeded (rig.GetHistory().GetReverseHost()->Fork(), L"Fork");
    }


    //  A write and then the save of a machine switch or an exit, which puts a
    //  disk that is only in memory in a file.
    static void Save (Rig & rig, Byte mark)
    {
        rig.Write (mark);
        SaveAll   (rig);
    }


    static void SaveAll (Rig & rig)
    {
        std::vector<MachineStorage::UnsavedImage>  unsaved;



        rig.Flush();
        AssertSucceeded (rig.GetStorage().FlushImages (ImageFlush::Whole, unsaved), L"FlushImages");
    }


    //  A save on each of two branches, and then another on the first one.
    static void CheckSwitchBack (Drive kind)
    {
        Rig          rig    (kind);
        std::string  first  = rig.GetPath (0);
        std::string  second;
        uint64_t     fork   = 0;



        rig.Run();
        fork = rig.GetPosition();
        rig.Run();
        Save (rig, kWrittenMark);
        rig.Run();

        ForkAt (rig, fork);
        Save   (rig, kLaterMark);
        rig.Run();

        second = rig.GetDrivePath();
        Assert::AreNotEqual (first, second, L"the second branch has a new file");
        Assert::AreEqual    (kWrittenMark, rig.ReadFile (first));
        Assert::AreEqual    (kLaterMark,   rig.ReadFile (second));

        SwitchBranch (rig);
        Assert::AreEqual (kWrittenMark, rig.ReadDisk());
        Assert::AreEqual (first, rig.GetDrivePath(), L"the first branch's file is in the drive");

        Save (rig, kThirdMark);
        rig.Run();
        Assert::AreEqual (kThirdMark, rig.ReadFile (first),  L"the save on the first branch");
        Assert::AreEqual (kLaterMark, rig.ReadFile (second), L"the second branch's file after it");

        SwitchBranch (rig);
        SaveAll      (rig);
        Assert::AreEqual (kLaterMark, rig.ReadDisk());
        Assert::AreEqual (second, rig.GetDrivePath(), L"the second branch's file is in the drive");
        Assert::AreEqual (kThirdMark, rig.ReadFile (first));
        Assert::AreEqual (kLaterMark, rig.ReadFile (second));
    }


    static std::vector<Byte> BuildState (Rig & rig)
    {
        std::vector<Byte>  history;
        std::vector<Byte>  state;
        uint64_t           resumeAt = 0;
        MachineStateError  error;



        AssertSucceeded (rig.GetHistory().BuildSavedHistory (history, resumeAt), L"BuildSavedHistory");
        AssertSucceeded (MachineStateFile::Build (rig.shell->GetMachine(), std::vector<Byte>(), history, state, error), L"Build");

        return state;
    }


    //  The rig has no window, which a load that replaces the machine needs.
    static void Load (Rig & rig, const std::vector<Byte> & state)
    {
        MachineStateError     error;
        MachineStateContents  contents;



        AssertSucceeded (MachineStateFile::Parse (state, contents, error), L"Parse");
        AssertSucceeded (rig.shell->ApplyMachineState (contents, error), L"ApplyMachineState");
    }


    //  A state file with both branches, loaded in a Casso started later.
    static void CheckSavedHistory (Drive kind)
    {
        Rig                rig    (kind);
        std::string        first  = rig.GetPath (0);
        std::string        second;
        std::vector<Byte>  state;
        uint64_t           fork   = 0;



        rig.Run();
        fork = rig.GetPosition();
        rig.Run();
        Save (rig, kWrittenMark);
        rig.Run();

        ForkAt (rig, fork);
        Save   (rig, kLaterMark);
        rig.Run();
        second = rig.GetDrivePath();
        state  = BuildState (rig);

        Rig  later (kind, &rig.io);



        Load             (later, state);
        Assert::AreEqual (second, later.GetDrivePath());

        SwitchBranch (later);
        SaveAll      (later);
        Assert::AreEqual (kWrittenMark, later.ReadDisk());
        Assert::AreEqual (first, later.GetDrivePath(), L"the first branch's file is in the drive");
        Assert::AreEqual (kWrittenMark, later.ReadFile (first));
        Assert::AreEqual (kLaterMark,   later.ReadFile (second));

        SwitchBranch (later);
        SaveAll      (later);
        Assert::AreEqual (kLaterMark, later.ReadDisk());
        Assert::AreEqual (second, later.GetDrivePath(), L"the second branch's file is in the drive");
    }


    //  The first branch has no save, and the second one's save went to the file
    //  that both had. A save on the first branch goes to a new file.
    static void CheckOlderBranch (Drive kind)
    {
        Rig          rig   (kind);
        std::string  file  = rig.GetPath (0);
        uint64_t     fork  = 0;



        rig.Run();
        fork = rig.GetPosition();
        rig.Run();

        ForkAt (rig, fork);
        Save   (rig, kLaterMark);
        rig.Run();
        Assert::AreEqual (file, rig.GetDrivePath());
        Assert::AreEqual (kLaterMark, rig.ReadFile (file));

        SwitchBranch (rig);
        SaveAll      (rig);
        rig.Run();
        Assert::AreEqual (kFirstMark, rig.ReadDisk());
        Assert::AreEqual (kLaterMark, rig.ReadFile (file), L"the file after the switch");

        Save (rig, kThirdMark);
        Assert::AreEqual    (kLaterMark, rig.ReadFile (file), L"the file after a save on the first branch");
        Assert::AreNotEqual (file, rig.GetDrivePath());
        Assert::AreEqual    (kThirdMark, rig.ReadFile (rig.GetDrivePath()));
    }
};
