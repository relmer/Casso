#include "Pch.h"

#include "DriveRunFixtures.h"
#include "../CassoLink/Diagnostics/DiskRunFixtures.h"
#include "CassoExplorer/Model/DriveCheckGraph.h"
#include "CassoExplorer/Model/DriveRunBuilder.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoExplorer/Window/DriveCheckGraphView.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckGraphTests
//
//  The graph of each check's result: the bar's value and bands, and the health
//  of each track.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveCheckGraphTests)
{
public:
    using End  = DriveRunFixtures::End;
    using Runs = DiskRunFixtures;

    static constexpr const char *  kTime = "2026-12-10T10:00:00Z";


    static DiagnosticReport  MakeReport (const DriveTestPageModel & model, DriveTestKind kind)
    {
        DiagnosticRun  run;



        Assert::AreEqual (S_OK, DriveRunBuilder::Build (model, kind, kTime, run));

        return run.reports.front();
    }


    static DriveCheckGraph  GetSpeedGraph (double rpm)
    {
        DriveTestPageModel  model;



        model.SetDriveMap (DriveRunFixtures::kBothDrives);
        model.SelectIndex (1);
        model.SetSlot     (DriveRunFixtures::kSlot);
        model.Start();
        model.AddReading  (1000, rpm);
        model.AddReading  (2000, rpm);
        model.Finish      (S_OK, DriveRunFixtures::MakeStatus());

        return DriveCheckGraphs::Get (MakeReport (model, DriveTestKind::Speed));
    }


    static DriveCheckGraph  GetAlignmentGraph (double fromBelow, double fromAbove)
    {
        return DriveCheckGraphs::Get (MakeReport (DriveRunFixtures::MakeAlignment (End::Complete, fromBelow, fromAbove), DriveTestKind::Alignment));
    }


    //  A stepper run that reads every track and position well.
    static StepperRun  MakeStepper()
    {
        StepperRun  run;



        StepperTest::InitRun (run);

        for (std::vector<StepResult> * results : { &run.tracks, &run.positions })
        {
            for (StepResult & result : *results)
            {
                result.isTested = true;
                result.fromAbove.fill ({ true, DriveRunFixtures::kGoodFields, result.position });
                result.fromBelow.fill ({ true, DriveRunFixtures::kGoodFields, result.position });
            }
        }

        run.track0First = { true, DriveRunFixtures::kGoodFields, 0 };
        run.track0Last  = { true, DriveRunFixtures::kGoodFields, 0 };

        return run;
    }


    static DiagnosticReport  MakeStepperReport (const StepperRun & run)
    {
        DiagnosticReport   report;
        std::vector<Byte>  results;



        StepperTest::BuildResults (run, (Byte) DiagnosticStatus::Complete, DriveRunFixtures::kSlot, 1, results);

        report.testId  = StepperTest::kTestId;
        report.status  = DiagnosticStatus::Complete;
        report.results = results;

        return report;
    }


    //  The health of the worst track is the health of the result.
    static DriveCheckGraph  GetStepperGraph (const StepperRun & run)
    {
        DiagnosticReport  report = MakeStepperReport (run);
        DriveCheckGraph   graph  = DriveCheckGraphs::Get (report);



        Assert::IsTrue (graph.kind == DriveGraphKind::Tracks);
        Assert::AreEqual<size_t> (StepperTest::kTrackCount, graph.tracks.size());
        Assert::IsTrue (DriveTestTreeModel::GetWorstHealth (graph.tracks) == DriveTestTreeModel::GetReportHealth (report));

        return graph;
    }


    static size_t  Count (const DriveCheckGraph & graph, DriveHealth health)
    {
        return (size_t) std::ranges::count (graph.tracks, health);
    }


    TEST_METHOD (Speed_HasTheReadingAndItsDifferenceFromTheNominalSpeed)
    {
        Assert::AreEqual (std::wstring (L"299.7 RPM, 0.10% slow"), GetSpeedGraph (299.7).valueText);
        Assert::AreEqual (std::wstring (L"302.1 RPM, 0.70% fast"), GetSpeedGraph (302.1).valueText);
        Assert::AreEqual (std::wstring (L"300.0 RPM"),             GetSpeedGraph (300.0).valueText);
        Assert::AreEqual (299.7, GetSpeedGraph (299.7).value, 0.01);
        Assert::IsTrue   (GetSpeedGraph (302.1).text.empty());
    }


    //  The band at a speed has the health that the speed has.
    TEST_METHOD (Speed_TheBandAtASpeedHasItsHealth)
    {
        for (double rpm : { 296.5, 297.9, 299.0, 300.0, 301.0, 302.1, 303.5 })
        {
            DriveCheckGraph  graph = GetSpeedGraph (rpm);



            for (const DriveGraphBand & band : graph.bands)
            {
                if (graph.value > band.low && graph.value < band.high)
                {
                    Assert::IsTrue (band.health == DriveTestTreeModel::GetSpeedHealth (rpm), graph.valueText.c_str());
                }
            }
        }

        Assert::AreEqual<size_t> (3, GetSpeedGraph (300.0).ticks.size());
        Assert::AreEqual (std::wstring (L"298.5"), GetSpeedGraph (300.0).ticks[0].text);
        Assert::AreEqual (std::wstring (L"300"),   GetSpeedGraph (300.0).ticks[1].text);
        Assert::AreEqual (std::wstring (L"301.5"), GetSpeedGraph (300.0).ticks[2].text);
    }


    TEST_METHOD (Alignment_HasTheOffsetAndItsDirection)
    {
        DriveCheckGraph  inward  = GetAlignmentGraph (0.6, 0.6);
        DriveCheckGraph  outward = GetAlignmentGraph (-0.8, -0.8);



        Assert::IsTrue (inward.kind == DriveGraphKind::Bar);
        Assert::IsTrue (inward.value > 0.0);
        Assert::IsTrue (inward.valueText.ends_with (L" quarter tracks inward"), inward.valueText.c_str());
        Assert::AreEqual (std::wstring (L"The head stops 0.00 quarter tracks apart when it moves inward and when it moves outward. The limit is 0.5."), inward.text, L"the centering is on the bar");
        Assert::IsTrue (outward.value < 0.0);
        Assert::IsTrue (outward.valueText.ends_with (L" quarter tracks outward"), outward.valueText.c_str());
        Assert::AreEqual (std::wstring (L"Centered"), GetAlignmentGraph (0.0, 0.0).valueText);
    }


    TEST_METHOD (Alignment_TheOtherFindingsAreText)
    {
        DriveCheckGraph  graph = GetAlignmentGraph (0.8, -0.8);



        Assert::IsTrue (graph.text.starts_with (L"The head stops ") && graph.text.find (L" quarter tracks apart when it moves inward and when it moves outward. The limit is 0.5.") != std::wstring::npos, graph.text.c_str());
    }


    TEST_METHOD (Alignment_ADiskThatCantBeUsed_HasNoGraph)
    {
        DriveCheckGraph  graph = DriveCheckGraphs::Get (MakeReport (DriveRunFixtures::MakeUnusableAlignment(), DriveTestKind::Alignment));



        Assert::IsTrue (graph.kind == DriveGraphKind::None);
    }


    TEST_METHOD (Stepper_EveryTrackFound_IsGood)
    {
        Assert::AreEqual<size_t> (StepperTest::kTrackCount, Count (GetStepperGraph (MakeStepper()), DriveHealth::Good));
    }


    TEST_METHOD (Stepper_APositionThatFailsAQuarterTrackAway_IsAWarningAtItsTrack)
    {
        StepperRun       run = MakeStepper();
        DriveCheckGraph  graph;



        run.positions[42].fromAbove[StepResult::kBelow].goodFields = 0;
        run.positions[42].fromBelow[StepResult::kBelow].goodFields = 0;
        run.positions[81].fromAbove[StepResult::kAbove].goodFields = 0;

        graph = GetStepperGraph (run);

        Assert::IsTrue (graph.tracks[10] == DriveHealth::Warning, L"both directions");
        Assert::IsTrue (graph.tracks[20] == DriveHealth::Warning, L"one direction");
        Assert::AreEqual<size_t> (2, Count (graph, DriveHealth::Warning));
        Assert::AreEqual<size_t> (0, Count (graph, DriveHealth::Bad));
    }


    TEST_METHOD (Stepper_AMissedTrackAndAnUnreadableOne_AreBad)
    {
        StepperRun       run = MakeStepper();
        DriveCheckGraph  graph;



        run.tracks[7].fromAbove[StepResult::kAt].position    = 32;
        run.tracks[12].fromAbove[StepResult::kAt].goodFields = 0;
        run.track0Last.position                              = 4;

        graph = GetStepperGraph (run);

        Assert::IsTrue (graph.tracks[0]  == DriveHealth::Bad, L"track 0 not found at the end");
        Assert::IsTrue (graph.tracks[7]  == DriveHealth::Bad, L"missed");
        Assert::IsTrue (graph.tracks[12] == DriveHealth::Bad, L"unreadable");
        Assert::AreEqual<size_t> (3, Count (graph, DriveHealth::Bad));
    }


    //  Backlash is one finding with no position, and is on every track it is at.
    TEST_METHOD (Stepper_Backlash_IsAWarningAtEachTrackThatHasIt)
    {
        StepperRun       run = MakeStepper();
        DriveCheckGraph  graph;



        for (size_t at = 40; at < run.positions.size(); at++)
        {
            run.positions[at].fromBelow[StepResult::kAt].goodFields = 0;
        }

        graph = GetStepperGraph (run);

        Assert::AreEqual<size_t> (10, Count (graph, DriveHealth::Good));
        Assert::AreEqual<size_t> (25, Count (graph, DriveHealth::Warning));
    }


    TEST_METHOD (Stepper_ATrackThatIsntTested_IsUntested)
    {
        DriveCheckGraph  graph = DriveCheckGraphs::Get (MakeReport (DriveRunFixtures::MakeStepper (End::Complete), DriveTestKind::Stepper));



        Assert::AreEqual<size_t> (1, Count (graph, DriveHealth::Good));
        Assert::IsTrue (graph.tracks[DriveRunFixtures::kSteppedTrack] == DriveHealth::Good);
        Assert::AreEqual<size_t> (StepperTest::kTrackCount - 1, Count (graph, DriveHealth::Untested));
    }


    TEST_METHOD (ReadWrite_HasTheHealthOfEachTrack)
    {
        constexpr size_t  kFailures = TrackVerifyTest::kResultsHeaderSize + (size_t) TrackVerifyTest::kSectorCount;
        Runs              runs;
        DiagnosticReport  report;
        DriveCheckGraph   graph;



        runs.Add (Runs::kDriveV, Runs::kDiskA, { { 5, 1 }, { 6, 2 } });

        report = runs.runs[Runs::kDriveV].front().reports.front();
        report.results[kFailures + 9 * (size_t) TrackVerifyTest::kSectorsPerTrack] = 1;

        graph = DriveCheckGraphs::Get (report);

        Assert::IsTrue (graph.kind == DriveGraphKind::Tracks);
        Assert::AreEqual (std::wstring (L"3 of 560 sectors failed, on tracks 5 to 6 and 9."), graph.text, L"a failure on any pass");
        Assert::IsTrue (graph.tracks[5] == DriveHealth::Bad);
        Assert::IsTrue (graph.tracks[6] == DriveHealth::Bad);
        Assert::IsTrue (graph.tracks[9] == DriveHealth::Warning, L"failed on an earlier pass");
        Assert::AreEqual<size_t> (TrackVerifyTest::kTrackCount - 3, Count (graph, DriveHealth::Good));
    }


    TEST_METHOD (View_AValuePastTheScale_IsAtItsEnd)
    {
        DriveCheckGraphView  view;



        view.Set (GetSpeedGraph (300.0));

        Assert::AreEqual (10.0f,  view.GetValueX (290.0, 10.0f, 200.0f));
        Assert::AreEqual (110.0f, view.GetValueX (300.0, 10.0f, 200.0f));
        Assert::AreEqual (210.0f, view.GetValueX (320.0, 10.0f, 200.0f));
    }
};
