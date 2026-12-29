#include "Pch.h"

#include "CassoLink/Diagnostics/DiskRecoveryScan.h"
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

    if (GetStatus() == DiagnosticStatus::NoDisk)
    {
        ClearUnread();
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
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskRecoveryScan::ReadSectors (Context & context, int firstTrack, int lastTrack, int retries)
{
    HRESULT                    hr      = S_OK;
    DiskSectorReader::Request  request { context.options.drive, firstTrack, lastTrack, retries };
    DiskSectorReader::Outcome  outcome;



    hr = DiskSectorReader::Read (context.link, request, [this]() { return m_isStopRequested.load(); }, nullptr,
                                 [this, &context] (const DiskSectorReader::TrackRead & read) { AddTrack (context, read); }, outcome);

    context.isCanceled = context.isCanceled || outcome.isCanceled;
    CHR (hr);

    if (outcome.status != DiagnosticStatus::Running)
    {
        SetStatus (outcome.status);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::AddTrack
//
//  One read of a track, with its pages. A sector whose page was dropped is one
//  that was not read, and is captured. The first pass is done with the last
//  track of the first CMDDSREAD's first pass.
//
////////////////////////////////////////////////////////////////////////////////

void DiskRecoveryScan::AddTrack (Context & context, const DiskSectorReader::TrackRead & read)
{
    if (context.phase != RecoveryPhase::Confirming)
    {
        context.phase = read.retry == 0 ? RecoveryPhase::ReadingOnce : RecoveryPhase::Rereading;
    }

    for (const DiskSectorReader::Page & page : read.pages)
    {
        m_evidence[GetIndex (read.track, page.sector)].AddRead (page.data);
    }

    {
        std::lock_guard<std::mutex>  lock (m_lock);

        if (read.pitch.IsTimed() && !m_pitch.IsTimed())
        {
            m_pitch = read.pitch;
        }

        if (read.angle.IsTimed() && !m_angles[(size_t) read.track].IsTimed())
        {
            m_angles[(size_t) read.track] = read.angle;
        }
    }

    if (context.phase != RecoveryPhase::Confirming)
    {
        std::lock_guard<std::mutex>  lock (m_lock);
        size_t                       row = (size_t) read.track * kRowSize;

        for (size_t sector = 0; sector < (size_t) kSectorsPerTrack; sector++)
        {
            bool  isRetried = read.retry > 0 && m_rows[row + sector] != kResultRead;

            m_rows[row + kSectorsPerTrack + sector] = isRetried ? (Byte) read.retry : m_rows[row + kSectorsPerTrack + sector];
            m_rows[row + sector]                    = read.results[sector];
        }
    }

    ClassifyTrack (context, read.track);

    if (read.track == context.options.lastTrack && read.retry == 0)
    {
        std::lock_guard<std::mutex>  lock (m_lock);

        m_isFirstPassDone = true;
    }

    ReportProgress (context, read.track, read.retry, 0);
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
    DiagnosticStatus   found      = DiagnosticStatus::Running;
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

            hr = DiskSectorReader::GetStatus (status, found);
            CHR (hr);

            SetStatus (found);

            isNoDisk = found != DiagnosticStatus::Running;
            BAIL_OUT_IF (isNoDisk, S_OK);

            AddCapture (track, captures, bytes);
            captures++;
            AddTurns (track);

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
//  DiskRecoveryScan::AddTurns
//
////////////////////////////////////////////////////////////////////////////////

void DiskRecoveryScan::AddTurns (int track)
{
    constexpr int                kMostTurns = 255;
    std::lock_guard<std::mutex>  lock       (m_lock);
    Byte                       & turns      = m_turns[(size_t) track];



    turns = (Byte) (std::min) (kMostTurns, turns + kRevolutionsPerCapture);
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
//  DiskRecoveryScan::ClearUnread
//
//  With no address field on any track there is no disk, or one that isn't
//  formatted, so no sector was read. Unreadable is for a sector of a disk, so a
//  scan that read a sector is left as it is.
//
////////////////////////////////////////////////////////////////////////////////

void DiskRecoveryScan::ClearUnread()
{
    std::lock_guard<std::mutex>  lock (m_lock);
    bool                         isAnyRead = false;



    isAnyRead = std::any_of (m_sectors.begin(), m_sectors.end(), [] (const RecoveredSector & each)
    {
        return each.sectorClass != SectorClass::NotRead && each.sectorClass != SectorClass::Unreadable;
    });

    if (isAnyRead)
    {
        return;
    }

    for (RecoveredSector & each : m_sectors)
    {
        each.sectorClass = SectorClass::NotRead;

        m_rows[(size_t) each.track * kRowSize + (size_t) each.sector] = kResultNotRead;
    }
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
//  DiskRecoveryScan::GetClasses
//
////////////////////////////////////////////////////////////////////////////////

DiskRecoveryScan::ClassList DiskRecoveryScan::GetClasses() const
{
    std::lock_guard<std::mutex>  lock    (m_lock);
    ClassList                    classes = {};



    for (size_t at = 0; at < classes.size(); at++)
    {
        classes[at] = m_sectors[at].sectorClass;
    }

    return classes;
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
    HRESULT            hr      = S_OK;
    bool               canSave = CanSave();
    std::vector<Byte>  sectors (kSectorsSize, 0);



    outImage.clear();
    outMissing.clear();

    CBREx (canSave, HRESULT_FROM_WIN32 (ERROR_NOT_READY));

    for (const RecoveredSector & sector : GetSectors())
    {
        size_t  at = GetIndex (sector.track, sector.sector) * NibbleFormat::kSectorByteSize;

        if (SectorRecovery::HasData (sector.sectorClass))
        {
            std::copy (sector.data.begin(), sector.data.end(), sectors.begin() + (ptrdiff_t) at);
        }
        else
        {
            outMissing.push_back (sector);
        }
    }

    hr = ToImage (sectors, format, outImage);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::ToImage
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskRecoveryScan::ToImage (std::span<const Byte> sectors, DiskFormat format, std::vector<Byte> & outImage)
{
    HRESULT      hr        = S_OK;
    bool         isDos     = format == DiskFormat::Dsk || format == DiskFormat::Do;
    bool         isProDos  = format == DiskFormat::Po;
    bool         isWhole   = sectors.size() == kSectorsSize;
    const int  * fileOrder = isProDos ? SectorInterleave::kPo_PhysicalToFile : SectorInterleave::kDsk_PhysicalToFile;



    outImage.clear();

    CBRAEx (isDos || isProDos, E_INVALIDARG);
    CBRAEx (isWhole,           E_INVALIDARG);

    outImage.assign (NibbleFormat::kImageByteSize, 0);

    for (int track = 0; track < kTrackCount; track++)
    {
        for (int sector = 0; sector < kSectorsPerTrack; sector++)
        {
            size_t  from = GetIndex (track, sector) * NibbleFormat::kSectorByteSize;
            size_t  to   = GetIndex (track, fileOrder[sector]) * NibbleFormat::kSectorByteSize;

            std::copy_n (sectors.begin() + (ptrdiff_t) from, NibbleFormat::kSectorByteSize, outImage.begin() + (ptrdiff_t) to);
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
    Byte             done    = 0;
    bool             hasData = false;
    std::span<Byte>  angles;



    hasData = std::any_of (m_sectors.begin(), m_sectors.end(), [] (const RecoveredSector & each) { return SectorRecovery::HasData (each.sectorClass); });

    outResults.assign (hasData ? kSavedAreaSize : kOffsetSectors, 0);

    angles = std::span<Byte> (outResults).subspan (kOffsetAngles);

    m_pitch.Encode (angles);

    for (size_t track = 1; track < m_angles.size(); track++)
    {
        m_angles[track].Encode (angles.subspan (track * TrackAngle::kEncodedSize));
    }

    std::copy (m_rows.begin(), m_rows.end(), outResults.begin() + kResultsHeaderSize);

    for (int track = 0; track < kTrackCount; track++)
    {
        done += m_rows[(size_t) track * kRowSize] != kResultNotRead ? 1 : 0;
    }

    for (size_t at = 0; at < kSectorCount; at++)
    {
        outResults[kOffsetClasses + at] = (Byte) m_sectors[at].sectorClass;

        if (SectorRecovery::HasData (m_sectors[at].sectorClass))
        {
            std::copy (m_sectors[at].data.begin(), m_sectors[at].data.end(), outResults.begin() + (ptrdiff_t) (kOffsetSectors + at * NibbleFormat::kSectorByteSize));
        }
    }

    std::copy (m_turns.begin(), m_turns.end(), outResults.begin() + kOffsetTurns);

    outResults[kOffsetTestId] = kTestId;
    outResults[kOffsetStatus] = (Byte) m_status;
    outResults[kOffsetSlot]   = slot;
    outResults[kOffsetDrive]  = drive;
    outResults[kOffsetDone]   = done;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::GetEffort
//
////////////////////////////////////////////////////////////////////////////////

DiskRecoveryScan::Effort DiskRecoveryScan::GetEffort() const
{
    std::lock_guard<std::mutex>  lock   (m_lock);
    Effort                       effort;



    ReadRetries (m_rows, effort);

    effort.turns = m_turns;

    return effort;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::ReadRetries
//
//  The second half of each track's row.
//
////////////////////////////////////////////////////////////////////////////////

void DiskRecoveryScan::ReadRetries (std::span<const Byte> rows, Effort & outEffort)
{
    for (int track = 0; track < kTrackCount; track++)
    {
        for (int sector = 0; sector < kSectorsPerTrack; sector++)
        {
            outEffort.retries[GetIndex (track, sector)] = rows[(size_t) track * kRowSize + kSectorsPerTrack + (size_t) sector];
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::DecodeEffort
//
////////////////////////////////////////////////////////////////////////////////

void DiskRecoveryScan::DecodeEffort (std::span<const Byte> results, Effort & outEffort)
{
    outEffort = Effort();

    if (results.size() >= kOffsetClasses)
    {
        ReadRetries (results.subspan (kResultsHeaderSize, kTrackCount * kRowSize), outEffort);
    }

    if (results.size() >= kOffsetSectors)
    {
        std::copy_n (results.begin() + kOffsetTurns, kTrackCount, outEffort.turns.begin());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::DecodeSectors
//
////////////////////////////////////////////////////////////////////////////////

void DiskRecoveryScan::DecodeSectors (std::span<const Byte> results, std::vector<Byte> & outSectors)
{
    outSectors.clear();

    if (results.size() >= kSavedAreaSize)
    {
        outSectors.assign (results.begin() + kOffsetSectors, results.begin() + kSavedAreaSize);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::GetAngles
//
////////////////////////////////////////////////////////////////////////////////

void DiskRecoveryScan::GetAngles (SectorPitch & outPitch, TrackAngles::AngleList & outAngles) const
{
    std::lock_guard<std::mutex>  lock (m_lock);



    outPitch  = m_pitch;
    outAngles = m_angles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan::DecodeAngles
//
////////////////////////////////////////////////////////////////////////////////

void DiskRecoveryScan::DecodeAngles (std::span<const Byte> results, SectorPitch & outPitch, TrackAngles::AngleList & outAngles)
{
    std::span<const Byte>  angles;



    outPitch  = {};
    outAngles = {};

    if (results.size() < kOffsetAngles + kAnglesSize)
    {
        return;
    }

    angles   = results.subspan (kOffsetAngles);
    outPitch = SectorPitch::Decode (angles);

    for (size_t track = 1; track < outAngles.size(); track++)
    {
        outAngles[track] = TrackAngle::Decode (angles.subspan (track * TrackAngle::kEncodedSize));
    }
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





