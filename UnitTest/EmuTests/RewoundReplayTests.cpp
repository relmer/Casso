#include "Pch.h"

#include "EmuTests/RewoundShellRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace RewoundShellRig;





////////////////////////////////////////////////////////////////////////////////
//
//  RewoundReplayTests
//
//  The end of a replay, from the last periodic keyframe up to where the machine
//  left live. A disk write there with nothing in the history for it makes the
//  replay end with an older disk than the file has.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RewoundReplayTests)
{
public:

    TEST_METHOD (AReplayThatEndsWrongLeavesA525InchDisksFile)  { CheckRunToLive (Drive::Floppy525); }
    TEST_METHOD (AReplayThatEndsWrongLeavesAHardDisksFile)     { CheckRunToLive (Drive::HardDisk);  }
    TEST_METHOD (AReplayThatEndsWrongLeavesA35InchDisksFile)   { CheckRunToLive (Drive::Floppy35);  }
    TEST_METHOD (AReplayThatEndsWrongLeavesAWozDisksFile)      { CheckRunToLive (Drive::Woz35);     }

    TEST_METHOD (GoLiveHasThe525InchDiskTheMachineLeftWith)    { CheckGoLive (Drive::Floppy525); }
    TEST_METHOD (GoLiveHasTheHardDiskTheMachineLeftWith)       { CheckGoLive (Drive::HardDisk);  }
    TEST_METHOD (GoLiveHasThe35InchDiskTheMachineLeftWith)     { CheckGoLive (Drive::Floppy35);  }
    TEST_METHOD (GoLiveHasTheWozDiskTheMachineLeftWith)        { CheckGoLive (Drive::Woz35);     }


    TEST_METHOD (LeavingLiveTwiceAtOnePointTakesOneKeyframe)
    {
        Rig       rig    (Drive::HardDisk);
        uint64_t  before = 0;
        size_t    count  = 0;



        rig.Run();
        before = rig.GetPosition();
        rig.Run();
        rig.shell->GetMachine().GetRunner().RunCycles (kShortRun);

        rig.Seek (before);
        count = rig.GetKeyframes().GetArena().GetCount();

        rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);
        rig.Seek (before);
        Assert::AreEqual (count, rig.GetKeyframes().GetArena().GetCount());
    }


private:

    static constexpr uint64_t  kShortRun = 100;


    //  Returns a position before the write. No keyframe has the write yet.
    static uint64_t WriteAfterTheLastKeyframe (Rig & rig)
    {
        uint64_t  before = 0;
        size_t    count  = 0;



        rig.Run();
        before = rig.GetPosition();
        rig.Run();
        rig.shell->GetMachine().GetRunner().RunCycles (kShortRun);

        count = rig.GetKeyframes().GetArena().GetCount();
        rig.WriteUnrecorded (kLaterMark);
        rig.shell->GetMachine().GetRunner().RunCycles (kShortRun);

        Assert::AreEqual (count, rig.GetKeyframes().GetArena().GetCount(), L"no keyframe since the write");
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the write is in the file");
        return before;
    }


    static void CheckRunToLive (Drive kind)
    {
        Rig       rig    (kind);
        uint64_t  before = WriteAfterTheLastKeyframe (rig);
        uint64_t  live   = rig.GetPosition();



        rig.Seek (before);
        Assert::AreEqual (kFirstMark, rig.ReadDisk());

        while (rig.GetHistory().IsBehindLive() && rig.GetPosition() < live)
        {
            rig.Run (1);
        }

        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        rig.Run          (1);
        Assert::AreEqual (kLaterMark, rig.ReadDisk(), L"the disk is the live end's");

        rig.Flush();
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file has the later write");
    }


    static void CheckGoLive (Drive kind)
    {
        Rig       rig    (kind);
        uint64_t  before = WriteAfterTheLastKeyframe (rig);
        uint64_t  live   = rig.GetPosition();



        rig.Seek (before);
        rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);

        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::AreEqual (live, rig.GetPosition());
        Assert::AreEqual (kLaterMark, rig.ReadDisk());

        rig.Flush();
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file has the later write");
    }
};
