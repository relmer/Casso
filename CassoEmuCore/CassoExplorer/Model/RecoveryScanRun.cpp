#include "Pch.h"

#include "CassoExplorer/Model/RecoveryScanRun.h"

#include "CassoLink/CassoLinkHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanRun::Shared::SetProgress
//
////////////////////////////////////////////////////////////////////////////////

void RecoveryScanRun::Shared::SetProgress (const RecoveryProgress & value)
{
    std::lock_guard<std::mutex>  guard (lock);



    progress = value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanRun::Shared::GetProgress
//
////////////////////////////////////////////////////////////////////////////////

RecoveryProgress RecoveryScanRun::Shared::GetProgress()
{
    std::lock_guard<std::mutex>  guard (lock);



    return progress;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanRun::Start
//
////////////////////////////////////////////////////////////////////////////////

void RecoveryScanRun::Start()
{
    if (CanStart())
    {
        m_shared = std::make_shared<Shared>();
        m_state  = State::Running;

        m_clock.Start();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanRun::Scan
//
////////////////////////////////////////////////////////////////////////////////

HRESULT RecoveryScanRun::Scan (Shared & shared, IDiskRecoveryLink & link, int drive, const std::function<void()> & onChange)
{
    HRESULT              hr = S_OK;
    RecoveryScanOptions  options;



    options.drive = (Byte) drive;

    hr = shared.scan.Run (link, options, DiskRecoveryScan::SectorFn(), [&shared, &onChange] (const RecoveryProgress & progress)
    {
        shared.SetProgress (progress);
        onChange();
    });

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanRun::GetWork
//
//  The disk's ID is read after a scan that finished, for a disk that has one.
//
////////////////////////////////////////////////////////////////////////////////

RecoveryScanRun::WorkFn RecoveryScanRun::GetWork() const
{
    std::shared_ptr<Shared>  shared = m_shared;
    int                      drive  = m_drive.number;



    return [shared, drive] (CassoLinkHost & host, const DriveTestRuns::ReportFn & report, const DriveTestRuns::CanceledFn &)
    {
        HRESULT  hr = S_OK;



        DriveTestRuns::ShowOnApple (host, drive, DriveTestRuns::kAppleLabel, "Recovery scan");

        hr = Scan (*shared, host, drive, [&report]() { report (0); });

        if (shared->scan.GetStatus() == DiagnosticStatus::Complete)
        {
            DriveTestRuns::ReadDiskId (host, hr, drive, shared->disk);
        }

        shared->isDone = true;
        report (0);

        return hr;
    };
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanRun::RunScan
//
////////////////////////////////////////////////////////////////////////////////

HRESULT RecoveryScanRun::RunScan (IDiskRecoveryLink & link)
{
    HRESULT  hr = S_OK;



    hr = Scan (*m_shared, link, m_drive.number, []() {});

    m_shared->isDone = true;

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanRun::RequestStop
//
////////////////////////////////////////////////////////////////////////////////

void RecoveryScanRun::RequestStop()
{
    if (CanStop())
    {
        m_shared->isCanceled = true;
        m_shared->scan.RequestStop();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanRun::Reset
//
////////////////////////////////////////////////////////////////////////////////

void RecoveryScanRun::Reset()
{
    if (m_state != State::Running)
    {
        m_shared = nullptr;
        m_state  = State::Setup;
        m_clock.Clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanRun::Abandon
//
////////////////////////////////////////////////////////////////////////////////

void RecoveryScanRun::Abandon()
{
    m_state  = State::Setup;
    m_shared = nullptr;

    m_clock.Clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanRun::Refresh
//
////////////////////////////////////////////////////////////////////////////////

bool RecoveryScanRun::Refresh()
{
    bool  isEnded = m_state == State::Running && m_shared->isDone;



    if (isEnded)
    {
        m_state = State::Ended;
        m_clock.End();
    }

    return isEnded;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanRun::GetData
//
////////////////////////////////////////////////////////////////////////////////

RecoveryScanData RecoveryScanRun::GetData() const
{
    RecoveryScanData  data;



    if (m_shared != nullptr)
    {
        data.status  = m_shared->scan.GetStatus();
        data.classes = m_shared->scan.GetClasses();
        data.effort  = m_shared->scan.GetEffort();

        m_shared->scan.GetAngles (data.pitch, data.angles);
    }

    return data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanRun::GetProgress
//
////////////////////////////////////////////////////////////////////////////////

RecoveryProgress RecoveryScanRun::GetProgress() const
{
    return m_shared != nullptr ? m_shared->GetProgress() : RecoveryProgress();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanRun::BuildImage
//
////////////////////////////////////////////////////////////////////////////////

HRESULT RecoveryScanRun::BuildImage (DiskFormat format, std::vector<Byte> & outImage) const
{
    HRESULT                       hr      = S_OK;
    bool                          canSave = CanSave();
    std::vector<RecoveredSector>  missing;



    CBREx (canSave, HRESULT_FROM_WIN32 (ERROR_NOT_READY));

    hr = m_shared->scan.BuildImage (format, outImage, missing);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanRun::BuildRun
//
////////////////////////////////////////////////////////////////////////////////

HRESULT RecoveryScanRun::BuildRun (const std::string & timestamp, DiagnosticRun & outRun) const
{
    HRESULT           hr       = S_OK;
    DiagnosticReport  report;
    DiagnosticRun     built;
    bool              hasEnded = m_state == State::Ended;



    outRun = DiagnosticRun {};

    CBREx (hasEnded, HRESULT_FROM_WIN32 (ERROR_BUSY));

    report.testId           = DiskRecoveryScan::kTestId;
    report.timestamp        = timestamp;
    report.status           = m_shared->scan.GetStatus();
    report.summary          = DiskRecoveryScan::GetSummaryText (m_shared->scan.GetCounts());
    report.drive.slot       = m_drive.slot;
    report.drive.drive      = (Byte) m_drive.number;
    report.drive.controller = m_drive.controller;

    m_shared->scan.BuildResults (report.drive.slot, report.drive.drive, report.results);

    hr = report.Validate();
    CHR (hr);

    built.kind      = DiagnosticRunKind::Test;
    built.timestamp = timestamp;
    built.status    = report.status;
    built.diskId    = m_shared->disk.GetDiskId();
    built.reports.push_back (std::move (report));

    outRun = std::move (built);

Error:
    return hr;
}
