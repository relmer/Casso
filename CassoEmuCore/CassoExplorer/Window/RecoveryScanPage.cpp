#include "Pch.h"

#include "CassoExplorer/Window/RecoveryScanPage.h"

#include "CassoLink/Diagnostics/ReadTestData.h"
#include "CassoLink/Diagnostics/RecoveryScanVerdict.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanPage::RecoveryScanPage
//
////////////////////////////////////////////////////////////////////////////////

RecoveryScanPage::RecoveryScanPage (ExplorerContext & context, IDriveTestHost & host)
    : DiskReadPage (context, host)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanPage::Open
//
////////////////////////////////////////////////////////////////////////////////

void RecoveryScanPage::Open (const DriveRef & drive, const std::string & diskId)
{
    m_failure.clear();

    if (!IsRunning())
    {
        m_run.Reset();
        m_run.SetDrive (drive.drive);

        m_drive  = drive;
        m_diskId = diskId;
        m_savedRunId.clear();
    }

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanPage::Start
//
//  Returns false when the scan can't start.
//
////////////////////////////////////////////////////////////////////////////////

bool RecoveryScanPage::Start()
{
    bool  isStarted = false;



    if (!m_run.CanStart())
    {
        return false;
    }

    m_run.Start();

    isStarted = Submit (m_run.GetDrive().number, m_run.GetWork(), L"The recovery scan couldn't be started.");

    if (!isStarted)
    {
        m_run.Abandon();
    }

    RequestRebuild();

    return isStarted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanPage::Stop
//
////////////////////////////////////////////////////////////////////////////////

void RecoveryScanPage::Stop()
{
    if (m_run.CanStop())
    {
        m_run.RequestStop();
        CancelSession();
        SetAction (L"Stop", false, false, [this]() { Stop(); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanPage::Restart
//
//  Scans the disk again at once.
//
////////////////////////////////////////////////////////////////////////////////

void RecoveryScanPage::Restart()
{
    m_run.Reset();
    m_savedRunId.clear();

    Start();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanPage::Refresh
//
////////////////////////////////////////////////////////////////////////////////

void RecoveryScanPage::Refresh()
{
    bool  isEnded = m_run.Refresh();



    if (isEnded && m_onRunEnded)
    {
        m_savedRunId = m_onRunEnded (m_drive.link, m_run);
    }

    if (!m_isVisible)
    {
        return;
    }

    if (isEnded || m_run.GetState() != m_builtState)
    {
        RequestRebuild();
    }
    else if (IsRunning())
    {
        m_view.UpdateScan (m_run.GetData(), m_run.GetProgress());
        ApplyStatus();
        m_host.Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanPage::CreateControls
//
////////////////////////////////////////////////////////////////////////////////

void RecoveryScanPage::CreateControls()
{
    RecoveryScanRun::State  state = m_run.GetState();



    m_builtState = state;

    if (state == RecoveryScanRun::State::Ended)
    {
        CreateEnded();
    }
    else if (state == RecoveryScanRun::State::Running)
    {
        m_view.CreateScanRunning (*m_panel);
        m_view.UpdateScan (m_run.GetData(), m_run.GetProgress());

        AddViewStops();
        SetNote   (kNeverWrites);
        SetAction (L"Stop", false, m_run.CanStop(), [this]() { Stop(); });
    }
    else
    {
        SetNote   (kNeverWrites);
        SetAction (L"Start", true, m_run.CanStart(), [this]() { Start(); });
    }

    ApplyStatus();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanPage::GetIntroText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RecoveryScanPage::GetIntroText() const
{
    return L"Saves what can be read from a failing disk. Every sector is read once first, and the tracks with errors are then read many times. "
           L"Each track with errors takes about two minutes.";
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanPage::ApplyStatus
//
//  The verdict of a test that ended, the track of one that runs, or why the last
//  one didn't start.
//
////////////////////////////////////////////////////////////////////////////////

void RecoveryScanPage::ApplyStatus()
{
    bool         isSetup = m_run.GetState() == RecoveryScanRun::State::Setup;
    bool         isEnded = m_run.GetState() == RecoveryScanRun::State::Ended;
    DriveHealth  health  = isEnded ? DriveTestTreeModel::GetRecoveryHealth (m_run.GetData()) : DriveHealth::Untested;



    SetStatus (isSetup ? m_failure : m_view.GetHeading(), isSetup && !m_failure.empty(), m_run.GetTimeText(), health);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanPage::CreateEnded
//
////////////////////////////////////////////////////////////////////////////////

void RecoveryScanPage::CreateEnded()
{
    bool  canSave = m_run.CanSave();



    //  With no disk in the drive there is nothing to choose a disk for.
    if (m_run.GetData().status != DiagnosticStatus::NoDisk)
    {
        CreateDiskView();
    }

    m_view.CreateScan (*m_panel, m_run.GetData(), GetNote());

    AddViewStops();

    if (canSave)
    {
        AddFollowUp (L"Save disk image...", true, [this]() { SaveImage(); });
    }

    SetAction (L"Scan again", !canSave, true, [this]() { Restart(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanPage::GetNote
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RecoveryScanPage::GetNote() const
{
    RecoveryCounts  counts     = m_run.GetData().GetCounts();
    std::wstring    text;
    bool            hasErrors  = counts.recovered + counts.reconstructed + counts.unreadable > 0;
    bool            isVerified = m_isVerified && m_isVerified (m_drive.id);



    if (m_run.CanSave())
    {
        text = RecoveryScanVerdict::kSavedText;
    }

    if (hasErrors && !isVerified)
    {
        text += (text.empty() ? L"" : L"\n\n") + TextEncoding::Utf8ToWide (DiskRecoveryScan::GetUnverifiedDriveText());
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanPage::SaveImage
//
////////////////////////////////////////////////////////////////////////////////

void RecoveryScanPage::SaveImage()
{
    RecoveryCounts  counts = m_run.GetData().GetCounts();
    ReadCounts      missing;



    missing.unreadable = counts.unreadable;
    missing.notRead    = counts.notRead;

    if (m_run.CanSave())
    {
        DiskReadPage::SaveImage ([this] (DiskFormat format, std::vector<Byte> & outImage) { return m_run.BuildImage (format, outImage); }, missing);
    }
}
