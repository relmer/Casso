#include "Pch.h"

#include "../../CassoExplorer/DriveRunFixtures.h"
#include "CassoExplorer/Model/DriveRunBuilder.h"
#include "CassoLink/Diagnostics/ReadTestData.h"
#include "CassoLink/Diagnostics/CrossCheck.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoLink/Diagnostics/HealthReport.h"
#include "CassoLink/Diagnostics/SurfaceTest.h"
#include "CassoLink/Diagnostics/TrackCaptureTest.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReportTests
//
//  The health report of a drive as one HTML text, built from catalog data and
//  runs made in memory: what it has for each test, how health is marked, what
//  is left out of it, and the escaping of every label.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (HealthReportTests)
{
public:

    static constexpr const char *  kMadeAt  = "2026-12-14T09:30:15Z";
    static constexpr const char *  kVersion = "9.8.7";
    static constexpr Byte          kSlot    = 6;
    static constexpr Byte          kDrive   = 1;



    static DiagnosticCatalogData  MakeCatalog()
    {
        DiagnosticCatalogData  catalog;
        Computer               computer;
        Drive                  drive;



        computer.id    = "c1";
        computer.label = "Den";
        computer.model = "Apple //e";

        drive.id                   = "d1";
        drive.label                = "Original Disk ][";
        drive.kind                 = DriveKind::DiskII;
        drive.computerId           = "c1";
        drive.position.kind        = DrivePositionKind::Slot;
        drive.position.slot        = kSlot;
        drive.position.driveNumber = kDrive;

        catalog.computers.push_back (computer);
        catalog.drives.push_back (drive);

        return catalog;
    }



    //  A UTC time as the report has it, in this computer's time zone.
    static std::string  GetLocalText (const std::string & timestamp)
    {
        std::string  local = DriveTestTreeModel::GetLocalTimestamp (timestamp);



        return local.substr (0, 10) + " " + local.substr (11, 5);
    }



    static std::string  Build (const DiagnosticCatalogData & catalog, const std::vector<DiagnosticRun> & runs, size_t unreadable = 0)
    {
        return HealthReport::Build (catalog, catalog.drives[0], runs, unreadable, kMadeAt, kVersion);
    }



    static std::string  Build (const std::vector<DiagnosticRun> & runs, size_t unreadable = 0)
    {
        return Build (MakeCatalog(), runs, unreadable);
    }



    static DiagnosticRun  MakeRun (const std::string & id, const std::string & timestamp, DiagnosticStatus status, DiagnosticRunKind kind = DiagnosticRunKind::Test)
    {
        DiagnosticRun  run;



        run.id         = id;
        run.kind       = kind;
        run.timestamp  = timestamp;
        run.computerId = "c1";
        run.driveId    = "d1";
        run.status     = status;

        return run;
    }



    static DiagnosticReport  MakeReport (Byte testId, const std::string & timestamp, DiagnosticStatus status, std::vector<Byte> results)
    {
        DiagnosticReport  report;



        report.testId       = testId;
        report.timestamp    = timestamp;
        report.drive.slot   = kSlot;
        report.drive.drive  = kDrive;
        report.status       = status;
        report.results      = std::move (results);

        return report;
    }



    //  A speed run with a reading each second at the speeds.
    static DiagnosticRun  MakeSpeedRun (const std::string & id, const std::string & timestamp, const std::vector<double> & speeds, DiagnosticStatus status = DiagnosticStatus::Complete)
    {
        DiagnosticRun             run     = MakeRun (id, timestamp, status);
        std::deque<SpeedReading>  readings;
        std::vector<Byte>         results;
        int64_t                   timeMs  = 0;



        for (double rpm : speeds)
        {
            readings.push_back (SpeedReading { timeMs, rpm });
            timeMs += 1000;
        }

        DriveSpeedTest::BuildResults (readings, (Byte) status, kSlot, kDrive, results);

        run.reports.push_back (MakeReport (DriveSpeedTest::kTestId, timestamp, status, results));
        return run;
    }



    //  Every sector passes but the ones in `failing`, which have the result.
    static std::vector<VerifySector>  MakeSectors (const std::vector<std::pair<int, int>> & failing, VerifyResult result)
    {
        std::vector<VerifySector>  sectors;



        for (int track = 0; track < TrackVerifyTest::kTrackCount; track++)
        {
            for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
            {
                VerifySector  each;
                bool          isFailing = std::find (failing.begin(), failing.end(), std::make_pair (track, sector)) != failing.end();



                each.track    = track;
                each.sector   = sector;
                each.result   = isFailing ? result : VerifyResult::Pass;
                each.failures = isFailing ? 1 : 0;

                sectors.push_back (each);
            }
        }

        return sectors;
    }



    static DiagnosticRun  MakeVerifyRun (const std::string & id, const std::string & timestamp, const std::vector<VerifySector> & sectors, Byte pattern = 0, DiagnosticStatus status = DiagnosticStatus::Complete)
    {
        DiagnosticRun      run = MakeRun (id, timestamp, status);
        std::vector<Byte>  results;



        TrackVerifyTest::BuildResults (sectors, (Byte) status, kSlot, kDrive, pattern, results);

        run.reports.push_back (MakeReport (TrackVerifyTest::kTestId, timestamp, status, results));
        return run;
    }



    static DiagnosticRun  MakeCaptureRun (const std::string & id, const std::string & timestamp)
    {
        DiagnosticRun       run    = MakeRun (id, timestamp, DiagnosticStatus::Complete);
        TrackCaptureResult  result;
        std::vector<Byte>   results;



        result.position    = 12;
        result.woz         = { 0x57, 0x4F, 0x5A, 0x32 };
        result.nibbleCount = 6656;
        result.bitCount    = 51200;

        TrackCaptureTest::BuildResults (result, (Byte) DiagnosticStatus::Complete, kSlot, kDrive, results);

        run.reports.push_back (MakeReport (TrackCaptureTest::kTestId, timestamp, DiagnosticStatus::Complete, results));
        return run;
    }



    //  A run of a drive test page model, as the window saves it.
    static DiagnosticRun  MakeBuiltRun (const DriveTestPageModel & model, DriveTestKind kind, const std::string & id, const std::string & timestamp)
    {
        DiagnosticRun  run;



        Assert::AreEqual (S_OK, DriveRunBuilder::Build (model, kind, timestamp, run));

        run.id         = id;
        run.computerId = "c1";
        run.driveId    = "d1";

        return run;
    }



    static DiagnosticRun  MakeCrossCheckRun (const std::string & id, const std::string & timestamp, bool isAgreeing)
    {
        DiagnosticRun     run = MakeRun (id, timestamp, DiagnosticStatus::Complete);
        CrossCheckData    data;
        std::vector<Byte> results;



        data.labelA     = "Doug";
        data.labelB     = "Dee";
        data.rpmA       = 300.0;
        data.rpmB       = 300.0;
        data.hasSpeedA  = true;
        data.hasSpeedB  = true;
        data.hasReadOnA = true;
        data.hasReadOnB = true;
        data.readOnA    = AlignmentFixtures::MakeRun (0.0, 0.0);
        data.readOnB    = isAgreeing ? AlignmentFixtures::MakeRun (0.0, 0.0) : AlignmentFixtures::MakeRun (2.0, 2.0);

        CrossCheck::BuildResults (data, CrossCheckSide::A, (Byte) DiagnosticStatus::Complete, kSlot, kDrive, results);

        run.reports.push_back (MakeReport (CrossCheck::kTestId, timestamp, DiagnosticStatus::Complete, results));
        return run;
    }



    static size_t  Count (const std::string & text, const std::string & needle)
    {
        size_t  count = 0;



        for (size_t at = text.find (needle); at != std::string::npos; at = text.find (needle, at + needle.size()))
        {
            count++;
        }

        return count;
    }



    static void  AssertHas (const std::string & text, const std::string & needle)
    {
        Assert::IsTrue (text.find (needle) != std::string::npos, (L"The report has: " + TextEncoding::Utf8ToWide (needle)).c_str());
    }



    static void  AssertHasNot (const std::string & text, const std::string & needle)
    {
        Assert::IsTrue (text.find (needle) == std::string::npos, (L"The report doesn't have: " + TextEncoding::Utf8ToWide (needle)).c_str());
    }



    TEST_METHOD (Build_ADriveWithNoRuns_SaysSoAndIsUntested)
    {
        std::string  html = Build ({});



        AssertHas (html, "No tests have been run on this drive.");
        AssertHas (html, "<span class=\"badge untested\">Untested</span>");
        AssertHas (html, "No other runs.");
        AssertHasNot (html, "<h2>Speed test");
        AssertHasNot (html, "Read/write test");
    }



    TEST_METHOD (Build_HasTheDriveItsKindPositionAndComputer)
    {
        std::string  html = Build ({});



        AssertHas (html, "<tr><th>Drive</th><td>Original Disk ][</td></tr>");
        AssertHas (html, "<tr><th>Kind</th><td>Disk ][</td></tr>");
        AssertHas (html, "<tr><th>Position</th><td>Slot 6, drive 1</td></tr>");
        AssertHas (html, "<tr><th>Computer</th><td>Den</td></tr>");
        AssertHas (html, "<tr><th>Computer model</th><td>Apple //e</td></tr>");
    }



    TEST_METHOD (Build_ADriveOnNoComputer_IsNotAttached)
    {
        DiagnosticCatalogData  catalog = MakeCatalog();



        catalog.drives[0].computerId.clear();

        std::string  html = Build (catalog, {});

        AssertHas (html, "<tr><th>Position</th><td>Not attached</td></tr>");
        AssertHas (html, "<tr><th>Computer</th><td>Not attached</td></tr>");
        AssertHas (html, "<tr><th>Computer model</th><td>Not attached</td></tr>");
    }



    TEST_METHOD (Build_HasTheDateItWasMadeAndTheVersion)
    {
        std::string  html = Build ({});



        AssertHas (html, "Report made " + GetLocalText ("2026-12-14T09:30:15Z") + " by Casso Drive Test 9.8.7.");
    }



    TEST_METHOD (Build_ASpeedRun_HasTheAverageLowestHighestAndAChart)
    {
        std::string  html = Build ({ MakeSpeedRun ("r1", "2026-12-13T10:20:30Z", { 299.0, 300.0, 301.0 }) });



        AssertHas (html, "<h2>Speed test</h2>");
        AssertHas (html, GetLocalText ("2026-12-13T10:20:30Z") + ", Speed test");
        AssertHas (html, "<tr><th>Average speed</th><td>300.0 RPM</td></tr>");
        AssertHas (html, "<tr><th>Lowest speed</th><td>299.0 RPM</td></tr>");
        AssertHas (html, "<tr><th>Highest speed</th><td>301.0 RPM</td></tr>");
        AssertHas (html, "<tr><th>Readings</th><td>3 over 2 seconds</td></tr>");
        AssertHas (html, "<svg class=\"chart\"");
        AssertHas (html, "<polyline class=\"line\" points=\"");
        AssertHas (html, "<rect class=\"bandbad\" x=\"44\" y=\"10.0\"");
        AssertHas (html, "<rect class=\"bandwarn\" x=\"44\"");
        AssertHas (html, "<rect class=\"band\" x=\"44\"");
        AssertHas (html, "<span class=\"badge good\">Good</span>");
    }



    TEST_METHOD (Build_ASpeedRunWithOneReading_HasAChartWithAPoint)
    {
        std::string  html = Build ({ MakeSpeedRun ("r1", "2026-12-13T10:20:30Z", { 300.0 }) });



        AssertHas (html, "<circle class=\"dot\"");
        AssertHas (html, "<tr><th>Readings</th><td>1 over 0 seconds</td></tr>");
    }



    TEST_METHOD (Build_ASpeedRunOutsideTheChartRange_WidensTheAxis)
    {
        std::string  html = Build ({ MakeSpeedRun ("r1", "2026-12-13T10:20:30Z", { 270.0, 330.0 }) });



        AssertHas (html, ">269</text>");
        AssertHas (html, ">331</text>");
    }



    TEST_METHOD (Build_Health_IsAWordBesideEachColor)
    {
        std::string  good    = Build ({ MakeSpeedRun ("r1", "2026-12-13T10:00:00Z", { 301.0 }) });
        std::string  warning = Build ({ MakeSpeedRun ("r1", "2026-12-13T10:00:00Z", { 297.5 }) });
        std::string  bad     = Build ({ MakeSpeedRun ("r1", "2026-12-13T10:00:00Z", { 280.0 }) });



        AssertHas (good,    "<span class=\"badge good\">Good</span>");
        AssertHas (warning, "<span class=\"badge warning\">Warning</span>");
        AssertHas (bad,     "<span class=\"badge bad\">Bad</span>");
        AssertHasNot (good,    "class=\"badge bad\"");
        AssertHasNot (warning, "class=\"badge good\"");
        AssertHasNot (bad,     "class=\"badge warning\"");
    }



    TEST_METHOD (Build_OverallHealth_IsTheWorseOfSpeedAndVerify)
    {
        std::string  html = Build ({ MakeSpeedRun ("r1", "2026-12-13T10:00:00Z", { 300.0 }),
                                     MakeVerifyRun ("r2", "2026-12-13T11:00:00Z", MakeSectors ({ { 1, 1 } }, VerifyResult::Missing)) });
        size_t       at   = html.find ("<th>Overall health</th>");



        Assert::IsTrue (at != std::string::npos);
        Assert::IsTrue (html.find ("<span class=\"badge warning\">Warning</span>", at) < html.find ("</table>", at), L"Overall health is Warning");
    }



    TEST_METHOD (Build_AVerifyRun_HasThePatternFailuresByKindAndTheGrid)
    {
        std::string  html = Build ({ MakeVerifyRun ("r1", "2026-12-13T10:20:30Z", MakeSectors ({ { 3, 5 }, { 4, 1 } }, VerifyResult::Missing), 3) });



        AssertHas (html, "<h2>Read/write test</h2>");
        AssertHas (html, "<tr><th>Pattern</th><td>Random</td></tr>");
        AssertHas (html, "<tr><th>Neighboring tracks checked</th><td>No</td></tr>");
        AssertHas (html, "<tr><th>Sectors passed</th><td>558 of 560</td></tr>");
        AssertHas (html, "<tr><th>Failures across all passes</th><td>2</td></tr>");
        AssertHas (html, "<tr><th>Missing sector</th><td>2</td></tr>");
        AssertHas (html, "<tr><th>Bad data checksum</th><td>0</td></tr>");
        AssertHas (html, "<svg class=\"grid\"");
        AssertHas (html, "Track 3, sector 5: missing");
        AssertHas (html, "Track 4, sector 1: missing");
    }



    TEST_METHOD (Build_AVerifyRunWithNoDataField_HasItsCountAndText)
    {
        std::string  html = Build ({ MakeVerifyRun ("r1", "2026-12-13T10:20:30Z", MakeSectors ({ { 0, 0 } }, VerifyResult::NoDataField)) });



        AssertHas (html, "<tr><th>No data field</th><td>1</td></tr>");
        AssertHas (html, "<tr><th>Bad data checksum</th><td>0</td></tr>");
        AssertHas (html, "Track 0, sector 0: no data field");
    }



    TEST_METHOD (Build_AVerifyRun_HasACellForEverySectorAndACrossOnEachFailure)
    {
        std::string  html = Build ({ MakeVerifyRun ("r1", "2026-12-13T10:20:30Z", MakeSectors ({ { 3, 5 }, { 4, 1 } }, VerifyResult::BadDataChecksum)) });



        Assert::AreEqual<size_t> (2, Count (html, "class=\"fail\""), L"A failed cell for each failing sector");
        Assert::AreEqual<size_t> (2, Count (html, "class=\"cross\""), L"A cross for each failing sector, so color is not the only sign");
        Assert::AreEqual<size_t> (558, Count (html, "class=\"ok\""));
        Assert::AreEqual<size_t> (0, Count (html, "class=\"notrun\""));
        AssertHas (html, "<tr><th>Bad data checksum</th><td>2</td></tr>");
    }



    TEST_METHOD (Build_AVerifyRunWithNeighborCheck_SaysSo)
    {
        std::string  html = Build ({ MakeVerifyRun ("r1", "2026-12-13T10:20:30Z", MakeSectors ({}, VerifyResult::Pass), (Byte) (1 | TrackVerifyTest::kNeighborCheckBit)) });



        AssertHas (html, "<tr><th>Pattern</th><td>Dense</td></tr>");
        AssertHas (html, "<tr><th>Neighboring tracks checked</th><td>Yes</td></tr>");
        AssertHas (html, "No failed sectors.");
        AssertHas (html, "<span class=\"badge good\">Good</span>");
    }



    TEST_METHOD (Build_AVerifyRunWithManyFailures_ListsTheFirstFortyAndCountsTheRest)
    {
        std::vector<std::pair<int, int>>  failing;
        std::string                       html;



        for (int index = 0; index < 45; index++)
        {
            failing.push_back ({ index / TrackVerifyTest::kSectorsPerTrack, index % TrackVerifyTest::kSectorsPerTrack });
        }

        html = Build ({ MakeVerifyRun ("r1", "2026-12-13T10:20:30Z", MakeSectors (failing, VerifyResult::DataMismatch)) });

        Assert::AreEqual<size_t> (40, Count (html, "<li>Track "));
        AssertHas (html, "<li>and 5 more</li>");
        AssertHas (html, "<span class=\"badge bad\">Bad</span>");
    }



    TEST_METHOD (Build_ACaptureRun_HasItsSummaryAndNoHealth)
    {
        std::string  html = Build ({ MakeCaptureRun ("r1", "2026-12-13T10:20:30Z") });



        AssertHas (html, "<h2>Track capture</h2>");
        AssertHas (html, "6656 nibbles, 51200 bits");
        AssertHas (html, "<span class=\"badge untested\">Untested</span>");
        AssertHasNot (html, "Result:");
    }



    TEST_METHOD (Build_ADriveWithNoCapture_HasNoCaptureSection)
    {
        std::string  html = Build ({ MakeSpeedRun ("r1", "2026-12-13T10:20:30Z", { 300.0 }) });



        AssertHasNot (html, "Track capture");
    }



    TEST_METHOD (Build_TheNewestConclusiveRunOfATest_IsTheOneShown)
    {
        std::string  html = Build ({ MakeSpeedRun ("old", "2026-12-01T10:00:00Z", { 300.0 }),
                                     MakeSpeedRun ("new", "2026-12-10T10:00:00Z", { 280.0 }) });



        AssertHas (html, GetLocalText ("2026-12-10T10:00:00Z") + ", Speed test");
        AssertHas (html, "<tr><th>Average speed</th><td>280.0 RPM</td></tr>");
        AssertHas (html, "<span class=\"badge bad\">Bad</span>");
        AssertHasNot (html, "<tr><th>Average speed</th><td>300.0 RPM</td></tr>");
        AssertHas (html, "<tr><td>" + GetLocalText ("2026-12-01T10:00:00Z") + "</td><td>Speed test</td><td>Complete</td></tr>");
    }



    TEST_METHOD (Build_ACanceledRun_IsListedAndHasNoPartInHealth)
    {
        std::string  html = Build ({ MakeSpeedRun ("good", "2026-12-01T10:00:00Z", { 300.0 }),
                                     MakeSpeedRun ("stopped", "2026-12-10T10:00:00Z", { 250.0 }, DiagnosticStatus::Canceled) });



        AssertHas (html, GetLocalText ("2026-12-01T10:00:00Z") + ", Speed test");
        AssertHas (html, "<tr><th>Average speed</th><td>300.0 RPM</td></tr>");
        AssertHasNot (html, "250.0 RPM");
        AssertHas (html, "<tr><td>" + GetLocalText ("2026-12-10T10:00:00Z") + "</td><td>Speed test</td><td>Canceled</td></tr>");
        AssertHas (html, "<th>Overall health</th><td><span class=\"badge good\">Good</span></td>");
    }



    TEST_METHOD (Build_ASpeedRunWithARange_HasTheLowestAndHighestOfTheWholeRun)
    {
        DiagnosticRun             run      = MakeSpeedRun ("r1", "2026-12-13T10:20:30Z", { 300.0 });
        std::deque<SpeedReading>  readings = { SpeedReading { 0, 300.0 } };
        std::string               html;



        DriveSpeedTest::BuildResults (readings, (Byte) DiagnosticStatus::Complete, kSlot, kDrive, run.reports[0].results, SpeedRange { 292.0, 304.0 });

        html = Build ({ run });

        AssertHas (html, "<tr><th>Lowest speed</th><td>292.0 RPM</td></tr>");
        AssertHas (html, "<tr><th>Highest speed</th><td>304.0 RPM</td></tr>");
    }



    TEST_METHOD (Build_ASpeedTestStoppedAfterAResult_IsTheLatestAndHasItsLast10Seconds)
    {
        std::vector<double>  speeds (20, 285.0);
        std::string          html;



        speeds.insert (speeds.end(), 11, 300.0);

        html = Build ({ MakeSpeedRun ("bad", "2026-12-01T10:00:00Z", { 285.0 }),
                        MakeSpeedRun ("adjusted", "2026-12-10T10:00:00Z", speeds, DiagnosticStatus::Canceled) });

        AssertHas (html, GetLocalText ("2026-12-10T10:00:00Z") + ", Speed test");
        AssertHas (html, "<tr><th>Average over the last 10 seconds</th><td>300.0 RPM</td></tr>");
        AssertHas (html, "<tr><th>Lowest speed</th><td>285.0 RPM</td></tr>");
        AssertHas (html, "<th>Overall health</th><td><span class=\"badge good\">Good</span></td>");
    }



    TEST_METHOD (Build_OnlyCanceledAndFailedRuns_HasNoConclusiveSectionsAndIsUntested)
    {
        std::string  html = Build ({ MakeSpeedRun ("a", "2026-12-01T10:00:00Z", { 300.0 }, DiagnosticStatus::Canceled),
                                     MakeVerifyRun ("b", "2026-12-02T10:00:00Z", MakeSectors ({}, VerifyResult::Pass), 0, DiagnosticStatus::Failed) });



        AssertHas (html, "No completed speed test.");
        AssertHas (html, "No completed read/write test.");
        AssertHas (html, "<th>Overall health</th><td><span class=\"badge untested\">Untested</span></td>");
        AssertHas (html, "<td>Read/write test</td><td>Failed</td>");
    }



    TEST_METHOD (Build_ARunThatIsShownAsALatestResult_IsNotInTheOtherRuns)
    {
        std::string  html = Build ({ MakeSpeedRun ("r1", "2026-12-10T10:00:00Z", { 300.0 }) });



        AssertHas (html, "No other runs.");
    }



    TEST_METHOD (Build_OtherRuns_AreNewestFirstAndAtMostTwenty)
    {
        std::vector<DiagnosticRun>  runs;
        std::string                 html;
        std::string                 oldest  = GetLocalText ("2026-11-06T10:00:00Z");
        std::string                 newest  = GetLocalText ("2026-11-25T10:00:00Z");



        for (int day = 1; day <= 25; day++)
        {
            runs.push_back (MakeSpeedRun (std::format ("r{}", day), std::format ("2026-11-{:02}T10:00:00Z", day), { 300.0 }, DiagnosticStatus::Canceled));
        }

        html = Build (runs);

        Assert::AreEqual<size_t> (20, Count (html, "<td>Speed test</td><td>Canceled</td>"));
        Assert::IsTrue (html.find (newest) < html.find (oldest), L"Newest first");
        AssertHas (html, oldest);
        AssertHasNot (html, GetLocalText ("2026-11-05T10:00:00Z"));
    }



    TEST_METHOD (Build_AReadTestWithErrors_HasThem_AndALinePassedLater)
    {
        ReadTestData       data;
        std::vector<Byte>  results;
        DiagnosticRun      read   = MakeRun ("r1", "2026-12-10T10:00:00Z", DiagnosticStatus::Complete);
        DiagnosticRun      verify = MakeVerifyRun ("r2", "2026-12-11T10:00:00Z", MakeSectors ({}, VerifyResult::Pass));
        const char       * passed = "This disk later passed the read/write test, so the errors were most likely in the old recording and not damage to the disk.";



        data.status = DiagnosticStatus::Complete;
        data.classes.fill (ReadClass::Good);
        data.classes[ReadTestData::GetIndex (30, 2)] = ReadClass::Unreadable;
        data.Encode (results);

        read.reports = { MakeReport (ReadTestData::kTestId, read.timestamp, DiagnosticStatus::Complete, results) };

        AssertHas    (Build ({ read, verify }), "1 sector is unreadable.");
        AssertHasNot (Build ({ read, verify }), passed);

        read.diskId   = "00112233445566778899aabbccddeeff";
        verify.diskId = read.diskId;
        AssertHas (Build ({ read, verify }), passed);

        verify.timestamp = "2026-12-09T10:00:00Z";
        AssertHasNot (Build ({ read, verify }), passed);
    }



    TEST_METHOD (Build_AFullSuiteRun_IsNamedAsASuite)
    {
        DiagnosticRun  suite = MakeSpeedRun ("r1", "2026-12-10T10:00:00Z", { 300.0 }, DiagnosticStatus::Canceled);



        suite.kind = DiagnosticRunKind::Suite;

        AssertHas (Build ({ suite }), "<td>Full suite</td><td>Canceled</td>");

        suite.kind = DiagnosticRunKind::Quick;

        AssertHas (Build ({ suite }), "<td>Quick suite</td><td>Canceled</td>");
    }



    TEST_METHOD (Build_ASurfaceTest_HasTheVerdictAndTheBadTracks)
    {
        DiagnosticRun  run = MakeSpeedRun ("r1", "2026-12-10T10:00:00Z", { 300.0 }, DiagnosticStatus::Complete);
        SurfaceData    data;



        data.verdict         = SurfaceVerdict::BadSpots;
        data.isDriveVerified = true;
        data.spots[17]       = 1 << 4;

        run.reports[0].testId = SurfaceTest::kTestId;
        SurfaceTest::Encode (data, run.reports[0].results);

        AssertHas (Build ({ run }), "This disk has a bad sector.");
        AssertHas (Build ({ run }), "<li>Track 17: Sector 4</li>");
        AssertHasNot (Build ({}), "Surface test");
    }



    TEST_METHOD (Build_UnreadableRuns_AreStatedOnlyWhenThereAreSome)
    {
        AssertHasNot (Build ({}, 0), "couldn't be read");
        AssertHas (Build ({}, 1), "1 saved run couldn't be read and is not in this report.");
        AssertHas (Build ({}, 2), "2 saved runs couldn't be read and are not in this report.");
    }



    TEST_METHOD (Build_ALabelWithMarkup_IsEscapedEverywhere)
    {
        DiagnosticCatalogData  catalog = MakeCatalog();
        std::string            html;



        catalog.drives[0].label     = "<b>\"A&B\"</b>'";
        catalog.computers[0].label  = "<script>alert(1)</script>";
        catalog.computers[0].model  = "<img src=x onerror=y>";

        html = Build (catalog, { MakeSpeedRun ("r1", "2026-12-10T10:00:00Z", { 300.0 }) });

        AssertHas (html, "&lt;b&gt;&quot;A&amp;B&quot;&lt;/b&gt;&#39;");
        AssertHas (html, "&lt;script&gt;alert(1)&lt;/script&gt;");
        AssertHas (html, "&lt;img src=x onerror=y&gt;");
        AssertHasNot (html, "<b>");
        AssertHasNot (html, "<script");
        AssertHasNot (html, "<img");
    }



    TEST_METHOD (Build_AVersionWithMarkup_IsEscaped)
    {
        DiagnosticCatalogData  catalog = MakeCatalog();
        std::string            html    = HealthReport::Build (catalog, catalog.drives[0], {}, 0, "<x>", "1.0<y>");



        AssertHas (html, "&lt;x&gt;");
        AssertHas (html, "Casso Drive Test 1.0&lt;y&gt;.");
        AssertHasNot (html, "<y>");
    }



    TEST_METHOD (Build_WithEveryKindOfRun_IsSelfContained)
    {
        std::string  html = Build ({ MakeSpeedRun ("a", "2026-12-10T10:00:00Z", { 299.0, 300.0 }),
                                     MakeVerifyRun ("b", "2026-12-10T11:00:00Z", MakeSectors ({ { 2, 2 } }, VerifyResult::Missing)),
                                     MakeCaptureRun ("c", "2026-12-10T12:00:00Z"),
                                     MakeSpeedRun ("d", "2026-12-11T12:00:00Z", { 250.0 }, DiagnosticStatus::Canceled) });



        AssertHasNot (html, "http");
        AssertHasNot (html, "<script");
        AssertHasNot (html, "<link");
        AssertHasNot (html, "<iframe");
        AssertHasNot (html, "src=");
        AssertHasNot (html, "href=");
        AssertHasNot (html, "url(");
        AssertHasNot (html, "@import");
        AssertHas (html, "<style>");
        AssertHas (html, "<meta charset=\"utf-8\">");
        Assert::IsTrue (html.starts_with ("<!DOCTYPE html>"));
        Assert::IsTrue (html.ends_with ("</html>\n"));
        Assert::AreEqual<size_t> (Count (html, "<svg"), Count (html, "</svg>"));
    }



    TEST_METHOD (EscapeHtml_ReplacesEachSpecialCharacter)
    {
        Assert::AreEqual (std::string ("&amp;&lt;&gt;&quot;&#39;"), HealthReport::EscapeHtml ("&<>\"'"));
        Assert::AreEqual (std::string ("plain text 1.5"), HealthReport::EscapeHtml ("plain text 1.5"));
        Assert::AreEqual (std::string(), HealthReport::EscapeHtml (""));
    }



    TEST_METHOD (GetDefaultFileName_IsTheMachineTheDriveTheReportAndTheDate)
    {
        Assert::AreEqual (std::wstring (L"Apple IIc - Built-in - Summary Report 2026-12-30.html"), HealthReport::GetDefaultFileName ("Apple //c", "Built-in", L"2026-12-30", ReportScope::Drive));
        Assert::AreEqual (std::wstring (L"Apple IIc - Disk ][ - Test Report 2026-12-30 2136.html"), HealthReport::GetDefaultFileName ("Apple //c", "Disk ][", L"2026-12-30 2136", ReportScope::Run));
    }



    TEST_METHOD (Build_ARunsReportHasAnotherTitleThanTheDrives)
    {
        DiagnosticCatalogData  catalog;
        Drive                  drive;
        std::string            summary;
        std::string            test;



        drive.label = "Doug";
        summary     = HealthReport::Build (catalog, drive, {}, 0, "2026-12-30T10:00:00Z", "1.0");
        test        = HealthReport::Build (catalog, drive, {}, 0, "2026-12-30T10:00:00Z", "1.0", DiskDiagnosis(), ReportScope::Run);

        Assert::IsTrue (summary.find ("<title>Drive summary report - Doug</title>") != std::string::npos);
        Assert::IsTrue (summary.find ("<h1>Drive summary report</h1>") != std::string::npos);
        Assert::IsTrue (test.find ("<title>Drive test report - Doug</title>") != std::string::npos);
        Assert::IsTrue (test.find ("<h1>Drive test report</h1>") != std::string::npos);
    }



    TEST_METHOD (GetFileNameText_ReplacesCharactersAFileNameCannotHave)
    {
        Assert::AreEqual (std::wstring (L"Disk ][ _1__ _a__b_c___"), HealthReport::GetFileNameText ("Disk ][ <1>: \"a\"/b\\c|?*"));
        Assert::AreEqual (std::wstring (L"Doug"), HealthReport::GetFileNameText ("  Doug  "));
        Assert::AreEqual (std::wstring(), HealthReport::GetFileNameText ("   "));
    }



    TEST_METHOD (GetFileNameText_ReplacesAModelsSlashesWithRomanNumerals)
    {
        Assert::AreEqual (std::wstring (L"Apple IIc (ROM 4)"), HealthReport::GetFileNameText ("Apple //c (ROM 4)"));
        Assert::AreEqual (std::wstring (L"Apple IIe"), HealthReport::GetFileNameText ("Apple //e"));
        Assert::AreEqual (std::wstring (L"Apple III"), HealthReport::GetFileNameText ("Apple ///"));
        Assert::AreEqual (std::wstring (L"IIc and IIe_x"), HealthReport::GetFileNameText ("//c and //e/x"));
    }



    TEST_METHOD (GetDefaultFileName_OmitsAnEmptyLabel)
    {
        Assert::AreEqual (std::wstring (L"Apple 5.25 - Summary Report 2026-12-30.html"), HealthReport::GetDefaultFileName ("", "Apple 5.25", L"2026-12-30", ReportScope::Drive));
        Assert::AreEqual (std::wstring (L"Summary Report 2026-12-30.html"), HealthReport::GetDefaultFileName ("", "   ", L"2026-12-30", ReportScope::Drive));
    }


    TEST_METHOD (Build_AStepperRun_HasItsFindingsAndAMapOfEveryPosition)
    {
        std::string  html = Build ({ MakeBuiltRun (DriveRunFixtures::MakeStepper (DriveRunFixtures::End::Complete), DriveTestKind::Stepper, "r1", "2026-12-13T10:00:00Z") });



        AssertHas (html, "<h2>Stepper test</h2>");
        AssertHas (html, "Result: <span class=\"badge good\">Good</span>");
        AssertHas (html, "1 track and 1 position tested.");
        AssertHas (html, "Every step lands correctly.");
        AssertHas (html, "aria-label=\"Result of each stepper position\"");
        Assert::AreEqual<size_t> (StepperTest::kTrackCount * StepperTest::kPositionsPerTrack,
                                  Count (html, "<rect class=\"ok\"") + Count (html, "<rect class=\"warn\"") + Count (html, "<rect class=\"fail\"") + Count (html, "<rect class=\"notrun\""),
                                  L"a cell for every track and quarter");
        Assert::AreEqual<size_t> (1, Count (html, "<rect class=\"ok\""), L"the position of the track that was tested");
        Assert::AreEqual<size_t> (StepperTest::kTrackCount * StepperTest::kPositionsPerTrack - 1, Count (html, "<rect class=\"notrun\""));
    }



    TEST_METHOD (Build_ADriveWithNoStepperRun_SaysSo)
    {
        std::string  html = Build ({ MakeSpeedRun ("r1", "2026-12-13T10:00:00Z", { 300.0 }) });



        AssertHas (html, "<h2>Stepper test</h2>");
        AssertHas (html, "No completed stepper test.");
        AssertHasNot (html, "Result of each stepper position");
    }



    TEST_METHOD (Build_AnAlignmentRun_HasEachFindingWithItsHealthAndARowForEveryTestTrack)
    {
        std::string  html = Build ({ MakeBuiltRun (DriveRunFixtures::MakeAlignment (DriveRunFixtures::End::Complete), DriveTestKind::Alignment, "r1", "2026-12-13T10:00:00Z") });



        AssertHas (html, "<h2>Alignment test</h2>");
        AssertHas (html, "<tr><th>Centering</th><td><span class=\"badge good\">Good</span> Head is centered</td></tr>");
        AssertHas (html, "<tr><th>Repeatability</th><td><span class=\"badge good\">Good</span> Head stops 0.00 quarter tracks apart moving inward and outward (limit 0.5)</td></tr>");
        AssertHas (html, "<tr><th>Track 0</th><td><span class=\"badge good\">Good</span> Track 0 reads the same every time</td></tr>");
        Assert::AreEqual<size_t> (1, Count (html, "aria-label=\"Head position error by track\""));

        for (int track : AlignmentTest::kTestTracks)
        {
            AssertHas (html, std::format (">Track {}</text>", track));
        }

        AssertHas (html, ">-2</text>");
        AssertHas (html, ">0</text>");
        AssertHas (html, ">+2</text>");
        Assert::AreEqual<size_t> (AlignmentTest::kTrackCount, Count (html, "<circle class=\"movein\""),  L"a dot for each track");
        Assert::AreEqual<size_t> (AlignmentTest::kTrackCount, Count (html, "<circle class=\"moveout\""), L"a ring for each track");
    }



    TEST_METHOD (Build_AnOffCenterAlignmentRun_MarksTheCenteringFinding)
    {
        std::string  html = Build ({ MakeBuiltRun (DriveRunFixtures::MakeAlignment (DriveRunFixtures::End::Complete, 2.0, 2.0), DriveTestKind::Alignment, "r1", "2026-12-13T10:00:00Z") });



        AssertHas (html, "off center by about");
        AssertHasNot (html, "<tr><th>Centering</th><td><span class=\"badge good\">");
    }



    TEST_METHOD (Build_AnAlignmentRunOnADiskItCantUse_HasNoResultAndIsNotASection)
    {
        std::string  html = Build ({ MakeBuiltRun (DriveRunFixtures::MakeUnusableAlignment(), DriveTestKind::Alignment, "r1", "2026-12-13T10:00:00Z") });



        AssertHas (html, "No completed alignment test.");
        AssertHasNot (html, "Read strength of track");
    }



    TEST_METHOD (Build_ACrossCheckRun_HasItsOutcome_AndNoneWhenThereIsNo)
    {
        std::string  agree    = Build ({ MakeCrossCheckRun ("r1", "2026-12-13T10:00:00Z", true) });
        std::string  disagree = Build ({ MakeCrossCheckRun ("r1", "2026-12-13T10:00:00Z", false) });
        std::string  none     = Build ({ MakeSpeedRun ("r1", "2026-12-13T10:00:00Z", { 300.0 }) });



        AssertHas (agree, "<h2>Cross-check</h2>");
        AssertHas (agree, "The drives read each other&#39;s disks cleanly");
        AssertHas (disagree, "A third drive or a commercial disk is needed to find which is off.");
        AssertHasNot (none, "<h2>Cross-check</h2>");
    }



    TEST_METHOD (Build_AVerifiedDrive_HasTheVerifiedBadge_AndOneThatIsNotListsWhatIsMissing)
    {
        std::string  none      = Build ({});
        std::string  verified  = Build ({ MakeBuiltRun (DriveRunFixtures::MakeAlignment (DriveRunFixtures::End::Complete), DriveTestKind::Alignment, "r1", "2026-12-13T10:00:00Z") });



        AssertHas (none, "Verification: <span class=\"badge untested\">Not verified</span>");
        AssertHas (none, "<li>Full suite: not run yet</li>");
        AssertHas (none, "<li>Alignment or cross-check: not run yet</li>");
        AssertHas (verified, "<li>Full suite: not run yet</li>");
        AssertHas (verified, "<li>Alignment: passed on Dec 13</li>");
        AssertHasNot (verified, "badge good\">Verified");
    }



    TEST_METHOD (Build_ASuiteAndAnAlignmentTest_HasTheVerifiedBadgeAndNothingMissing)
    {
        DiagnosticRun  suite = MakeBuiltRun (DriveRunFixtures::MakeSpeed (DriveRunFixtures::End::Complete), DriveTestKind::Speed, "s1", "2026-12-13T09:00:00Z");
        std::string    html;



        suite.kind = DiagnosticRunKind::Suite;
        suite.reports.push_back (MakeBuiltRun (DriveRunFixtures::MakeStepper (DriveRunFixtures::End::Complete), DriveTestKind::Stepper, "s1", "2026-12-13T09:00:00Z").reports[0]);
        suite.reports.push_back (MakeVerifyRun ("v", "2026-12-13T09:00:00Z", MakeSectors ({}, VerifyResult::Pass)).reports[0]);

        html = Build ({ suite, MakeBuiltRun (DriveRunFixtures::MakeAlignment (DriveRunFixtures::End::Complete), DriveTestKind::Alignment, "r1", "2026-12-13T10:00:00Z") });

        AssertHas (html, "Verification: <span class=\"badge good\">Verified</span>");
        AssertHasNot (html, "<li>Needs");
        AssertHas (html, "Full suite");
    }



    TEST_METHOD (Build_AVerifyRunWithTwoHalves_HasEachGrid_TheOxideFinding_AndTheFormatLeft)
    {
        std::vector<VerifySector>  sectors  = MakeSectors ({}, VerifyResult::Pass);
        std::vector<VerifySector>  second   = MakeSectors ({ { 1, 0 }, { 1, 1 }, { 1, 2 } }, VerifyResult::BadDataChecksum);
        DiagnosticRun              run      = MakeRun ("v1", "2026-12-01T10:00:00Z", DiagnosticStatus::Complete);
        VerifyFindings             findings;
        std::vector<Byte>          results;
        std::string                html;



        findings.isOxideShedding = true;
        findings.leaveFormat     = VerifyLeaveFormat::ProDos;
        findings.formatOutcome   = VerifyFormatOutcome::Ready;
        findings.volumeName      = "SCRATCH";

        TrackVerifyTest::BuildSavedResults (sectors, second, true, findings, (Byte) DiagnosticStatus::Complete, kSlot, kDrive, 0, results);
        run.reports.push_back (MakeReport (TrackVerifyTest::kTestId, "2026-12-01T10:00:00Z", DiagnosticStatus::Complete, results));

        html = Build ({ run });

        AssertHas (html, "Sectors passed, each half a sector later");
        AssertHas (html, "Tracks and sectors, each half a sector later");
        AssertHas (html, "More sectors failed on each pass, on tracks that passed at first");
        AssertHas (html, "ProDOS, volume /SCRATCH");
    }
};
