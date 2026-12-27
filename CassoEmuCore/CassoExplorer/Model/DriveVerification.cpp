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
//  A suite is judged by its run's worst health: Good is a pass, Warning or
//  Bad a failure, and no health is no result. An alignment test or a
//  cross-check is judged by its report's health the same way, and the
//  newest of the two kinds is the result. A drive fault counts as a failed
//  suite, so a drive needs another suite pass after one. So does a fault in a
//  quick suite, whose pass doesn't count.
//
////////////////////////////////////////////////////////////////////////////////

DriveVerificationStatus DriveVerification::Evaluate (const std::vector<DiagnosticRun> & runs, const DiskDiagnosis & diagnosis)
{
    DriveVerificationStatus  status;
    DriveHealth              health         = DriveHealth::Untested;
    std::string              newestSuite;
    std::string              newestReference;



    for (const DiagnosticRun & run : runs)
    {
        if (run.kind == DiagnosticRunKind::Suite)
        {
            health = GetSuiteHealth (run, diagnosis);

            if (health != DriveHealth::Untested && run.timestamp >= newestSuite)
            {
                newestSuite         = run.timestamp;
                status.hasSuitePass = health == DriveHealth::Good && run.status == DiagnosticStatus::Complete;
            }

            continue;
        }

        if (run.timestamp >= newestSuite && (IsDriveFault (run, diagnosis) || IsQuickFault (run, diagnosis)))
        {
            newestSuite         = run.timestamp;
            status.hasSuitePass = false;
        }

        for (const DiagnosticReport & report : run.reports)
        {
            if (report.testId != AlignmentTest::kTestId && report.testId != CrossCheck::kTestId)
            {
                continue;
            }

            health = DriveTestTreeModel::GetReportHealth (report);

            if (health != DriveHealth::Untested && run.timestamp >= newestReference)
            {
                newestReference         = run.timestamp;
                status.hasReferencePass = health == DriveHealth::Good;
            }
        }
    }

    return status;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerification::GetSuiteHealth
//
//  The worst health of the suite's reports, leaving out the disk's failures.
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
    std::string                newest;
    std::vector<SpeedReading>  readings;
    double                     rpm = 0.0;



    for (const DiagnosticRun & run : runs)
    {
        if (run.timestamp < newest || SurfaceTest::IsDriveFault (run))
        {
            continue;
        }

        for (const DiagnosticReport & report : run.reports)
        {
            bool     isGood = report.testId == DriveSpeedTest::kTestId && DriveTestTreeModel::GetReportHealth (report) == DriveHealth::Good;
            HRESULT  hr     = isGood ? DriveSpeedTest::DecodeReadings (report.results, readings) : E_FAIL;
            double   sum    = 0.0;



            if (FAILED (hr) || readings.empty())
            {
                continue;
            }

            for (const SpeedReading & reading : readings)
            {
                sum += reading.rpm;
            }

            rpm    = sum / (double) readings.size();
            newest = run.timestamp;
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
//  DriveVerification::GetMissingText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveVerification::GetMissingText (const DriveVerificationStatus & status)
{
    std::wstring  text;



    if (!status.hasSuitePass)
    {
        text = kNeedsSuiteText;
    }

    if (!status.hasReferencePass)
    {
        text += text.empty() ? L"" : L"\n";
        text += kNeedsReferenceText;
    }

    return text;
}
