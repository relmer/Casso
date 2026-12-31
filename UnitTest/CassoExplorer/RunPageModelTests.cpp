#include "Pch.h"

#include "DriveRunFixtures.h"
#include "CassoExplorer/Model/DrivePageModel.h"
#include "CassoExplorer/Model/DriveRunBuilder.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoExplorer/Model/RunPageModel.h"
#include "CassoLink/Diagnostics/CrossCheck.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/DriveSuite.h"
#include "CassoLink/Diagnostics/SurfaceTest.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RunPageModelTests
//
//  A saved run's page as data: the header, and for each kind of test the text
//  of its section, plus the health the tree and the drive's tiles take from
//  a saved run.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RunPageModelTests)
{
public:
    using End = DriveRunFixtures::End;

    static constexpr const char *  kNow = "2026-12-13T10:20:30Z";


    //  kNow as a page's title has it, in this computer's time zone.
    static std::wstring  GetNowText()
    {
        return DriveTestTreeModel::FormatTimestamp (DriveTestTreeModel::GetLocalTimestamp (kNow));
    }


    static Drive  MakeDrive()
    {
        Drive  drive;



        drive.id         = "d1";
        drive.label      = "Doug";
        drive.kind       = DriveKind::DiskII;
        drive.computerId = "c1";
        drive.position.kind        = DrivePositionKind::Slot;
        drive.position.slot        = DriveRunFixtures::kSlot;
        drive.position.driveNumber = DriveRunFixtures::kSecondDrive;

        return drive;
    }


    static Computer  MakeComputer()
    {
        Computer  computer;



        computer.id    = "c1";
        computer.label = "Den";

        return computer;
    }


    static DiagnosticRun  MakeRun (DriveTestKind kind, End end, const char * id = "r1")
    {
        DriveTestPageModel  model = (kind == DriveTestKind::Speed)   ? DriveRunFixtures::MakeSpeed (end)   :
                                    (kind == DriveTestKind::Verify)  ? DriveRunFixtures::MakeVerify (end)  :
                                    (kind == DriveTestKind::Stepper) ? DriveRunFixtures::MakeStepper (end) :
                                    (kind == DriveTestKind::Alignment) ? DriveRunFixtures::MakeAlignment (end) : DriveRunFixtures::MakeCapture (end);
        DiagnosticRun       run;



        DriveRunBuilder::Build (model, kind, kNow, run);

        run.id         = id;
        run.computerId = "c1";
        run.driveId    = "d1";

        return run;
    }


    static RunPageModel  MakePage (const DiagnosticRun & run)
    {
        RunPageModel  page;
        Drive         drive    = MakeDrive();
        Computer      computer = MakeComputer();



        page.Set (run, &drive, &computer);
        return page;
    }



    TEST_METHOD (Header_IsTheTestAndDateThenTheDriveComputerAndResult)
    {
        RunPageModel  page = MakePage (MakeRun (DriveTestKind::Speed, End::Complete));



        Assert::IsTrue (page.IsValid());
        Assert::AreEqual (L"Speed test, " + GetNowText(), page.GetHeader().title);
        Assert::AreEqual<size_t> (3, page.GetHeader().parts.size());
        Assert::AreEqual (std::wstring (L"Doug"),     page.GetHeader().parts[0]);
        Assert::AreEqual (std::wstring (L"Den"),      page.GetHeader().parts[1]);
        Assert::AreEqual (std::wstring (L"Complete"), page.GetHeader().parts[2]);
        Assert::AreEqual (std::wstring (RunPageModel::kGoToDriveText), page.GetHeader().linkText);
    }



    TEST_METHOD (Header_EachKindHasItsTitle)
    {
        Assert::AreEqual (L"Read/write test, " + GetNowText(),  MakePage (MakeRun (DriveTestKind::Verify,  End::Complete)).GetHeader().title);
        Assert::AreEqual (L"Track capture, " + GetNowText(), MakePage (MakeRun (DriveTestKind::Capture, End::Complete)).GetHeader().title);
        Assert::AreEqual (L"Stepper test, " + GetNowText(),      MakePage (MakeRun (DriveTestKind::Stepper, End::Complete)).GetHeader().title);
    }



    TEST_METHOD (Header_ADriveAndComputerThatAreGone_HaveUnknownLabels)
    {
        RunPageModel   page;
        DiagnosticRun  run = MakeRun (DriveTestKind::Speed, End::Failed);



        page.Set (run, nullptr, nullptr);

        Assert::AreEqual (std::wstring (L"Unknown drive"),    page.GetHeader().parts[0]);
        Assert::AreEqual (std::wstring (L"Unknown computer"), page.GetHeader().parts[1]);
        Assert::AreEqual (std::wstring (L"Failed"),           page.GetHeader().parts[2]);
    }



    TEST_METHOD (Speed_HasTheAverageReadingsAndSummary)
    {
        RunPageModel  page = MakePage (MakeRun (DriveTestKind::Speed, End::Complete));
        RunSection    section;



        Assert::AreEqual<size_t> (1, page.GetSections().size());

        section = page.GetSections()[0];

        Assert::IsTrue (section.kind == RunSectionKind::Speed);
        Assert::AreEqual (std::wstring (L"Speed"), section.heading);
        Assert::AreEqual<size_t> (2, section.readings.size());
        Assert::AreEqual (300.0, section.meanRpm, 0.01);
        Assert::IsTrue (section.rpmText.find (L"Average 300") == 0);
        Assert::IsTrue (section.summaryText.find (L"Lowest") != std::wstring::npos);
        Assert::IsTrue (section.summaryText.find (L"highest") != std::wstring::npos);
        Assert::IsTrue (section.hasHealth);
        Assert::IsTrue (section.health == DriveHealth::Good);
        Assert::IsTrue (section.outcomeText.empty());
        Assert::IsFalse (section.isFailure);
    }



    TEST_METHOD (Speed_ACanceledRun_IsStoppedAndNotFailed)
    {
        RunSection  section = MakePage (MakeRun (DriveTestKind::Speed, End::Canceled)).GetSections()[0];



        Assert::AreEqual (std::wstring (L"Stopped."), section.outcomeText);
        Assert::IsFalse (section.isFailure);
        Assert::IsTrue (section.health == DriveHealth::Untested);
    }



    TEST_METHOD (Speed_StoppedAfterAResult_HasTheAverageOfTheLast10Seconds)
    {
        DiagnosticRun             run = MakeRun (DriveTestKind::Speed, End::Canceled);
        std::deque<SpeedReading>  readings;
        RunSection                section;



        for (int second = 0; second <= 30; second++)
        {
            readings.push_back (SpeedReading { second * 1000, second < 20 ? 285.0 : 300.0 });
        }

        DriveSpeedTest::BuildResults (readings, (Byte) DiagnosticStatus::Canceled, DriveRunFixtures::kSlot, DriveRunFixtures::kSecondDrive, run.reports[0].results);

        section = MakePage (run).GetSections()[0];

        Assert::AreEqual (300.0, section.meanRpm, 0.01);
        Assert::AreEqual (std::wstring (L"Average 300.0 RPM over the last 10 seconds"), section.rpmText);
        Assert::AreEqual<size_t> (31, section.readings.size(), L"the chart has every reading");
        Assert::IsTrue (section.summaryText.ends_with (L"over the last minute"), L"the run has no range");
        Assert::AreEqual (285.0, section.range.lowest,  0.01, L"the lowest of the readings");
        Assert::AreEqual (300.0, section.range.highest, 0.01);
        Assert::IsTrue (section.outcomeText.empty());
        Assert::IsTrue (section.health == DriveHealth::Good);

        DriveSpeedTest::BuildResults (readings, (Byte) DiagnosticStatus::Canceled, DriveRunFixtures::kSlot, DriveRunFixtures::kSecondDrive, run.reports[0].results, SpeedRange { 280.0, 305.0 });

        section = MakePage (run).GetSections()[0];

        Assert::AreEqual (std::wstring (L"Lowest 280.0 and highest 305.0 RPM over the whole test. Average 290.3 RPM over the last minute."), section.summaryText);
        Assert::AreEqual (280.0, section.range.lowest,  0.01);
        Assert::AreEqual (305.0, section.range.highest, 0.01);
    }



    TEST_METHOD (Speed_AFailedRun_HasTheReasonAsAFailure)
    {
        DiagnosticRun  run     = MakeRun (DriveTestKind::Speed, End::Failed);
        RunSection     section = MakePage (run).GetSections()[0];



        Assert::IsTrue (section.isFailure);
        Assert::AreEqual (TextEncoding::Utf8ToWide (run.reports[0].summary), section.outcomeText);
    }



    TEST_METHOD (Verify_HasThePatternGridSummaryAndFailures)
    {
        RunSection  section = MakePage (MakeRun (DriveTestKind::Verify, End::Complete)).GetSections()[0];



        Assert::IsTrue (section.kind == RunSectionKind::Verify);
        Assert::AreEqual (std::wstring (L"Read/write test"), section.heading);
        Assert::IsTrue (section.optionsText.find (L"Pattern: ") == 0);
        Assert::IsTrue (section.optionsText.find (L", neighboring tracks checked") != std::wstring::npos);
        Assert::IsFalse (section.sectors.empty());
        Assert::IsFalse (section.summaryText.empty());
        Assert::IsFalse (section.failuresText.empty(), L"the missing sector is listed");
        Assert::IsTrue (section.health == DriveHealth::Warning, L"one failing sector");
    }



    TEST_METHOD (Capture_HasItsSummary_AndNoneWhenItDidNotFinish)
    {
        RunSection  done     = MakePage (MakeRun (DriveTestKind::Capture, End::Complete)).GetSections()[0];
        RunSection  canceled = MakePage (MakeRun (DriveTestKind::Capture, End::Canceled)).GetSections()[0];



        Assert::IsTrue (done.kind == RunSectionKind::Capture);
        Assert::AreEqual (std::wstring (L"Track capture"), done.heading);
        Assert::IsFalse (done.summaryText.empty());
        Assert::IsFalse (done.hasHealth);
        Assert::IsTrue (canceled.summaryText.empty());
        Assert::AreEqual (std::wstring (L"Stopped."), canceled.outcomeText);
    }



    TEST_METHOD (SetMissing_IsNotValid)
    {
        RunPageModel  page = MakePage (MakeRun (DriveTestKind::Speed, End::Complete));



        page.SetMissing();

        Assert::IsFalse (page.IsValid());
        Assert::IsTrue (page.GetSections().empty());
    }



    TEST_METHOD (Health_SpeedNearTheNominal_IsGood_AndFarIsBad)
    {
        DiagnosticRun             good     = MakeRun (DriveTestKind::Speed, End::Complete);
        DiagnosticRun             bad      = MakeRun (DriveTestKind::Speed, End::Complete);
        std::deque<SpeedReading>  readings = { { 0, 280.0 }, { 1000, 282.0 } };



        DriveSpeedTest::BuildResults (readings, (Byte) DiagnosticStatus::Complete, DriveRunFixtures::kSlot, DriveRunFixtures::kSecondDrive, bad.reports[0].results);

        Assert::IsTrue (DriveTestTreeModel::GetRunHealth (good) == DriveHealth::Good);
        Assert::IsTrue (DriveTestTreeModel::GetRunHealth (bad)  == DriveHealth::Bad);
    }



    TEST_METHOD (Health_ACanceledOrFailedRun_IsUntested)
    {
        Assert::IsTrue (DriveTestTreeModel::GetRunHealth (MakeRun (DriveTestKind::Speed,  End::Canceled)) == DriveHealth::Untested);
        Assert::IsTrue (DriveTestTreeModel::GetRunHealth (MakeRun (DriveTestKind::Verify, End::Failed))   == DriveHealth::Untested);
    }



    TEST_METHOD (Tree_AfterASave_ListsTheRunUnderItsDrive)
    {
        DiagnosticCatalogData  catalog;
        DriveRunsByDrive       runs;
        ComputerLinks          links;



        catalog.computers.push_back (MakeComputer());
        catalog.drives.push_back (MakeDrive());

        auto  before = DriveTestTreeModel::Build (catalog, links, runs);

        runs["d1"].push_back (MakeRun (DriveTestKind::Speed, End::Complete));

        auto  after = DriveTestTreeModel::Build (catalog, links, runs);

        Assert::IsTrue (before[0].children[0].children.empty());
        Assert::AreEqual<size_t> (1, after[0].children[0].children.size());
        Assert::AreEqual (DriveTestTreeModel::MakeRunNodeId ("d1", "r1"), after[0].children[0].children[0].id);
    }



    TEST_METHOD (DrivePage_AfterASave_HasTheTileHealthAndLastTested)
    {
        DrivePageModel              page;
        Drive                       drive    = MakeDrive();
        Computer                    computer = MakeComputer();
        std::vector<DiagnosticRun>  runs;



        page.Set (drive, &computer, true, runs);

        Assert::AreEqual (std::wstring (L"Never tested"), page.GetLastTestedText());
        Assert::IsTrue (page.GetTiles()[0].health == DriveHealth::Untested);

        runs.push_back (MakeRun (DriveTestKind::Speed, End::Complete));
        page.Set (drive, &computer, true, runs);

        Assert::AreEqual (L"Last tested " + DriveTestTreeModel::GetShortDate (DriveTestTreeModel::GetLocalTimestamp (kNow)), page.GetLastTestedText());
        Assert::IsTrue (page.GetTiles()[0].health == DriveHealth::Good, L"the speed tile");
    }



    TEST_METHOD (DrivePage_ANewerCanceledRun_KeepsTheEarlierHealth)
    {
        DrivePageModel              page;
        Drive                       drive    = MakeDrive();
        Computer                    computer = MakeComputer();
        std::vector<DiagnosticRun>  runs;



        runs.push_back (MakeRun (DriveTestKind::Speed, End::Canceled, "r2"));
        runs.push_back (MakeRun (DriveTestKind::Speed, End::Complete, "r1"));
        page.Set (drive, &computer, true, runs);

        Assert::IsTrue (page.GetTiles()[0].health == DriveHealth::Good);
    }



    TEST_METHOD (Stepper_HasTheReadsSummaryFindingsAndHealth)
    {
        RunSection  section = MakePage (MakeRun (DriveTestKind::Stepper, End::Complete)).GetSections()[0];



        Assert::IsTrue (section.kind == RunSectionKind::Stepper);
        Assert::AreEqual (std::wstring (L"Stepper test"), section.heading);
        Assert::IsTrue (section.stepper.tracks[DriveRunFixtures::kSteppedTrack].isTested);
        Assert::AreEqual (std::wstring (L"1 track and 1 position tested."), section.summaryText);
        Assert::AreEqual (std::wstring (L"Every step lands correctly."), section.failuresText);
        Assert::IsTrue (section.hasHealth);
        Assert::IsTrue (section.health == DriveHealth::Good);
    }



    TEST_METHOD (Alignment_HasTheReadsAndALineForEachFinding)
    {
        RunPageModel  page    = MakePage (MakeRun (DriveTestKind::Alignment, End::Complete));
        RunSection    section = page.GetSections()[0];



        Assert::AreEqual (L"Alignment test, " + GetNowText(), page.GetHeader().title);
        Assert::IsTrue (section.kind == RunSectionKind::Alignment);
        Assert::AreEqual (std::wstring (L"Alignment test"), section.heading);
        Assert::AreEqual<size_t> (AlignmentTest::kTrackCount, section.alignment.tracks.size());
        Assert::IsTrue (section.alignment.tracks[0].isTested);
        Assert::IsTrue (section.hasHealth);
        Assert::IsTrue (section.health == DriveHealth::Good);

        for (const DriveTestPageModel::AlignmentLine & line : section.alignmentLines)
        {
            Assert::IsTrue (line.isShown);
            Assert::IsTrue (line.level == AlignLevel::Green);
        }

        Assert::AreEqual (std::wstring (L"Head is centered"), section.alignmentLines[0].text);
    }



    TEST_METHOD (Alignment_ACanceledRun_HasTheOutcomeAndNoLines)
    {
        RunSection  section = MakePage (MakeRun (DriveTestKind::Alignment, End::Canceled)).GetSections()[0];



        Assert::AreEqual (std::wstring (L"Stopped."), section.outcomeText);
        Assert::IsFalse (section.alignmentLines[0].isShown);
        Assert::IsTrue (section.health == DriveHealth::Untested);
    }



    TEST_METHOD (Alignment_ADiskItCantUse_HasTheReasonAndNoHealth)
    {
        DiagnosticRun  run;



        Assert::AreEqual (S_OK, DriveRunBuilder::Build (DriveRunFixtures::MakeUnusableAlignment(), DriveTestKind::Alignment, kNow, run));

        run.id         = "r1";
        run.computerId = "c1";
        run.driveId    = "d1";

        RunSection  section = MakePage (run).GetSections()[0];



        Assert::IsTrue (section.alignmentLines[0].isShown);
        Assert::IsTrue (section.alignmentLines[0].level == AlignLevel::Red);
        Assert::IsTrue (section.health == DriveHealth::Untested);
    }



    TEST_METHOD (DrivePage_AfterAnAlignmentTest_HasTheAlignmentTileHealth)
    {
        DrivePageModel              page;
        Drive                       drive    = MakeDrive();
        Computer                    computer = MakeComputer();
        std::vector<DiagnosticRun>  runs;



        runs.push_back (MakeRun (DriveTestKind::Alignment, End::Complete));
        page.Set (drive, &computer, true, runs);

        Assert::AreEqual (std::wstring (L"Alignment"), page.GetTiles()[3].name);
        Assert::IsTrue (page.GetTiles()[3].health == DriveHealth::Good, L"the alignment tile");
    }



    TEST_METHOD (CrossCheck_HasTheOutcomeTheSpeedsAndEachRead)
    {
        DiagnosticRun     run;
        DiagnosticReport  report;
        CrossCheckData    data;
        RunSection        section;



        data.labelA     = "Doug";
        data.labelB     = "Dee";
        data.rpmA       = 299.5;
        data.rpmB       = 300.5;
        data.hasSpeedA  = true;
        data.hasSpeedB  = true;
        data.hasReadOnA = true;
        data.hasReadOnB = true;
        data.readOnA    = AlignmentFixtures::MakeRun (0.0, 0.0);
        data.readOnB    = AlignmentFixtures::MakeRun (0.0, 0.0);

        CrossCheck::BuildResults (data, CrossCheckSide::A, (Byte) DiagnosticStatus::Complete, DriveRunFixtures::kSlot, 1, report.results);

        report.testId      = CrossCheck::kTestId;
        report.status      = DiagnosticStatus::Complete;
        report.summary     = "x";
        report.drive.slot  = DriveRunFixtures::kSlot;
        report.drive.drive = 1;

        run.id         = "r1";
        run.timestamp  = kNow;
        run.status     = DiagnosticStatus::Complete;
        run.computerId = "c1";
        run.driveId    = "d1";
        run.reports.push_back (report);

        section = MakePage (run).GetSections()[0];

        Assert::AreEqual (L"Cross-check, " + GetNowText(), RunPageModel::GetTitleText (run));
        Assert::IsTrue (section.kind == RunSectionKind::CrossCheck);
        Assert::AreEqual (std::wstring (L"Cross-check"), section.heading);
        Assert::AreEqual (std::wstring (L"The drives read each other's disks cleanly, and both speeds are in range."), section.summaryText);
        Assert::AreEqual (std::wstring (L"Doug: 299.5 RPM. Dee: 300.5 RPM."), section.rpmText);
        Assert::IsTrue (section.failuresText.find (L"Dee read the disk Doug wrote: Alignment is good") != std::wstring::npos);
        Assert::IsTrue (section.hasHealth);
        Assert::IsTrue (section.health == DriveHealth::Good);
    }



    TEST_METHOD (DrivePage_AfterAStepperTest_HasTheStepperTileHealth)
    {
        DrivePageModel              page;
        Drive                       drive    = MakeDrive();
        Computer                    computer = MakeComputer();
        std::vector<DiagnosticRun>  runs;



        runs.push_back (MakeRun (DriveTestKind::Stepper, End::Complete));
        page.Set (drive, &computer, true, runs);

        Assert::AreEqual (std::wstring (L"Stepper"), page.GetTiles()[1].name);
        Assert::IsTrue (page.GetTiles()[1].health == DriveHealth::Good, L"the stepper tile");
    }


    TEST_METHOD (Verify_HasTheSecondHalf_TheOxideFinding_AndTheFormatLeft)
    {
        DiagnosticRun  run;
        RunSection     section;



        DriveRunBuilder::Build (DriveRunFixtures::MakeShedding(), DriveTestKind::Verify, kNow, run);
        run.id         = "r1";
        run.computerId = "c1";
        run.driveId    = "d1";

        section = MakePage (run).GetSections()[0];

        Assert::IsTrue (section.hasSecondHalf);
        Assert::IsFalse (section.secondHalf.empty());
        Assert::IsTrue (section.summaryText.find (L"half a sector later") != std::wstring::npos);
        Assert::IsTrue (section.summaryText.find (L"coating") != std::wstring::npos);
        Assert::IsTrue (section.summaryText.find (L"left formatted as ProDOS, volume /BLANK") != std::wstring::npos);
    }



    static DiagnosticReport  MakeSuiteText (Byte testId, const char * summary)
    {
        DiagnosticReport  report = MakeRun (DriveTestKind::Speed, End::Complete).reports[0];



        report.testId  = testId;
        report.summary = summary;
        report.results.clear();

        return report;
    }



    TEST_METHOD (Suite_HasASectionForEveryReport_WithTheDiskCheckAndResultHeadings)
    {
        DiagnosticRun     run   = MakeRun (DriveTestKind::Speed, End::Complete);
        RunPageModel      page;
        DiagnosticReport  speed = run.reports[0];



        run.kind = DiagnosticRunKind::Suite;
        run.reports.clear();
        run.reports.push_back (MakeSuiteText (DriveSuite::kCheckTestId, "The disk was checked and track 0 was formatted."));
        run.reports.push_back (speed);
        run.reports.push_back (MakeSuiteText (DriveSuite::kResultTestId, "The suite finished."));

        page = MakePage (run);

        Assert::AreEqual (L"Full suite, " + GetNowText(), page.GetHeader().title);
        Assert::AreEqual<size_t> (3, page.GetSections().size());
        //  The result is first, ahead of the steps.
        Assert::AreEqual (std::wstring (L"Full suite result"), page.GetSections()[0].heading);
        Assert::AreEqual (std::wstring (L"The suite finished."), page.GetSections()[0].summaryText);
        Assert::AreEqual (std::wstring (L"Disk check"),         page.GetSections()[1].heading);
        Assert::AreEqual (std::wstring (L"The disk was checked and track 0 was formatted."), page.GetSections()[1].summaryText);

        run.kind = DiagnosticRunKind::Quick;
        page     = MakePage (run);

        Assert::AreEqual (L"Quick suite, " + GetNowText(), page.GetHeader().title);
        Assert::AreEqual (std::wstring (L"Quick suite result"), page.GetSections()[0].heading);
    }



    //  Each step's line in a saved suite's summary is a step with its result,
    //  and the rest of the summary is text.
    TEST_METHOD (Suite_ResultHasAStepForEachLine)
    {
        DiagnosticReport  report = MakeSuiteText (DriveSuite::kResultTestId,
                                                  "The suite finished. 1 passed, 1 with a warning, 1 failed. Took 31:27.\n"
                                                  "Disk check and format of track 0: Passed, 0:12\n"
                                                  "Read/write test, Sparse: Warning, 4:01, 3 sectors failed\n"
                                                  "Alignment test, commercial disk: Failed, 1:02:03, head stops 1.20 quarter tracks apart");
        RunSection        section = RunPageModel::MakeSection (report);



        Assert::AreEqual (std::wstring (L"The suite finished. 1 passed, 1 with a warning, 1 failed. Took 31:27."), section.summaryText);
        Assert::AreEqual<size_t> (3, section.steps.size());

        Assert::AreEqual (std::wstring (L"Disk check and format of track 0"), section.steps[0].name);
        Assert::IsTrue   (section.steps[0].state == DriveSuiteStepState::Passed);
        Assert::AreEqual (std::wstring (L"0:12"), section.steps[0].timeText);
        Assert::IsTrue   (section.steps[0].detailText.empty());

        Assert::AreEqual (std::wstring (L"Read/write test, Sparse"), section.steps[1].name);
        Assert::IsTrue   (section.steps[1].state == DriveSuiteStepState::Warning);
        Assert::AreEqual (std::wstring (L"3 sectors failed"), section.steps[1].detailText);

        Assert::IsTrue   (section.steps[2].state == DriveSuiteStepState::Failed);
        Assert::AreEqual (std::wstring (L"1:02:03"), section.steps[2].timeText);
    }



    //  A suite that ended early has its reason as the outcome, apart from the
    //  steps.
    TEST_METHOD (Suite_ThatFailed_HasItsStepsApartFromTheReason)
    {
        DiagnosticReport  report = MakeSuiteText (DriveSuite::kResultTestId, "A step failed.\nStepper test: Failed, 5:12, 2 problems");
        RunSection        section;



        report.status = DiagnosticStatus::Failed;
        section       = RunPageModel::MakeSection (report);

        Assert::AreEqual (std::wstring (L"A step failed."), section.outcomeText);
        Assert::IsTrue (section.summaryText.empty());
        Assert::AreEqual<size_t> (1, section.steps.size());
    }



    //  A suite's section whose summary is the reason it failed has it once.
    TEST_METHOD (Suite_AFailedSection_HasItsReasonOnce)
    {
        DiagnosticRun     run = MakeRun (DriveTestKind::Speed, End::Complete);
        DiagnosticReport  result;
        RunPageModel      page;



        result.testId  = DriveSuite::kResultTestId;
        result.status  = DiagnosticStatus::Failed;
        result.summary = "A step failed.";

        run.kind = DiagnosticRunKind::Suite;
        run.reports.push_back (result);

        page = MakePage (run);

        Assert::AreEqual (std::wstring (L"A step failed."), page.GetSections().front().outcomeText);
        Assert::IsTrue (page.GetSections().front().summaryText.empty());
    }



    TEST_METHOD (Suite_HealthIsTheWorstOfItsSections)
    {
        DiagnosticRun     run   = MakeRun (DriveTestKind::Verify, End::Complete);
        DiagnosticReport  speed = MakeRun (DriveTestKind::Speed, End::Complete).reports[0];
        RunPageModel      page;



        run.kind = DiagnosticRunKind::Suite;
        run.reports.push_back (speed);

        page = MakePage (run);

        Assert::AreEqual<size_t> (2, page.GetSections().size());
        Assert::IsTrue (page.GetHealth() == DriveTestTreeModel::GetWorstHealth ({ page.GetSections()[0].health, page.GetSections()[1].health }));
    }



    //  The verdict's section is first, and the suite's result is its steps.
    TEST_METHOD (Set_ASurfaceTest_HasTheVerdictAndTheBadTracks)
    {
        DiagnosticRun     run;
        DiagnosticReport  report;
        SurfaceData       data;
        RunPageModel      model;



        data.verdict         = SurfaceVerdict::BadSpots;
        data.isDriveVerified = true;
        data.spots[17]       = 1 << 4;

        SurfaceTest::Encode (data, report.results);

        report.testId = SurfaceTest::kTestId;
        report.status = DiagnosticStatus::Complete;
        run.status    = DiagnosticStatus::Complete;
        run.reports.push_back (report);

        report.testId  = DriveSuite::kResultTestId;
        report.summary = "The surface test finished.";
        report.results.clear();
        run.reports.push_back (report);

        model.Set (run, nullptr, nullptr);

        Assert::IsTrue (RunPageModel::GetTitleText (run).starts_with (L"Surface test, "));
        Assert::IsTrue (model.GetHealth() == DriveHealth::Bad);
        Assert::IsTrue (model.GetSections()[0].summaryText.starts_with (L"This disk has a bad sector."));
        Assert::AreEqual<std::wstring> (L"Track 17: Sector 4", model.GetSections()[0].failuresText);
        Assert::AreEqual<std::wstring> (L"Steps", model.GetSections()[1].heading);
    }


    TEST_METHOD (Set_ASurfaceTestThatADriveFaultStopped_IsBad)
    {
        DiagnosticRun     run;
        DiagnosticReport  report;
        SurfaceData       data;
        RunPageModel      model;



        data.verdict        = SurfaceVerdict::DriveFault;
        data.isSpeedOutside = true;

        SurfaceTest::Encode (data, report.results);

        report.testId = SurfaceTest::kTestId;
        report.status = DiagnosticStatus::Failed;
        run.status    = DiagnosticStatus::Failed;
        run.reports.push_back (report);

        model.Set (run, nullptr, nullptr);

        Assert::IsTrue (model.GetSections()[0].health == DriveHealth::Bad);
    }
};
