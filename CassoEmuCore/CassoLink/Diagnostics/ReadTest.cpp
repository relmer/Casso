#include "Pch.h"

#include "CassoLink/Diagnostics/ReadTest.h"
#include "CassoLink/Diagnostics/IDiskRecoveryLink.h"
#include "Devices/Disk/IDiskImage.h"
#include "Machines/Apple2/Common/SectorInterleave.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTest::ReadTest
//
////////////////////////////////////////////////////////////////////////////////

ReadTest::ReadTest()
    : m_sectors (ReadTestData::kSectorCount),
      m_hasData (ReadTestData::kSectorCount, 0),
      m_passes  (ReadTestData::kSectorCount, 0)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTest::Run
//
//  S_OK for a test that finished or was stopped, and for one that ended because
//  the drive has no disk or isn't there: the data's status has which.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReadTest::Run (IDiskRecoveryLink & link, const Options & options, const ChangeFn & onChange)
{
    HRESULT                    hr      = S_OK;
    DiskSectorReader::Request  request { options.drive, options.firstTrack, options.lastTrack, kRetries };
    DiskSectorReader::Outcome  outcome;
    DiskSectorReader::StopFn   isStopped = [this]() { return m_isStopRequested.load(); };
    DiagnosticStatus           status    = DiagnosticStatus::Canceled;



    {
        std::lock_guard<std::mutex>  lock (m_lock);

        m_data.slot      = options.slot;
        m_data.drive     = options.drive;
        m_progress.track = options.firstTrack;
        m_progress.phase = ReadTestPhase::FirstRead;
    }

    BAIL_OUT_IF (isStopped(), S_OK);

    for (int pass = 0; pass < kReads; pass++)
    {
        bool  isFirst = pass == 0;

        hr = DiskSectorReader::Read (link, request, isStopped,
        [&] (const DiskSectorReader::Page & page)
        {
            if (isFirst && GetProgress().phase == ReadTestPhase::FirstRead)
            {
                AddPage (page);

                if (onChange)
                {
                    onChange();
                }
            }
        },
        [&] (const DiskSectorReader::TrackRead & read)
        {
            bool  isLast = isFirst && read.retry == 0 && read.track == options.lastTrack;

            AddTrack (read, !isFirst ? ReadTestPhase::SecondRead : (read.retry > 0 || isLast) ? ReadTestPhase::Retrying : ReadTestPhase::FirstRead);

            if (onChange)
            {
                onChange();
            }
        }, outcome);
        CHR (hr);

        status = outcome.isCanceled ? DiagnosticStatus::Canceled : outcome.status;
        BAIL_OUT_IF (status != DiagnosticStatus::Running, S_OK);

        request.retries = 0;
    }

    status = DiagnosticStatus::Complete;

Error:
    SetStatus (FAILED (hr) ? DiagnosticStatus::Failed : status);
    Finish();

    if (onChange)
    {
        onChange();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTest::AddPage
//
//  The sector is good until the rest of its track arrives. AddTrack has the
//  track's results, and counts the read.
//
////////////////////////////////////////////////////////////////////////////////

void ReadTest::AddPage (const DiskSectorReader::Page & page)
{
    std::lock_guard<std::mutex>  lock (m_lock);
    size_t                       at = ReadTestData::GetIndex (page.track, page.sector);



    if (m_data.classes[at] == ReadClass::NotRead)
    {
        m_data.classes[at] = ReadClass::Good;
        m_progress.track   = page.track;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTest::AddTrack
//
//  One read of a track. In a retry, a sector that had been read isn't read
//  again, so only the ones with no pass yet are counted.
//
//  A page that was lost on the way from the Apple is a read that passed, with
//  no data.
//
////////////////////////////////////////////////////////////////////////////////

void ReadTest::AddTrack (const DiskSectorReader::TrackRead & read, ReadTestPhase phase)
{
    std::lock_guard<std::mutex>  lock (m_lock);



    for (int sector = 0; sector < ReadTestData::kSectorsPerTrack; sector++)
    {
        size_t  at        = ReadTestData::GetIndex (read.track, sector);
        Byte    result    = read.results[(size_t) sector];
        bool    isCounted = read.retry == 0 || m_passes[at] == 0;
        bool    isPassed  = result == DiskSectorReader::kResultRead;
        bool    hasMarks  = result != DiskSectorReader::kResultNoData && result != DiskSectorReader::kResultNoAddress && result != DiskSectorReader::kResultNotRead;

        if (isCounted && isPassed)
        {
            m_passes[at]++;
        }
        else if (isCounted && m_data.failures[at] < UINT8_MAX)
        {
            m_data.failures[at]++;
        }

        if (isCounted && result == DiskSectorReader::kResultNoData)
        {
            m_data.noData.set (at);
        }

        if (hasMarks)
        {
            m_hasMarks.set (at);
        }

        Classify (at);
    }

    //  Two reads that pass their checksums and differ are a weak sector.
    for (const DiskSectorReader::Page & page : read.pages)
    {
        size_t  at = ReadTestData::GetIndex (read.track, page.sector);

        if (m_hasData[at] != 0 && m_sectors[at] != page.data)
        {
            m_data.failures[at] = (Byte) (std::min) (m_data.failures[at] + 1, (int) UINT8_MAX);
            Classify (at);
        }
        else
        {
            m_sectors[at] = page.data;
            m_hasData[at] = 1;
        }
    }

    if (read.pitch.IsTimed() && !m_data.pitch.IsTimed())
    {
        m_data.pitch = read.pitch;
    }

    if (read.angle.IsTimed() && !m_data.angles[(size_t) read.track].IsTimed())
    {
        m_data.angles[(size_t) read.track] = read.angle;
    }

    m_progress.phase       = phase;
    m_progress.track       = read.track;
    m_progress.retry       = read.retry;
    m_progress.tracksRead += read.retry == 0 ? 1 : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTest::Classify
//
////////////////////////////////////////////////////////////////////////////////

void ReadTest::Classify (size_t at)
{
    bool  isPassed = m_passes[at] > 0;
    bool  isFailed = m_data.failures[at] > 0;



    m_data.classes[at] = isPassed && isFailed ? ReadClass::Weak
                       : isPassed             ? ReadClass::Good
                       : isFailed             ? ReadClass::Unreadable : ReadClass::NotRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTest::Finish
//
//  With no address field on any track there is no disk, or one that isn't
//  formatted, so no sector was read. Unreadable is for a sector of a disk.
//
////////////////////////////////////////////////////////////////////////////////

void ReadTest::Finish()
{
    std::lock_guard<std::mutex>  lock    (m_lock);
    AffectedFiles::SectorList    sectors = {};
    ReadCounts                   counts  = m_data.GetCounts();



    if (m_data.status == DiagnosticStatus::NoDisk && counts.good + counts.weak == 0)
    {
        m_data.classes.fill  (ReadClass::NotRead);
        m_data.failures.fill (0);
        m_data.noData.reset();
    }

    for (size_t at = 0; at < sectors.size(); at++)
    {
        sectors[at] = m_hasData[at] != 0 ? m_sectors[at].data() : nullptr;

        if (m_hasData[at] != 0 && m_data.classes[at] == ReadClass::Good)
        {
            m_data.checksums[at] = ReadTestData::ComputeChecksum (m_sectors[at]);
        }
    }

    m_data.owners    = AffectedFiles::FindOwners (sectors);
    m_progress.phase = ReadTestPhase::Finished;

    m_data.FindTracksWithNoData (m_hasMarks);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTest::SetStatus
//
////////////////////////////////////////////////////////////////////////////////

void ReadTest::SetStatus (DiagnosticStatus status)
{
    std::lock_guard<std::mutex>  lock (m_lock);



    m_data.status = status;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTest::GetData
//
////////////////////////////////////////////////////////////////////////////////

ReadTestData ReadTest::GetData() const
{
    std::lock_guard<std::mutex>  lock (m_lock);



    return m_data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTest::GetProgress
//
////////////////////////////////////////////////////////////////////////////////

ReadTestProgress ReadTest::GetProgress() const
{
    std::lock_guard<std::mutex>  lock (m_lock);



    return m_progress;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTest::CanSave
//
////////////////////////////////////////////////////////////////////////////////

bool ReadTest::CanSave() const
{
    std::lock_guard<std::mutex>  lock (m_lock);



    return m_progress.phase == ReadTestPhase::Finished && std::any_of (m_hasData.begin(), m_hasData.end(), [] (Byte each) { return each != 0; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTest::BuildImage
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReadTest::BuildImage (DiskFormat format, std::vector<Byte> & outImage, std::vector<size_t> & outMissing) const
{
    HRESULT      hr        = S_OK;
    bool         isDos     = format == DiskFormat::Dsk || format == DiskFormat::Do;
    bool         isProDos  = format == DiskFormat::Po;
    bool         canSave   = CanSave();
    const int  * fileOrder = isProDos ? SectorInterleave::kPo_PhysicalToFile : SectorInterleave::kDsk_PhysicalToFile;



    outImage.clear();
    outMissing.clear();

    CBRAEx (isDos || isProDos, E_INVALIDARG);
    CBREx  (canSave,           HRESULT_FROM_WIN32 (ERROR_NOT_READY));

    outImage.assign (NibbleFormat::kImageByteSize, 0);

    {
        std::lock_guard<std::mutex>  lock (m_lock);

        for (size_t at = 0; at < m_sectors.size(); at++)
        {
            size_t  track = at / ReadTestData::kSectorsPerTrack;
            size_t  place = track * ReadTestData::kSectorsPerTrack + (size_t) fileOrder[at % ReadTestData::kSectorsPerTrack];

            if (m_hasData[at] != 0)
            {
                std::copy (m_sectors[at].begin(), m_sectors[at].end(), outImage.begin() + (ptrdiff_t) (place * NibbleFormat::kSectorByteSize));
            }
            else
            {
                outMissing.push_back (at);
            }
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTest::Decode
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReadTest::Decode (std::span<const Byte> results, DiagnosticReport & outReport) const
{
    HRESULT       hr = S_OK;
    ReadTestData  data;



    hr = ReadTestData::Decode (results, data);
    CHR (hr);

    outReport.testId  = kTestId;
    outReport.status  = data.status;
    outReport.summary = GetSummaryText (data.GetCounts());
    outReport.results.assign (results.begin(), results.end());

    if (data.slot >= DriveUnderTest::kMinSlot && data.slot <= DriveUnderTest::kMaxSlot)
    {
        outReport.drive.slot = data.slot;
    }

    if (data.drive >= DriveUnderTest::kMinDrive && data.drive <= DriveUnderTest::kMaxDrive)
    {
        outReport.drive.drive = data.drive;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTest::GetSummaryText
//
////////////////////////////////////////////////////////////////////////////////

std::string ReadTest::GetSummaryText (const ReadCounts & counts)
{
    std::string  text = std::format ("Sectors: {} good, {} weak, {} unreadable", counts.good, counts.weak, counts.unreadable);



    if (counts.notRead > 0)
    {
        text += std::format (", {} not read", counts.notRead);
    }

    return text;
}





