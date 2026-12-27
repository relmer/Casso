#include "Pch.h"

#include "DiskLossBench.h"

#include "../EhmTestHelper.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RewindTableTests
//
//  DiskLossBench rows with the machine behind live, and after it went on from
//  there. A disk's file never gets older contents over a newer write. How to
//  add a row is in SharedImageTableTests.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RewindTableTests)
{
public:

    using enum BenchStep;

    static constexpr BenchDisk   kDsk     = BenchDisk::Dsk;
    static constexpr BenchDisk   kNib     = BenchDisk::Nib;
    static constexpr BenchDisk   kWoz     = BenchDisk::Woz;
    static constexpr BenchDrive  kGuest   = BenchDrive::GuestDisk;
    static constexpr BenchDrive  kOutside = BenchDrive::OutsideDisk;
    static constexpr BenchDrive  kOther   = BenchDrive::OtherDisk;
    static constexpr BenchDrive  kEmpty   = BenchDrive::Empty;

    static inline int  s_boxes = 0;



    TEST_METHOD (ASaveBehindLive_AtAMotorStop_IsNotWrittenOverTheNewerFile)
    {
        DiskLossBench::RunRows (
        {
            { L"back and live again",       kDsk, { Write, MotorStop, SetPoint, Write, MotorStop, GoBack, GoLive, MotorStop }, kGuest, 0 },
            { L"motor stop behind live",    kDsk, { Write, SetPoint, Write, MotorStop, GoBack, MotorStop, GoLive },            kGuest, 0 },
        });
    }





    TEST_METHOD (ASaveBehindLive_OnRequest_IsNotWrittenOverTheNewerFile)
    {
        DiskLossBench::RunRows (
        {
            { L"save behind live",          kDsk, { Write, SetPoint, Write, MotorStop, GoBack, SaveNow, GoLive },              kGuest, 0 },
            { L"save behind live, .nib",    kNib, { Write, SetPoint, Write, MotorStop, GoBack, SaveNow, GoLive },              kGuest, 0 },
        });
    }





    TEST_METHOD (ASaveBehindLive_AtACommitOrAWriteProtection_IsNotWrittenOverTheNewerFile)
    {
        DiskLossBench::RunRows (
        {
            { L"commit behind live",        kDsk, { Write, SetPoint, Write, MotorStop, GoBack, Commit },                       kGuest, 0 },
            { L"protect drive behind live", kDsk, { Write, SetPoint, Write, MotorStop, GoBack, ProtectDrive },                 kGuest, 0 },
        });
    }





    TEST_METHOD (ADiskTakenOutBehindLive_ByAnEject_IsNotWrittenOverTheNewerFile)
    {
        DiskLossBench::RunRows (
        {
            { L"eject behind live",             kDsk, { Write, SetPoint, Write, MotorStop, GoBack, Eject },                kEmpty, 0 },
            { L"eject behind live, .nib",       kNib, { Write, SetPoint, Write, MotorStop, GoBack, Eject },                kEmpty, 0 },
        });
    }





    TEST_METHOD (ADiskTakenOutBehindLive_ByAnInsert_IsNotWrittenOverTheNewerFile)
    {
        DiskLossBench::RunRows (
        {
            { L"insert another behind live",    kDsk, { Write, SetPoint, Write, MotorStop, GoBack, InsertOther },          kOther, 0 },
            { L"insert the same behind live",   kDsk, { Write, SetPoint, Write, MotorStop, GoBack, InsertSame },           kGuest, 0 },
        });
    }





    TEST_METHOD (ADiskTakenOutBehindLive_AtExit_IsNotWrittenOverTheNewerFile)
    {
        DiskLossBench::RunRows (
        {
            { L"exit behind live",              kDsk, { Write, SetPoint, Write, MotorStop, GoBack, ShutDown },             kGuest, 0 },
            { L"exit behind live, copies fail", kDsk, { Write, SetPoint, Write, MotorStop, GoBack, CopiesFail, ShutDown }, kGuest, 0 },
        });
    }





    //  A yes to dropping the later history. The older disk goes to a new file.
    TEST_METHOD (ADiskAfterAYes_AtASaveOrAnEject_IsNotWrittenOverTheNewerFile)
    {
        DiskLossBench::RunRows (
        {
            { L"yes, save",           kDsk, { Write, SetPoint, Write, MotorStop, GoBack, GoOn, SaveNow },          kGuest, 0 },
            { L"yes, eject",          kDsk, { Write, SetPoint, Write, MotorStop, GoBack, GoOn, Eject },            kEmpty, 0 },
            { L"yes, save, .woz",     kWoz, { Write, SetPoint, Write, MotorStop, GoBack, GoOn, SaveNow },          kGuest, 0 },
            { L"yes, eject, .woz",    kWoz, { Write, SetPoint, Write, MotorStop, GoBack, GoOn, Eject },            kEmpty, 0 },
        });
    }





    TEST_METHOD (ADiskAfterAYes_AtAnInsertOrAWrite_IsNotWrittenOverTheNewerFile)
    {
        DiskLossBench::RunRows (
        {
            { L"yes, insert another", kDsk, { Write, SetPoint, Write, MotorStop, GoBack, GoOn, InsertOther },      kOther, 0 },
            { L"yes, write",          kDsk, { Write, SetPoint, Write, MotorStop, GoBack, GoOn, Write, MotorStop }, kGuest, 0 },
            { L"yes, insert, .woz",   kWoz, { Write, SetPoint, Write, MotorStop, GoBack, GoOn, InsertOther },      kOther, 0 },
            { L"yes, write, .woz",    kWoz, { Write, SetPoint, Write, MotorStop, GoBack, GoOn, Write, MotorStop }, kGuest, 0 },
        });
    }





    //  A flux track's data is its transitions, which GetTrackBits doesn't return.
    TEST_METHOD (AnOlderFluxTrack_IsNotWrittenOverTheNewerFile)
    {
        DiskLossBench::RunRows (
        {
            { L"flux, yes",          kWoz, { SetPoint, FluxWrite, MotorStop, GoBack, GoOn },                       kGuest, 0 },
            { L"flux, yes, save",    kWoz, { SetPoint, FluxWrite, MotorStop, GoBack, GoOn, SaveNow },              kGuest, 0 },
            { L"flux, yes, eject",   kWoz, { SetPoint, FluxWrite, MotorStop, GoBack, GoOn, Eject },                kEmpty, 0 },
            { L"flux, yes, write",   kWoz, { SetPoint, FluxWrite, MotorStop, GoBack, GoOn, FluxWrite, MotorStop }, kGuest, 0 },
            { L"flux, back, live",   kWoz, { SetPoint, FluxWrite, MotorStop, GoBack, GoLive, MotorStop },          kGuest, 0 },
            { L"flux, back, insert", kWoz, { SetPoint, FluxWrite, MotorStop, GoBack, InsertOther },                kOther, 0 },
        });
    }





    //  A replay to live that failed.
    TEST_METHOD (ACutHistory_IsNotWrittenOverTheNewerFile)
    {
        DiskLossBench::RunRows (
        {
            { L"cut, write", kDsk, { Write, SetPoint, Write, MotorStop, GoBack, CutHistory, Write, MotorStop }, kGuest, 0 },
            { L"cut, eject", kDsk, { Write, SetPoint, Write, MotorStop, GoBack, CutHistory, Eject },            kEmpty, 0 },
            { L"stop, exit", kDsk, { Write, SetPoint, Write, MotorStop, GoBack, StopHistory, ShutDown },        kGuest, 0 },
        });
    }





    //  The disk was in the drive, then another one, and then the first again,
    //  with a write in its file. The machine goes back to the first time.
    TEST_METHOD (ADiskInsertedAgainLater_HasItsLaterWriteInItsFile)
    {
        DiskLossBench::RunRows (
        {
            { L"inserted again, write",       kDsk, { Write, MotorStop, SetPoint, InsertOther, InsertSame, Write, MotorStop, GoBack, GoOn, Write, MotorStop },             kGuest, 0 },
            { L"inserted again, save",        kDsk, { Write, MotorStop, SetPoint, InsertOther, InsertSame, Write, MotorStop, GoBack, GoOn, Write, SaveNow },               kGuest, 0 },
            { L"inserted again, eject",       kDsk, { Write, MotorStop, SetPoint, InsertOther, InsertSame, Write, MotorStop, GoBack, GoOn, Write, Eject },                 kEmpty, 0 },
        });
    }





    TEST_METHOD (ADiskInsertedAgainLaterThenEjectedOrRestarted_HasItsLaterWriteInItsFile)
    {
        DiskLossBench::RunRows (
        {
            { L"inserted again, back, eject", kDsk, { Write, MotorStop, SetPoint, InsertOther, InsertSame, Write, MotorStop, GoBack, Eject },                              kEmpty, 0 },
            { L"inserted again, live again",  kDsk, { Write, MotorStop, SetPoint, InsertOther, InsertSame, Write, MotorStop, GoBack, GoLive, Write, MotorStop },           kGuest, 0 },
            { L"inserted again, power cycle", kDsk, { Write, MotorStop, SetPoint, InsertOther, InsertSame, Write, MotorStop, GoBack, GoOn, Write, PowerCycle, MotorStop }, kGuest, 0 },
        });
    }





    //  A keyframe with a change to the disk wasn't stored, so the machine is at
    //  live again with the disk from before the change.
    TEST_METHOD (AnOlderDiskAtLive_IsNotWrittenOverTheNewerFile)
    {
        DiskLossBench::RunRows (
        {
            { L"older at live, motor stop",  kDsk, { Write, SetPoint, Write, MotorStop, GoBack, GoLiveOlder, MotorStop },        kGuest, 0 },
            { L"older at live, write",       kDsk, { Write, SetPoint, Write, MotorStop, GoBack, GoLiveOlder, Write, MotorStop }, kGuest, 0 },
            { L"older at live, write, .nib", kNib, { Write, SetPoint, Write, MotorStop, GoBack, GoLiveOlder, Write, MotorStop }, kGuest, 0 },
        });
    }





    TEST_METHOD (AnOlderDiskTakenOutAtLive_IsNotWrittenOverTheNewerFile)
    {
        DiskLossBench::RunRows (
        {
            { L"older at live, eject",   kDsk, { Write, SetPoint, Write, MotorStop, GoBack, GoLiveOlder, Eject },                                      kEmpty, 0 },
            { L"older at live, exit",    kDsk, { Write, SetPoint, Write, MotorStop, GoBack, GoLiveOlder, ShutDown },                                   kGuest, 0 },
            { L"older at live, unsaved", kDsk, { Write, MotorStop, SetPoint, SavesFail, Write, MotorStop, GoBack, GoLiveOlder, SavesWork, MotorStop }, kGuest, 1 },
        });
    }





    //  A flux write, and then a half track write whose keyframe wasn't stored.
    TEST_METHOD (AWozDiskWithALostKeyframe_HasItsLaterWriteInItsFile)
    {
        DiskLossBench::RunRows (
        {
            { L"lost keyframe, motor stop, .woz", kWoz, { FluxWrite, MotorStop, SetPoint, HalfTrackWrite, GoBack, GoLiveOlder, MotorStop },              kGuest, 0 },
            { L"lost keyframe, write, .woz",      kWoz, { FluxWrite, MotorStop, SetPoint, HalfTrackWrite, GoBack, GoLiveOlder, FluxWrite, MotorStop },   kGuest, 0 },
            { L"lost keyframe, eject, .woz",      kWoz, { FluxWrite, MotorStop, SetPoint, HalfTrackWrite, GoBack, GoLiveOlder, Eject },                  kEmpty, 0 },
        });
    }





    TEST_METHOD (AWozDiskAfterAFailedStepBack_HasItsWritesInItsFile)
    {
        DiskLossBench::RunRows (
        {
            { L"failed step back, eject, .woz",      kWoz, { FluxWrite, SetPoint, HalfTrackWrite, LeaveFails, Eject },                           kEmpty, 0 },
            { L"failed step back, then back, .woz",  kWoz, { FluxWrite, SetPoint, HalfTrackWrite, LeaveFails, GoBack, GoLive, MotorStop },        kGuest, 0 },
            { L"failed step back, then older, .woz", kWoz, { FluxWrite, SetPoint, HalfTrackWrite, LeaveFails, GoBack, GoLiveOlder, MotorStop },   kGuest, 0 },
        });
    }





    //  The branches have different disks in the drive.
    TEST_METHOD (ABranchSwitch_SavesTheDiskOfTheBranchItLeaves)
    {
        DiskLossBench::RunRows (
        {
            { L"switch",                kDsk, { SetPoint, InsertOther, GoBack, GoOn, Write, SwitchBranch, MotorStop },                             kOther, 0 },
            { L"switch, .woz",          kWoz, { SetPoint, InsertOther, GoBack, GoOn, Write, SwitchBranch, MotorStop },                             kOther, 0 },
            { L"switch and back",       kDsk, { SetPoint, InsertOther, GoBack, GoOn, Write, SwitchBranch, SwitchBranch, Write, MotorStop },        kGuest, 0 },
            { L"switch from behind",    kDsk, { SetPoint, InsertOther, GoBack, GoOn, SetPoint, Write, GoBack, SwitchBranch, MotorStop },           kOther, 0 },
            { L"from behind, and back", kDsk, { SetPoint, InsertOther, GoBack, GoOn, SetPoint, Write, GoBack, SwitchBranch, SwitchBranch, Write }, kGuest, 0 },
        });
    }





    //  Both branches wrote to one disk. Each branch's writes are in a file after
    //  every step.
    TEST_METHOD (ABranchSwitch_WithOneDisk_LeavesTheOtherBranchsWritesInAFile)
    {
        DiskLossBench::RunRows (
        {
            { L"one disk, switch, write",       kDsk, { SetPoint, Write, MotorStop, GoBack, GoOn, Write, MotorStop, SwitchBranch, Write, MotorStop },                                    kGuest, 0 },
            { L"one disk, switch twice, write", kDsk, { SetPoint, Write, MotorStop, GoBack, GoOn, Write, MotorStop, SwitchBranch, Write, MotorStop, SwitchBranch, Write, MotorStop },     kGuest, 0 },
        });
    }





    TEST_METHOD (ABranchSwitch_WithOneDisk_LeavesUnsavedAndOlderWrites)
    {
        DiskLossBench::RunRows (
        {
            { L"one disk, no save, switch",     kDsk, { SetPoint, Write, GoBack, GoOn, Write, SwitchBranch, Write, SwitchBranch, Write, MotorStop },                                     kGuest, 0 },
            { L"one disk, older, switch",       kDsk, { SetPoint, Settle, GoBack, GoOn, Write, MotorStop, SwitchBranch, Write, MotorStop },                                              kGuest, 0 },
        });
    }





    TEST_METHOD (ABranchSwitch_WithOneNib_LeavesTheOtherBranchsWritesInAFile)
    {
        DiskLossBench::RunRows (
        {
            { L"one disk, switch, .nib",       kNib, { SetPoint, Write, MotorStop, GoBack, GoOn, Write, MotorStop, SwitchBranch, Write, MotorStop, SwitchBranch, Write, MotorStop },  kGuest, 0 },
        });
    }





    //  The later write is on a flux track.
    TEST_METHOD (ABranchSwitch_WithAFluxTrack_LeavesTheOtherBranchsWritesInAFile)
    {
        DiskLossBench::RunRows (
        {
            { L"one disk, switch, .woz",       kWoz, { SetPoint, FluxWrite, MotorStop, GoBack, GoOn, HalfTrackWrite, MotorStop, SwitchBranch, MotorStop },                            kGuest, 0 },
        });
    }





    TEST_METHOD (ABranchSwitch_WithADiskSavedAsAWoz_LeavesTheOtherBranchsWritesInAFile)
    {
        DiskLossBench::RunRows (
        {
            { L"one disk, saved as a .woz",    kDsk, { SetPoint, Write, MotorStop, GoBack, GoOn, HalfTrackWrite, MotorStop, SwitchBranch, Write, MotorStop, SwitchBranch, MotorStop }, kGuest, 0 },
        });
    }





    //  The first branch's file is changed or deleted, or can't be written, while
    //  the machine is on the second one.
    TEST_METHOD (ABranchSwitch_ToAFileThatChanged_LosesNoVersion)
    {
        DiskLossBench::RunRows (
        {
            { L"changed, switch",       kDsk, { SetPoint, Write, MotorStop, GoBack, GoOn, Write, MotorStop, ChangeFile, SwitchBranch, Write, MotorStop },   kGuest, 0 },
            { L"deleted, switch",       kDsk, { SetPoint, Write, MotorStop, GoBack, GoOn, Write, MotorStop, DeleteFile, SwitchBranch, Write, MotorStop },   kGuest, 0 },
            { L"saves fail, switch",    kDsk, { SetPoint, Write, MotorStop, GoBack, GoOn, Write, MotorStop, SavesFail, SwitchBranch, Write, MotorStop },    kGuest, 1 },
        });
    }





    TEST_METHOD (ABranchSwitch_ToAWozThatChanged_LosesNoVersion)
    {
        DiskLossBench::RunRows (
        {
            { L"changed, .woz, switch", kWoz, { SetPoint, FluxWrite, MotorStop, GoBack, GoOn, HalfTrackWrite, MotorStop, ChangeFile, SwitchBranch, Eject }, kEmpty, 0 },
        });
    }





    //  The guest's later writes are in no file when the machine goes back, and
    //  the history that has them ends.
    TEST_METHOD (AnUnsavedDisk_AfterGoingOnOrGoingLive_IsInAFileWhenItsHistoryEnds)
    {
        DiskLossBench::RunRows (
        {
            { L"unsaved, go on",      kDsk, { SetPoint, SavesFail, Write, MotorStop, GoBack, GoOn },                         kGuest, 1 },
            { L"unsaved, live again", kDsk, { SetPoint, SavesFail, Write, MotorStop, GoBack, GoLive, SavesWork, MotorStop }, kGuest, 1 },
        });
    }





    TEST_METHOD (AnUnsavedDisk_AfterACutOrAStop_IsInAFileWhenItsHistoryEnds)
    {
        DiskLossBench::RunRows (
        {
            { L"unsaved, cut",        kDsk, { SetPoint, SavesFail, Write, MotorStop, GoBack, CutHistory },                   kGuest, 1 },
            { L"unsaved, stop",       kDsk, { SetPoint, SavesFail, Write, MotorStop, GoBack, StopHistory },                  kGuest, 1 },
        });
    }





    TEST_METHOD (AnUnsavedDiskInsertedAgain_IsInAFileWhenItsHistoryEnds)
    {
        DiskLossBench::RunRows (
        {
            { L"unsaved, replaced, go on", kDsk, { SetPoint, InsertOther, InsertSame, SavesFail, Write, MotorStop, GoBack, GoOn, PruneHistory },       kGuest, 1 },
            { L"unsaved, replaced, stop",  kDsk, { SetPoint, InsertOther, InsertSame, SavesFail, Write, MotorStop, GoBack, StopHistory },              kGuest, 1 },
            { L"unsaved, replaced, cut",   kDsk, { SetPoint, InsertOther, InsertSame, SavesFail, Write, MotorStop, GoBack, PruneHistory, CutHistory }, kGuest, 1 },
        });
    }





    //  Another program changes the file ahead of the step back.
    TEST_METHOD (AChangeBeforeGoingBack_WithNoQuestion_LosesNeitherVersion)
    {
        DiskLossBench::RunRows (
        {
            { L"change, back, live",           kDsk, { SetPoint, Write, ChangeFile, GoBack, GoLive, MotorStop },                              kGuest,   0 },
            { L"change, back, go on",          kDsk, { SetPoint, Write, ChangeFile, GoBack, GoOn, Write, MotorStop },                         kGuest,   0 },
        });
    }





    TEST_METHOD (AChangeBeforeGoingBack_AnsweredAtLive_LosesNeitherVersion)
    {
        DiskLossBench::RunRows (
        {
            { L"question, back, live, insert", kDsk, { Write, MotorStop, SetPoint, Write, ChangeFile, Settle, GoBack, GoLive, Insert },       kOutside, 1 },
            { L"question, back, live, keep",   kDsk, { Write, MotorStop, SetPoint, Write, ChangeFile, Settle, GoBack, GoLive, Keep },         kGuest,   1 },
        });
    }





    TEST_METHOD (AChangeBeforeGoingBack_AnsweredBehindLive_LosesNeitherVersion)
    {
        DiskLossBench::RunRows (
        {
            { L"question, back, insert, live", kDsk, { Write, MotorStop, SetPoint, Write, ChangeFile, Settle, GoBack, Insert, GoLive, Tick }, kOutside, 1 },
            { L"question, back, keep, live",   kDsk, { Write, MotorStop, SetPoint, Write, ChangeFile, Settle, GoBack, Keep, GoLive, Tick },   kGuest,   1 },
        });
    }





    TEST_METHOD (AnAnswerAfterGoingBack_AndGoingOn_LosesNeitherVersion)
    {
        DiskLossBench::RunRows (
        {
            { L"question, back, go on, insert", kDsk, { Write, MotorStop, SetPoint, Write, ChangeFile, Settle, GoBack, GoOn, Insert },          kOutside, 1 },
            { L"question, back, go on, keep",   kDsk, { Write, MotorStop, SetPoint, Write, ChangeFile, Settle, GoBack, GoOn, Keep, MotorStop }, kGuest,   1 },
        });
    }





    TEST_METHOD (AnAnswerAfterGoingBack_AtAnEjectOrACut_LosesNeitherVersion)
    {
        DiskLossBench::RunRows (
        {
            { L"question, back, eject",         kDsk, { Write, MotorStop, SetPoint, Write, ChangeFile, Settle, GoBack, Eject },                 kEmpty,   1 },
            { L"question, back, cut, keep",     kDsk, { Write, MotorStop, SetPoint, Write, ChangeFile, Settle, GoBack, CutHistory, Keep },      kGuest,   1 },
        });
    }





    TEST_METHOD (ASaveAsBehindLive_HasTheLiveDisk)
    {
        DiskLossBench::RunRows (
        {
            { L"save as behind live",        kDsk, { SetPoint, SavesFail, Write, MotorStop, GoBack, SaveAs, GoLive, Tick, Write, MotorStop }, kGuest, 1 },
            { L"save as behind live, go on", kDsk, { SetPoint, SavesFail, Write, MotorStop, GoBack, SaveAs, GoOn, Tick },                     kGuest, 1 },
        });
    }





    TEST_METHOD (AnUnsavedDiskWithNoCopy_IsReportedAsLost)
    {
        DiskLossBench             bench (kDsk);
        std::vector<std::string>  lost;
        HRESULT                   error = S_OK;



        for (BenchStep step : { SetPoint, SavesFail, CopiesFail, Write, MotorStop, GoBack })
        {
            bench.Do (step);
        }

        bench.rig.store.SetLostWriteSink ([&lost, &error] (int, int, const std::string & path, const std::vector<Byte> &, bool, HRESULT hr) { lost.push_back (path); error = hr; });
        s_boxes = 0;
        SetNotifyFunction ([] (const wchar_t *) { s_boxes++; });
        bench.Do          (GoLiveOlder);
        SetNotifyFunction ([] (const wchar_t *) {});

        Assert::AreEqual ((size_t) 1, lost.size());
        Assert::AreEqual (bench.rig.imagePath, lost[0]);
        Assert::IsTrue   (FAILED (error) && error != STG_E_CANTSAVE, L"the save's error");
        Assert::AreEqual (0, s_boxes, L"no message box");
    }
};
