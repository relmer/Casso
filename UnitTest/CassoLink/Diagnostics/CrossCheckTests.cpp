#include "Pch.h"

#include "AlignmentFixtures.h"
#include "CassoLink/Diagnostics/CrossCheck.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckTests
//
//  The cross-check's sequence with the steps faked: the order of the steps,
//  each stop and continue rule, the outcome for each combination of reads
//  and speeds, and the results area saved for each drive.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CrossCheckTests)
{
public:

    //  Steps that return a scripted result for each index, and log the
    //  index of each step they are called with. A speed step returns a mean
    //  of rpmA or rpmB by its side, and a read step the reads for its side.
    class FakeSteps : public ICrossCheckSteps
    {
    public:
        std::map<size_t, CrossCheckStepResult>  overrides;
        std::map<size_t, HRESULT>               hrs;
        std::vector<size_t>                     called;
        double                                  rpmA    = 300.0;
        double                                  rpmB    = 300.0;
        AlignmentRun                            readOnA = AlignmentFixtures::MakeRun (0.0, 0.0);
        AlignmentRun                            readOnB = AlignmentFixtures::MakeRun (0.0, 0.0);


        HRESULT  RunStep (size_t index, const CrossCheckStep & step, CrossCheckStepResult & outResult) override
        {
            bool  isA = step.side == CrossCheckSide::A;



            called.push_back (index);

            outResult = CrossCheckStepResult();

            if (step.kind == CrossCheckStepKind::Speed)
            {
                outResult.hasSpeed = true;
                outResult.meanRpm  = isA ? rpmA : rpmB;
            }
            else if (step.kind == CrossCheckStepKind::Read)
            {
                outResult.hasAlignment = true;
                outResult.alignment    = isA ? readOnA : readOnB;
            }

            outResult = overrides.count (index) ? overrides[index] : outResult;

            return hrs.count (index) ? hrs[index] : S_OK;
        }
    };


    static constexpr size_t  kFormatA = 0;
    static constexpr size_t  kSpeedA  = 1;
    static constexpr size_t  kMoveToB = 2;
    static constexpr size_t  kReadB   = 3;
    static constexpr size_t  kSpeedB  = 4;
    static constexpr size_t  kFormatB = 5;
    static constexpr size_t  kMoveToA = 6;
    static constexpr size_t  kReadA   = 7;

    static constexpr double  kOffCenterQuarterSteps = 2.0;


    static std::function<bool()>  Never()
    {
        return []() { return false; };
    }


    static CrossCheckResult  Evaluate (const FakeSteps & steps)
    {
        CrossCheckData    data;
        CrossCheckResult  result;



        data.rpmA       = steps.rpmA;
        data.rpmB       = steps.rpmB;
        data.hasSpeedA  = true;
        data.hasSpeedB  = true;
        data.hasReadOnA = true;
        data.hasReadOnB = true;
        data.readOnA    = steps.readOnA;
        data.readOnB    = steps.readOnB;

        CrossCheck::Evaluate (data, result);

        return result;
    }


    static AlignmentRun  MakeOffCenter()
    {
        AlignmentRun     run = AlignmentFixtures::MakeRun (kOffCenterQuarterSteps, kOffCenterQuarterSteps);
        AlignmentResult  result;



        AlignmentTest::Evaluate (run, result);

        Assert::IsTrue (result.isUsable, L"the off-center fixture can be used");
        Assert::IsTrue (AlignmentTest::GetWorstLevel (result) != AlignLevel::Green, L"the off-center fixture is not green");

        return run;
    }


    TEST_METHOD (Plan_FormatsOnA_ThenReadsOnB_ThenFormatsOnB_ThenReadsOnA)
    {
        std::vector<CrossCheckStep>  plan = CrossCheck::BuildPlan();



        Assert::AreEqual (CrossCheck::kStepCount, plan.size());

        Assert::IsTrue (plan[kFormatA].kind == CrossCheckStepKind::Format && plan[kFormatA].side == CrossCheckSide::A);
        Assert::IsTrue (plan[kSpeedA].kind  == CrossCheckStepKind::Speed  && plan[kSpeedA].side  == CrossCheckSide::A);
        Assert::IsTrue (plan[kMoveToB].kind == CrossCheckStepKind::Move   && plan[kMoveToB].side == CrossCheckSide::B);
        Assert::IsTrue (plan[kReadB].kind   == CrossCheckStepKind::Read   && plan[kReadB].side   == CrossCheckSide::B);
        Assert::IsTrue (plan[kSpeedB].kind  == CrossCheckStepKind::Speed  && plan[kSpeedB].side  == CrossCheckSide::B);
        Assert::IsTrue (plan[kFormatB].kind == CrossCheckStepKind::Format && plan[kFormatB].side == CrossCheckSide::B);
        Assert::IsTrue (plan[kMoveToA].kind == CrossCheckStepKind::Move   && plan[kMoveToA].side == CrossCheckSide::A);
        Assert::IsTrue (plan[kReadA].kind   == CrossCheckStepKind::Read   && plan[kReadA].side   == CrossCheckSide::A);
    }


    TEST_METHOD (Run_EveryStepPasses_RunsEachInOrder_AndEndsComplete)
    {
        CrossCheck            check ("A", "B");
        FakeSteps             steps;
        CrossCheck::Snapshot  snapshot;
        CrossCheckResult      result;



        Assert::AreEqual (S_OK, check.Run (steps, Never()));

        snapshot = check.GetSnapshot();

        Assert::AreEqual<size_t> (CrossCheck::kStepCount, steps.called.size());

        for (size_t index = 0; index < steps.called.size(); index++)
        {
            Assert::AreEqual (index, steps.called[index]);
            Assert::IsTrue (snapshot.states[index] == DriveSuiteStepState::Passed);
        }

        Assert::IsTrue (snapshot.end == DriveSuiteEnd::Complete);

        CrossCheck::Evaluate (check.GetData(), result);

        Assert::IsTrue (result.outcome == CrossCheckOutcome::Agree);
        Assert::IsTrue (CrossCheck::IsPassed (result));
        Assert::IsTrue (result.level == AlignLevel::Green);
    }


    TEST_METHOD (Run_ChangedFn_IsCalledAsEachStepStartsAndEnds)
    {
        CrossCheck  check ("A", "B");
        FakeSteps   steps;
        int         changes = 0;



        check.SetOnChanged ([&changes]() { changes++; });

        Assert::AreEqual (S_OK, check.Run (steps, Never()));

        Assert::AreEqual<int> ((int) CrossCheck::kStepCount * 2 + 1, changes, L"a start and an end for each step, and the end");
    }


    TEST_METHOD (Run_CanceledBeforeAStep_SkipsItAndTheRest)
    {
        CrossCheck            check ("A", "B");
        FakeSteps             steps;
        CrossCheck::Snapshot  snapshot;
        int                   asked = 0;



        Assert::AreEqual (S_OK, check.Run (steps, [&asked]() { return ++asked > 3; }));

        snapshot = check.GetSnapshot();

        Assert::AreEqual<size_t> (3, steps.called.size());
        Assert::IsTrue (snapshot.end == DriveSuiteEnd::Canceled);
        Assert::IsTrue (snapshot.states[3] == DriveSuiteStepState::Skipped);
        Assert::IsTrue (snapshot.states[CrossCheck::kStepCount - 1] == DriveSuiteStepState::Skipped);
    }


    TEST_METHOD (Run_TheUserCancelsAtAMove_StopsThere)
    {
        CrossCheck            check ("A", "B");
        FakeSteps             steps;
        CrossCheck::Snapshot  snapshot;



        steps.hrs[kMoveToB] = HRESULT_FROM_WIN32 (ERROR_CANCELLED);

        Assert::AreEqual (S_OK, check.Run (steps, Never()));

        snapshot = check.GetSnapshot();

        Assert::AreEqual<size_t> (kMoveToB + 1, steps.called.size());
        Assert::IsTrue (snapshot.end == DriveSuiteEnd::Canceled);
        Assert::IsTrue (snapshot.states[kMoveToB] == DriveSuiteStepState::Skipped);
        Assert::IsTrue (snapshot.states[kReadB]   == DriveSuiteStepState::Skipped);
    }


    TEST_METHOD (Run_ADiskCheckThatStopsTheFormat_EndsDiskStopped)
    {
        CrossCheck            check ("A", "B");
        FakeSteps             steps;
        CrossCheckStepResult  stopped;
        CrossCheck::Snapshot  snapshot;
        CrossCheckResult      result;



        stopped.end = DriveSuiteStepEnd::DiskStopped;

        steps.overrides[kFormatA] = stopped;

        Assert::AreEqual (S_OK, check.Run (steps, Never()));

        snapshot = check.GetSnapshot();

        Assert::AreEqual<size_t> (1, steps.called.size());
        Assert::IsTrue (snapshot.end == DriveSuiteEnd::DiskStopped);
        Assert::IsTrue (snapshot.states[kFormatA] == DriveSuiteStepState::Failed);
        Assert::IsTrue (snapshot.states[kSpeedA]  == DriveSuiteStepState::Skipped);

        CrossCheck::Evaluate (check.GetData(), result);

        Assert::IsTrue (result.outcome == CrossCheckOutcome::Incomplete);
    }


    TEST_METHOD (Run_NoDiskOnTheSecondRead_EndsDriveError_AndIsIncomplete)
    {
        CrossCheck            check ("A", "B");
        FakeSteps             steps;
        CrossCheckStepResult  none;
        CrossCheckResult      result;



        none.end = DriveSuiteStepEnd::DriveError;

        steps.overrides[kReadA] = none;

        Assert::AreEqual (S_OK, check.Run (steps, Never()));

        Assert::IsTrue (check.GetSnapshot().end == DriveSuiteEnd::DriveError);

        CrossCheck::Evaluate (check.GetData(), result);

        Assert::IsTrue (result.outcome == CrossCheckOutcome::Incomplete);
        Assert::IsFalse (CrossCheck::IsPassed (result));
    }


    TEST_METHOD (Run_AFailedLink_EndsLinkFailed_AndReturnsTheError)
    {
        CrossCheck  check ("A", "B");
        FakeSteps   steps;



        steps.hrs[kReadB] = E_FAIL;

        Assert::AreEqual (E_FAIL, check.Run (steps, Never()));

        Assert::IsTrue (check.GetSnapshot().end == DriveSuiteEnd::LinkFailed);
        Assert::IsTrue (check.GetSnapshot().states[kReadB] == DriveSuiteStepState::Failed);
    }


    TEST_METHOD (Run_ARedSpeed_DoesNotStopTheReads)
    {
        CrossCheck  check ("A", "B");
        FakeSteps   steps;



        steps.rpmA = 280.0;

        Assert::AreEqual (S_OK, check.Run (steps, Never()));

        Assert::AreEqual<size_t> (CrossCheck::kStepCount, steps.called.size());
        Assert::IsTrue (check.GetSnapshot().states[kSpeedA] == DriveSuiteStepState::Failed);
        Assert::IsTrue (check.GetSnapshot().end == DriveSuiteEnd::Complete);
    }


    TEST_METHOD (Evaluate_BothReadCleanly_Agree)
    {
        FakeSteps         steps;
        CrossCheckResult  result = Evaluate (steps);



        Assert::IsTrue (result.outcome == CrossCheckOutcome::Agree);
        Assert::IsTrue (result.level == AlignLevel::Green);
    }


    TEST_METHOD (Evaluate_BReadsOffCenter_NamesTheDiskAWroteAndNeedsAThirdDrive)
    {
        FakeSteps         steps;
        CrossCheckResult  result;
        std::wstring      text;



        steps.readOnB = MakeOffCenter();
        result        = Evaluate (steps);
        text          = CrossCheck::GetOutcomeText (result, L"Drive A", L"Drive B");

        Assert::IsTrue (result.outcome == CrossCheckOutcome::OffCenterOnB);
        Assert::IsFalse (CrossCheck::IsPassed (result));
        Assert::IsTrue (result.level == AlignLevel::Yellow);
        Assert::IsTrue (text.find (L"The head is off center when Drive B reads the disk Drive A wrote.") != std::wstring::npos);
        Assert::IsTrue (text.find (L"A third drive or a commercial disk is needed") != std::wstring::npos);
    }


    TEST_METHOD (Evaluate_AReadsOffCenter_IsTheOtherDirection)
    {
        FakeSteps         steps;
        CrossCheckResult  result;
        std::wstring      text;



        steps.readOnA = MakeOffCenter();
        result        = Evaluate (steps);
        text          = CrossCheck::GetOutcomeText (result, L"Drive A", L"Drive B");

        Assert::IsTrue (result.outcome == CrossCheckOutcome::OffCenterOnA);
        Assert::IsTrue (text.find (L"The head is off center when Drive A reads the disk Drive B wrote.") != std::wstring::npos);
    }


    TEST_METHOD (Evaluate_BothReadOffCenter_IsOneDisagreement)
    {
        FakeSteps         steps;
        CrossCheckResult  result;



        steps.readOnA = MakeOffCenter();
        steps.readOnB = MakeOffCenter();
        result        = Evaluate (steps);

        Assert::IsTrue (result.outcome == CrossCheckOutcome::OffCenterBoth);
        Assert::IsTrue (CrossCheck::GetOutcomeText (result, L"A", L"B").find (L"A third drive or a commercial disk is needed") != std::wstring::npos);
    }


    TEST_METHOD (Evaluate_ADiskNoReadCanUse_IsUnreadable)
    {
        FakeSteps         steps;
        CrossCheckResult  result;



        steps.readOnB = AlignmentFixtures::MakeUnusableRun();
        result        = Evaluate (steps);

        Assert::IsTrue (result.outcome == CrossCheckOutcome::Unreadable);
        Assert::IsFalse (result.onB.isUsable);
        Assert::IsTrue (result.level == AlignLevel::Yellow);
        Assert::IsTrue (CrossCheck::GetOutcomeText (result, L"A", L"B").find (L"A third drive or a commercial disk is needed") != std::wstring::npos);
    }


    TEST_METHOD (Evaluate_ASpeedInTheYellowBand_IsYellow_AndInTheRedBand_IsRed)
    {
        FakeSteps         yellow;
        FakeSteps         red;



        yellow.rpmB = 302.5;
        red.rpmA    = 310.0;

        Assert::IsTrue (Evaluate (yellow).outcome == CrossCheckOutcome::SpeedOutOfRange);
        Assert::IsTrue (Evaluate (yellow).level   == AlignLevel::Yellow);
        Assert::IsTrue (Evaluate (red).outcome    == CrossCheckOutcome::SpeedOutOfRange);
        Assert::IsTrue (Evaluate (red).level      == AlignLevel::Red);
    }


    TEST_METHOD (Evaluate_AnOffCenterRead_TakesPrecedenceOverASpeed)
    {
        FakeSteps  steps;



        steps.readOnB = MakeOffCenter();
        steps.rpmA    = 310.0;

        Assert::IsTrue (Evaluate (steps).outcome == CrossCheckOutcome::OffCenterOnB);
    }


    TEST_METHOD (BuildResults_RoundTripsTheDataAndTheSide)
    {
        CrossCheckData      data;
        CrossCheckData      decoded;
        CrossCheckSide      side = CrossCheckSide::A;
        std::vector<Byte>   area;
        DiagnosticReport    report;



        data.labelA     = "Doug";
        data.labelB     = "Dee";
        data.rpmA       = 299.8;
        data.rpmB       = 300.4;
        data.hasSpeedA  = true;
        data.hasSpeedB  = true;
        data.hasReadOnA = true;
        data.hasReadOnB = true;
        data.readOnA    = AlignmentFixtures::MakeRun (0.0, 0.0);
        data.readOnB    = MakeOffCenter();

        CrossCheck::BuildResults (data, CrossCheckSide::B, (Byte) DiagnosticStatus::Complete, 6, 2, area);

        Assert::AreEqual (CrossCheck::kTestId, area[0]);
        Assert::AreEqual (S_OK, CrossCheck::DecodeResults (area, decoded, side));

        Assert::IsTrue (side == CrossCheckSide::B);
        Assert::AreEqual (std::string ("Doug"), decoded.labelA);
        Assert::AreEqual (std::string ("Dee"),  decoded.labelB);
        Assert::AreEqual (299.8, decoded.rpmA, 0.05);
        Assert::AreEqual (300.4, decoded.rpmB, 0.05);
        Assert::IsTrue (decoded.hasReadOnA && decoded.hasReadOnB && decoded.hasSpeedA && decoded.hasSpeedB);
        Assert::AreEqual<size_t> (AlignmentTest::kTrackCount, decoded.readOnB.tracks.size());
        Assert::IsTrue (decoded.readOnB.tracks[0].isTested);
        Assert::AreEqual (area[CrossCheck::kOffsetOutcome], (Byte) CrossCheckOutcome::OffCenterOnB);

        report.testId    = CrossCheck::kTestId;
        report.timestamp = "2026-12-11T10:20:30Z";
        report.status    = DiagnosticStatus::Complete;
        report.drive.slot  = 6;
        report.drive.drive = 2;
        report.results = area;
        report.summary = "x";

        Assert::AreEqual (S_OK, report.Validate());
    }


    TEST_METHOD (BuildResults_AnIncompleteRun_HasOnlyTheReadsItMade)
    {
        CrossCheckData      data;
        CrossCheckData      decoded;
        CrossCheckSide      side = CrossCheckSide::A;
        std::vector<Byte>   area;



        data.labelA     = "A";
        data.labelB     = "B";
        data.hasReadOnB = true;
        data.readOnB    = AlignmentFixtures::MakeRun (0.0, 0.0);

        CrossCheck::BuildResults (data, CrossCheckSide::A, (Byte) DiagnosticStatus::Canceled, 6, 1, area);

        Assert::AreEqual (S_OK, CrossCheck::DecodeResults (area, decoded, side));
        Assert::IsTrue (decoded.hasReadOnB);
        Assert::IsFalse (decoded.hasReadOnA);
        Assert::AreEqual (area[CrossCheck::kOffsetOutcome], (Byte) CrossCheckOutcome::Incomplete);
    }


    TEST_METHOD (DecodeResults_AnotherTestsAreaOrATruncatedOne_IsInvalidData)
    {
        CrossCheckData      data;
        CrossCheckData      decoded;
        CrossCheckSide      side = CrossCheckSide::A;
        std::vector<Byte>   area;



        data.labelA     = "A";
        data.labelB     = "B";
        data.hasReadOnB = true;
        data.readOnB    = AlignmentFixtures::MakeRun (0.0, 0.0);

        CrossCheck::BuildResults (data, CrossCheckSide::A, (Byte) DiagnosticStatus::Complete, 6, 1, area);

        area[0] = AlignmentTest::kTestId;

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), CrossCheck::DecodeResults (area, decoded, side));

        area[0] = CrossCheck::kTestId;
        area.resize (area.size() - 1);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), CrossCheck::DecodeResults (area, decoded, side));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), CrossCheck::DecodeResults (std::span<const Byte>(), decoded, side));
    }


    TEST_METHOD (GetStepName_AndMoveText_UseTheLabels)
    {
        std::vector<CrossCheckStep>  plan = CrossCheck::BuildPlan();



        Assert::AreEqual (std::wstring (L"Format a disk in Doug"), CrossCheck::GetStepName (plan[kFormatA], L"Doug", L"Dee"));
        Assert::AreEqual (std::wstring (L"Measure the speed of Dee"), CrossCheck::GetStepName (plan[kSpeedB], L"Doug", L"Dee"));
        Assert::AreEqual (std::wstring (L"Move the disk to Dee"), CrossCheck::GetStepName (plan[kMoveToB], L"Doug", L"Dee"));
        Assert::AreEqual (std::wstring (L"Read the disk in Doug"), CrossCheck::GetStepName (plan[kReadA], L"Doug", L"Dee"));
        Assert::AreEqual (std::wstring (L"Move the disk to the \"Dee\" drive, with the same side up, then choose Continue."), CrossCheck::GetMoveText (plan[kMoveToB], L"Doug", L"Dee"));
        Assert::AreEqual (std::wstring (L"Move the disk to the \"Doug\" drive, with the same side up, then choose Continue."), CrossCheck::GetMoveText (plan[kMoveToA], L"Doug", L"Dee"));
    }
};
