#include "Pch.h"

#include "Core/TextEncoding.h"
#include "EmuTests/RewoundShellRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace RewoundShellRig;





////////////////////////////////////////////////////////////////////////////////
//
//  RewoundSwapTests
//
//  A machine at a point in history from before a disk change, which then loads
//  a state or goes on from there. The file of a disk that wasn't in the drive
//  at that point is not written.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RewoundSwapTests)
{
public:

    TEST_METHOD (ALoadBeforeASwapLeavesA525InchDisksFileAlone)      { CheckLoadBeforeASwap (Drive::Floppy525); }
    TEST_METHOD (ALoadBeforeASwapLeavesAHardDisksFileAlone)         { CheckLoadBeforeASwap (Drive::HardDisk);  }
    TEST_METHOD (ALoadBeforeASwapLeavesA35InchDisksFileAlone)       { CheckLoadBeforeASwap (Drive::Floppy35);  }
    TEST_METHOD (ALoadBeforeASwapLeavesAWozDisksFileAlone)          { CheckLoadBeforeASwap (Drive::Woz35);     }

    TEST_METHOD (GoingOnBeforeAnInsertLeavesA525InchDisksFileAlone) { CheckGoingOnBeforeAnInsert (Drive::Floppy525); }
    TEST_METHOD (GoingOnBeforeAnInsertLeavesAHardDisksFileAlone)    { CheckGoingOnBeforeAnInsert (Drive::HardDisk);  }
    TEST_METHOD (GoingOnBeforeAnInsertLeavesA35InchDisksFileAlone)  { CheckGoingOnBeforeAnInsert (Drive::Floppy35);  }
    TEST_METHOD (GoingOnBeforeAnInsertLeavesAWozDisksFileAlone)     { CheckGoingOnBeforeAnInsert (Drive::Woz35);     }

    TEST_METHOD (GoingOnAfterAnInsertLeavesA525InchDisksFileAlone)  { CheckGoingOnAfterAnInsert (Drive::Floppy525); }
    TEST_METHOD (GoingOnAfterAnInsertLeavesAHardDisksFileAlone)     { CheckGoingOnAfterAnInsert (Drive::HardDisk);  }
    TEST_METHOD (GoingOnAfterAnInsertLeavesA35InchDisksFileAlone)   { CheckGoingOnAfterAnInsert (Drive::Floppy35);  }
    TEST_METHOD (GoingOnAfterAnInsertLeavesAWozDisksFileAlone)      { CheckGoingOnAfterAnInsert (Drive::Woz35);     }

    TEST_METHOD (GoingOnBeforeAnInsertLeavesA525InchDisksLaterWrite) { CheckGoingOnBeforeTwoWrites (Drive::Floppy525); }
    TEST_METHOD (GoingOnBeforeAnInsertLeavesAHardDisksLaterWrite)    { CheckGoingOnBeforeTwoWrites (Drive::HardDisk);  }
    TEST_METHOD (GoingOnBeforeAnInsertLeavesA35InchDisksLaterWrite)  { CheckGoingOnBeforeTwoWrites (Drive::Floppy35);  }
    TEST_METHOD (GoingOnBeforeAnInsertLeavesAWozDisksLaterWrite)     { CheckGoingOnBeforeTwoWrites (Drive::Woz35);     }

    TEST_METHOD (ABadReplayBeforeAnInsertLeavesA525InchDisksFileAlone) { CheckBadReplayBeforeAnInsert (Drive::Floppy525, false); }
    TEST_METHOD (ABadReplayBeforeAnInsertLeavesAHardDisksFileAlone)    { CheckBadReplayBeforeAnInsert (Drive::HardDisk,  false); }
    TEST_METHOD (ABadReplayBeforeAnInsertLeavesA35InchDisksFileAlone)  { CheckBadReplayBeforeAnInsert (Drive::Floppy35,  false); }
    TEST_METHOD (ABadReplayBeforeAnInsertLeavesAWozDisksFileAlone)     { CheckBadReplayBeforeAnInsert (Drive::Woz35,     false); }

    TEST_METHOD (AKeyframeThatDoesntLoadLeavesA525InchDisksFileAlone) { CheckBadReplayBeforeAnInsert (Drive::Floppy525, true); }
    TEST_METHOD (AKeyframeThatDoesntLoadLeavesAHardDisksFileAlone)    { CheckBadReplayBeforeAnInsert (Drive::HardDisk,  true); }
    TEST_METHOD (AKeyframeThatDoesntLoadLeavesA35InchDisksFileAlone)  { CheckBadReplayBeforeAnInsert (Drive::Floppy35,  true); }
    TEST_METHOD (AKeyframeThatDoesntLoadLeavesAWozDisksFileAlone)     { CheckBadReplayBeforeAnInsert (Drive::Woz35,     true); }

    TEST_METHOD (StoppingHistoryBeforeAnInsertLeavesA525InchDisksFileAlone) { CheckEndBeforeAnInsert (Drive::Floppy525, false); }
    TEST_METHOD (StoppingHistoryBeforeAnInsertLeavesAHardDisksFileAlone)    { CheckEndBeforeAnInsert (Drive::HardDisk,  false); }
    TEST_METHOD (StoppingHistoryBeforeAnInsertLeavesA35InchDisksFileAlone)  { CheckEndBeforeAnInsert (Drive::Floppy35,  false); }
    TEST_METHOD (StoppingHistoryBeforeAnInsertLeavesAWozDisksFileAlone)     { CheckEndBeforeAnInsert (Drive::Woz35,     false); }

    TEST_METHOD (ClosingBeforeAnInsertLeavesA525InchDisksFileAlone) { CheckEndBeforeAnInsert (Drive::Floppy525, true); }
    TEST_METHOD (ClosingBeforeAnInsertLeavesAHardDisksFileAlone)    { CheckEndBeforeAnInsert (Drive::HardDisk,  true); }
    TEST_METHOD (ClosingBeforeAnInsertLeavesA35InchDisksFileAlone)  { CheckEndBeforeAnInsert (Drive::Floppy35,  true); }
    TEST_METHOD (ClosingBeforeAnInsertLeavesAWozDisksFileAlone)     { CheckEndBeforeAnInsert (Drive::Woz35,     true); }

    TEST_METHOD (A525InchDiskEjectedInThePastIsSavedAsItIsThere)    { CheckEject (Drive::Floppy525); }
    TEST_METHOD (A35InchDiskEjectedInThePastIsSavedAsItIsThere)     { CheckEject (Drive::Floppy35);  }
    TEST_METHOD (AWozDiskEjectedInThePastIsSavedAsItIsThere)        { CheckEject (Drive::Woz35);     }

    TEST_METHOD (A525InchDiskEjectedBetweenWritesHasTheFirstOne)    { CheckEjectBetweenWrites (Drive::Floppy525); }
    TEST_METHOD (A35InchDiskEjectedBetweenWritesHasTheFirstOne)     { CheckEjectBetweenWrites (Drive::Floppy35);  }
    TEST_METHOD (AWozDiskEjectedBetweenWritesHasTheFirstOne)        { CheckEjectBetweenWrites (Drive::Woz35);     }


private:

    //  The first disk's file has `inFile`, and the only new file has `inNewFile`.
    static void AssertSavedBeside (Rig & rig, Byte inFile, Byte inNewFile)
    {
        int  count = 0;



        for (const auto & [path, bytes] : rig.io.files)
        {
            if (path != rig.GetPath (0) && path != rig.GetPath (1))
            {
                Assert::AreEqual (inNewFile, rig.ReadFile (path));
                count++;
            }
        }

        Assert::AreEqual (1, count, L"one new file");
        Assert::AreEqual (inFile, rig.ReadFile (rig.GetPath (0)));
    }


    //  The machine goes on from before a write that the file has.
    static void CheckEject (Drive kind)
    {
        Rig       rig      (kind);
        uint64_t  position = 0;



        rig.Run();
        position = rig.GetPosition();
        rig.Run();

        rig.Write (kWrittenMark);
        rig.Run();
        Assert::AreEqual (kWrittenMark, rig.ReadFile (rig.GetPath (0)), L"the write is in the file");

        rig.Seek (position);
        rig.GoOn();
        rig.Eject();

        AssertSavedBeside (rig, kWrittenMark, kFirstMark);
    }


    //  The file has both writes. The machine goes on from between them.
    static void CheckEjectBetweenWrites (Drive kind)
    {
        Rig       rig      (kind);
        uint64_t  position = 0;



        rig.Run();
        rig.Write (kWrittenMark);
        rig.Run();
        position = rig.GetPosition();
        rig.Run();

        rig.Write (kSecondMark);
        rig.Run();
        Assert::AreEqual (kSecondMark, rig.ReadFile (rig.GetPath (0)), L"the second write is in the file");

        rig.Seek (position);
        Assert::AreEqual (kWrittenMark, rig.ReadDisk(), L"the disk has the first write");

        rig.GoOn();
        rig.Eject();

        AssertSavedBeside (rig, kSecondMark, kWrittenMark);
    }


    //  The first disk is written, and its file has the write. The second disk
    //  is in the drive at live. The state is loaded where the first one is in
    //  the drive, before the write.
    static void CheckLoadBeforeASwap (Drive kind)
    {
        Rig                rig      (kind);
        std::vector<Byte>  state    = rig.BuildState();
        uint64_t           position = 0;
        MachineStateError  error;



        rig.Run();
        position = rig.GetPosition();
        rig.Run();

        rig.Write (kWrittenMark);
        rig.Run   (1);
        Assert::AreEqual (kWrittenMark, rig.ReadFile (rig.GetPath (0)), L"the write is in the file");

        rig.Insert (rig.GetPath (1));
        rig.Run();

        rig.Seek (position);
        Assert::AreEqual (kFirstMark, rig.ReadDisk());

        AssertSucceeded  (rig.Load (state, error), TextEncoding::Utf8ToWide (error.detail).c_str());
        Assert::AreEqual (kFirstMark,   rig.ReadDisk());
        Assert::AreEqual (kWrittenMark, rig.ReadFile (rig.GetPath (0)), L"the first disk's file");
        Assert::AreEqual (kSecondMark,  rig.ReadFile (rig.GetPath (1)), L"the second disk's file");
    }


    //  The second disk is put in and then written, and its file has the write.
    //  The machine goes back to between the two, where the disk is in the drive
    //  without the write, and then to before the insert.
    static uint64_t InsertWriteAndGoBack (Rig & rig, uint64_t & outBefore)
    {
        uint64_t  between = 0;



        rig.Run();
        outBefore = rig.GetPosition();
        rig.Run();

        rig.Insert (rig.GetPath (1));
        rig.Run();
        between = rig.GetPosition();
        rig.Run();

        rig.Write (kWrittenMark);
        rig.Run();
        Assert::AreEqual (kWrittenMark, rig.ReadFile (rig.GetPath (1)), L"the write is in the file");

        rig.Seek (between);
        Assert::AreEqual (kSecondMark, rig.ReadDisk());

        return between;
    }


    static void CheckGoingOnBeforeAnInsert (Drive kind)
    {
        Rig       rig    (kind);
        uint64_t  before = 0;



        (void) InsertWriteAndGoBack (rig, before);

        rig.Seek (before);
        Assert::AreEqual (kFirstMark, rig.ReadDisk());

        rig.GoOn();
        rig.Run   (1);
        rig.Flush();

        Assert::AreEqual (rig.GetPath (0), rig.GetDrivePath());
        Assert::AreEqual (kWrittenMark, rig.ReadFile (rig.GetPath (1)), L"the file of the disk that isn't in the drive");
        Assert::AreEqual (kFirstMark,   rig.ReadFile (rig.GetPath (0)), L"the file of the disk in the drive");

        rig.Write (kLaterMark);
        Assert::AreEqual (kLaterMark,   rig.ReadFile (rig.GetPath (0)), L"a later write is saved");
        Assert::AreEqual (kWrittenMark, rig.ReadFile (rig.GetPath (1)));

        rig.Insert (rig.GetPath (1));
        Assert::AreEqual (kWrittenMark, rig.ReadDisk(), L"the file goes in the drive again");
    }


    //  The second disk is put in and written twice, and its file has both
    //  writes. The machine goes back to between them, where the disk in the
    //  drive has the first one, and then to before the insert, which is the
    //  position returned.
    static uint64_t WriteTwiceAndGoBack (Rig & rig)
    {
        uint64_t  before  = 0;
        uint64_t  between = 0;



        rig.Run();
        before = rig.GetPosition();
        rig.Run();

        rig.Insert (rig.GetPath (1));
        rig.Run    (1);
        rig.Write  (kWrittenMark);
        rig.Run();
        between = rig.GetPosition();
        rig.Run();

        rig.Write (kLaterMark);
        rig.Run();
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (1)), L"both writes are in the file");

        rig.Seek (between);
        Assert::AreEqual (kWrittenMark, rig.ReadDisk());

        rig.Seek (before);
        Assert::AreEqual (kFirstMark, rig.ReadDisk());

        return before;
    }


    //  The later write is in the file of the disk that isn't in the drive, and
    //  the file goes in the drive again.
    static void AssertFilesAreAlone (Rig & rig)
    {
        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::AreEqual (rig.GetPath (0), rig.GetDrivePath());
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (1)), L"the file of the disk that isn't in the drive");
        Assert::AreEqual (kFirstMark, rig.ReadFile (rig.GetPath (0)), L"the file of the disk in the drive");

        rig.Insert (rig.GetPath (1));
        Assert::AreEqual (kLaterMark, rig.ReadDisk());
    }


    static void CheckGoingOnBeforeTwoWrites (Drive kind)
    {
        Rig  rig (kind);



        (void) WriteTwiceAndGoBack (rig);

        rig.GoOn();
        rig.Run   (1);
        rig.Flush();

        AssertFilesAreAlone (rig);
    }


    //  The history is cut before the insert, by a replay that doesn't match a
    //  keyframe or by one that doesn't load.
    static void CheckBadReplayBeforeAnInsert (Drive kind, bool isCutShort)
    {
        Rig  rig (kind);



        rig.DamageKeyframeAfter (WriteTwiceAndGoBack (rig), isCutShort);

        if (isCutShort)
        {
            rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);
        }
        else
        {
            rig.Run (3 * kFrames);
        }

        AssertFilesAreAlone (rig);
    }


    //  History stops, or the shell closes, with the machine before the insert.
    static void CheckEndBeforeAnInsert (Drive kind, bool isClosing)
    {
        Rig  rig (kind);



        (void) WriteTwiceAndGoBack (rig);

        if (isClosing)
        {
            rig.shell.reset();
        }
        else
        {
            rig.GetHistory().StopRecording();
        }

        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (1)));
    }


    //  The disk is in the drive at this point, so it is the live disk from here
    //  on. Its file has the write from after the point.
    static void CheckGoingOnAfterAnInsert (Drive kind)
    {
        Rig       rig    (kind);
        uint64_t  before = 0;



        rig.Seek (InsertWriteAndGoBack (rig, before));
        rig.GoOn();
        rig.Run   (1);
        rig.Write (kLaterMark);

        Assert::AreEqual (kLaterMark,   rig.ReadDisk());
        Assert::AreEqual (kWrittenMark, rig.ReadFile (rig.GetPath (1)));
        Assert::AreEqual (kFirstMark,   rig.ReadFile (rig.GetPath (0)));
    }
};
