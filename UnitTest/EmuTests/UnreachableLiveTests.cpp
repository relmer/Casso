#include "Pch.h"

#include "Core/IWorkQueue.h"
#include "Core/TextEncoding.h"
#include "Debugger/Reverse/KeyframePackQueue.h"
#include "Debugger/Reverse/ReverseSeeker.h"
#include "Devices/Disk/ChangePrompt.h"
#include "EmuTests/DeferredDiskIoQueue.h"
#include "EmuTests/RewoundShellRig.h"
#include "Shell/SavedImageLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace RewoundShellRig;





////////////////////////////////////////////////////////////////////////////////
//
//  LatePackQueue
//
//  Packs each keyframe only once something waits for it, as when the thread
//  pool is behind. With isFailing, the packing fails, as when memory runs out.
//
////////////////////////////////////////////////////////////////////////////////

struct LatePackQueue : public IWorkQueue
{
    struct Item
    {
        WorkFunction  function = nullptr;
        void        * context  = nullptr;
    };

    std::vector<Item>  items;
    size_t             failures  = 0;
    bool               isFailing = false;



    HRESULT Submit (WorkFunction function, void * context) override
    {
        items.push_back (Item { function, context });
        return S_OK;
    }


    void WaitAll() override
    {
        for (const Item & item : items)
        {
            item.function (item.context);

            if (isFailing)
            {
                static_cast<KeyframePackQueue::Job *> (item.context)->hr = E_OUTOFMEMORY;
                failures++;
            }
        }

        items.clear();
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  UnreachableLiveTests
//
//  A machine behind live whose history can't be replayed up to live. Each
//  disk's file has a later write than the disk in the drive, and stays as it
//  is. The disk in the drive goes to a new file, or stays in memory with an
//  infobar until it does.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UnreachableLiveTests)
{
public:

    TEST_METHOD (ACutHistoryLeavesA525InchDisksFile)      { CheckCut (Drive::Floppy525); }
    TEST_METHOD (ACutHistoryLeavesAHardDisksFile)         { CheckCut (Drive::HardDisk);  }
    TEST_METHOD (ACutHistoryLeavesA35InchDisksFile)       { CheckCut (Drive::Floppy35);  }
    TEST_METHOD (ACutHistoryLeavesAWozDisksFile)          { CheckCut (Drive::Woz35);     }

    TEST_METHOD (AStateLoadIsDeclinedWithA525InchDisk)    { CheckLoad (Drive::Floppy525); }
    TEST_METHOD (AStateLoadIsDeclinedWithAHardDisk)       { CheckLoad (Drive::HardDisk);  }
    TEST_METHOD (AStateLoadIsDeclinedWithA35InchDisk)     { CheckLoad (Drive::Floppy35);  }
    TEST_METHOD (AStateLoadIsDeclinedWithAWozDisk)        { CheckLoad (Drive::Woz35);     }

    TEST_METHOD (AMachineSwitchSavesA525InchDiskBeside)   { CheckSwitch (Drive::Floppy525); }
    TEST_METHOD (AMachineSwitchSavesAHardDiskBeside)      { CheckSwitch (Drive::HardDisk);  }
    TEST_METHOD (AMachineSwitchSavesA35InchDiskBeside)    { CheckSwitch (Drive::Floppy35);  }
    TEST_METHOD (AMachineSwitchSavesAWozDiskBeside)       { CheckSwitch (Drive::Woz35);     }

    TEST_METHOD (AnExitSavesA525InchDiskBeside)           { CheckExit (Drive::Floppy525); }
    TEST_METHOD (AnExitSavesAHardDiskBeside)              { CheckExit (Drive::HardDisk);  }
    TEST_METHOD (AnExitSavesA35InchDiskBeside)            { CheckExit (Drive::Floppy35);  }
    TEST_METHOD (AnExitSavesAWozDiskBeside)               { CheckExit (Drive::Woz35);     }

    TEST_METHOD (APowerCycleLeavesA525InchDisksFile)      { CheckPowerCycle (Drive::Floppy525); }
    TEST_METHOD (APowerCycleLeavesAHardDisksFile)         { CheckPowerCycle (Drive::HardDisk);  }
    TEST_METHOD (APowerCycleLeavesA35InchDisksFile)       { CheckPowerCycle (Drive::Floppy35);  }
    TEST_METHOD (APowerCycleLeavesAWozDisksFile)          { CheckPowerCycle (Drive::Woz35);     }

    TEST_METHOD (AClientsCloseSavesA525InchDiskBeside)    { CheckClientClose (Drive::Floppy525); }
    TEST_METHOD (AClientsCloseSavesAHardDiskBeside)       { CheckClientClose (Drive::HardDisk);  }
    TEST_METHOD (AClientsCloseSavesA35InchDiskBeside)     { CheckClientClose (Drive::Floppy35);  }
    TEST_METHOD (AClientsCloseSavesAWozDiskBeside)        { CheckClientClose (Drive::Woz35);     }

    TEST_METHOD (A525InchDiskThatMatchesStaysOnItsFile)   { CheckMatchingDisk (Drive::Floppy525); }
    TEST_METHOD (AHardDiskThatMatchesStaysOnItsFile)      { CheckMatchingDisk (Drive::HardDisk);  }
    TEST_METHOD (A35InchDiskThatMatchesStaysOnItsFile)    { CheckMatchingDisk (Drive::Floppy35);  }
    TEST_METHOD (AWozDiskThatMatchesStaysOnItsFile)       { CheckMatchingDisk (Drive::Woz35);     }

    TEST_METHOD (ASkipToLiveMatchesGoLiveWithA525InchDisk) { CheckSkipToLive (Drive::Floppy525); }
    TEST_METHOD (ASkipToLiveMatchesGoLiveWithAHardDisk)    { CheckSkipToLive (Drive::HardDisk);  }
    TEST_METHOD (ASkipToLiveMatchesGoLiveWithA35InchDisk)  { CheckSkipToLive (Drive::Floppy35);  }
    TEST_METHOD (ASkipToLiveMatchesGoLiveWithAWozDisk)     { CheckSkipToLive (Drive::Woz35);     }


    TEST_METHOD (GoLiveHasA525InchDisksWriteAfterAFailedPack) { CheckFailedPack (Drive::Floppy525); }
    TEST_METHOD (GoLiveHasAHardDisksWriteAfterAFailedPack)    { CheckFailedPack (Drive::HardDisk);  }
    TEST_METHOD (GoLiveHasA35InchDisksWriteAfterAFailedPack)  { CheckFailedPack (Drive::Floppy35);  }
    TEST_METHOD (GoLiveHasAWozDisksWriteAfterAFailedPack)     { CheckFailedPack (Drive::Woz35);     }

    TEST_METHOD (RunningToLiveHasA525InchDisksLostWrite)      { CheckLostKeyframe (Drive::Floppy525); }
    TEST_METHOD (RunningToLiveHasAHardDisksLostWrite)         { CheckLostKeyframe (Drive::HardDisk);  }
    TEST_METHOD (RunningToLiveHasA35InchDisksLostWrite)       { CheckLostKeyframe (Drive::Floppy35);  }
    TEST_METHOD (RunningToLiveHasAWozDisksLostWrite)          { CheckLostKeyframe (Drive::Woz35);     }

    TEST_METHOD (ALostKeyframeOfA525InchDisksWriteCutsNoHistory) { CheckHistoryAfterALostKeyframe (Drive::Floppy525); }
    TEST_METHOD (ALostKeyframeOfAHardDisksWriteCutsNoHistory)    { CheckHistoryAfterALostKeyframe (Drive::HardDisk);  }
    TEST_METHOD (ALostKeyframeOfA35InchDisksWriteCutsNoHistory)  { CheckHistoryAfterALostKeyframe (Drive::Floppy35);  }
    TEST_METHOD (ALostKeyframeOfAWozDisksWriteCutsNoHistory)     { CheckHistoryAfterALostKeyframe (Drive::Woz35);     }

    TEST_METHOD (ABranchHasA525InchDisksWriteAfterAFailedSwitch) { CheckFailedSwitch (Drive::Floppy525); }
    TEST_METHOD (ABranchHasAHardDisksWriteAfterAFailedSwitch)    { CheckFailedSwitch (Drive::HardDisk);  }
    TEST_METHOD (ABranchHasA35InchDisksWriteAfterAFailedSwitch)  { CheckFailedSwitch (Drive::Floppy35);  }
    TEST_METHOD (ABranchHasAWozDisksWriteAfterAFailedSwitch)     { CheckFailedSwitch (Drive::Woz35);     }


    TEST_METHOD (AStateLoadsAfterAReturnToLiveCutsTheHistory)
    {
        Rig                rig    (Drive::HardDisk);
        std::vector<Byte>  state  = rig.BuildState();
        uint64_t           before = 0;
        MachineStateError  error;



        before = WriteTwiceAndGoBack (rig, false);
        rig.Run (3 * kFrames);
        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::IsTrue   (rig.GetPosition() > before);

        AssertSucceeded  (rig.Load (state, error), TextEncoding::Utf8ToWide (error.detail).c_str());
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)));
    }


    //  What the declined load's message suggests.
    TEST_METHOD (AStateLoadsAfterGoLive)
    {
        for (Drive kind : { Drive::Floppy525, Drive::HardDisk, Drive::Floppy35, Drive::Woz35 })
        {
            Rig                rig    (kind);
            std::vector<Byte>  state  = rig.BuildState();
            MachineStateError  error;
            HRESULT            hr     = S_OK;



            (void) WriteTwiceAndGoBack (rig, true);

            hr = rig.Load (state, error);
            Assert::IsTrue   (FAILED (hr), L"the load is declined");

            rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);
            Assert::IsFalse  (rig.GetHistory().IsBehindLive(), L"live, at the last keyframe that loads");
            Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file after Go live");

            AssertSucceeded  (rig.Load (state, error), TextEncoding::Utf8ToWide (error.detail).c_str());
            Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file after the load");
        }
    }


    //  A keyframe that doesn't match, and one that doesn't load. The branch
    //  forked before the cut is there after it, and the one forked after the
    //  cut isn't.
    TEST_METHOD (ACutDropsTheBranchesForkedAfterIt)
    {
        CheckBranchesAfterACut (false, ReverseCommand::GoLive);
        CheckBranchesAfterACut (true,  ReverseCommand::GoLive);
    }


    TEST_METHOD (ASkipToLiveDropsTheBranchesForkedAfterItsCut)
    {
        CheckBranchesAfterACut (true, ReverseCommand::SkipForward);
    }


    //  The live end is more than ten seconds ahead. The skip moves ten seconds
    //  forward, and fails without a cut when the keyframe there doesn't load.
    TEST_METHOD (ASkipShortOfLiveDoesntCutTheHistory)
    {
        constexpr int          kFramesToSkip  = (int) (ReverseController::kSkipCycles / Rig::kFrameCycles);
        Rig                    rig            (Drive::HardDisk);
        const ReverseSeeker  & seeker         = rig.GetHistory().GetReverseHost()->GetController().GetSeeker();
        const KeyframeArena  & arena          = rig.GetKeyframes().GetArena();
        uint64_t               before         = 0;
        uint64_t               nearTarget     = 0;
        uint64_t               cycle          = 0;
        size_t                 count          = 0;



        rig.Run();
        before = rig.GetPosition();
        rig.Run (kFramesToSkip - kFrames);
        rig.Write (kLaterMark);
        nearTarget = rig.GetPosition();
        rig.Run (3 * kFrames);

        rig.Seek (before);
        cycle = rig.shell->GetMachine().GetCpu()->GetHistoryCycles();
        rig.GetHistory().RunCommand (ReverseCommand::SkipForward, 0);
        Assert::IsTrue (rig.GetHistory().IsBehindLive());
        Assert::IsTrue (rig.shell->GetMachine().GetCpu()->GetHistoryCycles() - cycle - ReverseController::kSkipCycles < Rig::kFrameCycles, L"ten seconds ahead");

        rig.Seek (before);
        rig.DamageKeyframeAfter (nearTarget, true);
        count = arena.GetCount();

        rig.GetHistory().RunCommand (ReverseCommand::SkipForward, 0);
        Assert::IsTrue   (rig.GetHistory().IsBehindLive());
        Assert::AreEqual ((size_t) 0, seeker.GetCutCount());
        Assert::AreEqual (count,      arena.GetCount());
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)));
    }


    //  The commands the menus post, where the history can all be replayed.
    TEST_METHOD (TheMenusStateLoadBehindLiveKeepsTheNewestWrite)     { CheckMenuCommand (IDM_FILE_LOAD_STATE,    "C:\\States\\Saved.cassostate"); }
    TEST_METHOD (TheMenusMachineSwitchBehindLiveKeepsTheNewestWrite) { CheckMenuCommand (IDM_FILE_OPEN,          "Apple2c");                        }
    TEST_METHOD (TheMenusPowerCycleBehindLiveKeepsTheNewestWrite)    { CheckMenuCommand (IDM_MACHINE_POWERCYCLE, RigShell::kDiscardHistoryPayload); }


    //  The write is in the file before the machine goes back, so it isn't
    //  lost when the machine can't return to it.
    TEST_METHOD (AWriteNotFlushedYetIsInTheFileBeforeTheMachineGoesBack)
    {
        for (Drive kind : { Drive::Floppy525, Drive::HardDisk, Drive::Floppy35 })
        {
            Rig       rig    (kind);
            uint64_t  before = 0;



            rig.Run();
            before = rig.GetPosition();
            rig.Run();

            rig.Write (kLaterMark, false);
            rig.Run   (1);
            Assert::AreEqual (kFirstMark, rig.ReadFile (rig.GetPath (0)), L"not flushed yet");

            rig.Seek (before);
            Assert::AreEqual (kFirstMark, rig.ReadDisk());
            Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)));
        }
    }


    //  Casso can end at any point behind live or after the return to live, and
    //  the file has the newest write at each of them.
    TEST_METHOD (A525InchDisksFileHasTheNewestWriteBehindLiveAndAfterGoLive) { CheckFileBehindLive (Drive::Floppy525); }
    TEST_METHOD (AHardDisksFileHasTheNewestWriteBehindLiveAndAfterGoLive)    { CheckFileBehindLive (Drive::HardDisk);  }
    TEST_METHOD (A35InchDisksFileHasTheNewestWriteBehindLiveAndAfterGoLive)  { CheckFileBehindLive (Drive::Floppy35);  }
    TEST_METHOD (AWozDisksFileHasTheNewestWriteBehindLiveAndAfterGoLive)     { CheckFileBehindLive (Drive::Woz35);     }


    //  No file could be written, so the write is only in the history.
    TEST_METHOD (AWriteInNoFileIsReportedAsLost)
    {
        Rig                         rig    (Drive::HardDisk);
        std::vector<RestoredImage>  images;
        uint64_t                    before = 0;
        HRESULT                     hr     = S_OK;



        rig.GetStorage().SetImageListener ([&images] (const RestoredImage & image) { images.push_back (image); });

        rig.Run();
        before = rig.GetPosition();
        rig.Run();

        rig.io.isFull = true;
        rig.Write (kLaterMark, false);
        rig.Run();

        rig.Seek (before);
        rig.DamageKeyframeAfter (before, true);
        hr = rig.GetHistory().StopRecordingAtLive();
        Assert::IsTrue (FAILED (hr));

        Assert::IsTrue (std::ranges::any_of (images, [&rig] (const RestoredImage & image)
        {
            return image.file == RestoredImageFile::LostInHistory && image.path == rig.GetPath (0);
        }));
    }


    //  The save before the machine goes back is in flight for longer than the
    //  wait for it, and lands in the file after the machine switch's saves
    //  begin. The later write goes to a copy as well, since nothing indicates by
    //  then that the save landed.
    TEST_METHOD (A525InchDisksSaveInFlightIsNotReplacedByAnOlderVersion)
    {
        StuckQueue  queue;
        Rig         rig    (Drive::Floppy525);
        uint64_t    before = 0;
        uint64_t    after  = 0;



        rig.GetStore().SetIoQueue (&queue);

        rig.Run();
        before = rig.GetPosition();
        rig.Run();

        rig.Write (kLaterMark, false);
        rig.Run();
        after = rig.GetPosition();
        rig.Run();

        queue.isStuck = true;
        rig.Seek (before);
        rig.DamageKeyframeAfter (after, true);
        Assert::AreEqual (kFirstMark, rig.ReadFile (rig.GetPath (0)), L"the save is in flight");

        rig.GetHistory().StopRecording();
        queue.isStuck = false;

        AssertSucceeded (rig.shell->SaveBeforeSwitch (true), L"the switch goes ahead");

        for (const std::string & path : GetNewFiles (rig))
        {
            Assert::AreEqual ((path == rig.GetDrivePath()) ? kFirstMark : kLaterMark, rig.ReadFile (path), L"each version has a file");
        }

        Assert::AreEqual    (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file has the later write");
        Assert::AreNotEqual (rig.GetPath (0), rig.GetDrivePath(), L"the disk in the drive is in a new file");
        Assert::AreEqual    (kFirstMark, rig.ReadFile (rig.GetDrivePath()));

        rig.GetStore().SetIoQueue (nullptr);
    }


    TEST_METHOD (TheNoticeHasBothFilesAndTheCause)
    {
        ChangePrompt  prompt = ChangePrompt::ComposeNewerFileReport ("C:\\Disks\\Game.dsk", 0, "C:\\Disks\\Game copy.dsk");



        Assert::AreEqual (std::wstring (L"The Wayback Machine couldn't replay part of its history, and \"Game.dsk\" has later changes than the disk in the drive. The disk in the drive was saved as \"Game copy.dsk\" in the same folder, and no changes were made to \"Game.dsk\"."),
                          ChangePrompt::FormatNewerFile ("C:\\Disks\\Game.dsk", "C:\\Disks\\Game copy.dsk"));

        Assert::IsTrue   (prompt.message.starts_with (ChangePrompt::FormatNewerFile ("C:\\Disks\\Game.dsk", "C:\\Disks\\Game copy.dsk")));
        Assert::AreEqual ((size_t) 1, prompt.answers.size());
    }


private:

    //  The keyframe of the live end can't be packed, so the machine stays live,
    //  and the next step back stores another one.
    static void CheckFailedPack (Drive kind)
    {
        LatePackQueue  queue;
        Rig            rig    (kind);
        uint64_t       before = 0;
        uint64_t       live   = 0;



        rig.Run();
        before = rig.GetPosition();
        rig.Run();
        rig.Write (kWrittenMark);
        rig.Run();

        rig.GetKeyframes().SetWorkQueue (&queue);
        rig.Write (kLaterMark);
        live = rig.GetPosition();

        queue.isFailing = true;
        rig.GetHistory().RunCommand (ReverseCommand::Seek, before);
        queue.isFailing = false;
        Assert::IsTrue   (queue.failures > 0, L"a keyframe wasn't packed");
        Assert::AreEqual (live, rig.GetPosition());
        Assert::IsFalse  (rig.GetHistory().IsBehindLive(), L"the machine stays live");

        for (ReverseCommand command : { ReverseCommand::GoLive, ReverseCommand::StepForward })
        {
            rig.Seek         (before);
            Assert::AreEqual (kFirstMark, rig.ReadDisk());

            if (command == ReverseCommand::GoLive)
            {
                rig.GetHistory().RunCommand (command, 0);
            }
            else
            {
                rig.Run (4 * kFrames);
            }

            Assert::IsFalse  (rig.GetHistory().IsBehindLive());
            Assert::AreEqual (kLaterMark, rig.ReadDisk(), L"the disk at live");

            rig.Run          (1);
            rig.Flush();
            Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file after a flush");
        }

        Assert::AreEqual ((size_t) 0, rig.GetHistory().GetReverseHost()->GetController().GetSeeker().GetCutCount());
        Assert::AreEqual ((size_t) 0, GetNewFiles (rig).size());
    }


    //  The disk changes, and the keyframe of that change can't be packed. A
    //  replay from before it runs up to live without the change. The disk has
    //  the change once the machine is live, and the file is not overwritten.
    static void CheckLostKeyframe (Drive kind)
    {
        LatePackQueue  queue;
        Rig            rig    (kind);
        uint64_t       before = 0;
        uint64_t       live   = 0;
        HRESULT        hr     = S_OK;



        rig.Run();
        before = rig.GetPosition();
        rig.Run();
        rig.Write (kWrittenMark);
        rig.Run();

        rig.GetKeyframes().SetWorkQueue (&queue);
        queue.isFailing = true;
        rig.Write (kLaterMark);
        rig.shell->GetMachine().GetRunner().StepOne();
        hr = rig.GetKeyframes().WaitForPending();
        queue.isFailing = false;
        Assert::AreEqual (E_OUTOFMEMORY, hr, L"the write's keyframe wasn't packed");

        rig.Run   (1);
        live = rig.GetPosition();
        rig.Seek  (before);
        rig.Run   (4 * kFrames);

        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::IsTrue   (rig.GetPosition() >= live);
        Assert::AreEqual (kLaterMark, rig.ReadDisk(), L"the disk at live");

        rig.Flush();
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file after a flush");
        Assert::AreEqual ((size_t) 0, rig.GetHistory().GetReverseHost()->GetController().GetSeeker().GetCutCount());
        Assert::AreEqual ((size_t) 0, GetNewFiles (rig).size());
    }


    //  The disk changes, and the keyframe of that change can't be packed. The
    //  machine runs on past more keyframes. A replay from before the change
    //  loads the first of those instead of comparing the machine with it, so
    //  the history isn't cut there.
    static void CheckHistoryAfterALostKeyframe (Drive kind)
    {
        LatePackQueue  queue;
        Rig            rig    (kind);
        uint64_t       before = 0;
        uint64_t       live   = 0;



        rig.Run();
        before = rig.GetPosition();
        rig.Run();
        rig.Write (kWrittenMark);
        rig.Run();

        rig.GetKeyframes().SetWorkQueue (&queue);
        queue.isFailing = true;
        rig.Write (kLaterMark);
        rig.shell->GetMachine().GetRunner().StepOne();
        queue.WaitAll();
        queue.isFailing = false;
        Assert::IsTrue (queue.failures > 0, L"the write's keyframe wasn't packed");

        rig.Run   (2 * kFrames);
        live = rig.GetPosition();
        rig.Seek  (before);
        Assert::AreEqual (kFirstMark, rig.ReadDisk());
        rig.Run   (6 * kFrames);

        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::IsTrue   (rig.GetPosition() >= live, L"live is where it was");
        Assert::AreEqual (kLaterMark, rig.ReadDisk(), L"the disk at live");

        rig.Flush();
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file after a flush");
        Assert::AreEqual ((size_t) 0, rig.GetHistory().GetReverseHost()->GetController().GetSeeker().GetCutCount());
        Assert::AreEqual ((size_t) 0, GetNewFiles (rig).size());
    }


    //  The history has one branch other than the active path.
    static void SwitchBranch (Rig & rig)
    {
        std::vector<KeyframeBranch>  branches;



        rig.GetKeyframes().GetArena().GetBranches (branches);
        Assert::AreEqual ((size_t) 1, branches.size());

        rig.GetHistory().RunCommand (ReverseCommand::SwitchBranch, branches[0].id);
    }


    //  A write that isn't in the file yet, and then a switch to the other
    //  branch, whose keyframe of the live end can't be packed. The machine stays
    //  on its branch and runs on. The branch has the write in a replay, and
    //  after a switch to the other branch and back.
    static void CheckFailedSwitch (Drive kind)
    {
        LatePackQueue  queue;
        Rig            rig    (kind);
        uint64_t       fork   = 0;
        uint64_t       live   = 0;



        rig.Run();
        fork = rig.GetPosition();
        rig.Run();

        rig.Seek        (fork);
        AssertSucceeded (rig.GetHistory().GetReverseHost()->Fork(), L"Fork");
        rig.Run();

        rig.GetKeyframes().SetWorkQueue (&queue);
        rig.Write (kLaterMark, false);
        live = rig.GetPosition();

        queue.isFailing = true;
        SwitchBranch (rig);
        queue.isFailing = false;
        Assert::IsTrue   (queue.failures > 0, L"a keyframe wasn't packed");
        Assert::AreEqual (live, rig.GetPosition(), L"the machine stays on its branch");
        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::AreEqual (kLaterMark, rig.ReadDisk());

        rig.Run          (2 * kFrames);
        rig.Seek         (fork);
        Assert::AreEqual (kFirstMark, rig.ReadDisk());
        rig.Run          (5 * kFrames);
        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::AreEqual (kLaterMark, rig.ReadDisk(), L"after a replay to live");

        SwitchBranch     (rig);
        Assert::AreEqual (kFirstMark, rig.ReadDisk(), L"the other branch");

        SwitchBranch     (rig);
        Assert::AreEqual (kLaterMark, rig.ReadDisk(), L"after a switch back");
        rig.Flush();
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file after a switch back");
        Assert::AreEqual ((size_t) 0, rig.GetHistory().GetReverseHost()->GetController().GetSeeker().GetCutCount());
    }


    static void CheckBranchesAfterACut (bool isLoadBroken, ReverseCommand command)
    {
        Rig                          rig      (Drive::HardDisk);
        const KeyframeArena        & arena    = rig.GetKeyframes().GetArena();
        uint64_t                     early    = 0;
        uint64_t                     late     = 0;
        std::vector<KeyframeBranch>  branches;



        rig.Run();
        early = rig.GetPosition();
        rig.Run();

        rig.Seek        (early);
        AssertSucceeded (rig.GetHistory().GetReverseHost()->Fork(), L"Fork at the earlier point");
        rig.Run         (3 * kFrames);
        late = rig.GetPosition();
        rig.Run();

        rig.Seek        (late);
        AssertSucceeded (rig.GetHistory().GetReverseHost()->Fork(), L"Fork at the later point");
        rig.Run();

        arena.GetBranches (branches);
        Assert::AreEqual  ((size_t) 2, branches.size());

        rig.Seek                (early);
        rig.DamageKeyframeAfter (early + (late - early) / 2, isLoadBroken);

        if (isLoadBroken)
        {
            rig.GetHistory().RunCommand (command, 0);
        }
        else
        {
            rig.Run (4 * kFrames);
        }

        Assert::IsFalse   (rig.GetHistory().IsBehindLive(), L"live, where the history is cut");
        arena.GetBranches (branches);
        Assert::AreEqual  ((size_t) 1, branches.size());
        Assert::AreEqual  (early, branches[0].forkPosition);
    }


    //  The machine, its files, and its notices after a command that moves to
    //  live. A new file has the time of day in its name, so only its contents
    //  are compared.
    struct LiveResult
    {
        uint64_t                    position  = 0;
        size_t                      keyframes = 0;
        size_t                      cuts      = 0;
        size_t                      notices   = 0;
        Byte                        disk      = 0;
        bool                        isMoved   = false;
        std::vector<RestoredImage>  images;
        std::vector<Byte>           newFiles;
    };


    static void MoveToABadLiveEnd (Drive kind, ReverseCommand command, LiveResult & outResult)
    {
        Rig  rig (kind);



        rig.GetStorage().SetImageListener  ([&outResult] (const RestoredImage & image) { outResult.images.push_back (image); });
        rig.GetStore().SetChangeReportSink ([&outResult] (int, int, const ChangePrompt &) { outResult.notices++; });

        (void) WriteTwiceAndGoBack (rig, true, true);

        rig.GetHistory().RunCommand (command, 0);
        Assert::IsFalse  (rig.GetHistory().IsBehindLive(), L"live, at the last keyframe that loads");
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file has the later write");

        rig.Run (1);
        rig.Flush();
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file after a flush");

        outResult.position  = rig.GetPosition();
        outResult.keyframes = rig.GetKeyframes().GetArena().GetCount();
        outResult.cuts      = rig.GetHistory().GetReverseHost()->GetController().GetSeeker().GetCutCount();
        outResult.disk      = rig.ReadDisk();
        outResult.isMoved   = rig.GetDrivePath() != rig.GetPath (0);

        for (const std::string & path : GetNewFiles (rig))
        {
            outResult.newFiles.push_back (rig.ReadFile (path));
        }
    }


    static void CheckSkipToLive (Drive kind)
    {
        LiveResult  live;
        LiveResult  skip;



        MoveToABadLiveEnd (kind, ReverseCommand::GoLive,      live);
        MoveToABadLiveEnd (kind, ReverseCommand::SkipForward, skip);

        Assert::IsTrue   (live.cuts > 0, L"the history is cut");
        Assert::AreEqual ((size_t) 1, live.notices + live.images.size(), L"one notice");
        Assert::AreEqual (kWrittenMark, live.disk, L"the disk is older than its file");

        Assert::AreEqual (live.cuts,      skip.cuts);
        Assert::AreEqual (live.position,  skip.position);
        Assert::AreEqual (live.keyframes, skip.keyframes);
        Assert::AreEqual (live.disk,      skip.disk);
        Assert::AreEqual (live.notices,   skip.notices);
        Assert::AreEqual (live.isMoved,   skip.isMoved, L"the disk is on a new file");
        Assert::IsTrue   (live.newFiles == skip.newFiles, L"the same new files");

        Assert::IsTrue (std::ranges::equal (live.images, skip.images, [] (const RestoredImage & a, const RestoredImage & b)
        {
            return a.file == b.file && a.path == b.path && a.isInMemory == b.isInMemory;
        }), L"the same infobars");
    }


    //  A queue whose work does not run in a wait while it is stuck.
    struct StuckQueue : public DeferredDiskIoQueue
    {
        bool     isStuck = false;

        HRESULT  WaitUntil (const std::function<bool()> & isDone, DWORD timeoutMs) override
        {
            return isStuck ? HRESULT_FROM_WIN32 (ERROR_TIMEOUT) : DeferredDiskIoQueue::WaitUntil (isDone, timeoutMs);
        }
    };


    //  The disk is written twice, and its file has both writes. The machine
    //  goes back to before the first one. A keyframe between the writes, or
    //  the one after them, is damaged. One that doesn't load is after them
    //  unless isBetweenWrites.
    static uint64_t WriteTwiceAndGoBack (Rig & rig, bool isLoadBroken, bool isBetweenWrites = false)
    {
        uint64_t  before  = 0;
        uint64_t  between = 0;
        uint64_t  after   = 0;



        rig.Run();
        before = rig.GetPosition();
        rig.Run();

        rig.Write (kWrittenMark);
        rig.Run();
        between = rig.GetPosition();
        rig.Run();

        rig.Write (kLaterMark);
        rig.Run();
        after = rig.GetPosition();
        rig.Run();

        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the writes are in the file");

        rig.Seek (before);
        Assert::AreEqual (kFirstMark, rig.ReadDisk());

        rig.DamageKeyframeAfter (isLoadBroken && !isBetweenWrites ? after : between, isLoadBroken);
        return before;
    }


    //  The files other than the rig's two.
    static std::vector<std::string> GetNewFiles (const Rig & rig)
    {
        std::vector<std::string>  paths;



        for (const auto & [path, bytes] : rig.io.files)
        {
            if (path != rig.GetPath (0) && path != rig.GetPath (1))
            {
                paths.push_back (path);
            }
        }

        return paths;
    }


    //  The disk's first file has the later write, and one new file has the
    //  contents of the disk in the drive.
    static void AssertSavedBeside (Rig & rig, Byte mark)
    {
        std::vector<std::string>  files = GetNewFiles (rig);



        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file has the later write");
        Assert::AreEqual ((size_t) 1, files.size(), L"one new file");
        Assert::AreEqual (mark, rig.ReadFile (files.front()), L"the new file has the disk in the drive");
        Assert::AreEqual (files.front(), rig.GetDrivePath());
    }


    //  The machine runs on from the past, up to the keyframe that doesn't
    //  match, and is live at the last good one.
    static void CheckCut (Drive kind)
    {
        Rig                         rig     (kind);
        std::vector<RestoredImage>  images;
        std::vector<std::wstring>   notices;
        std::string                 newPath;
        std::wstring                error;
        MountDiagnosis              diagnosis;



        rig.GetStorage().SetImageListener    ([&images] (const RestoredImage & image) { images.push_back (image); });
        rig.GetStore().SetChangeReportSink   ([&notices] (int, int, const ChangePrompt & notice) { notices.push_back (notice.message); });

        (void) WriteTwiceAndGoBack (rig, false);

        rig.Run (3 * kFrames);
        Assert::IsFalse  (rig.GetHistory().IsBehindLive(), L"the history is cut");
        Assert::AreEqual (kWrittenMark, rig.ReadDisk());

        rig.Flush();
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file has the later write");

        if (kind == Drive::Floppy525)
        {
            Assert::AreEqual ((size_t) 1, notices.size());
        }
        else
        {
            Assert::IsTrue   (rig.GetImageDrive().IsInMemory());
            Assert::AreEqual ((size_t) 0, GetNewFiles (rig).size());
            Assert::AreEqual ((size_t) 1, images.size());
            Assert::IsTrue   (images.front().file == RestoredImageFile::FileNewer && images.front().isInMemory);

            rig.Insert (rig.GetPath (1));
            Assert::AreEqual (kSecondMark, rig.ReadDisk());
            Assert::AreEqual ((size_t) 1, GetNewFiles (rig).size());
            Assert::AreEqual (kWrittenMark, rig.ReadFile (GetNewFiles (rig).front()), L"the replaced disk is in a new file");
            Assert::AreEqual (kLaterMark,   rig.ReadFile (rig.GetPath (0)));
            return;
        }

        AssertSavedBeside (rig, kWrittenMark);
    }


    //  The disk has its file's contents where the history is cut, so the next
    //  write goes to the file.
    static void CheckMatchingDisk (Drive kind)
    {
        Rig       rig    (kind);
        uint64_t  before = 0;



        rig.Run();
        rig.Write (kWrittenMark);
        rig.Run();
        before = rig.GetPosition();
        rig.Run   (2 * kFrames);

        rig.Seek (before);
        rig.DamageKeyframeAfter (before, false);
        rig.Run  (3 * kFrames);
        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::AreEqual (kWrittenMark, rig.ReadDisk());

        rig.Write (kLaterMark);
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)));
        Assert::AreEqual (rig.GetPath (0), rig.GetDrivePath());
        Assert::AreEqual ((size_t) 0, GetNewFiles (rig).size());
    }


    static void CheckLoad (Drive kind)
    {
        Rig                rig    (kind);
        std::vector<Byte>  state  = rig.BuildState();
        uint64_t           before = WriteTwiceAndGoBack (rig, true);
        size_t             count  = rig.GetKeyframes().GetArena().GetCount();
        MachineStateError  error;
        HRESULT            hr     = rig.Load (state, error);



        Assert::IsTrue   (FAILED (hr), L"the load is declined");
        Assert::AreEqual (std::string ("history not replayed"), error.label);
        Assert::AreEqual (std::string ("The state wasn't loaded, because part of the Wayback Machine's history can't be replayed. Choose History > Go live to drop that part, then load the state again."), error.detail);

        Assert::IsTrue   (rig.GetHistory().IsBehindLive());
        Assert::AreEqual (before,      rig.GetPosition());
        Assert::AreEqual (count,       rig.GetKeyframes().GetArena().GetCount(), L"the history is all there");
        Assert::AreEqual (kFirstMark,  rig.ReadDisk());
        Assert::AreEqual (kLaterMark,  rig.ReadFile (rig.GetPath (0)));
        Assert::AreEqual ((size_t) 0,  GetNewFiles (rig).size());
    }


    static void CheckFileBehindLive (Drive kind)
    {
        Rig       rig    (kind);
        uint64_t  before = 0;



        rig.Run();
        before = rig.GetPosition();
        rig.Run();

        rig.Write (kLaterMark, false);
        rig.Run   (1);
        Assert::AreEqual (kFirstMark, rig.ReadFile (rig.GetPath (0)), L"not flushed yet");

        rig.Seek (before);
        Assert::AreEqual (kFirstMark, rig.ReadDisk());
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file after the step back");

        rig.Flush();
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file after a flush behind live");

        rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);
        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::AreEqual (kLaterMark, rig.ReadDisk());
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file after Go live, ahead of a flush");
    }


    static void CheckMenuCommand (WORD id, const std::string & payload)
    {
        for (Drive kind : { Drive::Floppy525, Drive::HardDisk, Drive::Floppy35, Drive::Woz35 })
        {
            for (bool isFlushed : { true, false })
            {
                Rig       rig    (kind);
                uint64_t  before = 0;



                rig.shell->state = rig.BuildState();

                rig.Run();
                before = rig.GetPosition();
                rig.Run();

                rig.Write (kLaterMark, isFlushed);
                rig.Run   (1);
                rig.Seek  (before);
                Assert::AreEqual (kFirstMark, rig.ReadDisk());

                rig.Dispatch (id, payload);
                Assert::IsFalse  (rig.GetHistory().IsBehindLive());

                if (id != IDM_MACHINE_POWERCYCLE)
                {
                    AssertSucceeded (rig.shell->hrCommand, L"the command");
                }

                rig.Flush();
                Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file has the later write");
                Assert::AreEqual ((size_t) 0, GetNewFiles (rig).size());
            }
        }
    }


    static void CheckSwitch (Drive kind)
    {
        Rig  rig (kind);



        (void) WriteTwiceAndGoBack (rig, true);

        AssertSucceeded   (rig.shell->SaveBeforeSwitch (true), L"the switch goes ahead");
        AssertSavedBeside (rig, kFirstMark);
    }


    static void CheckExit (Drive kind)
    {
        Rig                        rig     (kind);
        std::vector<std::wstring>  reports;



        (void) WriteTwiceAndGoBack (rig, true);

        rig.shell->GetMachine().GetConfig().isTemporary = true;
        rig.shell->SetExitReport ([&reports] (const std::wstring & text) { reports.push_back (text); });

        rig.shell->StopHistoryAtExit();
        rig.shell->SaveAtExit();
        AssertSucceeded   (rig.GetStore().GetFlusher().FlushAllForShutdown(), L"FlushAllForShutdown");

        AssertSavedBeside (rig, kFirstMark);
        Assert::AreEqual  ((size_t) 1, reports.size());
        Assert::AreEqual  (ChangePrompt::FormatNewerFile (rig.GetPath (0), rig.GetDrivePath()), reports.front());
    }


    static void CheckPowerCycle (Drive kind)
    {
        Rig  rig (kind);



        (void) WriteTwiceAndGoBack (rig, true);

        rig.Dispatch (IDM_MACHINE_POWERCYCLE, RigShell::kDiscardHistoryPayload);
        rig.Run      (1);
        rig.Flush();

        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)));
        Assert::AreEqual (kFirstMark, rig.ReadDisk());
    }


    static void CheckClientClose (Drive kind)
    {
        for (UnsavedDisksChoice choice : { UnsavedDisksChoice::Copy, UnsavedDisksChoice::Discard, UnsavedDisksChoice::Fail })
        {
            Rig          rig     (kind);
            uint64_t     before  = WriteTwiceAndGoBack (rig, true);
            ExitOutcome  outcome = rig.shell->SaveBeforeClientClose (choice);



            if (choice == UnsavedDisksChoice::Copy)
            {
                AssertSavedBeside (rig, kFirstMark);
                Assert::IsTrue    (outcome.problem.empty());
                Assert::AreEqual  ((size_t) 1, outcome.lines.size());
                Assert::AreEqual  (std::format ("\"{}\" was saved as \"{}\".", rig.GetPath (0), rig.GetDrivePath()), outcome.lines.front());
                continue;
            }

            Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)));
            Assert::AreEqual ((size_t) 0, GetNewFiles (rig).size());

            if (choice == UnsavedDisksChoice::Discard)
            {
                Assert::IsTrue   (outcome.problem.empty());
                Assert::AreEqual (std::format ("The changes to \"{}\" weren't saved.", rig.GetPath (0)), outcome.lines.front());
            }
            else
            {
                Assert::IsFalse  (outcome.problem.empty());
                Assert::IsTrue   (rig.GetHistory().IsBehindLive(), L"the machine is where it was in history");
                Assert::AreEqual (before, rig.GetPosition());
            }
        }
    }
};
