#include "Pch.h"

#include "DiskRunFixtures.h"
#include "../../CassoExplorer/DriveRunFixtures.h"
#include "CassoExplorer/Model/ComputerPageModel.h"
#include "CassoExplorer/Model/DrivePageModel.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoExplorer/Model/DriveVerification.h"
#include "CassoLink/Diagnostics/DiskDiagnosisText.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/HealthReport.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosisHealthTests
//
//  The verdicts in a drive's health, on the pages, and in the health report,
//  and their text.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskDiagnosisHealthTests)
{
public:

    using Fixture = DiskRunFixtures;
    using Places  = std::vector<DiskRunFixtures::Place>;

    static constexpr const char  * kV      = Fixture::kDriveV;
    static constexpr const char  * kW      = Fixture::kDriveW;
    static constexpr const char  * kA      = Fixture::kDiskA;
    static constexpr const char  * kB      = Fixture::kDiskB;
    static constexpr const char  * kMadeAt = "2026-12-13T00:00:00Z";


    static DiagnosticCatalogData  MakeCatalog()
    {
        DiagnosticCatalogData  catalog;
        Computer               computer;
        Drive                  drive;



        computer.id    = "home";
        computer.label = "Home";

        catalog.computers.push_back (computer);

        drive.id         = kV;
        drive.label      = "Drive <V>";
        drive.kind       = DriveKind::DiskII;
        drive.computerId = computer.id;
        drive.isDetected = true;

        catalog.drives.push_back (drive);

        drive.id                    = kW;
        drive.label                 = "Drive W";
        drive.position.driveNumber += 1;

        catalog.drives.push_back (drive);

        catalog.disks.push_back ({ kA, "Red label",  false });
        catalog.disks.push_back ({ kB, "Blue label", true });

        return catalog;
    }


    //  The part of the report from `heading` to the next heading of its
    //  level or above.
    static std::string  GetPart (const std::string & html, const std::string & heading)
    {
        size_t  start = html.find (heading);
        size_t  end   = 0;



        Assert::AreNotEqual (std::string::npos, start, L"the heading");

        end = html.find ("<h", start + heading.size());

        return html.substr (start, end - start);
    }


    static bool  Contains (const std::string & text, const std::string & part)
    {
        return text.find (part) != std::string::npos;
    }


    static DriveHealth  GetVerifyTile (const Fixture & runs)
    {
        DiagnosticCatalogData  catalog = MakeCatalog();
        DrivePageModel         page;



        page.Set (catalog.drives[0], &catalog.computers[0], true, runs.runs.at (kV), DriveRunState::Idle, runs.Compare());

        for (const DriveCheckTile & tile : page.GetTiles())
        {
            if (tile.check == DriveCheck::ReadWrite)
            {
                return tile.health;
            }
        }

        return DriveHealth::Untested;
    }


    //  The drive's result is the second disk's pass, which is older than the
    //  bad disk's last failure.
    TEST_METHOD (BadDisksFailures_DontLowerTheDrivesHealth)
    {
        Fixture                runs;
        DiagnosticCatalogData  catalog = MakeCatalog();
        ComputerPageModel      computer;



        runs.Add (kV, kA, { { 17, 4 } });

        Assert::IsTrue (DriveHealth::Warning == DriveTestTreeModel::GetDriveHealth (catalog.drives[0], runs.runs[kV], runs.Compare()), L"one failing disk");

        runs.Add (kV, kB);
        runs.Add (kV, kA, { { 17, 6 } });

        Assert::IsTrue (DriveHealth::Good == DriveTestTreeModel::GetDriveHealth (catalog.drives[0], runs.runs[kV], runs.Compare()), L"the drive, once the disk is bad");
        Assert::IsTrue (DriveHealth::Good == GetVerifyTile (runs), L"the drive page's tile");

        computer.Set (catalog, "home", "COM3", {}, runs.runs);

        Assert::IsTrue (DriveHealth::Good == computer.GetRows()[0].health, L"the computer page's row");
        Assert::AreEqual (DriveTestTreeModel::GetStatusDot (DriveHealth::Good), DriveTestTreeModel::Build (catalog, {}, runs.runs)[0].children[0].statusDot, L"the tree's dot");
    }


    TEST_METHOD (DrivesVerdict_IsInItsHealth)
    {
        Fixture  runs;
        Drive    drive = MakeCatalog().drives[0];



        runs.Add (kV, kA, { { 5, 1 } }, FailureCause::Drive);
        runs.Add (kV, kB, { { 9, 2 } }, FailureCause::Drive);

        Assert::IsTrue (DriveHealth::Warning == DriveTestTreeModel::GetDriveHealth (drive, runs.runs[kV], runs.Compare()), L"likely bad");

        runs.Add (kW, kB);

        Assert::IsTrue (DriveHealth::Bad == DriveTestTreeModel::GetDriveHealth (drive, runs.runs[kV], runs.Compare()), L"bad");

        //  One later pass doesn't hide it.
        runs.Add (kV, Fixture::kDiskC);

        Assert::IsTrue (DriveHealth::Bad == DriveTestTreeModel::GetDriveHealth (drive, runs.runs[kV], runs.Compare()), L"bad after a pass");
    }


    //  A suite on a disk that turned out to be bad doesn't undo an earlier
    //  pass, and isn't a pass.
    TEST_METHOD (SuiteThatFailedOnABadDisk_IsNoResult)
    {
        Fixture                     runs;
        std::vector<DiagnosticRun>  only;



        runs.Add (kV, kB);
        runs.Add (kV, kA, { { 17, 4 } });
        runs.Add (kV, kB);

        runs.runs[kV][0].kind = DiagnosticRunKind::Suite;
        runs.runs[kV][1].kind = DiagnosticRunKind::Suite;

        Assert::IsTrue  (DriveVerification::Evaluate (runs.runs[kV], runs.Compare()).suite.IsPassed(), L"the suite that passed");
        Assert::IsFalse (DriveVerification::Evaluate (runs.runs[kV]).suite.IsPassed(), L"without the verdict on the disk");

        only.push_back (runs.runs[kV][1]);

        Assert::IsFalse (DriveVerification::Evaluate (only, runs.Compare()).suite.IsPassed(), L"the failed suite alone");
    }


    TEST_METHOD (SpeedOnABadDisk_CountsForTheDrive)
    {
        Fixture           runs;
        DiagnosticRun     speed;
        DiagnosticReport  report;



        runs.Add (kV, kA, { { 17, 4 } });
        runs.Add (kV, kB);

        report.testId = DriveSpeedTest::kTestId;
        report.status = DiagnosticStatus::Complete;
        speed.diskId  = kA;

        Assert::IsFalse (DriveTestTreeModel::IsDiskFailure (speed, report, runs.Compare()), L"a speed test on the bad disk");
        Assert::IsTrue  (DriveTestTreeModel::IsDiskFailure (runs.runs[kV][0], runs.runs[kV][0].reports[0], runs.Compare()), L"its format and verify");
    }


    TEST_METHOD (Report_HasAVerdictForTheDriveAndEachDisk)
    {
        Fixture                runs;
        DiagnosticCatalogData  catalog = MakeCatalog();
        std::string            html;
        std::string            drive;
        std::string            red;
        std::string            blue;



        runs.Add (kV, kA, { { 17, 4 }, { 17, 5 } });
        runs.Add (kV, kB);

        html  = HealthReport::Build (catalog, catalog.drives[0], runs.runs[kV], 0, kMadeAt, "1.0", runs.Compare());
        drive = GetPart (html, "<h3>Drive &lt;V&gt;</h3>");
        red   = GetPart (html, "<h3>Red label</h3>");
        blue  = GetPart (html, "<h3>Blue label (reference disk)</h3>");

        Assert::IsTrue (Contains (drive, ">Not the cause<"), L"the drive");
        Assert::IsTrue (Contains (red,   ">Likely bad<"),    L"the disk that failed");
        Assert::IsTrue (Contains (blue,  ">No failures<"),   L"the disk that passed");

        Assert::IsTrue (Contains (red, "To confirm, run the read/write test on Red label again."), L"the confirming run");
        Assert::IsTrue (Contains (red, "Red label in Drive &lt;V&gt; failed at track 17 (sectors 4 and 5)</li>"), L"the failure behind it");
        Assert::IsTrue (Contains (red, "Blue label in Drive &lt;V&gt; passed</li>"), L"the pass behind it");
        Assert::IsTrue (Contains (red, "Failures in this drive"), L"the failures under the disk");

        Assert::IsTrue (Contains (GetPart (html, "<h2>Read/write test</h2>"), ">Good<"), L"the drive's latest result is the other disk's");
        Assert::IsTrue (Contains (html, "<th>Overall health</th><td><span class=\"badge good\">"), L"the drive's health");
    }


    TEST_METHOD (Report_OfABadDrive_HasTheRunInTheOtherDrive)
    {
        Fixture                runs;
        DiagnosticCatalogData  catalog = MakeCatalog();
        std::string            html;



        runs.Add (kV, kA, { { 5, 1 } }, FailureCause::Drive);
        runs.Add (kV, kB, { { 9, 2 } }, FailureCause::Drive);

        html = HealthReport::Build (catalog, catalog.drives[0], runs.runs[kV], 0, kMadeAt, "1.0", runs.Compare());

        Assert::IsTrue (Contains (GetPart (html, "<h3>Drive &lt;V&gt;</h3>"), "To confirm, run the read/write test on Blue label or Red label in another drive."), L"the confirming run");
        Assert::IsTrue (Contains (GetPart (html, "<h3>Red label</h3>"), ">Not the cause<"), L"a disk that failed in it");

        runs.Add (kW, kB);

        html = HealthReport::Build (catalog, catalog.drives[0], runs.runs[kV], 0, kMadeAt, "1.0", runs.Compare());

        Assert::IsTrue (Contains (GetPart (html, "<h3>Drive &lt;V&gt;</h3>"), ">Bad<"), L"the verdict");
        Assert::IsTrue (Contains (GetPart (html, "<h3>Drive &lt;V&gt;</h3>"), "Blue label in Drive W passed</li>"), L"the run in the other drive");
        Assert::IsTrue (Contains (html, "<th>Overall health</th><td><span class=\"badge bad\">"), L"the drive's health");
    }


    //  The report of one run on a bad disk has that run's results.
    TEST_METHOD (Report_OfOneRunOnABadDisk_HasItsResults_AndTheNote)
    {
        Fixture                runs;
        DiagnosticCatalogData  catalog = MakeCatalog();
        std::string            html;
        std::string            verify;



        runs.Add (kV, kA, { { 17, 4 } });
        runs.Add (kV, kB);

        html   = HealthReport::Build (catalog, catalog.drives[0], { runs.runs[kV][0] }, 0, kMadeAt, "1.0", runs.Compare());
        verify = GetPart (html, "<h2>Read/write test</h2>");

        Assert::IsTrue  (Contains (verify, "559 of 560"), L"the run's results");
        Assert::IsTrue  (Contains (verify, "These failures are the disk's, so they don't count against the drive."), L"the note");
        Assert::IsFalse (Contains (html, "<h3>Blue label"), L"a disk the report has no run on");
    }


    TEST_METHOD (Report_OfRunsWithNoDisk_HasNoDiskSection)
    {
        Fixture                runs;
        DiagnosticCatalogData  catalog = MakeCatalog();



        runs.Add (kV, "", { { 17, 4 } });

        Assert::IsFalse (Contains (HealthReport::Build (catalog, catalog.drives[0], runs.runs[kV], 0, kMadeAt, "1.0", runs.Compare()), "Disk or drive"));
    }


    TEST_METHOD (Text_OfEachRequest)
    {
        DiagnosticCatalogData  catalog = MakeCatalog();
        DiagnosisVerdict       verdict;



        Assert::IsTrue (DiskDiagnosisText::FormatRequest (catalog, verdict).empty(), L"no request");

        verdict.verdict      = DiskVerdict::Undetermined;
        verdict.request.kind = DiskRequestKind::SecondDisk;

        Assert::AreEqual (std::string ("Clean the head, then run the read/write test on a second scratch disk."), DiskDiagnosisText::FormatRequest (catalog, verdict));

        verdict.request = { DiskRequestKind::AllInOtherDrive, { kA, kB } };

        Assert::AreEqual (std::string ("To find the cause, run the read/write test on Red label and Blue label in another drive."), DiskDiagnosisText::FormatRequest (catalog, verdict));

        verdict.verdict = DiskVerdict::LikelyBad;
        verdict.request = { DiskRequestKind::OneInOtherDrive, { kA, kB, "gone" } };

        Assert::AreEqual (std::string ("To confirm, run the read/write test on Red label, Blue label, or Deleted disk in another drive."), DiskDiagnosisText::FormatRequest (catalog, verdict));

        verdict.verdict = DiskVerdict::Bad;
        verdict.request = { DiskRequestKind::Repair, {} };

        Assert::AreEqual (std::string (DiskDiagnosisText::kRepairText), DiskDiagnosisText::FormatRequest (catalog, verdict));

        verdict.request.diskIds = { kA };

        Assert::AreEqual (std::string ("Red label passed since the last failure. Run the full suite on a different disk. If it passes too, the drive is good again."), DiskDiagnosisText::FormatRequest (catalog, verdict));

        Assert::IsTrue (DiskDiagnosisText::FormatPassedElsewhere (0).empty());
        Assert::AreEqual (std::string ("1 disk failed in this drive and passed in another drive."), DiskDiagnosisText::FormatPassedElsewhere (1));
        Assert::AreEqual (std::string ("3 disks failed in this drive and passed in another drive."), DiskDiagnosisText::FormatPassedElsewhere (3));

        Assert::AreEqual (std::string ("Red label is probably bad."), DiskDiagnosisText::FormatDisk (catalog, kA, DiskVerdict::LikelyBad));
        Assert::AreEqual (std::string ("Red label is bad."), DiskDiagnosisText::FormatDisk (catalog, kA, DiskVerdict::Bad));
        Assert::AreEqual (std::string ("This drive is bad."), DiskDiagnosisText::FormatDrive (DiskVerdict::Bad));
        Assert::IsTrue (DiskDiagnosisText::FormatDrive (DiskVerdict::Undetermined).empty());
    }


    TEST_METHOD (Text_OfPlaces_CountsTheTracksPastTheLimit)
    {
        std::vector<Word>  failing ((size_t) TrackVerifyTest::kTrackCount, 1);



        Assert::AreEqual (std::string ("track 0 (sector 0), track 1 (sector 0), track 2 (sector 0), track 3 (sector 0), track 4 (sector 0), track 5 (sector 0), and 29 more tracks"),
                          DiskDiagnosisText::FormatPlaces (failing));
    }
};
