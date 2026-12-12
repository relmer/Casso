#include "Pch.h"

#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoLink/CassoLinkHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::SetDriveMap
//
//  A pick whose drive left the map goes to the first drive, and to none
//  with no drives.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::SetDriveMap (Byte driveMap)
{
    int   picked = GetSelectedDrive();
    auto  found  = m_drives.end();



    m_drives.clear();

    for (int drive = 1; drive <= kDriveCount; drive++)
    {
        if ((driveMap & (1 << (drive - 1))) != 0)
        {
            m_drives.push_back (drive);
        }
    }

    found      = std::find (m_drives.begin(), m_drives.end(), picked);
    m_selected = (found != m_drives.end()) ? (int) (found - m_drives.begin())
               : m_drives.empty()          ? -1
                                           : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetSelectedDrive
//
//  The drive's number, 1 or 2, or 0 with none picked.
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestPageModel::GetSelectedDrive() const
{
    return (m_selected >= 0 && m_selected < (int) m_drives.size()) ? m_drives[(size_t) m_selected] : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::SelectIndex
//
//  The pick changes only while no test runs.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::SelectIndex (int index)
{
    if (!IsActive() && index >= 0 && index < (int) m_drives.size())
    {
        m_selected = index;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::Start
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::Start()
{
    if (!CanStart())
    {
        return;
    }

    m_run.Clear();
    m_failure.clear();
    m_state      = DriveTestState::LoadingModule;
    m_isStopping = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::RequestStop
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::RequestStop()
{
    if (IsActive())
    {
        m_isStopping = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::AddReading
//
//  A reading that arrives after the run ended is dropped.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::AddReading (int64_t timeMs, double rpm)
{
    if (!IsActive())
    {
        return;
    }

    m_run.Add (timeMs, rpm);
    m_state = DriveTestState::Running;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::Finish
//
//  The speed test ends with no error after Cancel, and after the Apple stops
//  for want of the PC's keepalive. Its Status's count tells a drive that
//  returned no nibble, as with no disk in it, from one whose disk has no
//  address field for sector 0.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::Finish (HRESULT hr, const CassoLinkStatus & status)
{
    bool  canceled = hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED);



    if (!IsActive())
    {
        return;
    }

    if (canceled || (m_isStopping && SUCCEEDED (hr)))
    {
        m_state = DriveTestState::Canceled;
    }
    else if (FAILED (hr))
    {
        Fail (L"The drive test stopped because the link to the Apple failed.");
    }
    else if (status.error == CassoLinkHost::kErrorNone)
    {
        m_state = DriveTestState::Complete;
    }
    else if (status.error == CassoLinkHost::kErrorNotFound)
    {
        Fail (status.done == 0 ? L"No disk in the drive" : L"The disk isn't formatted");
    }
    else if (status.error == CassoLinkHost::kErrorDrive)
    {
        Fail (L"No Disk II controller or IWM was found in the drive's slot.");
    }
    else
    {
        Fail (L"The drive test failed.");
    }

    m_isStopping = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::Fail
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPageModel::Fail (const std::wstring & message)
{
    m_failure    = message;
    m_state      = DriveTestState::Failed;
    m_isStopping = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetLatest
//
////////////////////////////////////////////////////////////////////////////////

double DriveTestPageModel::GetLatest() const
{
    DriveSpeedRun::Summary  summary;



    return m_run.TryGetSummary (summary) ? summary.latest : 0.0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::IsOnTarget
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPageModel::IsOnTarget() const
{
    double  latest = GetLatest();



    return HasReading() && latest >= kTargetLowRpm && latest <= kTargetHighRpm;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetStateText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetStateText() const
{
    std::wstring  text;



    switch (m_state)
    {
        case DriveTestState::Idle:
            text = m_drives.empty() ? L"The Apple has no 5.25-inch drive to test."
                                    : L"Put a formatted disk in the drive, then press Start.";
            break;

        case DriveTestState::LoadingModule:
            text = m_isStopping ? L"Stopping..." : L"Loading the drive test on the Apple...";
            break;

        case DriveTestState::Running:
            text = m_isStopping ? L"Stopping..." : L"Adjust the speed until the reading stays between 299 and 301 RPM.";
            break;

        case DriveTestState::Complete:
            text = L"The test ended.";
            break;

        case DriveTestState::Canceled:
            text = L"Stopped.";
            break;

        case DriveTestState::Failed:
            text = m_failure;
            break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetRpmText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetRpmText() const
{
    return HasReading() ? std::format (L"{:.1f} RPM", GetLatest()) : std::wstring (L"-- RPM");
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetSummaryText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestPageModel::GetSummaryText() const
{
    DriveSpeedRun::Summary  summary;



    if (!m_run.TryGetSummary (summary))
    {
        return std::wstring();
    }

    return std::format (L"Lowest {:.1f}, highest {:.1f}, mean {:.1f} RPM over the last minute", summary.min, summary.max, summary.mean);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::IsStopAvailable
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestPageModel::IsStopAvailable (Stop stop) const
{
    bool  isAvailable = false;



    switch (stop)
    {
        case Stop::DrivePicker: isAvailable = CanPick();  break;
        case Stop::Start:       isAvailable = CanStart(); break;
        case Stop::Stop:        isAvailable = CanStop();  break;
        case Stop::Count:       isAvailable = false;      break;
    }

    return isAvailable;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetTabStop
//
////////////////////////////////////////////////////////////////////////////////

DriveTestPageModel::Stop DriveTestPageModel::GetTabStop (Stop focused, bool backward) const
{
    int  step = backward ? -1 : 1;
    int  at   = (int) focused + step;



    if (focused == Stop::Count)
    {
        return GetEntryStop (!backward);
    }

    while (at >= 0 && at < (int) Stop::Count && !IsStopAvailable ((Stop) at))
    {
        at += step;
    }

    return (at >= 0 && at < (int) Stop::Count) ? (Stop) at : Stop::Count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPageModel::GetEntryStop
//
////////////////////////////////////////////////////////////////////////////////

DriveTestPageModel::Stop DriveTestPageModel::GetEntryStop (bool forward) const
{
    int  step = forward ? 1 : -1;
    int  at   = forward ? 0 : (int) Stop::Count - 1;



    while (at >= 0 && at < (int) Stop::Count && !IsStopAvailable ((Stop) at))
    {
        at += step;
    }

    return (at >= 0 && at < (int) Stop::Count) ? (Stop) at : Stop::Count;
}





