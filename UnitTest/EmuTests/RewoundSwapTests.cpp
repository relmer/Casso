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

    TEST_METHOD (GoingOnAfterAnInsertWritesThe525InchDisk)          { CheckGoingOnAfterAnInsert (Drive::Floppy525); }
    TEST_METHOD (GoingOnAfterAnInsertWritesTheHardDisk)             { CheckGoingOnAfterAnInsert (Drive::HardDisk);  }
    TEST_METHOD (GoingOnAfterAnInsertWritesThe35InchDisk)           { CheckGoingOnAfterAnInsert (Drive::Floppy35);  }
    TEST_METHOD (GoingOnAfterAnInsertWritesTheWozDisk)              { CheckGoingOnAfterAnInsert (Drive::Woz35);     }

    TEST_METHOD (A525InchDiskEjectedInThePastIsSavedAsItIsThere)    { CheckEject (Drive::Floppy525); }
    TEST_METHOD (A35InchDiskEjectedInThePastIsSavedAsItIsThere)     { CheckEject (Drive::Floppy35);  }
    TEST_METHOD (AWozDiskEjectedInThePastIsSavedAsItIsThere)        { CheckEject (Drive::Woz35);     }

    TEST_METHOD (A525InchDiskEjectedBetweenWritesHasTheFirstOne)    { CheckEjectBetweenWrites (Drive::Floppy525); }
    TEST_METHOD (A35InchDiskEjectedBetweenWritesHasTheFirstOne)     { CheckEjectBetweenWrites (Drive::Floppy35);  }
    TEST_METHOD (AWozDiskEjectedBetweenWritesHasTheFirstOne)        { CheckEjectBetweenWrites (Drive::Woz35);     }


private:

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

        Assert::AreEqual (kFirstMark, rig.ReadFile (rig.GetPath (0)));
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

        Assert::AreEqual (kWrittenMark, rig.ReadFile (rig.GetPath (0)));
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


    //  The disk is in the drive at this point, so it is the live disk from here
    //  on.
    static void CheckGoingOnAfterAnInsert (Drive kind)
    {
        Rig       rig    (kind);
        uint64_t  before = 0;



        rig.Seek (InsertWriteAndGoBack (rig, before));
        rig.GoOn();
        rig.Run   (1);
        rig.Write (kLaterMark);

        Assert::AreEqual (rig.GetPath (1), rig.GetDrivePath());
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (1)), L"a later write is saved");
        Assert::AreEqual (kFirstMark, rig.ReadFile (rig.GetPath (0)));
    }
};
