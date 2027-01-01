#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestConnections.h"
#include "CassoExplorer/Model/DriveTestWalkthrough.h"

class  DiagnosticStore;
struct CassoExplorerPrefs;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTour
//
//  The drive test window's walkthrough. While it is open, the store and the
//  connections have DriveTestExample's computer in place of the user's, and
//  nothing is saved. When it closes, the user's catalog and connections are there
//  again, and the node that was selected is selected.
//
//  It opens by itself the first time the window opens, when walkthroughs open
//  automatically. Show later puts that off until Casso Explorer is started
//  again.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestTour
{
public:
    //  What the tour uses of the window. setAside is called before the catalog
    //  changes, so no page has something of the old one, and restore after it
    //  changed back.
    struct Host
    {
        std::function<void ()>                                                      setAside;
        std::function<void (const std::wstring & nodeId, DriveTestTourArea area)>   showStep;
        std::function<void (const std::wstring & nodeId)>                           restore;
        std::function<RECT (DriveTestTourArea area)>                                getArea;
        std::function<void ()>                                                      saveSession;
    };

    static constexpr const char  * kSeenKey = "drive-test";

    DriveTestTour (DiagnosticStore & store, DriveTestConnections & connections, CassoExplorerPrefs & prefs, Host host);

    //  Whether the tour opens with the window.
    bool     IsDue () const;

    //  `selectedId` is the tree node to select when the tour closes.
    HRESULT  Open   (std::chrono::sys_seconds now, const std::wstring & selectedId);
    void     Close  () { m_walkthrough.Close(); }
    bool     IsOpen () const { return m_walkthrough.IsOpen(); }

    DxuiWalkthrough  & GetWalkthrough () { return m_walkthrough; }

private:
    void  ShowStep ();
    void  End      ();

    DiagnosticStore       & m_store;
    DriveTestConnections  & m_connections;
    CassoExplorerPrefs    & m_prefs;
    Host                    m_host;
    DxuiWalkthrough         m_walkthrough;
    std::wstring            m_selectedId;
    bool                    m_isPutOff    = false;
};





