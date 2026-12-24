#include "Pch.h"

#include "CassoLink/Diagnostics/DiskRecoveryScan.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/IDiskRecoveryLink.h"
#include "Config/IFileSystem.h"
#include "Devices/Disk/IDiskImage.h"
#include "Machines/Apple2/Common/SectorInterleave.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::DiskRecoveryScan
//
////////////////////////////////////////////////////////////////////////////////

DiskRecoveryScan::DiskRecoveryScan()
    : m_evidence (kSectorCount),
      m_sectors  (kSectorCount),
      m_rows     ((size_t) kTrackCount * kRowSize, 0)
{
    for (int track = 0; track < kTrackCount; track++)
    {
        for (int sector = 0; sector < kSectorsPerTrack; sector++)
        {
            m_sectors[GetIndex (track, sector)].track        = track;
            m_sectors[GetIndex (track, sector)].sector       = sector;
            m_rows[(size_t) track * kRowSize + (size_t) sector] = kResultNotRead;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::Run
//
//  S_OK for a scan that finished or was stopped, and for one that ended
//  because the drive has no disk or isn't there: GetStatus has which. What
//  was recovered before a failure of the link can be saved.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskRecoveryScan::Run (IDiskRecoveryLink & link, const RecoveryScanOptions & options, const SectorFn & onSector, const ProgressFn & onProgress)
{
    HRESULT  hr      = S_OK;
    Context  context { link, options, onSector, onProgress };



    hr = CheckOptions (options);
    CHR (hr);

    hr = RunPhases (context);
    CHR (hr);

    if (GetStatus() == DiagnosticStatus::Running)
    {
        SetStatus (context.isCanceled ? DiagnosticStatus::Canceled : DiagnosticStatus::Complete);
    }

Error:
    if (FAILED (hr))
    {
        SetStatus (DiagnosticStatus::Failed);
    }

    context.phase = RecoveryPhase::Finished;
    ReportProgress (context, options.lastTrack, 0, 0);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::CheckOptions
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskRecoveryScan::CheckOptions (const RecoveryScanOptions & options)
{
    HRESULT  hr         = S_OK;
    bool     isDrive    = options.drive >= DriveUnderTest::kMinDrive && options.drive <= DriveUnderTest::kMaxDrive;
    bool     isInRange  = options.firstTrack >= 0 && options.firstTrack <= options.lastTrack && options.lastTrack < kTrackCount;
    bool     isInLimits = options.retries >= 0 && options.retries <= UINT8_MAX && options.revolutionsPerTrack >= 0;



    CBRAEx (isDrive,    E_INVALIDARG);
    CBRAEx (isInRange,  E_INVALIDARG);
    CBRAEx (isInLimits, E_INVALIDARG);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::RunPhases
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskRecoveryScan::RunPhases (Context & context)
{
    HRESULT  hr         = S_OK;
    bool     isStopped  = m_isStopRequested;
    bool     isEnded    = false;



    context.isCanceled = isStopped;
    BAIL_OUT_IF (isStopped, S_OK);

    hr = ReadSectors (context, context.options.firstTrack, context.options.lastTrack, context.options.retries);
    CHR (hr);

    isEnded = context.isCanceled || GetStatus() != DiagnosticStatus::Running;
    BAIL_OUT_IF (isEnded, S_OK);

    if (context.options.isConfirming)
    {
        hr = ConfirmSectors (context);
        CHR (hr);
    }

    isEnded = context.isCanceled || GetStatus() != DiagnosticStatus::Running;
    BAIL_OUT_IF (isEnded, S_OK);

    hr = CaptureTracks (context);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::ReadSectors
//
//  One CMDDSREAD. A stop is sent to the Apple from a reply, on this thread,
//  while the module is running, so no other thread sends Cancel to an Apple
//  that has gone on to its next request.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskRecoveryScan::ReadSectors (Context & context, int firstTrack, int lastTrack, int retries)
{
    HRESULT          hr        = S_OK;
    const Byte       request[] = { context.options.drive, (Byte) firstTrack, (Byte) lastTrack, (Byte) retries };
    CassoLinkStatus  status;
    bool             isStopped = false;



    context.pages.clear();
    context.hrReply = S_OK;

    hr = context.link.ReadDiskSectors (request, [this, &context] (const CassoLinkPacket & packet)
    {
        if (SUCCEEDED (context.hrReply))
        {
            context.hrReply = AddReply (context, packet);
        }

        if (packet.command == CassoLinkCodec::kDiskScanTrack && !context.isCanceled && (m_isStopRequested || FAILED (context.hrReply)))
        {
            HRESULT  hrCancel = context.link.CancelDiskRead();

            context.isCanceled = true;
            context.hrReply    = SUCCEEDED (context.hrReply) ? hrCancel : context.hrReply;
        }
    }, status);

    //  A stop between the request and the Apple's start is canceled by the
    //  host, before anything was read.
    isStopped          = m_isStopRequested;
    context.isCanceled = context.isCanceled || isStopped;
    BAIL_OUT_IF (isStopped && hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED), S_OK);
    CHR (hr);

    hr = context.hrReply;
    CHR (hr);

    hr = SetStatusOnError (status);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::SetStatusOnError
//
//  No nibble from the drive is no disk. ERROR_READ_FAULT for an error that
//  is neither that nor a missing drive.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskRecoveryScan::SetStatusOnError (const CassoLinkStatus & status)
{
    HRESULT  hr       = S_OK;
    bool     isNoDisk = status.error == CassoLinkHost::kErrorNotFound;
    bool     isNoUnit = status.error == CassoLinkHost::kErrorDrive;
    bool     isClean  = status.error == CassoLinkHost::kErrorNone;



    if (isNoDisk)
    {
        SetStatus (DiagnosticStatus::NoDisk);
    }
    else if (isNoUnit)
    {
        SetStatus (DiagnosticStatus::NoDrive);
    }

    CBREx (isClean || isNoDisk || isNoUnit, HRESULT_FROM_WIN32 (ERROR_READ_FAULT));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::AddReply
//
//  A page that fails its CRC is dropped, so its sector is one that was not
//  read, and is captured.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskRecoveryScan::AddReply (Context & context, const CassoLinkPacket & packet)
{
    HRESULT  hr      = S_OK;
    bool     isPage  = packet.command == CassoLinkCodec::kDriveTestPage;
    bool     isTrack = packet.command == CassoLinkCodec::kDiskScanTrack;
    Page     page;



    CBREx (isPage || isTrack, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (isTrack)
    {
        hr = AddTrack (context, packet.payload);
        CHR (hr);
    }
    else if (TryDecodePage (packet.payload, page))
    {
        context.pages.push_back (page);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::TryDecodePage
//
//  The sequence number, 256 bytes, and their CRC, low byte first. The
//  sequence number's high four bits are the track's low four.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskRecoveryScan::TryDecodePage (std::span<const Byte> payload, Page & outPage)
{
    std::span<const Byte>  bytes;
    Word                   crc    = 0;
    bool                   isGood = payload.size() == 1 + kPageSize + kCrcBytes;



    if (isGood)
    {
        bytes  = payload.subspan (1, kPageSize);
        crc    = (Word) (payload[1 + kPageSize] | (payload[2 + kPageSize] << 8));
        isGood = CassoLinkCodec::ComputeCrc (bytes) == crc;
    }

    if (isGood)
    {
        outPage.trackBits = payload[0] >> kTrackBits;
        outPage.sector    = payload[0] & kNibbleMask;
        std::copy (bytes.begin(), bytes.end(), outPage.data.begin());
    }

    return isGood;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::AddTrack
//
//  One read of a track, with the pages that arrived ahead of it. The first
//  pass is done with the last track of the first CMDDSREAD's first pass.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskRecoveryScan::AddTrack (Context & context, std::span<const Byte> payload)
{
    HRESULT  hr      = S_OK;
    bool     isWhole = payload.size() == kTrackPayloadSize;
    bool     isKnown = false;
    int      track   = 0;
    Byte     retry   = 0;



    CBREx (isWhole, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    track   = payload[0];
    retry   = payload[1 + kSectorsPerTrack];
    isKnown = track >= context.options.firstTrack && track <= context.options.lastTrack;
    CBREx (isKnown, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (context.phase != RecoveryPhase::Confirming)
    {
        context.phase = retry == 0 ? RecoveryPhase::ReadingOnce : RecoveryPhase::Rereading;
    }

    for (const Page & page : context.pages)
    {
        if (page.trackBits == (track & kNibbleMask))
        {
            m_evidence[GetIndex (track, page.sector)].AddRead (page.data);
        }
    }

    context.pages.clear();

    if (context.phase != RecoveryPhase::Confirming)
    {
        std::lock_guard<std::mutex>  lock (m_lock);
        size_t                       row = (size_t) track * kRowSize;

        for (size_t sector = 0; sector < (size_t) kSectorsPerTrack; sector++)
        {
            bool  isRetried = retry > 0 && m_rows[row + sector] != kResultRead;

            m_rows[row + kSectorsPerTrack + sector] = isRetried ? retry : m_rows[row + kSectorsPerTrack + sector];
            m_rows[row + sector]                    = payload[1 + sector];
        }
    }

    ClassifyTrack (context, track);

    if (track == context.options.lastTrack && retry == 0)
    {
        std::lock_guard<std::mutex>  lock (m_lock);

        m_isFirstPassDone = true;
    }

    ReportProgress (context, track, retry, 0);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::ConfirmSectors
//
//  A second read of the sectors that only one read has returned, for each run
//  of tracks that have them. A track with an unreadable sector is left out:
//  it is captured next, and the captures read its other sectors again too.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskRecoveryScan::ConfirmSectors (Context & context)
{
    HRESULT  hr      = S_OK;
    int      first   = -1;
    bool     isEnded = false;



    context.phase = RecoveryPhase::Confirming;

    for (int track = context.options.firstTrack; track <= context.options.lastTrack + 1; track++)
    {
        bool  isIn = track <= context.options.lastTrack && HasClass (track, SectorClass::ReadOnce) && !HasClass (track, SectorClass::Unreadable);

        if (isIn && first < 0)
        {
            first = track;
        }

        if (isIn || first < 0)
        {
            continue;
        }

        hr = ReadSectors (context, first, track - 1, 0);
        CHR (hr);

        isEnded = context.isCanceled || GetStatus() != DiagnosticStatus::Running;
        BAIL_OUT_IF (isEnded, S_OK);

        first = -1;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::CaptureTracks
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskRecoveryScan::CaptureTracks (Context & context)
{
    HRESULT  hr      = S_OK;
    bool     isEnded = false;



    context.phase = RecoveryPhase::Capturing;

    for (int track = context.options.firstTrack; track <= context.options.lastTrack; track++)
    {
        if (IsTrackSettled (context, track))
        {
            continue;
        }

        hr = CaptureTrack (context, track);
        CHR (hr);

        isEnded = context.isCanceled || GetStatus() != DiagnosticStatus::Running;
        BAIL_OUT_IF (isEnded, S_OK);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::CaptureTrack
//
//  The track's sectors are classed after each turn of the three positions,
//  and at the end. The arm goes to track 0 before the first capture, so the
//  quarter steps are counted from a known place.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskRecoveryScan::CaptureTrack (Context & context, int track)
{
    HRESULT            hr         = S_OK;
    int                limit      = context.options.revolutionsPerTrack / kRevolutionsPerCapture;
    int                captures   = 0;
    size_t             turn       = 0;
    bool               isSettled  = false;
    bool               isNoDisk   = false;
    std::vector<Byte>  bytes;
    CassoLinkStatus    status;



    while (captures < limit && !isSettled && !context.isCanceled)
    {
        size_t  place    = turn % kCaptureOffsets.size();
        int     position = track * kPositionsPerTrack + kCaptureOffsets[place];
        bool    isLast   = place + 1 == kCaptureOffsets.size();

        turn++;

        if (position >= 0 && position <= kLastPosition)
        {
            hr = context.link.CaptureDiskTrack (context.options.drive, (Byte) position, captures == 0, bytes, status);
            CHR (hr);

            hr = SetStatusOnError (status);
            CHR (hr);

            isNoDisk = GetStatus() != DiagnosticStatus::Running;
            BAIL_OUT_IF (isNoDisk, S_OK);

            AddCapture (track, captures, bytes);
            captures++;

            ReportProgress (context, track, 0, captures * kRevolutionsPerCapture);
        }

        context.isCanceled = m_isStopRequested;

        if (isLast)
        {
            ClassifyTrack (context, track);
            isSettled = IsTrackSettled (context, track);
        }
    }

Error:
    if (!isSettled)
    {
        ClassifyTrack (context, track);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::AddCapture
//
//  A sector that is good already has nothing to gain from more reads.
//
////////////////////////////////////////////////////////////////////////////////

void DiskRecoveryScan::AddCapture (int track, int capture, std::span<const Byte> bytes)
{
    std::vector<CapturedField>  fields;



    SectorRecovery::FindFields (bytes, track, fields);

    for (const CapturedField & field : fields)
    {
        if (GetSector (track, field.sector).sectorClass != SectorClass::Good)
        {
            m_evidence[GetIndex (track, field.sector)].AddField (capture, field.nibbles);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::ClassifyTrack
//
////////////////////////////////////////////////////////////////////////////////

void DiskRecoveryScan::ClassifyTrack (Context & context, int track)
{
    for (int sector = 0; sector < kSectorsPerTrack; sector++)
    {
        RecoveredSector  found = GetSector (track, sector);

        if (found.sectorClass == SectorClass::Good)
        {
            continue;
        }

        found.sectorClass = m_evidence[GetIndex (track, sector)].Classify (found.data);
        SetSector (context, found);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::SetSector
//
//  The callback runs with no lock, so it can call the accessors.
//
////////////////////////////////////////////////////////////////////////////////

void DiskRecoveryScan::SetSector (Context & context, const RecoveredSector & sector)
{
    bool  isChanged = false;



    {
        std::lock_guard<std::mutex>  lock  (m_lock);
        RecoveredSector            & stored = m_sectors[GetIndex (sector.track, sector.sector)];

        isChanged = stored.sectorClass != sector.sectorClass;
        stored    = sector;
    }

    if (isChanged && context.onSector)
    {
        context.onSector (sector);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::IsSettled
//
//  Whether captures have nothing to add to a sector of this class.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskRecoveryScan::IsSettled (SectorClass sectorClass, bool isConfirming)
{
    return sectorClass == SectorClass::Good || sectorClass == SectorClass::Recovered || (sectorClass == SectorClass::ReadOnce && !isConfirming);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::IsTrackSettled
//
////////////////////////////////////////////////////////////////////////////////

bool DiskRecoveryScan::IsTrackSettled (const Context & context, int track) const
{
    std::lock_guard<std::mutex>  lock         (m_lock);
    auto                         first        = m_sectors.begin() + (ptrdiff_t) GetIndex (track, 0);
    bool                         isConfirming = context.options.isConfirming;



    return std::all_of (first, first + kSectorsPerTrack, [isConfirming] (const RecoveredSector & each) { return IsSettled (each.sectorClass, isConfirming); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::HasClass
//
////////////////////////////////////////////////////////////////////////////////

bool DiskRecoveryScan::HasClass (int track, SectorClass sectorClass) const
{
    std::lock_guard<std::mutex>  lock  (m_lock);
    auto                         first = m_sectors.begin() + (ptrdiff_t) GetIndex (track, 0);



    return std::any_of (first, first + kSectorsPerTrack, [sectorClass] (const RecoveredSector & each) { return each.sectorClass == sectorClass; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::ReportProgress
//
////////////////////////////////////////////////////////////////////////////////

void DiskRecoveryScan::ReportProgress (const Context & context, int track, int retry, int revolutions) const
{
    RecoveryProgress  progress;



    progress.phase           = context.phase;
    progress.track           = track;
    progress.retry           = retry;
    progress.revolutions     = revolutions;
    progress.revolutionLimit = context.options.revolutionsPerTrack;

    if (context.onProgress)
    {
        context.onProgress (progress);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::GetStatus
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticStatus DiskRecoveryScan::GetStatus() const
{
    std::lock_guard<std::mutex>  lock (m_lock);



    return m_status;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::SetStatus
//
////////////////////////////////////////////////////////////////////////////////

void DiskRecoveryScan::SetStatus (DiagnosticStatus status)
{
    std::lock_guard<std::mutex>  lock (m_lock);



    m_status = status;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::GetSector
//
////////////////////////////////////////////////////////////////////////////////

RecoveredSector DiskRecoveryScan::GetSector (int track, int sector) const
{
    std::lock_guard<std::mutex>  lock (m_lock);



    return m_sectors.at (GetIndex (track, sector));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::GetSectors
//
////////////////////////////////////////////////////////////////////////////////

std::vector<RecoveredSector> DiskRecoveryScan::GetSectors() const
{
    std::lock_guard<std::mutex>  lock (m_lock);



    return m_sectors;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::GetCounts
//
////////////////////////////////////////////////////////////////////////////////

RecoveryCounts DiskRecoveryScan::GetCounts() const
{
    std::lock_guard<std::mutex>  lock   (m_lock);
    RecoveryCounts               counts;



    for (const RecoveredSector & sector : m_sectors)
    {
        AddCount (sector.sectorClass, counts);
    }

    return counts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::AddCount
//
////////////////////////////////////////////////////////////////////////////////

void DiskRecoveryScan::AddCount (SectorClass sectorClass, RecoveryCounts & ioCounts)
{
    switch (sectorClass)
    {
        case SectorClass::NotRead:        ioCounts.notRead++;        break;
        case SectorClass::ReadOnce:       ioCounts.readOnce++;       break;
        case SectorClass::Good:           ioCounts.good++;           break;
        case SectorClass::Recovered:      ioCounts.recovered++;      break;
        case SectorClass::Reconstructed:  ioCounts.reconstructed++;  break;
        case SectorClass::Unreadable:     ioCounts.unreadable++;     break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::CanSave
//
////////////////////////////////////////////////////////////////////////////////

bool DiskRecoveryScan::CanSave() const
{
    std::lock_guard<std::mutex>  lock   (m_lock);
    bool                         isDone = m_isFirstPassDone || m_status != DiagnosticStatus::Running;



    return isDone && std::any_of (m_sectors.begin(), m_sectors.end(), [] (const RecoveredSector & each) { return SectorRecovery::HasData (each.sectorClass); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::BuildImage
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskRecoveryScan::BuildImage (DiskFormat format, std::vector<Byte> & outImage, std::vector<RecoveredSector> & outMissing) const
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

    for (const RecoveredSector & sector : GetSectors())
    {
        size_t  at = GetIndex (sector.track, fileOrder[sector.sector]) * NibbleFormat::kSectorByteSize;

        if (SectorRecovery::HasData (sector.sectorClass))
        {
            std::copy (sector.data.begin(), sector.data.end(), outImage.begin() + (ptrdiff_t) at);
        }
        else
        {
            outMissing.push_back (sector);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::SaveImage
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskRecoveryScan::SaveImage (IFileSystem & fileSystem, const std::wstring & path, DiskFormat format, std::vector<RecoveredSector> & outMissing) const
{
    HRESULT            hr    = S_OK;
    std::vector<Byte>  image;
    std::string        content;



    hr = BuildImage (format, image, outMissing);
    CHR (hr);

    content.assign (reinterpret_cast<const char *> (image.data()), image.size());

    hr = fileSystem.WriteAllText (path, content);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::BuildResults
//
////////////////////////////////////////////////////////////////////////////////

void DiskRecoveryScan::BuildResults (Byte slot, Byte drive, std::vector<Byte> & outResults) const
{
    std::lock_guard<std::mutex>  lock (m_lock);
    Byte                         done = 0;



    outResults.assign (kResultsAreaSize, 0);

    std::copy (m_rows.begin(), m_rows.end(), outResults.begin() + kResultsHeaderSize);

    for (int track = 0; track < kTrackCount; track++)
    {
        done += m_rows[(size_t) track * kRowSize] != kResultNotRead ? 1 : 0;
    }

    for (size_t at = 0; at < kSectorCount; at++)
    {
        outResults[kOffsetClasses + at] = (Byte) m_sectors[at].sectorClass;
    }

    outResults[kOffsetTestId] = kTestId;
    outResults[kOffsetStatus] = (Byte) m_status;
    outResults[kOffsetSlot]   = slot;
    outResults[kOffsetDrive]  = drive;
    outResults[kOffsetDone]   = done;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::DecodeClasses
//
//  ERROR_INVALID_DATA for an area that is too short, is another test's, or
//  has a class that isn't defined.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskRecoveryScan::DecodeClasses (std::span<const Byte> results, ClassList & outClasses)
{
    HRESULT  hr      = S_OK;
    bool     isWhole = results.size() >= kResultsAreaSize;
    bool     isScan  = isWhole && results[kOffsetTestId] == kTestId;
    bool     isKnown = true;



    outClasses.fill (SectorClass::NotRead);

    CBREx (isScan, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (Byte each : results.subspan (kOffsetClasses, kSectorCount))
    {
        isKnown = isKnown && each <= (Byte) SectorClass::Unreadable;
    }

    CBREx (isKnown, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (size_t at = 0; at < kSectorCount; at++)
    {
        outClasses[at] = (SectorClass) results[kOffsetClasses + at];
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::Decode
//
//  The summary is from the classes of a saved run. The Apple's area has zeros
//  there, and its results are used.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskRecoveryScan::Decode (std::span<const Byte> results, DiagnosticReport & outReport) const
{
    HRESULT         hr         = S_OK;
    ClassList       classes    = {};
    RecoveryCounts  counts;
    bool            slotValid  = false;
    bool            driveValid = false;



    hr = DecodeClasses (results, classes);
    CHR (hr);

    for (int track = 0; track < kTrackCount; track++)
    {
        for (int sector = 0; sector < kSectorsPerTrack; sector++)
        {
            Byte         read        = results[kResultsHeaderSize + (size_t) track * kRowSize + (size_t) sector];
            SectorClass  sectorClass = classes[GetIndex (track, sector)];

            if (sectorClass == SectorClass::NotRead && read != kResultNotRead)
            {
                sectorClass = read == kResultRead ? SectorClass::ReadOnce : SectorClass::Unreadable;
            }

            AddCount (sectorClass, counts);
        }
    }

    slotValid  = results[kOffsetSlot]  >= DriveUnderTest::kMinSlot  && results[kOffsetSlot]  <= DriveUnderTest::kMaxSlot;
    driveValid = results[kOffsetDrive] >= DriveUnderTest::kMinDrive && results[kOffsetDrive] <= DriveUnderTest::kMaxDrive;

    outReport.testId  = kTestId;
    outReport.status  = (DiagnosticStatus) results[kOffsetStatus];
    outReport.summary = GetSummaryText (counts);

    outReport.results.assign (results.begin(), results.end());

    if (slotValid)
    {
        outReport.drive.slot = results[kOffsetSlot];
    }

    if (driveValid)
    {
        outReport.drive.drive = results[kOffsetDrive];
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::GetSummaryText
//
//  The four classes of a finished scan, and the two others when there are
//  any.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskRecoveryScan::GetSummaryText (const RecoveryCounts & counts)
{
    std::string  text = std::format ("Sectors: {} good, {} recovered, {} reconstructed, {} unreadable", counts.good, counts.recovered, counts.reconstructed, counts.unreadable);



    if (counts.readOnce > 0)
    {
        text += std::format (", {} read only once", counts.readOnce);
    }

    if (counts.notRead > 0)
    {
        text += std::format (", {} not read", counts.notRead);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::GetUnverifiedDriveText
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskRecoveryScan::GetUnverifiedDriveText()
{
    return "This drive isn't verified, so sectors that failed may be the drive's fault and not the disk's.";
}





