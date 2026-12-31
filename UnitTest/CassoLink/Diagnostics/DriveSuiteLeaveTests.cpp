#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "../FakeApple.h"
#include "../InMemoryCassoLinkFolder.h"
#include "CassoExplorer/Model/DriveSpeedFeed.h"
#include "CassoExplorer/Model/DriveSuiteRun.h"
#include "CassoExplorer/Model/DriveSuiteSteps.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/LeavePassTally.h"
#include "Seams/InProcessByteStream.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteLeaveTests
//
//  The full suite's final format step against FakeApple: its state and the saved run's format outcome from the sectors
//  the Apple reports.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveSuiteLeaveTests)
{
public:

    static constexpr int  kFailedTrack = 9;

    using TrackResults = LeavePassTally::TrackResults;


    //  Only the Leave step runs on the Apple. The rest end their feeds, and
    //  the last pattern starts the model that gets the Leave step's tracks.
    class LeaveOnly : public IDriveSuiteSteps
    {
    public:
        LeaveOnly (IDriveSuiteSteps & inner, DriveSuiteRun & run) : m_inner (inner), m_run (run) {}

        HRESULT  RunStep (size_t index, const DriveSuiteStep & step, DriveSuiteStepResult & outResult) override
        {
            CassoLinkStatus  status;



            outResult = {};

            if (step.kind == DriveSuiteStepKind::Leave)
            {
                return m_inner.RunStep (index, step, outResult);
            }

            m_run.GetFeed (index)->Finish (S_OK, status);

            return S_OK;
        }

    private:
        IDriveSuiteSteps  & m_inner;
        DriveSuiteRun     & m_run;
    };


    struct Outcome
    {
        DriveSuiteStepState  state  = DriveSuiteStepState::Waiting;
        VerifyFormatOutcome  format = VerifyFormatOutcome::NotRun;
    };


    static std::vector<std::vector<Byte>>  MakeTracks (int count)
    {
        std::vector<std::vector<Byte>>  tracks;



        for (int track = 0; track < count; track++)
        {
            tracks.emplace_back (TrackVerifyTest::kTrackPayloadSize, (Byte) VerifyResult::Pass);
            tracks.back()[0] = (Byte) track;
        }

        return tracks;
    }


    //  The suite with an empty ProDOS volume last. `tracks` are the results
    //  FakeApple sends for that pass.
    static void  RunLeave (const std::vector<std::vector<Byte>> & tracks, Outcome & outOutcome)
    {
        FakeApple                             apple;
        std::shared_ptr<InProcessByteStream>  appleEnd;
        std::shared_ptr<InProcessByteStream>  pcEnd;
        InMemoryCassoLinkFolder               folder;
        DriveSuiteRun                         run;
        DriveSuiteSteps::FeedList             feeds;
        DiagnosticRun                         saved;
        VerifyFindings                        findings;



        InProcessByteStream::CreateVirtualPair (appleEnd, pcEnd);

        apple.driveTestTracks = tracks;
        apple.Attach (appleEnd);

        run.GetOptions().SelectLeaveFormat (DriveTestKind::Verify, (int) VerifyLeaveFormat::ProDos);
        run.SetAlignment (false);
        run.SetDrive (1, 6, DriveController::Iwm);
        run.Start();

        for (size_t index = 0; index < run.GetPlan().size(); index++)
        {
            feeds.emplace_back (run.GetFeed (index), [] (DriveSpeedFeed *) {});
        }

        CassoLinkHost    host  (pcEnd, folder, [] () { return std::array<Byte, 4> {}; });
        DriveSuiteSteps  steps (host, 1, run.GetSettings(), *run.GetPrompt(), feeds, [] (int) {}, []() { return false; });
        LeaveOnly        leave (steps, run);



        AssertSucceeded (host.PromptReady());
        AssertSucceeded (run.RunSteps (leave, nullptr));

        apple.Detach();

        Assert::IsTrue (run.Refresh(), L"the suite has ended");
        Assert::IsTrue (run.GetEnd() == DriveSuiteEnd::Complete, L"a failed format doesn't stop the suite");

        AssertSucceeded (run.BuildRun ("2026-12-14T10:00:00Z", saved));
        TrackVerifyTest::DecodeFindings (saved.reports[saved.reports.size() - 2].results, findings);

        Assert::IsTrue (findings.leaveFormat == VerifyLeaveFormat::ProDos, L"the last pattern's report has the format");

        outOutcome.state  = run.GetSteps().back().state;
        outOutcome.format = findings.formatOutcome;
    }


    TEST_METHOD (Leave_EverySectorPassing_IsPassedAndReady)
    {
        Outcome  outcome;



        RunLeave (MakeTracks (TrackVerifyTest::kTrackCount), outcome);

        Assert::IsTrue (outcome.state  == DriveSuiteStepState::Passed, L"the step");
        Assert::IsTrue (outcome.format == VerifyFormatOutcome::Ready,  L"the saved outcome");
    }


    TEST_METHOD (Leave_OneFailedSector_IsFailedInBoth)
    {
        std::vector<std::vector<Byte>>  tracks = MakeTracks (TrackVerifyTest::kTrackCount);
        Outcome                         outcome;



        tracks[kFailedTrack][TrackVerifyTest::kSectorsPerTrack] = (Byte) VerifyResult::NoDataField;

        RunLeave (tracks, outcome);

        Assert::IsTrue (outcome.state  == DriveSuiteStepState::Failed, L"the step");
        Assert::IsTrue (outcome.format == VerifyFormatOutcome::Failed, L"the saved outcome");
    }


    TEST_METHOD (Leave_WithTheLastTrackNotReported_IsFailedInBoth)
    {
        Outcome  outcome;



        RunLeave (MakeTracks (TrackVerifyTest::kTrackCount - 1), outcome);

        Assert::IsTrue (outcome.state  == DriveSuiteStepState::Failed, L"the step");
        Assert::IsTrue (outcome.format == VerifyFormatOutcome::Failed, L"the saved outcome");
    }


    TEST_METHOD (Tally_IsNotRunWithNoTracks_AndNeedsEachTrackOnce)
    {
        LeavePassTally  tally;
        TrackResults    passed;



        passed.fill (VerifyResult::Pass);

        Assert::IsTrue (tally.GetOutcome() == VerifyFormatOutcome::NotRun);

        for (int count = 0; count < TrackVerifyTest::kTrackCount; count++)
        {
            tally.AddTrack (0, passed);
        }

        tally.AddTrack (TrackVerifyTest::kTrackCount, passed);
        Assert::IsTrue (tally.GetOutcome() == VerifyFormatOutcome::Failed, L"one track, reported many times");

        for (int track = 1; track < TrackVerifyTest::kTrackCount; track++)
        {
            tally.AddTrack (track, passed);
        }

        Assert::IsTrue (tally.GetOutcome() == VerifyFormatOutcome::Ready);
    }


    TEST_METHOD (Tally_WithAnUntestedSector_IsFailed)
    {
        LeavePassTally  tally;
        TrackResults    results;



        results.fill (VerifyResult::Pass);
        results[0] = VerifyResult::NotTested;

        for (int track = 0; track < TrackVerifyTest::kTrackCount; track++)
        {
            tally.AddTrack (track, results);
        }

        Assert::IsTrue (tally.GetOutcome() == VerifyFormatOutcome::Failed);
    }
};
