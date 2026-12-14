#include "Pch.h"

#include "CassoExplorer/Model/DriveVerification.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/CrossCheck.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerification::Evaluate
//
//  A suite is judged by its run's worst health: Good is a pass, Warning or
//  Bad a failure, and no health is no result. An alignment test or a
//  cross-check is judged by its report's health the same way, and the
//  newest of the two kinds is the result.
//
////////////////////////////////////////////////////////////////////////////////

DriveVerificationStatus DriveVerification::Evaluate (const std::vector<DiagnosticRun> & runs)
{
    DriveVerificationStatus  status;
    DriveHealth              health         = DriveHealth::Untested;
    std::string              newestSuite;
    std::string              newestReference;



    for (const DiagnosticRun & run : runs)
    {
        if (run.kind == DiagnosticRunKind::Suite)
        {
            health = DriveTestTreeModel::GetRunHealth (run);

            if (health != DriveHealth::Untested && run.timestamp >= newestSuite)
            {
                newestSuite         = run.timestamp;
                status.hasSuitePass = health == DriveHealth::Good && run.status == DiagnosticStatus::Complete;
            }

            continue;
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
//  DriveVerification::IsVerified
//
////////////////////////////////////////////////////////////////////////////////

bool DriveVerification::IsVerified (const std::vector<DiagnosticRun> & runs)
{
    return Evaluate (runs).IsVerified();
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
