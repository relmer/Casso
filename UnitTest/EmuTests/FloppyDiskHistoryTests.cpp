#include "Pch.h"

#include "Devices/Disk/FloppyDiskHistory.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FloppyDiskHistoryTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FloppyDiskHistoryTests)
{
public:

    TEST_METHOD (NoCandidateBeforeASecondDisk)
    {
        FloppyDiskHistory  history;



        Assert::AreEqual (std::string(), history.GetSwapCandidate (6, 0, "C:\\A.dsk"));

        history.Observe (6, 0, "C:\\A.dsk");

        Assert::AreEqual (std::string(), history.GetSwapCandidate (6, 0, "C:\\A.dsk"));
    }


    TEST_METHOD (InsertingBOffersA)
    {
        FloppyDiskHistory  history;



        history.Observe (6, 0, "C:\\A.dsk");
        history.Observe (6, 0, "C:\\B.dsk");

        Assert::AreEqual (std::string ("C:\\A.dsk"), history.GetSwapCandidate (6, 0, "C:\\B.dsk"));
    }


    TEST_METHOD (SwappingBackOffersB)
    {
        FloppyDiskHistory  history;



        history.Observe (6, 0, "C:\\A.dsk");
        history.Observe (6, 0, "C:\\B.dsk");
        history.Observe (6, 0, "C:\\A.dsk");

        Assert::AreEqual (std::string ("C:\\B.dsk"), history.GetSwapCandidate (6, 0, "C:\\A.dsk"));
    }


    TEST_METHOD (EjectAndInsertCountsAsASwap)
    {
        FloppyDiskHistory  history;



        history.Observe (6, 0, "C:\\A.dsk");
        history.Observe (6, 0, std::string());
        history.Observe (6, 0, "C:\\B.dsk");

        Assert::AreEqual (std::string ("C:\\A.dsk"), history.GetSwapCandidate (6, 0, "C:\\B.dsk"));
    }


    TEST_METHOD (AnEmptyDriveOffersItsLastDisk)
    {
        FloppyDiskHistory  history;



        history.Observe (6, 0, "C:\\A.dsk");
        history.Observe (6, 0, "C:\\B.dsk");

        Assert::AreEqual (std::string ("C:\\B.dsk"), history.GetSwapCandidate (6, 0, std::string()));
    }


    TEST_METHOD (RemountingTheSameDiskChangesNothing)
    {
        FloppyDiskHistory  history;



        history.Observe (6, 0, "C:\\A.dsk");
        history.Observe (6, 0, "C:\\B.dsk");
        history.Observe (6, 0, "c:\\b.DSK");

        Assert::AreEqual (std::string ("C:\\A.dsk"), history.GetSwapCandidate (6, 0, "C:\\B.dsk"));
    }


    TEST_METHOD (DrivesAreTrackedApart)
    {
        FloppyDiskHistory  history;



        history.Observe (6, 0, "C:\\A.dsk");
        history.Observe (6, 0, "C:\\B.dsk");
        history.Observe (5, 0, "C:\\C.po");

        Assert::AreEqual (std::string ("C:\\A.dsk"), history.GetSwapCandidate (6, 0, "C:\\B.dsk"));
        Assert::AreEqual (std::string(),               history.GetSwapCandidate (5, 0, "C:\\C.po"));
        Assert::AreEqual (std::string(),               history.GetSwapCandidate (6, 1, "C:\\B.dsk"));
    }
};
