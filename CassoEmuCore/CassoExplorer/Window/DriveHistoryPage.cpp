#include "Pch.h"

#include "CassoExplorer/Window/DriveHistoryPage.h"
#include "CassoExplorer/Model/DriveHistoryRows.h"
#include "CassoExplorer/Model/DrivePageModel.h"
#include "CassoExplorer/Window/DriveHistoryList.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryPage::DriveHistoryPage
//
////////////////////////////////////////////////////////////////////////////////

DriveHistoryPage::DriveHistoryPage (IDriveTestHost & host, DriveTestServices & services)
    : DriveTestFormPane (host),
      m_services        (services)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryPage::Open
//
////////////////////////////////////////////////////////////////////////////////

void DriveHistoryPage::Open (const std::string & driveId, DriveCheck check)
{
    m_driveId = driveId;
    m_check   = check;

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryPage::Refresh
//
////////////////////////////////////////////////////////////////////////////////

void DriveHistoryPage::Refresh()
{
    if (IsShowing())
    {
        RequestRebuild();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryPage::GetTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveHistoryPage::GetTitle (DriveCheck check)
{
    return DrivePageModel::GetCheckName (check) + L" runs";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryPage::CreateControls
//
////////////////////////////////////////////////////////////////////////////////

void DriveHistoryPage::CreateControls()
{
    const DriveRunsByDrive       & runs    = m_services.getRuns();
    const DiagnosticCatalogData  & catalog = m_services.store->GetCatalog();
    auto                           found   = runs.find (m_driveId);
    DriveCheckHistory              history;



    if (found != runs.end())
    {
        history.Set (m_check, found->second, DiskDiagnosis::Build (runs, catalog));
    }

    m_intro = CreateLabel (kIntroText, DxuiTextRole::Muted);
    m_list  = m_panel->CreateChild<DriveHistoryList>();

    m_list->SetRows     (DriveHistoryRows::Build (history, catalog));
    m_list->SetOnOpen   ([this] (const std::string & runId) { OpenRun (runId); });
    m_list->SetOnReveal ([this] (const RECT & bounds) { Reveal (bounds); });

    if (!m_list->GetRows().empty())
    {
        AddStop (*m_list);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryPage::PlaceControls
//
////////////////////////////////////////////////////////////////////////////////

void DriveHistoryPage::PlaceControls (int left, int right, int top)
{
    int  rowH = ToPx (kLabelHeightDip);



    if (m_list == nullptr)
    {
        return;
    }

    m_panel->PlaceChild (*m_intro, RECT { left, top, right, top + rowH });
    top += rowH + ToPx (kRowGapDip);

    m_panel->PlaceChild (*m_list, RECT { left, top, right, top + ToPx (m_list->GetHeightDip()) });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryPage::OpenRun
//
////////////////////////////////////////////////////////////////////////////////

void DriveHistoryPage::OpenRun (const std::string & runId)
{
    m_services.onChanged (DriveTestTreeModel::MakeRunNodeId (m_driveId, runId));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryPage::Reveal
//
////////////////////////////////////////////////////////////////////////////////

void DriveHistoryPage::Reveal (const RECT & bounds)
{
    m_panel->SetScrollPosPx (DxuiScrollPanel::GetScrollPosToReveal (m_panel->GetScrollPosPx(), bounds, m_panel->GetViewportPx()));

    m_host.Invalidate();
}
