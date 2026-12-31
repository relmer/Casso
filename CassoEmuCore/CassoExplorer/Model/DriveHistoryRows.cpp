#include "Pch.h"

#include "CassoExplorer/Model/DriveHistoryRows.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoLink/Diagnostics/DiskDiagnosisText.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryRows::Build
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DriveHistoryRow> DriveHistoryRows::Build (const DriveCheckHistory & history, const DiagnosticCatalogData & catalog)
{
    std::vector<DriveHistoryRow>  rows;



    for (const DriveCheckRun & run : history.GetRuns())
    {
        DriveHistoryRow  row;
        const wchar_t  * note = run.isCurrent ? kCurrentText : run.isDiskFault ? kDiskFaultText : L"";



        row.runId      = run.runId;
        row.health     = run.health;
        row.resultText = (run.health == DriveHealth::Untested) ? kNoResultText : DriveTestTreeModel::GetHealthText (run.health);
        row.dateText   = DriveTestTreeModel::FormatTimestamp (DriveTestTreeModel::GetLocalTimestamp (run.timestamp));
        row.kindText   = run.kindText;
        row.diskText   = run.diskId.empty() ? kNoDiskText : TextEncoding::Utf8ToWide (DiskDiagnosisText::GetDiskLabel (catalog, run.diskId));
        row.reasonText = note;

        row.reasonText += (row.reasonText.empty() ? L"" : L" ") + run.reason.summary;

        rows.push_back (std::move (row));
    }

    return rows;
}
