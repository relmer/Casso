#include "Pch.h"

#include "CassoExplorer/Window/DriveTestTour.h"
#include "CassoExplorer/Model/CassoExplorerPrefs.h"
#include "CassoExplorer/Model/DriveTestExample.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTour::DriveTestTour
//
////////////////////////////////////////////////////////////////////////////////

DriveTestTour::DriveTestTour (DiagnosticStore & store, DriveTestConnections & connections, CassoExplorerPrefs & prefs, Host host)
    : m_store       (store),
      m_connections (connections),
      m_prefs       (prefs),
      m_host        (std::move (host))
{
    m_walkthrough.SetAreaSource ([this] (int area) { return m_host.getArea ((DriveTestTourArea) area); });
    m_walkthrough.SetOnStep     ([this] (int)      { ShowStep(); });

    m_walkthrough.SetOnClosed ([this] (bool)
    {
        End();
        m_prefs.walkthroughsSeen.insert (kSeenKey);
        m_host.saveSession();
    });

    m_walkthrough.SetOnLater ([this]()
    {
        m_isPutOff = true;
        End();
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTour::IsDue
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTour::IsDue() const
{
    return !IsOpen() && !m_isPutOff && m_prefs.autoWalkthroughs && !m_prefs.walkthroughsSeen.contains (kSeenKey);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTour::Open
//
//  Does nothing while the tour is open.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestTour::Open (std::chrono::sys_seconds now, const std::wstring & selectedId)
{
    HRESULT                 hr        = S_OK;
    DriveTestExample::Data  example;
    std::string             time;
    bool                    isChanged = false;
    bool                    isOpen    = IsOpen();



    BAIL_OUT_IF (isOpen, S_OK);

    hr = DriveTestExample::Build (now, example);
    CHR (hr);

    time         = example.catalog.computers.front().lastConnection;
    m_selectedId = selectedId;

    m_host.setAside();
    m_store.StartExample (std::move (example.catalog), std::move (example.runs));
    m_connections.StartExample();

    hr = m_connections.Sync ({ example.link }, time, isChanged);
    CHR (hr);

    m_walkthrough.Open (DriveTestWalkthrough::BuildSteps());

Error:
    if (FAILED (hr) && m_store.IsExample())
    {
        End();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTour::ShowStep
//
//  Also called when the walkthrough closes, which has no step.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTour::ShowStep()
{
    std::span<const DriveTestWalkthrough::Step>  steps = DriveTestWalkthrough::GetSteps();
    size_t                                       at    = (size_t) m_walkthrough.GetStep();



    if (IsOpen() && at < steps.size())
    {
        m_host.showStep (DriveTestWalkthrough::GetNodeId (steps[at].node), steps[at].area);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTour::End
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTour::End()
{
    m_host.setAside();
    m_connections.EndExample();
    m_store.EndExample();
    m_host.restore (m_selectedId);
}





