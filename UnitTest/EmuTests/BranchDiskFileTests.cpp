#include "Pch.h"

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

    TEST_METHOD (ASwitchPutsBackAHardDisksFile)    { CheckSwitchBack (Drive::HardDisk);  }
    TEST_METHOD (ASwitchPutsBackA35InchDisksFile)  { CheckSwitchBack (Drive::Floppy35);  }
    TEST_METHOD (ASwitchPutsBackAWozDisksFile)     { CheckSwitchBack (Drive::Woz35);     }

    TEST_METHOD (AnOlderBranchLeavesAHardDisksSave)    { CheckOlderBranch (Drive::HardDisk);  }
    TEST_METHOD (AnOlderBranchLeavesA35InchDisksSave)  { CheckOlderBranch (Drive::Floppy35);  }
    TEST_METHOD (AnOlderBranchLeavesAWozDisksSave)     { CheckOlderBranch (Drive::Woz35);     }

    TEST_METHOD (ASavedHistoryHasEachBranchsHardDisk)    { CheckSavedHistory (Drive::HardDisk);  }
    TEST_METHOD (ASavedHistoryHasEachBranchs35InchFile)  { CheckSavedHistory (Drive::Floppy35);  }
    TEST_METHOD (ASavedHistoryHasEachBranchsWozFile)     { CheckSavedHistory (Drive::Woz35);     }


private:

    static constexpr Byte  kThirdMark = 0x35;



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
