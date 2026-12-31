#include "Pch.h"

#include "DriveRunFixtures.h"
#include "CassoExplorer/Model/DrivePageModel.h"
#include "CassoExplorer/Model/DriveRunBuilder.h"
#include "CassoExplorer/Model/DriveVerification.h"
#include "CassoLink/Diagnostics/CrossCheck.h"
#include "CassoLink/Diagnostics/SurfaceTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerificationTests
//
//  Whether a drive is verified, from its runs: each combination of a suite
//  pass with an alignment test or a cross-check, each later result that
//  clears it, the runs that are not results, and what the drive page and its
//  tree row have.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveVerificationTests)
{
public:
    using End = DriveRunFixtures::End;

    static constexpr const char *  kT1 = "2026-12-10T10:00:00Z";
    static constexpr const char *  kT2 = "2026-12-11T10:00:00Z";
    static constexpr const char *  kT3 = "2026-12-12T10:00:00Z";
    static constexpr double        kOffCenterQuarterSteps = 2.0;


    static DiagnosticRun  MakeRun (const DriveTestPageModel & model, DriveTestKind kind, const char * timestamp)
    {
        DiagnosticRun  run;



        Assert::AreEqual (S_OK, DriveRunBuilder::Build (model, kind, timestamp, run));

        run.id = std::string (timestamp) + std::to_string ((int) kind);

        return run;
    }


    static DriveTestPageModel  MakeGoodVerify()
    {
        DriveTestPageModel                                           model;
        std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack>  results;



        results.fill (VerifyResult::Pass);

        model.SetDriveMap (DriveRunFixtures::kBothDrives);
        model.SelectIndex (1);
        model.SetSlot (DriveRunFixtures::kSlot);
        model.StartVerify();

        for (int track = 0; track < TrackVerifyTest::kTrackCount; track++)
        {
            model.AddTrackResults (1, track, results);
        }

        model.Finish (S_OK, DriveRunFixtures::MakeStatus());

        return model;
    }


    //  A suite of the speed test, the stepper test, and the verify. A suite
    //  that passes has a verify with no failing sector.
    static DiagnosticRun  MakeSuite (bool isPassing, const char * timestamp)
    {
        DiagnosticRun  run;



        run.kind      = DiagnosticRunKind::Suite;
        run.id        = std::string ("suite") + timestamp;
        run.timestamp = timestamp;
        run.status    = DiagnosticStatus::Complete;

        run.reports.push_back (MakeRun (DriveRunFixtures::MakeSpeed   (End::Complete), DriveTestKind::Speed,   timestamp).reports[0]);
        run.reports.push_back (MakeRun (DriveRunFixtures::MakeStepper (End::Complete), DriveTestKind::Stepper, timestamp).reports[0]);
        run.reports.push_back (MakeRun (isPassing ? MakeGoodVerify() : DriveRunFixtures::MakeVerify (End::Complete), DriveTestKind::Verify, timestamp).reports[0]);

        Assert::IsTrue (DriveTestTreeModel::GetRunHealth (run) == (isPassing ? DriveHealth::Good : DriveHealth::Warning), L"the suite has the health the fixture is built for");

        return run;
    }


    static DiagnosticRun  MakeAlignment (bool isPassing, const char * timestamp)
    {
        DiagnosticRun  run = MakeRun (isPassing ? DriveRunFixtures::MakeAlignment (End::Complete)
                                                : DriveRunFixtures::MakeAlignment (End::Complete, kOffCenterQuarterSteps, kOffCenterQuarterSteps),
                                      DriveTestKind::Alignment, timestamp);



        Assert::IsTrue (DriveTestTreeModel::GetRunHealth (run) == (isPassing ? DriveHealth::Good : DriveHealth::Warning) ||
                        (!isPassing && DriveTestTreeModel::GetRunHealth (run) == DriveHealth::Bad),
                        L"the alignment run has the health its test expects");

        return run;
    }


    static DiagnosticRun  MakeCrossCheck (bool isPassing, const char * timestamp)
    {
        DiagnosticRun     run;
        DiagnosticReport  report;
        CrossCheckData    data;



        data.labelA     = "A";
        data.labelB     = "B";
        data.rpmA       = 300.0;
        data.rpmB       = 300.0;
        data.hasSpeedA  = true;
        data.hasSpeedB  = true;
        data.hasReadOnA = true;
        data.hasReadOnB = true;
        data.readOnA    = AlignmentFixtures::MakeRun (0.0, 0.0);
        data.readOnB    = isPassing ? AlignmentFixtures::MakeRun (0.0, 0.0) : AlignmentFixtures::MakeRun (kOffCenterQuarterSteps, kOffCenterQuarterSteps);

        CrossCheck::BuildResults (data, CrossCheckSide::A, (Byte) DiagnosticStatus::Complete, DriveRunFixtures::kSlot, 1, report.results);

        report.testId      = CrossCheck::kTestId;
        report.timestamp   = timestamp;
        report.status      = DiagnosticStatus::Complete;
        report.summary     = "cross-check";
        report.drive.slot  = DriveRunFixtures::kSlot;
        report.drive.drive = 1;

        run.id        = std::string ("cross") + timestamp;
        run.timestamp = timestamp;
        run.status    = DiagnosticStatus::Complete;
        run.reports.push_back (report);

        Assert::IsTrue ((DriveTestTreeModel::GetRunHealth (run) == DriveHealth::Good) == isPassing, L"the cross-check has the health its test expects");

        return run;
    }


    static void  AssertLines (const DriveVerificationStatus & status, const wchar_t * suite, const wchar_t * reference)
    {
        std::vector<std::wstring>  lines = DriveVerification::GetRequirementLines (status);



        Assert::AreEqual<size_t> (2, lines.size());
        Assert::AreEqual (std::wstring (suite),     lines[0]);
        Assert::AreEqual (std::wstring (reference), lines[1]);
    }


    static bool  IsVerified (const std::vector<DiagnosticRun> & runs)
    {
        return DriveVerification::IsVerified (runs);
    }


    TEST_METHOD (Evaluate_NoRuns_IsNotVerified_AndNeedsBoth)
    {
        DriveVerificationStatus  status = DriveVerification::Evaluate ({});



        Assert::IsFalse (status.IsVerified());
        Assert::IsFalse (status.suite.IsPassed());
        Assert::IsFalse (status.reference.IsPassed());
        AssertLines (status, L"Full suite: not run yet", L"Alignment or cross-check: not run yet");
    }


    TEST_METHOD (Evaluate_ASuitePassAlone_NeedsAnAlignmentTestOrACrossCheck)
    {
        std::vector<DiagnosticRun>  runs   = { MakeSuite (true, kT1) };
        DriveVerificationStatus     status = DriveVerification::Evaluate (runs);



        Assert::IsTrue (status.suite.IsPassed());
        Assert::IsFalse (IsVerified (runs));
        AssertLines (status, L"Full suite: passed on Dec 10", L"Alignment or cross-check: not run yet");
    }


    TEST_METHOD (Evaluate_ASuiteWithItsAlignmentTest_IsBothRequirements)
    {
        DriveVerificationStatus  status;
        DiagnosticRun            good      = MakeSuite (true, kT1);
        DiagnosticRun            offCenter = MakeSuite (true, kT1);



        good.reports.push_back      (MakeAlignment (true,  kT1).reports[0]);
        offCenter.reports.push_back (MakeAlignment (false, kT1).reports[0]);

        status = DriveVerification::Evaluate ({ good });

        Assert::IsTrue (status.suite.IsPassed());
        Assert::IsTrue (status.reference.IsPassed());
        Assert::IsFalse (status.isCrossCheck);
        Assert::IsTrue (IsVerified ({ good }), L"one full suite with its alignment test verifies a drive");

        status = DriveVerification::Evaluate ({ offCenter });

        Assert::IsTrue  (status.suite.IsPassed(), L"the alignment test isn't part of the suite's health");
        Assert::IsFalse (status.reference.IsPassed());
        Assert::IsFalse (IsVerified ({ offCenter }));
    }


    TEST_METHOD (Evaluate_AnAlignmentPassAlone_NeedsAFullSuitePass)
    {
        std::vector<DiagnosticRun>  runs   = { MakeAlignment (true, kT1) };
        DriveVerificationStatus     status = DriveVerification::Evaluate (runs);



        Assert::IsTrue (status.reference.IsPassed());
        Assert::IsFalse (IsVerified (runs));
        AssertLines (status, L"Full suite: not run yet", L"Alignment: passed on Dec 10");
    }


    TEST_METHOD (GetRequirementLines_HasTheStateAndDateOfEachResult)
    {
        DiagnosticRun  stopped  = MakeSuite (true, kT1);
        DiagnosticRun  canceled = MakeSuite (true, kT1);
        DiagnosticRun  quick    = MakeSuite (false, kT2);



        stopped.status = DiagnosticStatus::Canceled;
        quick.kind     = DiagnosticRunKind::Quick;

        canceled.status = DiagnosticStatus::Canceled;
        canceled.reports.clear();

        AssertLines (DriveVerification::Evaluate ({ MakeSuite (false, kT1), MakeAlignment (false, kT2) }), L"Full suite: warning on Dec 10", L"Alignment: failed on Dec 11");
        AssertLines (DriveVerification::Evaluate ({ stopped, MakeCrossCheck (true, kT3) }), L"Full suite: stopped on Dec 10", L"Cross-check: passed on Dec 12");
        AssertLines (DriveVerification::Evaluate ({ canceled }), L"Full suite: no result yet", L"Alignment or cross-check: not run yet");
        AssertLines (DriveVerification::Evaluate ({ MakeSuite (true, kT1), quick }), L"Full suite: needed because a test had a warning or failed on Dec 11", L"Alignment or cross-check: not run yet");
    }


    TEST_METHOD (Evaluate_ASuitePassAndAnAlignmentPass_IsVerified)
    {
        std::vector<DiagnosticRun>  runs = { MakeSuite (true, kT1), MakeAlignment (true, kT2) };



        Assert::IsTrue (IsVerified (runs));
        Assert::IsTrue (DriveVerification::GetRequirementLines (DriveVerification::Evaluate (runs)).empty());
    }


    TEST_METHOD (Evaluate_ASuitePassAndACrossCheckPass_IsVerified)
    {
        std::vector<DiagnosticRun>  runs = { MakeSuite (true, kT1), MakeCrossCheck (true, kT2) };



        Assert::IsTrue (IsVerified (runs));
    }


    TEST_METHOD (Evaluate_TheOrderOfTheSavedRuns_DoesNotMatter)
    {
        std::vector<DiagnosticRun>  runs = { MakeAlignment (true, kT2), MakeSuite (true, kT1) };



        Assert::IsTrue (IsVerified (runs));
    }


    //  A quick suite that passes adds nothing, and one with a fault means the
    //  drive needs the full suite again.
    TEST_METHOD (Evaluate_AQuickSuite_CountsOnlyWhenItFindsAFault)
    {
        DiagnosticRun  passing = MakeSuite (true,  kT1);
        DiagnosticRun  failing = MakeSuite (false, kT3);



        passing.kind = DiagnosticRunKind::Quick;
        failing.kind = DiagnosticRunKind::Quick;

        Assert::IsFalse (IsVerified ({ passing, MakeAlignment (true, kT2) }), L"a quick pass isn't the full suite");
        Assert::IsFalse (IsVerified ({ MakeSuite (true, kT1), MakeAlignment (true, kT2), failing }), L"a fault in the quick suite counts");

        passing.timestamp = kT3;

        Assert::IsTrue (IsVerified ({ MakeSuite (true, kT1), MakeAlignment (true, kT2), passing }), L"the drive is verified after a later quick pass");
        Assert::IsFalse (IsVerified ({ MakeSuite (false, kT1), MakeAlignment (true, kT2), passing }), L"a quick pass doesn't clear a failed full suite");
    }


    TEST_METHOD (Evaluate_ASuiteWithAWarning_IsNotAPass)
    {
        std::vector<DiagnosticRun>  runs = { MakeSuite (false, kT1), MakeAlignment (true, kT2) };



        Assert::IsFalse (IsVerified (runs));
        Assert::IsFalse (DriveVerification::Evaluate (runs).suite.IsPassed());
    }


    TEST_METHOD (Evaluate_ALaterFailingSuite_ClearsIt)
    {
        std::vector<DiagnosticRun>  runs = { MakeSuite (true, kT1), MakeAlignment (true, kT2), MakeSuite (false, kT3) };



        Assert::IsFalse (IsVerified (runs));
        Assert::IsTrue (DriveVerification::Evaluate (runs).reference.IsPassed());
    }


    static DiagnosticRun  MakeSurface (SurfaceVerdict verdict, const char * timestamp)
    {
        DiagnosticRun     run;
        DiagnosticReport  report;
        SurfaceData       data;



        data.verdict         = verdict;
        data.isDriveVerified = true;

        SurfaceTest::Encode (data, report.results);

        report.testId = SurfaceTest::kTestId;
        report.status = DiagnosticStatus::Complete;

        run.id        = std::string ("surface") + timestamp;
        run.timestamp = timestamp;
        run.status    = DiagnosticStatus::Complete;
        run.reports.push_back (report);

        return run;
    }


    TEST_METHOD (Evaluate_ALaterSurfaceTestWithADriveFault_ClearsIt)
    {
        std::vector<DiagnosticRun>  runs = { MakeSuite (true, kT1), MakeAlignment (true, kT1), MakeSurface (SurfaceVerdict::BadSpots, kT2) };



        Assert::IsTrue (IsVerified (runs), L"a drive is verified after a fault of the disk");

        runs.push_back (MakeSurface (SurfaceVerdict::DriveFault, kT3));

        Assert::IsFalse (DriveVerification::Evaluate (runs).suite.IsPassed());
    }


    TEST_METHOD (Evaluate_AFailureOnTheReferenceDisk_ClearsIt)
    {
        DiagnosticCatalogData       catalog;
        DiskDiagnosis::RunsByDrive  runs;
        TestDisk                    disk;



        disk.id   = "disk";
        runs["d"] = { MakeSuite (true, kT1), MakeAlignment (true, kT1), MakeRun (DriveRunFixtures::MakeVerify (End::Complete), DriveTestKind::Verify, kT2) };

        runs["d"].back().diskId = disk.id;
        catalog.disks           = { disk };

        Assert::IsTrue (DriveVerification::IsVerified (runs["d"], DiskDiagnosis::Build (runs, catalog)), L"a failure on another disk");

        catalog.disks[0].isReference = true;

        Assert::IsFalse (DriveVerification::IsVerified (runs["d"], DiskDiagnosis::Build (runs, catalog)));
    }


    TEST_METHOD (GetLastGoodRpm_IsTheNewestSpeedInRange_FromARunWithNoDriveFault)
    {
        std::vector<DiagnosticRun>  runs  = { MakeRun (DriveRunFixtures::MakeSpeed (End::Complete), DriveTestKind::Speed, kT1) };
        DiagnosticRun               fault = MakeSurface (SurfaceVerdict::DriveFault, kT2);



        Assert::AreEqual (0.0, DriveVerification::GetLastGoodRpm ({}));
        Assert::AreEqual (300.0, DriveVerification::GetLastGoodRpm (runs), 0.1);

        fault.reports.push_back (runs[0].reports[0]);

        Assert::AreEqual (0.0, DriveVerification::GetLastGoodRpm ({ fault }));
    }


    TEST_METHOD (Evaluate_ALaterFailingAlignmentTest_ClearsIt)
    {
        std::vector<DiagnosticRun>  runs = { MakeSuite (true, kT1), MakeAlignment (true, kT2), MakeAlignment (false, kT3) };



        Assert::IsFalse (IsVerified (runs));
        Assert::IsTrue (DriveVerification::Evaluate (runs).suite.IsPassed());
    }


    TEST_METHOD (Evaluate_ALaterFailingCrossCheck_ClearsIt)
    {
        std::vector<DiagnosticRun>  runs = { MakeSuite (true, kT1), MakeCrossCheck (true, kT2), MakeCrossCheck (false, kT3) };



        Assert::IsFalse (IsVerified (runs));
    }


    TEST_METHOD (Evaluate_ALaterPassAfterAFailure_VerifiesAgain)
    {
        std::vector<DiagnosticRun>  runs = { MakeSuite (false, kT1), MakeAlignment (false, kT1), MakeSuite (true, kT2), MakeAlignment (true, kT3) };



        Assert::IsTrue (IsVerified (runs));
    }


    TEST_METHOD (Evaluate_ANewerPassOfEitherKind_ReplacesAnOlderFailureOfTheOther)
    {
        std::vector<DiagnosticRun>  runs = { MakeSuite (true, kT1), MakeAlignment (false, kT1), MakeCrossCheck (true, kT2) };



        Assert::IsTrue (IsVerified (runs), L"the cross-check is the newest result of the two");
    }


    TEST_METHOD (Evaluate_ACanceledAlignmentTestLater_IsNotAResult)
    {
        DiagnosticRun               canceled = MakeRun (DriveRunFixtures::MakeAlignment (End::Canceled), DriveTestKind::Alignment, kT3);
        std::vector<DiagnosticRun>  runs     = { MakeSuite (true, kT1), MakeAlignment (true, kT2), canceled };



        Assert::IsTrue (canceled.status == DiagnosticStatus::Canceled);
        Assert::IsTrue (IsVerified (runs));
    }


    TEST_METHOD (Evaluate_AnAlignmentTestOnADiskItCantUse_IsNotAResult)
    {
        DiagnosticRun               unusable = MakeRun (DriveRunFixtures::MakeUnusableAlignment(), DriveTestKind::Alignment, kT3);
        std::vector<DiagnosticRun>  runs     = { MakeSuite (true, kT1), MakeAlignment (true, kT2), unusable };



        Assert::IsTrue (IsVerified (runs));
    }


    TEST_METHOD (Evaluate_ASuiteThatWasCanceled_IsNotAResult)
    {
        DiagnosticRun               canceled = MakeSuite (false, kT3);
        std::vector<DiagnosticRun>  runs;



        canceled.status = DiagnosticStatus::Canceled;
        canceled.reports.clear();

        runs = { MakeSuite (true, kT1), MakeAlignment (true, kT2), canceled };

        Assert::IsTrue (IsVerified (runs));
    }


    TEST_METHOD (DrivePageModel_Set_ComputesTheBadgeAndWhatIsMissingFromTheRuns)
    {
        DrivePageModel  model;
        Drive           drive;
        Computer        computer;



        drive.id         = "d1";
        drive.label      = "Doug";
        drive.kind       = DriveKind::Apple525;
        drive.computerId = "c1";
        drive.isDetected = true;

        computer.id    = "c1";
        computer.label = "Den";

        model.Set (drive, &computer, true, { MakeSuite (true, kT1) });

        Assert::AreEqual (std::wstring (L"Not verified"), model.GetHeader().badgeText);
        Assert::AreEqual (std::wstring (L"Full suite: passed on Dec 10\nAlignment or cross-check: not run yet"), model.GetRequirementText());
        Assert::AreEqual (std::wstring (L"A verified drive has passed the full suite, and either the alignment test or a cross-check. To verify this drive, run the alignment test or a cross-check."),
                          model.GetHeader().badgeTip);

        //  The suite passed, so the alignment test is the primary step, and the
        //  suite's has no button.
        Assert::IsTrue (model.GetVerdict().steps[0].buttonText.empty());
        Assert::IsTrue (model.GetVerdict().steps[1].isPrimary);
        Assert::AreEqual (std::wstring (L"No problems found"), model.GetVerdict().heading);
        Assert::AreEqual (std::wstring (L"To verify this drive, pass the full suite and either the alignment test or a cross-check."), model.GetVerdict().verifyText);

        model.Set (drive, &computer, true, {});
        Assert::IsTrue (model.GetHeader().badgeTip.ends_with (L"run the full suite, then the alignment test or a cross-check. The quick suite doesn't count."));

        model.Set (drive, &computer, true, { MakeAlignment (true, kT1) });
        Assert::IsTrue (model.GetHeader().badgeTip.ends_with (L"To verify this drive, run the full suite. The quick suite doesn't count."));

        model.Set (drive, &computer, true, { MakeSuite (true, kT1), MakeAlignment (true, kT2) });

        Assert::AreEqual (std::wstring (L"Verified"), model.GetHeader().badgeText);
        Assert::IsTrue (model.GetHeader().badgeKind == DriveBadgeKind::Success);
        Assert::IsTrue (model.GetRequirementText().empty());
        Assert::IsTrue (model.GetHeader().badgeTip.empty());
        Assert::IsTrue (model.GetVerdict().steps.empty(), L"a verified drive has no steps");
        Assert::AreEqual (std::wstring (L"Verified: this drive passed every test"), model.GetVerdict().heading);
        Assert::IsTrue (model.GetVerdict().health == DriveHealth::Good);
        Assert::IsTrue (model.GetTiles()[3].health == DriveHealth::Good, L"the alignment tile has the latest alignment result");
    }
};
