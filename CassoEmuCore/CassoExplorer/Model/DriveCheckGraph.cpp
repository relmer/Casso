#include "Pch.h"

#include "CassoExplorer/Model/DriveCheckGraph.h"
#include "CassoExplorer/Model/DriveCheckReason.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/DriveSuite.h"
#include "CassoLink/Diagnostics/StepperTest.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckGraphs::Get
//
////////////////////////////////////////////////////////////////////////////////

DriveCheckGraph DriveCheckGraphs::Get (const DiagnosticReport & report)
{
    HRESULT          hr    = S_OK;
    DriveCheckGraph  graph;



    switch (report.testId)
    {
        case DriveSpeedTest::kTestId:  hr = GetSpeed     (report, graph);  break;
        case StepperTest::kTestId:     hr = GetStepper   (report, graph);  break;
        case TrackVerifyTest::kTestId: hr = GetReadWrite (report, graph);  break;
        case AlignmentTest::kTestId:   hr = GetAlignment (report, graph);  break;
        default:                                                           break;
    }

    return SUCCEEDED (hr) ? graph : DriveCheckGraph();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckGraphs::GetSpeed
//
//  The value has its difference from the nominal speed, unless that rounds to
//  zero.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveCheckGraphs::GetSpeed (const DiagnosticReport & report, DriveCheckGraph & outGraph)
{
    double        rpm     = 0.0;
    double        percent = 0.0;
    std::wstring  offset;



    if (!DriveSpeedTest::TryGetResultRpm (report, rpm))
    {
        return S_OK;
    }

    percent = (rpm - DriveSuite::kNominalRpm) / DriveSuite::kNominalRpm * kPercent;
    offset  = std::format (L"{:.2f}", std::abs (percent));

    outGraph.kind      = DriveGraphKind::Bar;
    outGraph.value     = rpm;
    outGraph.valueText = std::format (L"{:.1f} RPM", rpm);

    if (offset != L"0.00")
    {
        outGraph.valueText += std::format (L", {}% {}", offset, percent < 0 ? L"slow" : L"fast");
    }

    outGraph.bands =
    {
        { kLowestRpm,                 DriveSuite::kYellowLowRpm,  DriveHealth::Bad     },
        { DriveSuite::kYellowLowRpm,  DriveSuite::kGreenLowRpm,   DriveHealth::Warning },
        { DriveSuite::kGreenLowRpm,   DriveSuite::kGreenHighRpm,  DriveHealth::Good    },
        { DriveSuite::kGreenHighRpm,  DriveSuite::kYellowHighRpm, DriveHealth::Warning },
        { DriveSuite::kYellowHighRpm, kHighestRpm,                DriveHealth::Bad     },
    };

    for (double tick : { DriveSuite::kGreenLowRpm, DriveSuite::kNominalRpm, DriveSuite::kGreenHighRpm })
    {
        outGraph.ticks.push_back ({ tick, std::format (L"{}", tick) });
    }

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckGraphs::GetStepper
//
//  A track has the worst of the findings at it and at the quarter tracks after
//  it. A backlash finding has no position, so each position that reads in one
//  direction only is a warning at its track.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveCheckGraphs::GetStepper (const DiagnosticReport & report, DriveCheckGraph & outGraph)
{
    HRESULT                   hr            = S_OK;
    StepperRun                run;
    std::vector<StepFinding>  findings;
    std::vector<StepFinding>  ignored;
    bool                      isDirectional = false;
    bool                      isBad         = false;



    hr = StepperTest::DecodeResults (report.results, run);
    CHR (hr);

    BAIL_OUT_IF (!StepperTest::HasTested (run), S_OK);

    outGraph.kind = DriveGraphKind::Tracks;
    outGraph.text = DriveCheckReasons::Get (report).summary;
    outGraph.tracks.assign ((size_t) StepperTest::kTrackCount, DriveHealth::Untested);

    for (const std::vector<StepResult> * results : { &run.tracks, &run.positions })
    {
        for (const StepResult & result : *results)
        {
            if (result.isTested)
            {
                StepperTest::FindAtResult (result, ignored, isDirectional);
                RaiseTrack (outGraph.tracks, (size_t) (result.position / StepperTest::kPositionsPerTrack), isDirectional ? DriveHealth::Warning : DriveHealth::Good);
            }
        }
    }

    StepperTest::FindFindings (run, findings);

    for (const StepFinding & finding : findings)
    {
        isBad = finding.kind == StepFindingKind::MissedStep || finding.kind == StepFindingKind::Unreadable || finding.kind == StepFindingKind::TrackZero;

        if (finding.kind != StepFindingKind::Backlash)
        {
            RaiseTrack (outGraph.tracks, (size_t) (finding.position / StepperTest::kPositionsPerTrack), isBad ? DriveHealth::Bad : DriveHealth::Warning);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckGraphs::GetReadWrite
//
//  A track with a sector that failed the last pass is bad. One with a sector
//  that failed only an earlier pass is a warning.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveCheckGraphs::GetReadWrite (const DiagnosticReport & report, DriveCheckGraph & outGraph)
{
    HRESULT                    hr       = S_OK;
    std::vector<VerifySector>  sectors;
    VerifyTotals               totals;
    DriveHealth                health   = DriveHealth::Untested;



    hr = TrackVerifyTest::DecodeLatest (report.results, sectors);
    CHR (hr);

    TrackVerifyTest::ComputeTotals (sectors, totals);

    BAIL_OUT_IF (totals.sectorsTested == 0, S_OK);

    outGraph.kind = DriveGraphKind::Tracks;
    outGraph.text = DriveCheckReasons::Get (report).summary;
    outGraph.tracks.assign ((size_t) TrackVerifyTest::kTrackCount, DriveHealth::Untested);

    for (const VerifySector & sector : sectors)
    {
        if (sector.result != VerifyResult::NotTested)
        {
            health = (sector.result != VerifyResult::Pass) ? DriveHealth::Bad : (sector.failures > 0) ? DriveHealth::Warning : DriveHealth::Good;

            RaiseTrack (outGraph.tracks, (size_t) sector.track, health);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckGraphs::GetAlignment
//
//  The bar is the centering. The text has the difference between the two
//  directions, and track 0 when it isn't good.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveCheckGraphs::GetAlignment (const DiagnosticReport & report, DriveCheckGraph & outGraph)
{
    HRESULT          hr     = S_OK;
    AlignmentRun     run;
    AlignmentResult  result;
    double           offset = 0.0;
    std::wstring     amount;



    hr = AlignmentTest::DecodeResults (report.results, run);
    CHR (hr);

    AlignmentTest::Evaluate (run, result);

    BAIL_OUT_IF (!result.isUsable || !result.findings[(size_t) AlignFindingKind::Centering].isMeasured, S_OK);

    offset = result.findings[(size_t) AlignFindingKind::Centering].quarterSteps;
    amount = std::format (L"{:.1f}", std::abs (offset));

    outGraph.kind      = DriveGraphKind::Bar;
    outGraph.value     = offset;
    outGraph.valueText = (amount == L"0.0") ? std::wstring (L"Centered") : std::format (L"{} quarter tracks {}", amount, offset > 0 ? L"inward" : L"outward");
    outGraph.lowText   = L"Outward";
    outGraph.highText  = L"Inward";
    outGraph.text      = DriveCheckReasons::GetOtherAlignmentText (result);

    outGraph.bands =
    {
        { -kOffsetLimit,                      -AlignmentTest::kOffCenterRedLimit, DriveHealth::Bad     },
        { -AlignmentTest::kOffCenterRedLimit, -AlignmentTest::kCenteredLimit,     DriveHealth::Warning },
        { -AlignmentTest::kCenteredLimit,     AlignmentTest::kCenteredLimit,      DriveHealth::Good    },
        { AlignmentTest::kCenteredLimit,      AlignmentTest::kOffCenterRedLimit,  DriveHealth::Warning },
        { AlignmentTest::kOffCenterRedLimit,  kOffsetLimit,                       DriveHealth::Bad     },
    };

    for (double tick : { -AlignmentTest::kCenteredLimit, 0.0, AlignmentTest::kCenteredLimit })
    {
        outGraph.ticks.push_back ({ tick, std::format (L"{}", std::abs (tick)) });
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckGraphs::RaiseTrack
//
//  Sets a track's health when it is worse than the one it has.
//
////////////////////////////////////////////////////////////////////////////////

void DriveCheckGraphs::RaiseTrack (std::vector<DriveHealth> & ioTracks, size_t track, DriveHealth health)
{
    if (track < ioTracks.size())
    {
        ioTracks[track] = DriveTestTreeModel::GetWorstHealth ({ ioTracks[track], health });
    }
}
