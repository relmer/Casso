#include "Pch.h"

#include "CassoExplorer/Window/ReadTestPage.h"

#include "CassoExplorer/Window/ExplorerContext.h"
#include "Core/TextEncoding.h"
#include "Seams/IMessageBoxes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::ReadTestPage
//
////////////////////////////////////////////////////////////////////////////////

ReadTestPage::ReadTestPage (ExplorerContext & context, IDriveTestHost & host)
    : DiskReadPage (context, host)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::Open
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::Open (const DriveRef & drive, const std::string & diskId)
{
    m_failure.clear();

    if (!IsRunning())
    {
        m_run.Reset();
        m_run.SetDrive (drive.drive);

        m_drive      = drive;
        m_first      = std::move (m_nextFirst);
        m_nextFirst  = std::nullopt;
        m_diskId     = m_first.has_value() ? m_first->diskId : diskId;
        m_savedRunId.clear();

        if (m_first.has_value())
        {
            m_run.SetCompared (m_first->runId, TextEncoding::WideToUtf8 (m_first->side.label));
        }
    }

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::Start
//
//  Returns false when the test can't start.
//
////////////////////////////////////////////////////////////////////////////////

bool ReadTestPage::Start()
{
    bool  isStarted = false;



    if (!m_run.CanStart())
    {
        return false;
    }

    m_run.Start();

    isStarted = Submit (m_run.GetDrive().number, m_run.GetWork(), L"The read test couldn't be started.");

    if (!isStarted)
    {
        m_run.Abandon();
    }

    RequestRebuild();

    return isStarted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::Stop
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::Stop()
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
//  ReadTestPage::Restart
//
//  Reads the disk again at once. A comparison ends with it.
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::Restart()
{
    m_run.Reset();
    m_first = std::nullopt;
    m_savedRunId.clear();

    Start();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::Refresh
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::Refresh()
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
        m_view.Update (m_run.GetData(), m_run.GetProgress());
        ApplyStatus();
        m_host.Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::ApplyPending
//
//  The window changes to the other drive here and not in the button's handler,
//  since the change deletes the button.
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::ApplyPending()
{
    std::string  id = std::move (m_pendingId);



    m_pendingId.clear();

    if (!id.empty() && m_onReadOther)
    {
        m_onReadOther (id);
        return;
    }

    DriveTestAreaPane::ApplyPending();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::CreateControls
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::CreateControls()
{
    ReadTestRun::State  state = m_run.GetState();



    m_builtState = state;

    if (state == ReadTestRun::State::Ended)
    {
        CreateEnded();
    }
    else if (state == ReadTestRun::State::Running)
    {
        m_view.CreateRunning (*m_panel);
        m_view.Update (m_run.GetData(), m_run.GetProgress());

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
//  ReadTestPage::GetIntroText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestPage::GetIntroText() const
{
    return L"Reads every sector of the disk twice, and lists the tracks and files that have errors.";
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::ApplyStatus
//
//  The verdict of a test that ended, the track of one that runs, or why the last
//  one didn't start.
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::ApplyStatus()
{
    bool         isSetup = m_run.GetState() == ReadTestRun::State::Setup;
    bool         isEnded = m_run.GetState() == ReadTestRun::State::Ended;
    DriveHealth  health  = isEnded ? DriveTestTreeModel::GetReadHealth (m_run.GetData()) : DriveHealth::Untested;



    SetStatus (isSetup ? m_failure : m_view.GetHeading(), isSetup && !m_failure.empty(), m_run.GetTimeText(), health);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::CreateEnded
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::CreateEnded()
{
    ReadTestData           data      = m_run.GetData();
    ReadCounts             counts    = data.GetCounts();
    bool                   hasDamage = counts.unreadable > 0 && !data.IsOnlyProtected();
    std::vector<DriveRef>  others    = m_getOtherDrives ? m_getOtherDrives (m_drive.id) : std::vector<DriveRef>();



    //  With no disk in the drive there is nothing to choose a disk for.
    if (data.status != DiagnosticStatus::NoDisk)
    {
        CreateDiskView();
    }

    if (m_first.has_value() && data.status == DiagnosticStatus::Complete)
    {
        m_view.CreateComparison (*m_panel, m_first->side, ReadTestView::Side { data, m_drive.drive.label });
    }
    else
    {
        m_view.CreateResult (*m_panel, data);
    }

    AddImageLink();
    AddViewStops();

    if (m_run.CanSave())
    {
        AddFollowUp (DiskImageSaver::kButtonText, hasDamage, [this]() { SaveImage(); });
    }

    if (hasDamage && m_onRecover)
    {
        AddFollowUp (L"Recover sectors...", false, [this]() { m_onRecover (m_drive.id); });
    }

    for (const DriveRef & other : others)
    {
        if (data.status == DiagnosticStatus::Complete && !m_first.has_value())
        {
            std::wstring  name = ReadTestDrives::GetText (other, others, m_drive);

            AddFollowUp (others.size() == 1 ? std::wstring (L"Read in another drive") : L"Read in " + name, false, [this, other, name]() { ReadOther (other, name); });
        }
    }

    if (hasDamage && m_onVerify)
    {
        AddFollowUp (L"Format and verify...", false, [this]() { m_onVerify (m_drive.id); });
    }

    SetAction (L"Read again", !counts.HasError(), true, [this]() { Restart(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::ReadOther
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::ReadOther (const DriveRef & other, const std::wstring & name)
{
    std::wstring  text   = std::format (L"Move the disk to the \"{}\" drive, with the same side up, then choose OK to continue the test.", name);
    int           answer = m_context.messageBoxes.Show (m_host.GetHwnd(), m_context.theme, text, kTitle, MB_OKCANCEL | MB_ICONINFORMATION, {}, -1);



    if (answer != IDOK)
    {
        return;
    }

    m_nextFirst = First { ReadTestView::Side { m_run.GetData(), m_drive.drive.label }, m_savedRunId, FindSavedDisk() };
    m_pendingId = other.id;

    m_host.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::SaveImage
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::SaveImage()
{
    std::vector<size_t>  missing;



    if (m_run.CanSave())
    {
        DiskReadPage::SaveImage ([this, &missing] (DiskFormat format, std::vector<Byte> & outImage) { return m_run.BuildImage (format, outImage, missing); }, m_run.GetData().GetCounts());
    }
}
