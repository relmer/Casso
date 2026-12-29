#include "Pch.h"

#include "CassoExplorer/Model/ReadTestRun.h"

#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/ReadTestVerdict.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestRun::Start
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestRun::Start()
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
//  ReadTestRun::GetWork
//
//  The disk's ID is read after a test that finished, for a disk that has one.
//
////////////////////////////////////////////////////////////////////////////////

ReadTestRun::WorkFn ReadTestRun::GetWork() const
{
    std::shared_ptr<Shared>  shared = m_shared;
    ReadTest::Options        options;



    options.drive = (Byte) m_drive.number;
    options.slot  = m_drive.slot;

    return [shared, options] (CassoLinkHost & host, const DriveTestRuns::ReportFn & report, const DriveTestRuns::CanceledFn &)
    {
        HRESULT  hr = S_OK;



        DriveTestRuns::ShowOnApple (host, options.drive, DriveTestRuns::kAppleLabel, "Read test");

        hr = shared->test.Run (host, options, [&report]() { report (0); });

        if (shared->test.GetData().status == DiagnosticStatus::Complete)
        {
            DriveTestRuns::ReadDiskId (host, hr, options.drive, shared->disk);
        }

        shared->isDone = true;
        report (0);

        return hr;
    };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestRun::RunTest
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReadTestRun::RunTest (IDiskRecoveryLink & link)
{
    HRESULT            hr = S_OK;
    ReadTest::Options  options;



    options.drive = (Byte) m_drive.number;
    options.slot  = m_drive.slot;

    hr = m_shared->test.Run (link, options);

    m_shared->isDone = true;

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestRun::RequestStop
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestRun::RequestStop()
{
    if (CanStop())
    {
        m_shared->isCanceled = true;
        m_shared->test.RequestStop();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestRun::Reset
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestRun::Reset()
{
    if (m_state != State::Running)
    {
        m_shared = nullptr;
        m_state  = State::Setup;
        m_clock.Clear();
        m_comparedRunId.clear();
        m_comparedLabel.clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestRun::Abandon
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestRun::Abandon()
{
    m_state  = State::Setup;
    m_shared = nullptr;

    m_clock.Clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestRun::Refresh
//
////////////////////////////////////////////////////////////////////////////////

bool ReadTestRun::Refresh()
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
//  ReadTestRun::GetData
//
////////////////////////////////////////////////////////////////////////////////

ReadTestData ReadTestRun::GetData() const
{
    ReadTestData  data = m_shared != nullptr ? m_shared->test.GetData() : ReadTestData();



    data.comparedRunId = m_comparedRunId;
    data.comparedLabel = m_comparedLabel;

    return data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestRun::GetTrackText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestRun::GetTrackText (const ReadTestProgress & progress)
{
    int           last = ReadTestData::kTrackCount - 1;
    std::wstring  text;



    switch (progress.phase)
    {
        case ReadTestPhase::NotStarted:
        case ReadTestPhase::FirstRead:  text = std::format (L"Reading track {} of {}", progress.track, last);                break;
        case ReadTestPhase::Retrying:   text = std::format (L"Retrying track {}", progress.track);                           break;
        case ReadTestPhase::SecondRead: text = std::format (L"Reading track {} of {} a second time", progress.track, last);  break;
        case ReadTestPhase::Finished:   text = L"Finishing";                                                                 break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestRun::GetCountText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestRun::GetCountText (const ReadTestData & data, const ReadTestProgress & progress)
{
    int   twice    = (std::max) (0, progress.tracksRead - ReadTestData::kTrackCount) * ReadTestData::kSectorsPerTrack;
    bool  isSecond = progress.phase == ReadTestPhase::SecondRead || progress.phase == ReadTestPhase::Finished;



    return isSecond ? std::format (L"{} of {} sectors read twice", twice, ReadTestData::kSectorCount)
                    : std::format (L"{} of {} sectors read", data.GetCounts().GetRead(), ReadTestData::kSectorCount);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestRun::GetErrorsText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestRun::GetErrorsText (const ReadTestData & data)
{
    ReadCounts  counts = data.GetCounts();



    return counts.HasError() ? ReadTestVerdict::GetCountsText (counts) + L" so far" : L"No retries so far";
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestRun::BuildImage
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReadTestRun::BuildImage (DiskFormat format, std::vector<Byte> & outImage, std::vector<size_t> & outMissing) const
{
    HRESULT  hr      = S_OK;
    bool     canSave = CanSave();



    CBREx (canSave, HRESULT_FROM_WIN32 (ERROR_NOT_READY));

    hr = m_shared->test.BuildImage (format, outImage, outMissing);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestRun::BuildRun
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReadTestRun::BuildRun (const std::string & timestamp, DiagnosticRun & outRun) const
{
    HRESULT           hr       = S_OK;
    ReadTestData      data     = GetData();
    DiagnosticReport  report;
    DiagnosticRun     built;
    bool              hasEnded = m_state == State::Ended;



    outRun = DiagnosticRun {};

    CBREx (hasEnded, HRESULT_FROM_WIN32 (ERROR_BUSY));

    data.slot  = m_drive.slot;
    data.drive = (Byte) m_drive.number;

    report.testId           = ReadTest::kTestId;
    report.timestamp        = timestamp;
    report.status           = data.status;
    report.summary          = ReadTest::GetSummaryText (data.GetCounts());
    report.drive.slot       = data.slot;
    report.drive.drive      = data.drive;
    report.drive.controller = m_drive.controller;

    data.Encode (report.results);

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





