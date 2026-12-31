#include "Pch.h"

#include "../HResultAssert.h"
#include "../CassoLink/Diagnostics/DiskRunFixtures.h"
#include "../CassoLink/Diagnostics/FakeRecoveryLink.h"
#include "DriveTestPagesFixture.h"
#include "DriveTestWalkAsserts.h"
#include "FakeDriveTestHost.h"
#include "CassoExplorer/Model/CauseChecklist.h"
#include "CassoExplorer/Model/DiskPageModel.h"
#include "CassoExplorer/Model/ReadTestDrives.h"
#include "CassoExplorer/Model/ReadTestRun.h"
#include "CassoExplorer/Window/CauseChecklistPage.h"
#include "CassoExplorer/Window/RunPage.h"
#include "CassoLink/Diagnostics/DiskDiagnosisText.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklistTests
//
//  The steps and the verdict of a drive's checklist and of a disk's, from saved
//  runs built in memory, and the page's keyboard walk.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CauseChecklistTests)
{
public:

    using Fixture = DiskRunFixtures;
    using Place   = Fixture::Place;
    using State   = CauseStepState;

    static constexpr const char  * kV = Fixture::kDriveV;
    static constexpr const char  * kW = Fixture::kDriveW;
    static constexpr const char  * kA = Fixture::kDiskA;
    static constexpr const char  * kB = Fixture::kDiskB;
    static constexpr const char  * kC = Fixture::kDiskC;

    static constexpr RECT  kContent = { 0, 0, 900, 700 };


    static std::vector<Place>  GetSpot() { return { { 20, 4 } }; }
    static std::vector<Place>  GetOther() { return { { 5, 11 } }; }


    static DiagnosticCatalogData  MakeCatalog()
    {
        DiagnosticCatalogData  catalog;



        for (auto [id, label] : { std::pair (kV, "Doug's drive"), std::pair (kW, "Built-in") })
        {
            Drive  drive;

            drive.id    = id;
            drive.label = label;
            catalog.drives.push_back (drive);
        }

        for (auto [id, label] : { std::pair (kA, "Disk A"), std::pair (kB, "Disk B"), std::pair (kC, "Disk C") })
        {
            TestDisk  disk;

            disk.id    = id;
            disk.label = label;
            catalog.disks.push_back (disk);
        }

        return catalog;
    }


    static std::vector<CauseDrive>  MakeDrives (bool hasSecond = true)
    {
        std::vector<CauseDrive>  drives = { { kV, "Home", true } };



        if (hasSecond)
        {
            drives.push_back ({ kW, "Home", true });
        }

        return drives;
    }


    static CauseChecklist  MakeFor (const CauseTopic & topic, const Fixture & runs, bool hasSecond = true)
    {
        CauseChecklist         list;
        DiagnosticCatalogData  catalog = MakeCatalog();



        list.Set (topic, catalog, runs.runs, MakeDrives (hasSecond));

        return list;
    }


    static CauseChecklist  ForDrive (const Fixture & runs, bool hasSecond = true) { return MakeFor ({ CauseSubject::Drive, kV, "", false }, runs, hasSecond); }
    static CauseChecklist  ForDisk  (const Fixture & runs, bool hasSecond = true) { return MakeFor ({ CauseSubject::Disk,  "", kA, false }, runs, hasSecond); }


    static void  AssertSteps (const std::vector<std::pair<State, std::wstring>> & expected, const CauseChecklist & list)
    {
        for (size_t index = 0; index < (std::min) (expected.size(), list.GetSteps().size()); index++)
        {
            Assert::AreEqual (expected[index].second, list.GetSteps()[index].text);
            Assert::IsTrue   (expected[index].first == list.GetSteps()[index].state, expected[index].second.c_str());
        }

        Assert::AreEqual (expected.size(), list.GetSteps().size());
    }


    TEST_METHOD (Drive_AfterOneFailure_TestsAnotherDiskThere_ThenTheDiskInAnotherDrive)
    {
        Fixture  runs;



        runs.Add (kV, kA, GetSpot());

        AssertSteps ({ { State::Failed, L"Disk A failed in Doug's drive" },
                       { State::Next,   L"Test a different scratch disk in Doug's drive" },
                       { State::Later,  L"Test Disk A in Built-in" } }, ForDrive (runs));

        Assert::AreEqual (std::wstring (L"Is this drive bad?"), ForDrive (runs).GetHeading());
        Assert::IsTrue   (ForDrive (runs).GetSteps()[1].canStart);
        Assert::AreEqual (std::string (kV), ForDrive (runs).GetSteps()[1].driveId);
    }


    TEST_METHOD (Disk_AfterOneFailure_TestsTheDiskInAnotherDriveFirst)
    {
        Fixture  runs;



        runs.Add (kV, kA, GetSpot());

        AssertSteps ({ { State::Failed, L"Disk A failed in Doug's drive" },
                       { State::Next,   L"Test Disk A in Built-in" } }, ForDisk (runs));

        Assert::AreEqual (std::wstring (L"Is this disk bad?"), ForDisk (runs).GetHeading());
        Assert::AreEqual (std::string (kW), ForDisk (runs).GetSteps()[1].driveId);
        Assert::AreEqual (std::string (kA), ForDisk (runs).GetSteps()[1].diskId);
    }


    TEST_METHOD (DiskPassesInAnotherDrive_TheDiskIsFine_AndTheDriveIsNext)
    {
        Fixture  runs;



        runs.Add (kV, kA, GetSpot());
        runs.Add (kW, kA);

        AssertSteps ({ { State::Failed, L"Disk A failed in Doug's drive" },
                       { State::Passed, L"Disk A passed in Built-in" } }, ForDisk (runs));

        Assert::AreEqual (std::wstring (L"This disk is fine"), ForDisk (runs).GetHeading());
        Assert::IsTrue   (ForDisk (runs).GetOther().has_value());
        Assert::IsTrue   (*ForDisk (runs).GetOther() == CauseTopic { CauseSubject::Drive, kV, kA, false });
        Assert::AreEqual (std::wstring (L"Check Doug's drive"), ForDisk (runs).GetOtherText());

        AssertSteps ({ { State::Failed, L"Disk A failed in Doug's drive" },
                       { State::Passed, L"Disk A passed in Built-in" },
                       { State::Next,   L"Test a different scratch disk in Doug's drive" } }, ForDrive (runs));
    }


    TEST_METHOD (DisksThatPassInAnotherDrive_TheDriveIsBad_AndTheStepsAreItsRepair)
    {
        Fixture  runs;



        runs.Add (kV, kA, GetSpot());
        runs.Add (kV, kB, GetOther());
        runs.Add (kW, kA);
        runs.Add (kW, kB);

        Assert::AreEqual (std::wstring (L"This drive is bad"), ForDrive (runs).GetHeading());
        Assert::IsTrue   (ForDrive (runs).GetHealth() == DriveHealth::Bad);
        Assert::AreEqual (std::wstring (L"Repair steps"),   std::wstring (CauseChecklist::GetOpenText (runs.runs, { CauseSubject::Drive, kV, "", false })));
        Assert::AreEqual (std::wstring (L"Find the cause"), std::wstring (CauseChecklist::GetOpenText (runs.runs, { CauseSubject::Drive, kW, "", false })));

        AssertSteps ({ { State::Failed, L"Disk A failed in Doug's drive" },
                       { State::Failed, L"Disk B failed in Doug's drive" },
                       { State::Passed, L"Disk A passed in Built-in" },
                       { State::Passed, L"Disk B passed in Built-in" },
                       { State::Next,   L"Clean the drive's head, then test a scratch disk in Doug's drive" },
                       { State::Later,  L"Test a different scratch disk in Doug's drive" } }, ForDrive (runs));

        runs.Add (kV, kA);

        Assert::AreEqual (std::wstring (L"This drive is bad"), ForDrive (runs).GetHeading(), L"after one disk passes");
        Assert::IsTrue   (ForDrive (runs).GetSteps().back().state == State::Next);
        Assert::AreEqual (std::wstring (L"Test a different scratch disk in Doug's drive"), ForDrive (runs).GetSteps().back().text);

        runs.Add (kV, kB);

        Assert::AreEqual (std::wstring (L"This drive is fine"), ForDrive (runs).GetHeading(), L"after two disks pass");
    }


    TEST_METHOD (DiskFailsInTwoDrives_InTheSamePlaces_IsBad)
    {
        Fixture  runs;



        runs.Add (kV, kA, GetSpot());
        runs.Add (kW, kA, GetSpot());

        AssertSteps ({ { State::Failed, L"Disk A failed in Doug's drive" },
                       { State::Failed, L"Disk A failed in Built-in" } }, ForDisk (runs));

        Assert::AreEqual (std::wstring (L"This disk is bad"), ForDisk (runs).GetHeading());
        Assert::AreEqual (std::wstring (L"This drive is fine"), ForDrive (runs).GetHeading());
        Assert::IsTrue   (ForDrive (runs).GetOther().has_value());
    }


    TEST_METHOD (DiskFailsInTwoDrives_InOtherPlaces_IsLikelyBad_UntilAnotherDiskPasses)
    {
        Fixture  runs;



        runs.Add (kV, kA, GetSpot());
        runs.Add (kW, kA, GetOther());

        Assert::AreEqual (std::wstring (L"This disk is probably bad"), ForDisk (runs).GetHeading());
        Assert::AreEqual (std::wstring (L"Test a different scratch disk in Built-in"), ForDisk (runs).GetSteps().back().text);

        runs.Add (kW, kB);

        Assert::AreEqual (std::wstring (L"This disk is bad"), ForDisk (runs).GetHeading());
    }


    TEST_METHOD (OneDrive_TheDiskChecklistComparesTwoDisksInIt)
    {
        Fixture  runs;



        runs.Add (kV, kA, GetSpot());

        AssertSteps ({ { State::Failed, L"Disk A failed in Doug's drive" },
                       { State::Next,   L"Test a different scratch disk in Doug's drive" },
                       { State::Later,  L"Test Disk A in Doug's drive again" } }, ForDisk (runs, false));

        runs.Add (kV, kB);

        AssertSteps ({ { State::Failed, L"Disk A failed in Doug's drive" },
                       { State::Passed, L"Disk B passed in Doug's drive" },
                       { State::Next,   L"Test Disk A in Doug's drive again" } }, ForDisk (runs, false));

        runs.Add (kV, kA, GetSpot());

        Assert::AreEqual (std::wstring (L"This disk is bad"), ForDisk (runs, false).GetHeading());
    }


    TEST_METHOD (OneDrive_TwoDisksFail_TheDriveIsLikelyBad_AndItsHeadIsCleaned)
    {
        Fixture         runs;
        CauseChecklist  list;



        runs.Add (kV, kA, GetSpot());
        runs.Add (kV, kB, GetOther());

        list = ForDrive (runs, false);

        Assert::AreEqual (std::wstring (L"This drive is probably bad"), list.GetHeading());

        AssertSteps ({ { State::Failed, L"Disk A failed in Doug's drive" },
                       { State::Failed, L"Disk B failed in Doug's drive" },
                       { State::Later,  L"Connect another drive, then test Disk B in it" },
                       { State::Next,   L"Clean the drive's head, then test a scratch disk in Doug's drive" } }, list);

        Assert::IsTrue (list.GetSteps()[2].driveId.empty());
    }


    TEST_METHOD (Drive_WhenAnotherDiskPassed_IsProbablyFine)
    {
        Fixture  runs;



        runs.Add (kV, kA, GetSpot());
        runs.Add (kV, kB);

        Assert::AreEqual (std::wstring (L"This drive is probably fine"), ForDrive (runs).GetHeading());
        Assert::IsTrue   (*ForDrive (runs).GetOther() == CauseTopic { CauseSubject::Disk, "", kA, false });
    }


    TEST_METHOD (DriveThatIsntConnected_HasStepsThatCantStart)
    {
        Fixture                runs;
        CauseChecklist         list;
        DiagnosticCatalogData  catalog = MakeCatalog();



        runs.Add (kV, kA, GetSpot());

        list.Set ({ CauseSubject::Drive, kV, "", false }, catalog, runs.runs, {});

        Assert::AreEqual (std::wstring (CauseChecklist::kConnectText), list.GetBlockedText());
        Assert::IsFalse  (list.GetSteps()[1].canStart);

        list.Set ({ CauseSubject::Drive, kV, "", false }, catalog, runs.runs, { { kV, "Home", false } });

        Assert::AreEqual (std::wstring (CauseChecklist::kBusyText), list.GetBlockedText());
        Assert::IsFalse  (list.GetSteps()[1].canStart);
    }


    TEST_METHOD (FindTopic_IsForARunThatFailed)
    {
        Fixture                    runs;
        std::string                failed = runs.Add (kV, kA, GetSpot());
        std::string                passed = runs.Add (kV, kB);
        std::optional<CauseTopic>  drive  = CauseChecklist::FindTopic (runs.runs, failed, false);
        std::optional<CauseTopic>  disk   = CauseChecklist::FindTopic (runs.runs, failed, true);



        Assert::IsTrue  (drive.has_value() && *drive == CauseTopic { CauseSubject::Drive, kV, kA, false });
        Assert::IsTrue  (disk.has_value()  && *disk  == CauseTopic { CauseSubject::Disk,  "", kA, false });
        Assert::IsFalse (CauseChecklist::FindTopic (runs.runs, passed, false).has_value());
    }


    //  A read test of each disk, saved in the store.
    struct ReadRig
    {
        DriveTestPagesFixture  fixture;
        FakeDriveTestHost      host;

        std::string  Read (Byte driveNumber, const std::string & diskId, bool hasErrors)
        {
            ReadTestRun               run;
            FakeRecoveryLink          link;
            DiagnosticRun             saved;
            ReadTestDrives::DriveRef  drive;
            std::string               driveId;
            size_t                    unreadable = 0;



            Assert::IsTrue (ReadTestDrives::TryFind (fixture.store.GetCatalog(), fixture.connections, fixture.FindDriveAt (DrivePositionKind::Slot, driveNumber), drive));

            if (hasErrors)
            {
                link.failures[{ 28, 3 }] = FakeRecoveryLink::kNeverReads;
            }

            run.SetDrive (drive.drive);
            run.Start();
            AssertSucceeded (run.RunTest (link));
            Assert::IsTrue  (run.Refresh());
            AssertSucceeded (run.BuildRun (fixture.kNow, saved));

            saved.diskId       = diskId;
            saved.isDiskPicked = true;

            AssertSucceeded (fixture.recorder.RecordRun (fixture.kLink, driveNumber, saved, driveId));
            AssertSucceeded (fixture.store.ListRuns (driveId, fixture.runs[driveId], unreadable));

            return saved.id;
        }
    };


    //  A read of disk A in Doug's drive, with no standard data on track 1 when
    //  `isProtected` is set, and otherwise with one unreadable sector there.
    static void  AddRead (Fixture & runs, const char * timestamp, bool isProtected)
    {
        ReadTestData      data;
        DiagnosticRun     run;
        DiagnosticReport  report;



        data.status = DiagnosticStatus::Complete;

        for (int track = 0; track < ReadTestData::kTrackCount; track++)
        {
            for (int sector = 0; sector < ReadTestData::kSectorsPerTrack; sector++)
            {
                bool    isError = track == 1 && (isProtected || sector == 0);
                size_t  index   = ReadTestData::GetIndex (track, sector);

                data.classes[index] = isError ? ReadClass::Unreadable : ReadClass::Good;
                data.noData[index]  = isError && isProtected;
            }
        }

        report.testId = ReadTestData::kTestId;
        report.status = DiagnosticStatus::Complete;
        data.Encode (report.results);

        run.id        = timestamp;
        run.timestamp = timestamp;
        run.status    = DiagnosticStatus::Complete;
        run.driveId   = kV;
        run.diskId    = kA;
        run.reports.push_back (report);

        runs.runs[kV].push_back (run);
    }


    static DiskPageModel  MakeDiskPage (const Fixture & runs)
    {
        DiskPageModel          page;
        DiagnosticCatalogData  catalog = MakeCatalog();
        DriveTestSelection     selection;



        selection.kind   = DriveTestNodeKind::Disk;
        selection.diskId = kA;

        page.Set (catalog, runs.runs, selection);

        return page;
    }


    TEST_METHOD (DiskPage_WithNoReadTest_HasTheVerdictOfTheWriteTests)
    {
        Fixture  runs;



        runs.Add (kV, kA, GetSpot());

        Assert::AreEqual (std::wstring (L"Is this disk bad?"),              MakeDiskPage (runs).GetHeading());
        Assert::AreEqual (std::wstring (L"Disk A failed in Doug's drive."), MakeDiskPage (runs).GetDetail());
        Assert::AreEqual (std::wstring (L"Find the cause"),                 MakeDiskPage (runs).GetCauseText());
        Assert::IsTrue   (MakeDiskPage (runs).GetHealth() == DriveHealth::Warning);

        runs.Add (kW, kA);

        Assert::AreEqual (std::wstring (L"This disk is fine"), MakeDiskPage (runs).GetHeading());
        Assert::AreEqual (std::wstring (L"It failed in Doug's drive but passed in Built-in, so check Doug's drive next."), MakeDiskPage (runs).GetDetail());
        Assert::AreEqual (std::wstring (L"Check Doug's drive"), MakeDiskPage (runs).GetCauseText());

        runs.Add (kV, kB, GetOther());
        runs.Add (kW, kB);

        Assert::AreEqual (std::wstring (L"This disk is fine"), MakeDiskPage (runs).GetHeading());
        Assert::AreEqual (std::wstring (L"It failed in Doug's drive, but that drive is bad. It passed in Built-in."), MakeDiskPage (runs).GetDetail());
        Assert::IsFalse  (MakeDiskPage (runs).GetCause().has_value(), L"the cause is known");
        Assert::IsTrue   (MakeDiskPage (runs).GetHealth() == DriveHealth::Good);
    }


    TEST_METHOD (DiskPage_OfADiskThatPassed_HasNoButton)
    {
        Fixture  runs;



        runs.Add (kV, kA);

        Assert::AreEqual (std::wstring (L"This disk is fine"), MakeDiskPage (runs).GetHeading());
        Assert::IsFalse  (MakeDiskPage (runs).GetCause().has_value());
    }


    TEST_METHOD (DiskPage_WithErrorsOnlyOnProtectedTracks_HasNoButton)
    {
        Fixture  runs;



        AddRead (runs, "2026-12-01T01:00:00Z", false);

        Assert::IsTrue  (MakeDiskPage (runs).GetCause().has_value(), L"an unreadable sector");

        AddRead (runs, "2026-12-01T02:00:00Z", true);

        Assert::AreEqual (std::wstring (L"This disk may be copy-protected"), MakeDiskPage (runs).GetHeading());
        Assert::IsTrue   (MakeDiskPage (runs).GetHealth() == DriveHealth::Untested);
        Assert::IsFalse  (MakeDiskPage (runs).GetCause().has_value());
    }


    TEST_METHOD (DrivesWithTheSameName_HaveTheirComputersInTheSteps)
    {
        DiagnosticCatalogData  catalog = MakeCatalog();



        for (auto [id, label] : { std::pair ("c1", "Apple //c"), std::pair ("c2", "Apple //e") })
        {
            Computer  computer;

            computer.id    = id;
            computer.label = label;
            catalog.computers.push_back (computer);
        }

        catalog.drives[0].computerId = "c1";
        catalog.drives[1].computerId = "c2";

        Assert::AreEqual (std::string ("Built-in"), DiskDiagnosisText::GetUniqueDriveLabel (catalog, kW));

        catalog.drives[0].label = "Built-in";

        Assert::AreEqual (std::string ("Built-in on Apple //c"), DiskDiagnosisText::GetUniqueDriveLabel (catalog, kV));
        Assert::AreEqual (std::string ("Built-in on Apple //e"), DiskDiagnosisText::GetUniqueDriveLabel (catalog, kW));
    }


    TEST_METHOD (ReadTestsChecklist_NeverTestsWithAWrite)
    {
        ReadRig                    rig;
        CauseChecklist             list;
        std::vector<CauseDrive>    drives;
        std::string                runId;
        std::optional<CauseTopic>  topic;



        AssertSucceeded (rig.fixture.store.AddDiskByName (kA, "Boot disk", DiskSide::A));

        runId = rig.Read (1, kA, true);

        for (const ReadTestDrives::DriveRef & each : ReadTestDrives::ListAll (rig.fixture.store.GetCatalog(), rig.fixture.connections))
        {
            drives.push_back ({ each.id, each.link, true });
        }

        for (bool isDisk : { false, true })
        {
            topic = CauseChecklist::FindTopic (rig.fixture.runs, runId, isDisk);

            Assert::IsTrue (topic.has_value() && topic->isReadOnly);

            list.Set (topic.value_or (CauseTopic()), rig.fixture.store.GetCatalog(), rig.fixture.runs, drives);

            Assert::IsTrue (list.GetSteps().size() > 1);

            for (const CauseStep & step : list.GetSteps())
            {
                Assert::IsTrue (step.text.find (L"scratch")     == std::wstring::npos);
                Assert::IsTrue (step.promptText.find (L"erase") == std::wstring::npos);
                Assert::IsTrue (step.IsDone() || step.promptText.find (L"doesn't write to the disk") != std::wstring::npos);
            }
        }

        rig.Read (2, kA, true);

        list.Set ({ CauseSubject::Disk, "", kA, true }, rig.fixture.store.GetCatalog(), rig.fixture.runs, drives);

        Assert::AreEqual (std::wstring (L"This disk is bad"), list.GetHeading());
    }


    TEST_METHOD (Page_VisitsEveryStartButton_AndStartsTheStep)
    {
        ReadRig                 rig;
        CauseChecklistPage      page (rig.host, rig.fixture.services);
        std::vector<CauseStep>  started;



        AssertSucceeded (rig.fixture.store.AddDiskByName (kA, "Boot disk", DiskSide::A));
        rig.Read (1, kA, true);

        page.SetOnStart ([&started] (const CauseTopic &, const CauseStep & step) { started.push_back (step); });
        page.Create();
        page.Open   ({ CauseSubject::Drive, rig.fixture.FindDriveAt (DrivePositionKind::Slot, 1), kA, true });
        page.Layout (kContent);

        DriveTestWalkAsserts::AssertPageWalk   (page, L"Checklist");
        DriveTestWalkAsserts::AssertWindowWalk (page, true, false, L"Checklist");

        Assert::IsNull (page.GetStartButton (0), L"a step that is done");

        page.GetStartButton (1)->Click();
        Assert::AreEqual<size_t> (0, started.size(), L"the step starts at ApplyPending");

        page.ApplyPending();
        Assert::AreEqual<size_t> (1, started.size());
        Assert::IsTrue (started[0].state == State::Next);
    }


    TEST_METHOD (RunPage_OfARunThatFailed_OpensTheChecklistOfItsRow)
    {
        ReadRig                  rig;
        RunPage                  page (rig.host, rig.fixture.services);
        std::vector<CauseTopic>  opened;
        std::string              driveId = rig.fixture.FindDriveAt (DrivePositionKind::Slot, 1);
        std::string              runId;



        AssertSucceeded (rig.fixture.store.AddDiskByName (kA, "Boot disk", DiskSide::A));
        runId = rig.Read (1, kA, true);

        rig.fixture.services.openCause = [&opened] (const CauseTopic & topic) { opened.push_back (topic); };

        page.Create();

        for (bool isOfDisk : { false, true })
        {
            page.Open   (driveId, runId, isOfDisk);
            page.Layout (kContent);
            DriveTestWalkAsserts::AssertPageWalk (page, L"Failed run");

            Assert::IsNotNull (page.GetCauseButton());
            page.GetCauseButton()->Click();
            page.ApplyPending();
        }

        Assert::AreEqual<size_t> (2, opened.size());
        Assert::IsTrue (opened[0].subject == CauseSubject::Drive);
        Assert::IsTrue (opened[1].subject == CauseSubject::Disk);

        runId = rig.Read (1, kB, false);
        page.Open (driveId, runId);
        Assert::IsNull (page.GetCauseButton(), L"a run that passed");
    }
};
