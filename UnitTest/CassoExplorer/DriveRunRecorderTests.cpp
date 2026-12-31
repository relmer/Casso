#include "Pch.h"

#include "../EhmTestHelper.h"
#include "DriveTestPagesFixture.h"
#include "CassoExplorer/Model/DiskAssignment.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRunRecorderTests
//
//  The disk of a saved run: its ID in the run, and its entry in the catalog.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveRunRecorderTests)
{
public:

    static constexpr const char  * kDiskA = "A1B2C3D4E5F60718293A4B5C6D7E8F90";
    static constexpr const char  * kDiskB = "0102030405060708090A0B0C0D0E0F10";


    //  A run of `kind` on the disk. A verify of the fixtures has a failed
    //  sector, and a speed test isn't part of a diagnosis.
    static void  Record (DriveTestPagesFixture & fixture, const std::string & diskId, const std::string & now, DriveTestKind kind = DriveTestKind::Speed)
    {
        DriveTestPageModel          model      = kind == DriveTestKind::Speed ? DriveRunFixtures::MakeSpeed (DriveRunFixtures::End::Complete) : DriveRunFixtures::MakeVerify (DriveRunFixtures::End::Complete);
        std::vector<DiagnosticRun>  saved;
        size_t                      unreadable = 0;



        model.SetDiskId (diskId);

        AssertSucceeded (fixture.recorder.Record (DriveTestPagesFixture::kLink, kind, model, now, fixture.driveId));
        AssertSucceeded (fixture.store.ListRuns (fixture.driveId, saved, unreadable));

        fixture.runs[fixture.driveId] = saved;
    }


    TEST_METHOD (Run_HasItsDisksId_AndTheDiskHasALabel)
    {
        DriveTestPagesFixture            fixture;
        const std::vector<TestDisk>    & disks = fixture.store.GetCatalog().disks;



        Record (fixture, kDiskA, "2026-12-12T10:00:00Z");
        Record (fixture, kDiskB, "2026-12-12T11:00:00Z");
        Record (fixture, kDiskA, "2026-12-12T12:00:00Z");

        Assert::AreEqual ((size_t) 2, disks.size(), L"a disk is added once");
        Assert::AreEqual (std::string (kDiskA), disks[0].id);
        Assert::AreEqual (std::string ("Scratch disk 1"), disks[0].label);
        Assert::AreEqual (std::string ("Scratch disk 2"), disks[1].label);

        for (const DiagnosticRun & run : fixture.runs[fixture.driveId])
        {
            Assert::AreEqual (std::string (run.timestamp == "2026-12-12T11:00:00Z" ? kDiskB : kDiskA), run.diskId, L"the run's disk");
        }
    }


    //  The user typed a label for a new disk before the test wrote its ID.
    TEST_METHOD (RunOnADiskPickedForTheTest_HasItsLabel)
    {
        DriveTestPagesFixture            fixture;
        const std::vector<TestDisk>    & disks = fixture.store.GetCatalog().disks;
        std::string                      diskId;



        Assert::AreEqual (std::string ("Scratch disk 1"), DiskAssignment::GetNextLabel (fixture.store.GetCatalog()));

        AssertSucceeded (DiskAssignment::FindOrAdd (fixture.store, { "", "Red label", DiskSide::B }, diskId));
        Record (fixture, diskId, "2026-12-12T10:00:00Z");

        Assert::AreEqual ((size_t) 1, disks.size(), L"the run doesn't add another disk");
        Assert::AreEqual (std::string ("Red label"), disks[0].label);
        Assert::IsTrue   (disks[0].side == DiskSide::B, L"the side");
        Assert::IsFalse  (disks[0].isByName, L"the test wrote its ID");
    }


    TEST_METHOD (RunOnADiskWithNoId_AddsNoDisk)
    {
        DriveTestPagesFixture  fixture;



        Record (fixture, "", "2026-12-12T10:00:00Z");

        Assert::IsTrue (fixture.store.GetCatalog().disks.empty(), L"no disk");
    }
};
