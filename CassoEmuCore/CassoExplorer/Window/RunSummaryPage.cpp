#include "Pch.h"

#include "CassoExplorer/Window/RunSummaryPage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RunSummaryPage::RunSummaryPage
//
////////////////////////////////////////////////////////////////////////////////

RunSummaryPage::RunSummaryPage (IDriveTestHost & host, DriveTestServices & services)
    : DriveTestFormPane (host),
      m_services        (services)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunSummaryPage::Open
//
////////////////////////////////////////////////////////////////////////////////

void RunSummaryPage::Open (const std::string & driveId, const std::string & runId)
{
    m_driveId = driveId;
    m_runId   = runId;

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunSummaryPage::CreateControls
//
//  The run is found among the drive's saved runs. A run that is not there
//  has empty fields.
//
////////////////////////////////////////////////////////////////////////////////

void RunSummaryPage::CreateControls()
{
    const DriveRunsByDrive  & runs  = m_services.getRuns();
    auto                      found = runs.find (m_driveId);



    m_info.clear();
    m_summary = DriveRunSummary();

    if (found != runs.end())
    {
        for (const DiagnosticRun & run : found->second)
        {
            if (run.id == m_runId)
            {
                m_summary = DriveTestTreeModel::GetRunSummary (run);
            }
        }
    }

    m_info.push_back (InfoRow { CreateLabel (L"Date"),   CreateLabel (m_summary.date) });
    m_info.push_back (InfoRow { CreateLabel (L"Kind"),   CreateLabel (m_summary.kind) });
    m_info.push_back (InfoRow { CreateLabel (L"Status"), CreateLabel (m_summary.status) });
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunSummaryPage::PlaceControls
//
////////////////////////////////////////////////////////////////////////////////

void RunSummaryPage::PlaceControls (int left, int right, int top)
{
    int  rowH      = ToPx (kRowHeightDip);
    int  fieldLeft = left + ToPx (kCaptionWidthDip);



    for (const InfoRow & row : m_info)
    {
        m_panel->PlaceChild (*row.caption, RECT { left, top, fieldLeft, top + rowH });
        m_panel->PlaceChild (*row.field,   RECT { fieldLeft, top, right, top + rowH });
        top += rowH + ToPx (kRowGapDip);
    }
}





