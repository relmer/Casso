#include "Pch.h"

#include "CassoExplorer/Model/DriveCheckHistory.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/StepperTest.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckHistory::Set
//
//
//  Of two runs with the same time, the one that was saved later is first.
//
////////////////////////////////////////////////////////////////////////////////

void DriveCheckHistory::Set (DriveCheck check, const std::vector<DiagnosticRun> & runs, const DiskDiagnosis & diagnosis)
{
    bool  hasCurrent = false;



    m_check = check;
    m_runs.clear();

    for (const DiagnosticRun & run : runs)
    {
        DriveCheckRun  each;



        if (TryMakeRun (GetTestId (check), run, diagnosis, each))
        {
            m_runs.push_back (std::move (each));
        }
    }

    std::reverse     (m_runs.begin(), m_runs.end());
    std::stable_sort (m_runs.begin(), m_runs.end(), [] (const DriveCheckRun & a, const DriveCheckRun & b) { return a.timestamp > b.timestamp; });

    for (DriveCheckRun & each : m_runs)
    {
        each.isCurrent = each.isCounted && !hasCurrent;
        hasCurrent     = hasCurrent || each.isCounted;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckHistory::TryMakeRun
//
//
//  A run with more than one result of the test has the reason of the worst one.
//  Results that are the disk's fault are left out while the run has another.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveCheckHistory::TryMakeRun (Byte testId, const DiagnosticRun & run, const DiskDiagnosis & diagnosis, DriveCheckRun & outRun)
{
    const DiagnosticReport  * counted      = nullptr;
    const DiagnosticReport  * blamed       = nullptr;
    const DiagnosticReport  * chosen       = nullptr;
    DriveHealth               countedWorst = DriveHealth::Untested;
    DriveHealth               blamedWorst  = DriveHealth::Untested;
    DriveRunSummary           summary      = DriveTestTreeModel::GetRunSummary (run);



    for (const DiagnosticReport & report : run.reports)
    {
        bool                        isBlamed = report.testId == testId && DriveTestTreeModel::IsDiskFailure (run, report, diagnosis);
        DriveHealth                 health   = (report.testId == testId) ? DriveTestTreeModel::GetReportHealth (report) : DriveHealth::Untested;
        DriveHealth               & worst    = isBlamed ? blamedWorst : countedWorst;
        const DiagnosticReport *  & at       = isBlamed ? blamed      : counted;
        bool                        isWorse  = health != worst && DriveTestTreeModel::GetWorstHealth ({ health, worst }) == health;



        if (report.testId == testId && (at == nullptr || isWorse))
        {
            worst = health;
            at    = &report;
        }
    }

    outRun.isCounted   = countedWorst != DriveHealth::Untested;
    outRun.isDiskFault = !outRun.isCounted && blamed != nullptr;

    chosen = outRun.isDiskFault ? blamed : counted;

    if (chosen == nullptr)
    {
        return false;
    }

    outRun.runId     = run.id;
    outRun.timestamp = run.timestamp;
    outRun.diskId    = run.diskId;
    outRun.kindText  = summary.kind;
    outRun.health    = outRun.isDiskFault ? blamedWorst : countedWorst;
    outRun.reason    = DriveCheckReasons::Get (*chosen);

    if (outRun.health == DriveHealth::Untested && (outRun.reason.summary.empty() || chosen->status != DiagnosticStatus::Complete))
    {
        outRun.reason         = DriveCheckReason();
        outRun.reason.summary = summary.status;
        outRun.reason.details = summary.status;
    }
    else
    {
        outRun.graph = DriveCheckGraphs::Get (*chosen);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckHistory::GetCurrent
//
////////////////////////////////////////////////////////////////////////////////

const DriveCheckRun * DriveCheckHistory::GetCurrent() const
{
    auto  found = std::find_if (m_runs.begin(), m_runs.end(), [] (const DriveCheckRun & each) { return each.isCurrent; });



    return (found != m_runs.end()) ? &*found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckHistory::GetHealth
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DriveCheckHistory::GetHealth() const
{
    const DriveCheckRun  * current = GetCurrent();



    return (current != nullptr) ? current->health : DriveHealth::Untested;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckHistory::GetRecentText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveCheckHistory::GetRecentText() const
{
    size_t  count   = 0;
    size_t  notGood = 0;



    for (const DriveCheckRun & each : m_runs)
    {
        if (each.isCounted && count < kRecentRuns)
        {
            count++;
            notGood += (each.health != DriveHealth::Good) ? 1 : 0;
        }
    }

    if (notGood == 0 || notGood == count)
    {
        return std::wstring();
    }

    return std::format (L"{} of the last {} runs had a warning or failed.", notGood, count);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckHistory::GetTestId
//
////////////////////////////////////////////////////////////////////////////////

Byte DriveCheckHistory::GetTestId (DriveCheck check)
{
    Byte  testId = DriveSpeedTest::kTestId;



    switch (check)
    {
        case DriveCheck::Speed:     testId = DriveSpeedTest::kTestId;  break;
        case DriveCheck::Stepper:   testId = StepperTest::kTestId;     break;
        case DriveCheck::ReadWrite: testId = TrackVerifyTest::kTestId; break;
        case DriveCheck::Alignment: testId = AlignmentTest::kTestId;   break;
    }

    return testId;
}
