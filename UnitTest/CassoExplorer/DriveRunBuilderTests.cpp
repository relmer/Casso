#include "Pch.h"

#include "../UiTests/InMemoryFileSystem.h"
#include "DriveRunFixtures.h"
#include "CassoExplorer/Model/DriveRunBuilder.h"
#include "CassoExplorer/Model/DriveRunRecorder.h"
#include "CassoExplorer/Model/DriveTestConnections.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRunBuilderTests
//
//  The run saved for each test the drive test page runs, for a test that
//  ended, failed, and was canceled, and the recorder that saves it under the
//  drive that was tested, once.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveRunBuilderTests)
{
public:
    using End = DriveRunFixtures::End;

    static constexpr const wchar_t *  kRoot = L"C:/Profile";
    static constexpr const char *     kNow  = "2026-12-12T10:00:00Z";
    static constexpr const char *     kLink = "Home";


    static DriveTestLinkInfo  MakeLink()
    {
        DriveTestLinkInfo  info;



        info.link      = kLink;
        info.model     = "Apple //e";
        info.isReady   = true;
        info.positions = DriveTestConnections::GetDetectedPositions (info.model, DriveController::DiskII, DriveRunFixtures::kBothDrives);

        return info;
    }


    static DiagnosticStatus  GetExpected (End end)
    {
        return end == End::Complete ? DiagnosticStatus::Complete : end == End::Canceled ? DiagnosticStatus::Canceled : DiagnosticStatus::Failed;
    }


    static DriveTestPageModel  Make (DriveTestKind kind, End end)
    {
        return kind == DriveTestKind::Speed   ? DriveRunFixtures::MakeSpeed (end)   :
               kind == DriveTestKind::Verify  ? DriveRunFixtures::MakeVerify (end)  :
               kind == DriveTestKind::Stepper ? DriveRunFixtures::MakeStepper (end) :
               kind == DriveTestKind::Alignment ? DriveRunFixtures::MakeAlignment (end) : DriveRunFixtures::MakeCapture (end);
    }


    static constexpr DriveTestKind  kKinds[] = { DriveTestKind::Speed, DriveTestKind::Verify, DriveTestKind::Capture, DriveTestKind::Stepper, DriveTestKind::Alignment };
    static constexpr End            kEnds[]  = { End::Complete, End::Canceled, End::Failed };



    TEST_METHOD (Build_EachKindAndEnd_HasOneReportWithTheStatusAndTheDrive)
    {
        for (DriveTestKind kind : kKinds)
        {
            for (End end : kEnds)
            {
                DriveTestPageModel  model = Make (kind, end);
                DiagnosticRun       run;



                Assert::AreEqual (S_OK, DriveRunBuilder::Build (model, kind, kNow, run));

                Assert::IsTrue (run.kind == DiagnosticRunKind::Test);
                Assert::IsTrue (run.status == GetExpected (end));
                Assert::AreEqual (std::string (kNow), run.timestamp);
                Assert::AreEqual<size_t> (1, run.reports.size());
                Assert::IsTrue (run.reports[0].status == GetExpected (end));
                Assert::AreEqual<int> (DriveRunFixtures::kSecondDrive, run.reports[0].drive.drive);
                Assert::AreEqual<int> (DriveRunFixtures::kSlot, run.reports[0].drive.slot);
                Assert::AreEqual (S_OK, run.reports[0].Validate());
            }
        }
    }



    TEST_METHOD (Build_EachKind_HasTheTestIdAndItsResults)
    {
        DiagnosticRun  speed;
        DiagnosticRun  verify;
        DiagnosticRun  capture;



        Assert::AreEqual (S_OK, DriveRunBuilder::Build (DriveRunFixtures::MakeSpeed   (End::Complete), DriveTestKind::Speed,   kNow, speed));
        Assert::AreEqual (S_OK, DriveRunBuilder::Build (DriveRunFixtures::MakeVerify  (End::Complete), DriveTestKind::Verify,  kNow, verify));
        Assert::AreEqual (S_OK, DriveRunBuilder::Build (DriveRunFixtures::MakeCapture (End::Complete), DriveTestKind::Capture, kNow, capture));

        Assert::AreEqual<int> (DriveSpeedTest::kTestId,   speed.reports[0].testId);
        Assert::AreEqual<int> (TrackVerifyTest::kTestId,  verify.reports[0].testId);
        Assert::AreEqual<int> (TrackCaptureTest::kTestId, capture.reports[0].testId);

        std::vector<SpeedReading>   readings;
        std::vector<VerifySector>   sectors;
        TrackCaptureResult          image;

        Assert::AreEqual (S_OK, DriveSpeedTest::DecodeReadings (speed.reports[0].results, readings));
        Assert::AreEqual<size_t> (2, readings.size());
        Assert::AreEqual (S_OK, TrackVerifyTest::DecodeSectors (verify.reports[0].results, sectors));
        Assert::AreEqual (S_OK, TrackCaptureTest::DecodeResults (capture.reports[0].results, image));
        Assert::IsFalse (image.woz.empty());
        Assert::IsFalse (speed.reports[0].summary.empty());
        Assert::IsFalse (verify.reports[0].summary.empty());
        Assert::IsFalse (capture.reports[0].summary.empty());
    }



    TEST_METHOD (Build_AFailedRun_HasTheReasonAsItsSummary)
    {
        DiagnosticRun  run;



        Assert::AreEqual (S_OK, DriveRunBuilder::Build (DriveRunFixtures::MakeSpeed (End::Failed), DriveTestKind::Speed, kNow, run));
        Assert::IsFalse (run.reports[0].summary.empty());
    }



    TEST_METHOD (Build_ACanceledCapture_HasThePositionAndNoImage)
    {
        DiagnosticRun       run;
        TrackCaptureResult  image;



        Assert::AreEqual (S_OK, DriveRunBuilder::Build (DriveRunFixtures::MakeCapture (End::Canceled), DriveTestKind::Capture, kNow, run));
        Assert::AreEqual (S_OK, TrackCaptureTest::DecodeResults (run.reports[0].results, image));
        Assert::IsTrue (image.woz.empty());
        Assert::AreEqual (DriveRunFixtures::kCaptureTrack * QuarterTrackScan::kPositionsPerTrack + DriveRunFixtures::kCaptureQuarter, image.position);
    }



    TEST_METHOD (Build_RoundTripsThroughTheStoredText)
    {
        DiagnosticRun  run;
        DiagnosticRun  loaded;
        std::string    text;



        Assert::AreEqual (S_OK, DriveRunBuilder::Build (DriveRunFixtures::MakeVerify (End::Failed), DriveTestKind::Verify, kNow, run));
        run.id = "r1";

        Assert::AreEqual (S_OK, DiagnosticStore::ToRunText (run, text));
        Assert::AreEqual (S_OK, DiagnosticStore::FromRunText (text, loaded));
        Assert::IsTrue (loaded.status == DiagnosticStatus::Failed);
        Assert::IsTrue (loaded.reports[0].results == run.reports[0].results);
    }



    TEST_METHOD (Build_ARunThatHasNotEnded_IsBusy)
    {
        DriveTestPageModel  model;
        DiagnosticRun       run;



        model.SetDriveMap (DriveRunFixtures::kBothDrives);
        model.SetSlot (DriveRunFixtures::kSlot);
        model.Start();

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_BUSY), DriveRunBuilder::Build (model, DriveTestKind::Speed, kNow, run));
    }



    TEST_METHOD (Build_TheScan_IsNotSaved)
    {
        DiagnosticRun  run;



        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED), DriveRunBuilder::Build (DriveRunFixtures::MakeSpeed (End::Complete), DriveTestKind::Scan, kNow, run));
    }



    TEST_METHOD (TryTakeEndedRun_IsTrueOnceForEachEnd)
    {
        for (DriveTestKind kind : kKinds)
        {
            for (End end : kEnds)
            {
                DriveTestPageModel  model = Make (kind, end);
                DriveTestKind       taken = DriveTestKind::Scan;



                Assert::IsTrue  (model.TryTakeEndedRun (taken));
                Assert::IsTrue  (taken == kind);
                Assert::IsFalse (model.TryTakeEndedRun (taken), L"a second take");
            }
        }
    }



    TEST_METHOD (TryTakeEndedRun_AFailedStart_IsTakenOnce)
    {
        DriveTestPageModel  model;
        DriveTestKind       kind = DriveTestKind::Scan;



        model.SetDriveMap (DriveRunFixtures::kBothDrives);
        model.SetSlot (DriveRunFixtures::kSlot);
        model.Start();
        model.FailStart (L"The drive test couldn't be started.");

        Assert::IsTrue  (model.TryTakeEndedRun (kind));
        Assert::IsTrue  (kind == DriveTestKind::Speed);
        Assert::IsTrue  (model.GetEndStatus() == DiagnosticStatus::Failed);
        Assert::IsFalse (model.TryTakeEndedRun (kind));
    }



    TEST_METHOD (Record_SavesTheRunUnderTheDriveThatWasTested)
    {
        InMemoryFileSystem          fs;
        DiagnosticStore             store (fs, kRoot);
        DriveTestConnections        connections (store);
        DriveRunRecorder            recorder (store, connections);
        bool                        isChanged  = false;
        std::string                 driveId;
        std::vector<DiagnosticRun>  runs;
        size_t                      unreadable = 0;



        Assert::AreEqual (S_OK, connections.Sync ({ MakeLink() }, kNow, isChanged));
        Assert::AreEqual (S_OK, recorder.Record (kLink, DriveTestKind::Speed, DriveRunFixtures::MakeSpeed (End::Complete), kNow, driveId));

        Assert::AreEqual (S_OK, store.ListRuns (driveId, runs, unreadable));
        Assert::AreEqual<size_t> (1, runs.size());
        Assert::IsFalse (runs[0].id.empty());
        Assert::AreEqual (store.GetCatalog().computers[0].id, runs[0].computerId);
        Assert::AreEqual (driveId, runs[0].driveId);

        const Drive  * drive = store.FindDrive (driveId);

        Assert::IsNotNull (drive);
        Assert::AreEqual (DriveRunFixtures::kSecondDrive, DriveTestConnections::GetDriveNumber (drive->position));
    }



    TEST_METHOD (Record_TwoRuns_AreTwoSavedRuns)
    {
        InMemoryFileSystem          fs;
        DiagnosticStore             store (fs, kRoot);
        DriveTestConnections        connections (store);
        DriveRunRecorder            recorder (store, connections);
        bool                        isChanged  = false;
        std::string                 driveId;
        std::vector<DiagnosticRun>  runs;
        size_t                      unreadable = 0;



        Assert::AreEqual (S_OK, connections.Sync ({ MakeLink() }, kNow, isChanged));
        Assert::AreEqual (S_OK, recorder.Record (kLink, DriveTestKind::Speed,  DriveRunFixtures::MakeSpeed  (End::Canceled), kNow, driveId));
        Assert::AreEqual (S_OK, recorder.Record (kLink, DriveTestKind::Verify, DriveRunFixtures::MakeVerify (End::Failed),   kNow, driveId));

        Assert::AreEqual (S_OK, store.ListRuns (driveId, runs, unreadable));
        Assert::AreEqual<size_t> (2, runs.size());
    }



    TEST_METHOD (Record_AConnectionWithNoComputer_IsNotFoundAndSavesNothing)
    {
        InMemoryFileSystem    fs;
        DiagnosticStore       store (fs, kRoot);
        DriveTestConnections  connections (store);
        DriveRunRecorder      recorder (store, connections);
        std::string           driveId;



        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), recorder.Record (kLink, DriveTestKind::Speed, DriveRunFixtures::MakeSpeed (End::Complete), kNow, driveId));
        Assert::IsTrue (store.GetCatalog().drives.empty());
    }



    TEST_METHOD (Record_ADriveTheComputerLacks_IsNotFound)
    {
        InMemoryFileSystem    fs;
        DiagnosticStore       store (fs, kRoot);
        DriveTestConnections  connections (store);
        DriveRunRecorder      recorder (store, connections);
        DriveTestLinkInfo     info      = MakeLink();
        bool                  isChanged = false;
        std::string           driveId;



        info.positions = DriveTestConnections::GetDetectedPositions (info.model, DriveController::DiskII, 0x01);

        Assert::AreEqual (S_OK, connections.Sync ({ info }, kNow, isChanged));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), recorder.Record (kLink, DriveTestKind::Speed, DriveRunFixtures::MakeSpeed (End::Complete), kNow, driveId));
    }



    TEST_METHOD (Build_TheStepperTest_HasItsReads)
    {
        DiagnosticRun  run;
        StepperRun     stepper;
        Byte           at      = (Byte) (DriveRunFixtures::kSteppedTrack * StepperTest::kPositionsPerTrack);



        Assert::AreEqual (S_OK, DriveRunBuilder::Build (DriveRunFixtures::MakeStepper (End::Complete), DriveTestKind::Stepper, kNow, run));

        Assert::AreEqual<int> (StepperTest::kTestId, run.reports[0].testId);
        Assert::AreEqual (S_OK, StepperTest::DecodeResults (run.reports[0].results, stepper));
        Assert::IsTrue (stepper.tracks[DriveRunFixtures::kSteppedTrack].isTested);
        Assert::IsTrue (stepper.positions[at].isTested);
        Assert::AreEqual (std::string ("1 track and 1 position tested."), run.reports[0].summary);
    }


    TEST_METHOD (Build_TheAlignmentTest_HasItsReadsAndSummary)
    {
        DiagnosticRun    run;
        AlignmentRun     alignment;
        AlignmentResult  result;



        Assert::AreEqual (S_OK, DriveRunBuilder::Build (DriveRunFixtures::MakeAlignment (End::Complete), DriveTestKind::Alignment, kNow, run));

        Assert::AreEqual<int> (AlignmentTest::kTestId, run.reports[0].testId);
        Assert::AreEqual (S_OK, AlignmentTest::DecodeResults (run.reports[0].results, alignment));
        Assert::AreEqual<size_t> (AlignmentTest::kTrackCount, alignment.tracks.size());

        for (const AlignTrack & track : alignment.tracks)
        {
            Assert::IsTrue (track.isTested);
        }

        AlignmentTest::Evaluate (alignment, result);

        Assert::IsTrue (result.isUsable);
        Assert::AreEqual (AlignmentTest::GetSummaryText (result), run.reports[0].summary);
        Assert::AreEqual (std::string ("Alignment is good. Head stops 0.00 quarter tracks apart moving inward and outward (limit 0.5)"), run.reports[0].summary);
    }


    TEST_METHOD (Build_AnAlignmentTestOnADiskItCantUse_HasTheUnusableText)
    {
        DiagnosticRun  run;



        Assert::AreEqual (S_OK, DriveRunBuilder::Build (DriveRunFixtures::MakeUnusableAlignment(), DriveTestKind::Alignment, kNow, run));

        Assert::AreEqual (AlignmentTest::GetUnusableText(), run.reports[0].summary);
        Assert::IsTrue (run.reports[0].status == DiagnosticStatus::Complete);
    }


    TEST_METHOD (Build_Verify_SavesEachHalf_TheOxideFinding_AndTheFormatLeft)
    {
        DiagnosticRun              run;
        std::vector<VerifySector>  second;
        VerifyFindings             findings;
        bool                       hasSecond = false;



        Assert::AreEqual (S_OK, DriveRunBuilder::Build (DriveRunFixtures::MakeShedding(), DriveTestKind::Verify, kNow, run));
        Assert::AreEqual (S_OK, TrackVerifyTest::DecodeSecondHalf (run.reports[0].results, second, hasSecond));

        TrackVerifyTest::DecodeFindings (run.reports[0].results, findings);

        Assert::IsTrue (hasSecond);
        Assert::IsTrue (second[TrackVerifyTest::kSectorsPerTrack].result == VerifyResult::BadDataChecksum, L"track 1 sector 0 failed in the second half");
        Assert::IsTrue (findings.isOxideShedding);
        Assert::IsTrue (findings.leaveFormat   == VerifyLeaveFormat::ProDos);
        Assert::IsTrue (findings.formatOutcome == VerifyFormatOutcome::Ready);
        Assert::AreEqual (std::string ("BLANK"), findings.volumeName);
    }
};
