#include "Pch.h"

#include "CassoExplorer/Model/DriveVerification.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/CrossCheck.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/SurfaceTest.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerification::Evaluate
//
//
//  A suite is judged by its run's worst health: Good is a pass, Warning or
//  Bad a failure, and no health is no result. An alignment test or a
//  cross-check is judged by its report's health the same way, and the
//  newest of the two kinds is the result. A drive fault counts as a failed
//  suite, so a drive needs another suite pass after one. So does a fault in a
//  quick suite, whose pass doesn't count. A suite's alignment test is a
//  reference result, and isn't part of the suite's health.
//
////////////////////////////////////////////////////////////////////////////////

DriveVerificationStatus DriveVerification::Evaluate (const std::vector<DiagnosticRun> & runs, const DiskDiagnosis & diagnosis)
{
    DriveVerificationStatus  status;
    DriveHealth              health = DriveHealth::Untested;



    for (const DiagnosticRun & run : runs)
    {
        if (run.kind == DiagnosticRunKind::Suite)
        {
            health = GetSuiteHealth (run, diagnosis);

            if (health != DriveHealth::Untested && run.timestamp >= status.suite.timestamp)
            {
                bool  isStopped = health == DriveHealth::Good && run.status != DiagnosticStatus::Complete;



                status.suite = DriveRequirement { isStopped ? DriveRequirementState::Stopped : GetState (health), run.timestamp };
            }

            if (status.suite.state == DriveRequirementState::NotRun)
            {
                status.suite.state = DriveRequirementState::NoResult;
            }

            AddReference (run, status);

            continue;
        }

        if (run.timestamp >= status.suite.timestamp && (IsDriveFault (run, diagnosis) || IsQuickFault (run, diagnosis)))
        {
            status.suite = DriveRequirement { DriveRequirementState::LaterFault, run.timestamp };
        }

        AddReference (run, status);
    }

    return status;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerification::AddReference
//
////////////////////////////////////////////////////////////////////////////////

void DriveVerification::AddReference (const DiagnosticRun & run, DriveVerificationStatus & ioStatus)
{
    for (const DiagnosticReport & report : run.reports)
    {
        bool         isReference = report.testId == AlignmentTest::kTestId || report.testId == CrossCheck::kTestId;
        DriveHealth  health      = isReference ? DriveTestTreeModel::GetReportHealth (report) : DriveHealth::Untested;



        if (health != DriveHealth::Untested && run.timestamp >= ioStatus.reference.timestamp)
        {
            ioStatus.reference    = DriveRequirement { GetState (health), run.timestamp };
            ioStatus.isCrossCheck = report.testId == CrossCheck::kTestId;
        }
        else if (isReference && ioStatus.reference.state == DriveRequirementState::NotRun)
        {
            ioStatus.reference.state = DriveRequirementState::NoResult;
            ioStatus.isCrossCheck    = report.testId == CrossCheck::kTestId;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerification::GetSuiteHealth
//
//  The worst health of the suite's reports, leaving out the disk's failures
//  and the alignment test, which is on a different disk.
//  A suite that is good without them didn't test the drive's writing on a
//  good disk, so it is untested.
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DriveVerification::GetSuiteHealth (const DiagnosticRun & run, const DiskDiagnosis & diagnosis)
{
    std::vector<DriveHealth>  healths;
    DriveHealth               worst       = DriveHealth::Untested;
    bool                      isDiskFault = false;



    for (const DiagnosticReport & report : run.reports)
    {
        if (report.testId == AlignmentTest::kTestId)
        {
            continue;
        }

        if (DriveTestTreeModel::IsDiskFailure (run, report, diagnosis))
        {
            isDiskFault = true;
        }
        else
        {
            healths.push_back (DriveTestTreeModel::GetReportHealth (report));
        }
    }

    worst = DriveTestTreeModel::GetWorstHealth (healths);

    return (isDiskFault && worst == DriveHealth::Good) ? DriveHealth::Untested : worst;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerification::IsDriveFault
//
////////////////////////////////////////////////////////////////////////////////

bool DriveVerification::IsDriveFault (const DiagnosticRun & run, const DiskDiagnosis & diagnosis)
{
    bool  isReference = diagnosis.IsReferenceDisk (run.diskId) && !diagnosis.IsDiskBlamed (run.diskId);
    bool  isFault     = SurfaceTest::IsDriveFault (run);



    for (const DiagnosticReport & report : run.reports)
    {
        DriveHealth  health = (isReference && report.testId == TrackVerifyTest::kTestId) ? DriveTestTreeModel::GetReportHealth (report) : DriveHealth::Untested;



        isFault = isFault || health == DriveHealth::Warning || health == DriveHealth::Bad;
    }

    return isFault;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerification::IsQuickFault
//
////////////////////////////////////////////////////////////////////////////////

bool DriveVerification::IsQuickFault (const DiagnosticRun & run, const DiskDiagnosis & diagnosis)
{
    DriveHealth  health = (run.kind == DiagnosticRunKind::Quick) ? GetSuiteHealth (run, diagnosis) : DriveHealth::Untested;



    return health == DriveHealth::Warning || health == DriveHealth::Bad;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerification::GetLastGoodRpm
//
////////////////////////////////////////////////////////////////////////////////

double DriveVerification::GetLastGoodRpm (const std::vector<DiagnosticRun> & runs)
{
    std::string  newest;
    double       result = 0.0;
    double       rpm    = 0.0;



    for (const DiagnosticRun & run : runs)
    {
        if (run.timestamp < newest || SurfaceTest::IsDriveFault (run))
        {
            continue;
        }

        for (const DiagnosticReport & report : run.reports)
        {
            if (DriveSpeedTest::TryGetResultRpm (report, result) && DriveTestTreeModel::GetSpeedHealth (result) == DriveHealth::Good)
            {
                rpm    = result;
                newest = run.timestamp;
            }
        }
    }

    return rpm;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerification::IsVerified
//
////////////////////////////////////////////////////////////////////////////////

bool DriveVerification::IsVerified (const std::vector<DiagnosticRun> & runs, const DiskDiagnosis & diagnosis)
{
    return Evaluate (runs, diagnosis).IsVerified();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerification::GetRequirementLines
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> DriveVerification::GetRequirementLines (const DriveVerificationStatus & status)
{
    std::vector<std::wstring>  lines;
    const wchar_t            * reference = status.isCrossCheck ? L"Cross-check: " : L"Alignment: ";



    if (status.IsVerified())
    {
        return lines;
    }

    if (status.reference.state == DriveRequirementState::NotRun)
    {
        reference = L"Alignment or cross-check: ";
    }

    lines.push_back (L"Full suite: " + GetStateText (status.suite));
    lines.push_back (reference + GetStateText (status.reference));

    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerification::GetHelpText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveVerification::GetHelpText (const DriveVerificationStatus & status)
{
    std::wstring  tests;



    if (status.IsVerified())
    {
        return std::wstring();
    }

    if (!status.suite.IsPassed())
    {
        tests = L"the full suite";
    }

    if (!status.reference.IsPassed())
    {
        tests += (tests.empty() ? L"" : L", then ") + std::wstring (L"the alignment test or a cross-check");
    }

    return std::format (L"A verified drive has passed the full suite, and either the alignment test or a cross-check. To verify this drive, run {}.{}",
                        tests, status.suite.IsPassed() ? L"" : L" The quick suite doesn't count.");
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerification::GetStateText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveVerification::GetStateText (const DriveRequirement & requirement)
{
    std::wstring  date = DriveTestTreeModel::GetShortDate (DriveTestTreeModel::GetLocalTimestamp (requirement.timestamp));
    std::wstring  text;



    switch (requirement.state)
    {
        case DriveRequirementState::NotRun:     text = L"not run yet";                                                     break;
        case DriveRequirementState::NoResult:   text = L"no result yet";                                                   break;
        case DriveRequirementState::Passed:     text = L"passed on " + date;                                               break;
        case DriveRequirementState::Warning:    text = L"warning on " + date;                                              break;
        case DriveRequirementState::Failed:     text = L"failed on " + date;                                               break;
        case DriveRequirementState::Stopped:    text = L"stopped on " + date;                                              break;
        case DriveRequirementState::LaterFault: text = L"needed because a test had a warning or failed on " + date;       break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerification::GetState
//
////////////////////////////////////////////////////////////////////////////////

DriveRequirementState DriveVerification::GetState (DriveHealth health)
{
    return (health == DriveHealth::Good)    ? DriveRequirementState::Passed
         : (health == DriveHealth::Warning) ? DriveRequirementState::Warning
                                            : DriveRequirementState::Failed;
}
