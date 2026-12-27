#include "Pch.h"

#include "../EhmTestHelper.h"
#include "DriveTestPagesFixture.h"
#include "CassoLink/Diagnostics/ReadTestData.h"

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


    static ReadTestData  MakeRead (Word seed)
    {
        constexpr size_t  kUsedSectors = 200;
        ReadTestData      data;



        data.status = DiagnosticStatus::Complete;
        data.classes.fill (ReadClass::Good);

        for (size_t at = 0; at < kUsedSectors; at++)
        {
            data.checksums[at] = (Word) (seed + at);
        }

        return data;
    }


    static DiagnosticRun  MakeReadRun (const std::string & diskId, const std::string & timestamp, const ReadTestData & data)
    {
        DiagnosticRun     run;
        DiagnosticReport  report;



        report.testId = ReadTestData::kTestId;
        report.status = DiagnosticStatus::Complete;
        data.Encode (report.results);

        run.id        = timestamp;
        run.timestamp = timestamp;
        run.diskId    = diskId;
        run.reports.push_back (report);

        return run;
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


    //  A read of a disk with no ID, after a read of disk A.
    TEST_METHOD (LastDisk_IsNone_AfterAReadOfAnotherDisk)
    {
        DriveTestPagesFixture  fixture;
        ReadTestData           diskA = MakeRead (1000);
        ReadTestData           other = MakeRead (5000);



        Record (fixture, kDiskA, "2026-12-12T10:00:00Z");

        fixture.runs[fixture.driveId].push_back (MakeReadRun (kDiskA, "2026-12-12T11:00:00Z", diskA));
        fixture.runs[fixture.driveId].push_back (MakeReadRun ("",     "2026-12-12T12:00:00Z", diskA));
        Assert::AreEqual (std::string (kDiskA), fixture.recorder.FindLastDisk (DriveTestPagesFixture::kLink, DriveRunFixtures::kSecondDrive, fixture.runs).id, L"the same data");

        fixture.runs[fixture.driveId].push_back (MakeReadRun ("", "2026-12-12T13:00:00Z", other));
        Assert::IsTrue (fixture.recorder.FindLastDisk (DriveTestPagesFixture::kLink, DriveRunFixtures::kSecondDrive, fixture.runs).id.empty(), L"other data");

        fixture.runs[fixture.driveId].push_back (MakeReadRun (kDiskA, "2026-12-12T14:00:00Z", diskA));
        Assert::AreEqual (std::string (kDiskA), fixture.recorder.FindLastDisk (DriveTestPagesFixture::kLink, DriveRunFixtures::kSecondDrive, fixture.runs).id, L"disk A again");
    }


    //  Two disks failed the same way in drive 2, so one of them is to be
    //  tested in the other drive.
    TEST_METHOD (LastDisk_IsTheOneTheDiagnosisRequests)
    {
        DriveTestPagesFixture  fixture;
        KnownDisk              last;



        Record (fixture, kDiskA, "2026-12-12T11:00:00Z", DriveTestKind::Verify);
        Record (fixture, kDiskB, "2026-12-12T12:00:00Z", DriveTestKind::Verify);

        last = fixture.recorder.FindLastDisk (DriveTestPagesFixture::kLink, 1, fixture.runs);

        Assert::AreEqual (std::string (kDiskB), last.id, L"in the drive that has no runs");
    }
};
