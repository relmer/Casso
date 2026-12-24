#include "Pch.h"

#include "../EhmTestHelper.h"
#include "DriveTestPagesFixture.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRunRecorderTests
//
//  The disk of a saved run: its ID in the run, its entry in the catalog, and
//  the last disk of a drive.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveRunRecorderTests)
{
public:

    static constexpr const char  * kDiskA = "A1B2C3D4E5F60718293A4B5C6D7E8F90";
    static constexpr const char  * kDiskB = "0102030405060708090A0B0C0D0E0F10";


    static void  Record (DriveTestPagesFixture & fixture, const std::string & diskId, const std::string & now)
    {
        DriveTestPageModel          model      = DriveRunFixtures::MakeVerify (DriveRunFixtures::End::Complete);
        std::vector<DiagnosticRun>  saved;
        size_t                      unreadable = 0;



        model.SetDiskId (diskId);

        AssertSucceeded (fixture.recorder.Record (DriveTestPagesFixture::kLink, DriveTestKind::Verify, model, now, fixture.driveId));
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


    TEST_METHOD (RunOnADiskWithNoId_AddsNoDisk)
    {
        DriveTestPagesFixture  fixture;



        Record (fixture, "", "2026-12-12T10:00:00Z");

        Assert::IsTrue (fixture.store.GetCatalog().disks.empty(), L"no disk");
        Assert::IsTrue (fixture.recorder.FindLastDisk (DriveTestPagesFixture::kLink, DriveRunFixtures::kSecondDrive, fixture.runs).id.empty(), L"no last disk");
    }


    TEST_METHOD (LastDisk_IsTheNewestRunsDisk)
    {
        DriveTestPagesFixture  fixture;
        KnownDisk              last;



        Record (fixture, kDiskA, "2026-12-12T12:00:00Z");
        Record (fixture, kDiskB, "2026-12-12T11:00:00Z");
        Record (fixture, "",     "2026-12-12T13:00:00Z");

        last = fixture.recorder.FindLastDisk (DriveTestPagesFixture::kLink, DriveRunFixtures::kSecondDrive, fixture.runs);

        Assert::AreEqual (std::string (kDiskA), last.id, L"the newest run that has a disk");
        Assert::AreEqual (std::string ("Scratch disk 1"), last.label);

        Assert::IsTrue (fixture.recorder.FindLastDisk (DriveTestPagesFixture::kLink, 1, fixture.runs).id.empty(), L"another drive");
        Assert::IsTrue (fixture.recorder.FindLastDisk ("Other", DriveRunFixtures::kSecondDrive, fixture.runs).id.empty(), L"another link");
    }
};
