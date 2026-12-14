#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/DriveTestFormPane.h"
#include "CassoExplorer/Window/DriveTestServices.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RunSummaryPage
//
//  The page of one saved run: its date, kind, and status. It has no controls
//  to visit, and a page of the run's readings can replace it.
//
////////////////////////////////////////////////////////////////////////////////

class RunSummaryPage : public DriveTestFormPane
{
public:
    RunSummaryPage (IDriveTestHost & host, DriveTestServices & services);

    //  The page of the run, built from the saved runs and made visible.
    void  Open (const std::string & driveId, const std::string & runId);

    const DriveRunSummary  & GetSummary () const { return m_summary; }

protected:
    void  CreateControls () override;
    void  PlaceControls  (int left, int right, int top) override;

private:
    struct InfoRow
    {
        DxuiLabel  * caption = nullptr;
        DxuiLabel  * field   = nullptr;
    };

    DriveTestServices    & m_services;
    DriveRunSummary        m_summary;
    std::string            m_driveId;
    std::string            m_runId;
    std::vector<InfoRow>   m_info;
};
