#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveCheckHistory.h"
#include "CassoExplorer/Window/DriveTestFormPane.h"
#include "CassoExplorer/Window/DriveTestServices.h"

class DriveHistoryList;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryPage
//
//
//  Every run of one check on a drive, newest first, opened from the check's tile
//  on the drive's page. A run opens its results, by selecting it in the tree.
//
////////////////////////////////////////////////////////////////////////////////

class DriveHistoryPage : public DriveTestFormPane
{
public:
    static constexpr const wchar_t  * kIntroText = L"Select a run to see its results.";

    DriveHistoryPage (IDriveTestHost & host, DriveTestServices & services);

    void  Open    (const std::string & driveId, DriveCheck check);
    void  Refresh ();

    //  Scrolls to the top, since the focus moves the list to the top of the page.
    void  ShowTop () { m_panel->SetScrollPosPx (0); }

    const std::string       & GetDriveId () const { return m_driveId; }
    const DriveHistoryList  * GetList    () const { return m_list; }

    //  The page's title without the drive, such as "Alignment runs".
    static std::wstring  GetTitle (DriveCheck check);

protected:
    void  CreateControls () override;
    void  PlaceControls  (int left, int right, int top) override;

private:
    void  OpenRun (const std::string & runId);
    void  Reveal  (const RECT & bounds);

    DriveTestServices  & m_services;
    std::string          m_driveId;
    DriveCheck           m_check = DriveCheck::Speed;
    DxuiLabel          * m_intro = nullptr;
    DriveHistoryList   * m_list  = nullptr;
};
