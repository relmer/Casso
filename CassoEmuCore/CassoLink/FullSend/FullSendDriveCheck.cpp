#include "Pch.h"

#include "CassoLink/FullSend/FullSendDriveCheck.h"

#include "CassoLink/FullSend/FullSendContext.h"
#include "CassoLink/FullSend/FullSendDisk.h"
#include "CassoLink/FullSend/FullSendLink.h"
#include "CassoLink/FullSend/FullSendStatus.h"
#include "Machines/Apple2/Common/NibbleFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDriveCheck::FullSendDriveCheck
//
////////////////////////////////////////////////////////////////////////////////

FullSendDriveCheck::FullSendDriveCheck (FullSendContext & context) :
    m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDriveCheck::Check
//
//  A disk is a repeat when the folder has an image of it, under the name it
//  was saved as or a new one. The folder is locked until the repeat
//  is reported, as another session may be writing to it. A disk that changed
//  during its read is checked again as a repeat, but it isn't one of the
//  manifest's.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendDriveCheck::Check (int drive, FullSendCheckedDisk & outDisk)
{
    HRESULT                       hr         = S_OK;
    DriveRecord                 & record     = GetRecord (drive);
    bool                          present    = m_context.link.HasDrive (drive);
    bool                          stable     = false;
    bool                          known      = false;
    std::unique_lock<std::mutex>  folderLock = std::unique_lock<std::mutex> (m_context.folder.GetLock(), std::defer_lock);



    outDisk              = {};
    record.repeat        = false;
    record.swapped       = false;
    record.ejectedRepeat = false;
    record.ejectedBlank  = false;

    BAIL_OUT_IF (!present, S_OK);

    m_context.screen.SetDriveState (drive, FullSendDriveState::Checking);
    m_context.status.SetActivity (FullSendActivity::Checking, drive);
    m_context.status.ClearDisk (drive, FullSendDiskState::Checking);

    hr = m_context.ShowScreen();
    CHR (hr);

    if (FullSendDrive::IsBlockDrive (drive))
    {
        hr = CheckBlockDisk (drive, outDisk, stable);
        CHR (hr);
    }
    else
    {
        hr = ReadFingerprint (drive, outDisk, stable);
        CHR (hr);
    }

    if (outDisk.noSectors)
    {
        hr = CheckRawOnly (drive, outDisk, known);
        CHR (hr);
    }

    if (stable)
    {
        folderLock.lock();

        hr = FindRepeat (outDisk, known);
        CHR (hr);
    }

    record.swapped = outDisk.check == FullSendDiskCheck::Repeat && !known;

    CountRepeat (drive, outDisk, record.swapped);

    if (outDisk.check == FullSendDiskCheck::Repeat)
    {
        record.repeat = true;
        ReportRepeat (drive, outDisk);
    }

    if (folderLock.owns_lock())
    {
        folderLock.unlock();
    }

    record.blank = false;

    if (outDisk.check == FullSendDiskCheck::New && !FullSendDrive::IsBlockDrive (drive))
    {
        hr = CheckBlank (drive, outDisk);
        CHR (hr);
    }
    else if (outDisk.check == FullSendDiskCheck::New && FullSendDisk::IsBlankProDosVolume (outDisk.image))
    {
        MarkBlank (drive, outDisk, "ProDOS");
    }
    else if (outDisk.check == FullSendDiskCheck::New)
    {
        record.blankDisk.clear();
    }

    hr = ShowResult (drive, outDisk);
    CHR (hr);

    //  A 3.5-inch repeat or blank goes out of the drive, except one that was
    //  ejected before and put in again, which its drive's number sends.
    if (record.repeat && FullSendDrive::IsBlockDrive (drive) && outDisk.fingerprint != record.ejected)
    {
        bool  blank = record.blank;

        hr = Eject (drive, outDisk.fingerprint);
        CHR (hr);

        record.ejectedBlank  = blank;
        record.ejectedRepeat = !blank;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDriveCheck::CheckBlockDisk
//
//  A 3.5-inch drive's disk by its boot blocks and directory, blocks 0 to 5,
//  read until two reads match. Its fingerprint is a hash of blocks 0 and 2
//  to 5: block 2 is a ProDOS or Pascal volume's directory or an HFS disk's
//  master directory block. A drive whose STATUS has no disk isn't read, and a
//  read that fails, with no disk or with one that doesn't read, is an empty
//  drive. The check's image is the disk's size, with those blocks.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendDriveCheck::CheckBlockDisk (int drive, FullSendCheckedDisk & outDisk, bool & outStable)
{
    constexpr size_t        kPrintBytes = (size_t) FullSendDrive::kBootBlocks * FullSendDrive::kBlockBytes;
    HRESULT                 hr          = S_OK;
    const FullSendDrive   * device      = m_context.FindBlockDrive (drive);
    bool                    hasDisk     = false;
    uint32_t                size        = 0;
    Byte                    error       = 0;
    std::vector<Byte>       blocks;
    std::vector<Byte>       previous;
    std::vector<Byte>       printed;
    DriveRecord           & record      = GetRecord (drive);



    outStable    = false;
    record.empty = false;

    CBRAEx (device != nullptr, E_INVALIDARG);

    hr = m_context.link.HasBlockDisk (drive, hasDisk);
    CHR (hr);

    record.empty = !hasDisk;
    BAIL_OUT_IF (!hasDisk, S_OK);

    //  A disk put in during the Full Send may be another size than the one
    //  the drive had when it started.
    hr = m_context.link.GetBlockCount (drive, size);
    CHR (hr);

    if (size != 0 && size != device->blocks)
    {
        m_context.SetBlockCount (drive, size);
    }

    for (int read = 0; read < kFingerprintReads && !outStable; read++)
    {
        hr = m_context.link.ReadBlocks (drive, 0, (uint32_t) FullSendDrive::kBootBlocks, blocks, error);
        CHR (hr);

        record.empty = error == FullSendDrive::kNoDisk;
        BAIL_OUT_IF (error != 0 || blocks.size() != kPrintBytes, S_OK);

        outStable = read > 0 && blocks == previous;
        previous  = blocks;
    }

    BAIL_OUT_IF (!outStable, S_OK);

    outDisk.image.assign ((size_t) device->blocks * FullSendDrive::kBlockBytes, 0);
    std::copy (previous.begin(), previous.end(), outDisk.image.begin());

    printed.assign (previous.begin(), previous.begin() + FullSendDrive::kBlockBytes);
    printed.insert (printed.end(), previous.begin() + 2 * FullSendDrive::kBlockBytes, previous.end());

    hr = FullSendDisk::ComputeHash (printed, outDisk.fingerprint);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDriveCheck::ReadFingerprint
//
//  Track 0, then the catalog track, then CP/M's directory track for a disk with
//  no file system Casso recognizes, and the whole-disk read skips each one read
//  whole. outStable is clear for a drive with no disk, or one whose reads
//  do not match. A disk with a track 0 and no catalog track has a fingerprint
//  too, with that track as zeros.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendDriveCheck::ReadFingerprint (int drive, FullSendCheckedDisk & outDisk, bool & outStable)
{
    HRESULT  hr      = S_OK;
    bool     hasDisk = false;



    outStable = false;
    outDisk.image.assign (NibbleFormat::kImageByteSize, 0);

    hr = ReadStableTrack (drive, 0, outDisk, hasDisk, outStable);
    CHR (hr);

    outDisk.noSectors = !hasDisk;
    BAIL_OUT_IF (!hasDisk || !outStable, S_OK);

    if (!FullSendDisk::IsCatalogOnTrackZero (outDisk.image))
    {
        hr = ReadStableTrack (drive, FullSendDisk::kDosCatalogTrack, outDisk, hasDisk, outStable);
        CHR (hr);
        BAIL_OUT_IF (hasDisk && !outStable, S_OK);

        if (FullSendDisk::NeedsDirectoryTrack (outDisk.image))
        {
            hr = ReadStableTrack (drive, FullSendDisk::kCpmDirectoryTrack, outDisk, hasDisk, outStable);
            CHR (hr);
            BAIL_OUT_IF (hasDisk && !outStable, S_OK);
        }

        outStable = true;
    }

    hr = FullSendDisk::ComputeFingerprint (outDisk.image, outDisk.fingerprint);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDriveCheck::ReadStableTrack
//
//  A track read whole passed every sector's checksum, so one read is enough. A
//  disk that is not seated, or that is being swapped, fails some of them and
//  reads differently from one read to the next, and is not sent until two reads
//  in a row match.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendDriveCheck::ReadStableTrack (int drive, int track, FullSendCheckedDisk & ioDisk, bool & outHasDisk, bool & outStable)
{
    constexpr size_t   kTrackBytes = (size_t) NibbleFormat::kSectorsPerTrack * NibbleFormat::kSectorByteSize;
    HRESULT            hr          = S_OK;
    auto               start       = ioDisk.image.begin() + (ptrdiff_t) ((size_t) track * kTrackBytes);
    bool               whole       = false;
    std::vector<Byte>  previous;



    outStable = false;

    for (int read = 0; read < kFingerprintReads && !outStable; read++)
    {
        hr = m_context.link.ReadTrack (drive, track, ioDisk.image, outHasDisk, whole);
        CHR (hr);
        BAIL_OUT_IF (!outHasDisk, S_OK);

        outStable = whole || (read > 0 && std::equal (previous.begin(), previous.end(), start));
        previous.assign (start, start + (ptrdiff_t) kTrackBytes);
    }

    if (outStable && whole)
    {
        ioDisk.wholeTracks.push_back (track);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDriveCheck::CheckRawOnly
//
//  A drive whose track 0 has no sector that reads is empty, or has a disk
//  whose tracks aren't standard sectors. A raw read of track 0 that repeats
//  is a disk, sent as a raw capture. Its fingerprint is from that read, so
//  the same disk read again in the drive is matched by its revolution: a
//  repeat once its image is in the folder.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendDriveCheck::CheckRawOnly (int drive, FullSendCheckedDisk & ioDisk, bool & outKnown)
{
    HRESULT            hr     = S_OK;
    DriveRecord      & record = GetRecord (drive);
    std::vector<Byte>  revolution;
    bool               same   = false;



    outKnown = false;

    hr = m_context.link.ProbeRaw (drive, record.rawRevolution, revolution, same);
    CHR (hr);

    //  A disk whose track 0 is damaged past reading can have directory
    //  tracks that read: captured raw, with those tracks for its fingerprint.
    if (revolution.empty())
    {
        hr = ProbeDirectory (drive, ioDisk);
        CHR (hr);

        if (ioDisk.isRawOnly)
        {
            ioDisk.check = FullSendDiskCheck::New;
            m_context.Report (std::format ("Track 0 of the disk in drive {} doesn't read, but its directory track does, so the disk appears to be damaged and is captured in raw mode.", drive), drive);
        }
    }

    BAIL_OUT_IF (revolution.empty(), S_OK);

    ioDisk.isRawOnly = true;
    same             = same && !record.rawPrint.empty();

    if (same)
    {
        ioDisk.fingerprint = record.rawPrint;
        outKnown           = m_context.folder.FindWithImage ([&] (const FullSendRow & row) { return row.fingerprint == record.rawPrint; }) != nullptr;
    }
    else
    {
        hr = FullSendDisk::ComputeHash (revolution, ioDisk.fingerprint);
        CHR (hr);

        record.rawRevolution = std::move (revolution);
        record.rawPrint      = ioDisk.fingerprint;
    }

    ioDisk.check = outKnown ? FullSendDiskCheck::Repeat : FullSendDiskCheck::New;

    if (!outKnown)
    {
        m_context.Report (std::format ("Track 0 of the disk in drive {} has no sectors that read, so the disk is captured in raw mode.", drive), drive);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDriveCheck::ProbeDirectory
//
//  DOS's catalog track and CP/M's directory track, read for a disk whose
//  track 0 doesn't read. Any sector there that reads is a disk.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendDriveCheck::ProbeDirectory (int drive, FullSendCheckedDisk & ioDisk)
{
    HRESULT  hr      = S_OK;
    bool     hasDisk = false;
    bool     whole   = false;
    bool     found   = false;



    for (int track : { FullSendDisk::kDosCatalogTrack, FullSendDisk::kCpmDirectoryTrack })
    {
        hr = m_context.link.ReadTrack (drive, track, ioDisk.image, hasDisk, whole);
        CHR (hr);

        found = found || hasDisk;
    }

    BAIL_OUT_IF (!found, S_OK);

    hr = FullSendDisk::ComputeFingerprint (ioDisk.image, ioDisk.fingerprint);
    CHR (hr);

    ioDisk.isRawOnly = true;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDriveCheck::FindRepeat
//
//  From the manifest as it is in the folder now, with any of its images that
//  were renamed found. The caller has the folder's lock.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendDriveCheck::FindRepeat (FullSendCheckedDisk & ioDisk, bool & outKnown)
{
    HRESULT                   hr      = S_OK;
    FullSendFolder::RowMatch  matches = [&] (const FullSendRow & row) { return row.fingerprint == ioDisk.fingerprint; };



    outKnown = false;

    hr = m_context.folder.Reload();
    CHR (hr);

    m_context.status.RenameDisks (m_context.folder.GetManifest().GetRows());

    hr = m_context.FindMovedImages (matches);
    CHR (hr);

    outKnown     = m_context.folder.FindWithImage (matches) != nullptr;
    ioDisk.check = (outKnown || m_changed.contains (ioDisk.fingerprint)) ? FullSendDiskCheck::Repeat : FullSendDiskCheck::New;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDriveCheck::CountRepeat
//
//  A repeat is a duplicate once while it stays in its drive, however many
//  times the drive is checked.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendDriveCheck::CountRepeat (int drive, const FullSendCheckedDisk & disk, bool swapped)
{
    DriveRecord  & record = GetRecord (drive);



    if (disk.check == FullSendDiskCheck::Repeat && !swapped && record.counted != disk.fingerprint)
    {
        record.counted = disk.fingerprint;
        m_context.screen.duplicates++;
    }
    else if (disk.check != FullSendDiskCheck::Repeat)
    {
        record.counted.clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDriveCheck::ReportRepeat
//
////////////////////////////////////////////////////////////////////////////////

void FullSendDriveCheck::ReportRepeat (int drive, const FullSendCheckedDisk & disk)
{
    const FullSendRow  * match = m_context.folder.FindWithImage ([&] (const FullSendRow & row) { return row.fingerprint == disk.fingerprint; });



    if (match == nullptr)
    {
        m_context.Report (std::format ("The disk in drive {} changed while it was being read. Press {} on the Apple to read it again.", drive, drive), drive);
    }
    else
    {
        m_context.screen.GetName (drive) = match->file;

        m_context.Report (std::format ("The disk in drive {} matches {}. A match compares only a few tracks, so different disks can match. Press {} on the Apple to send it anyway.", drive, match->file, drive), drive);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDriveCheck::CheckBlank
//
//  A new disk that is formatted and has no files isn't sent: its drive's
//  number on the Apple sends it, as it sends a repeat. A DOS 3.3 disk whose
//  one file is a short BASIC program has that program's track read first, as
//  a program with no lines is what INIT writes after NEW. A disk that passes
//  is called blank only when it isn't write-protected and each of
//  FullSendDisk::kBlankProbeTracks reads whole and all zero, as a formatter
//  leaves it. A blank is counted once while it stays in its drive.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendDriveCheck::CheckBlank (int drive, FullSendCheckedDisk & ioDisk)
{
    HRESULT        hr      = S_OK;
    DriveRecord  & record  = GetRecord (drive);
    int            track   = FullSendDisk::FindLoneProgramTrack (ioDisk.image);
    bool           hasDisk = true;
    bool           whole   = false;
    bool           isBlank = false;
    std::string    system;



    if (track >= 0 && !ioDisk.IsReadWhole (track))
    {
        hr = m_context.link.ReadTrack (drive, track, ioDisk.image, hasDisk, whole);
        CHR (hr);

        if (hasDisk && whole)
        {
            ioDisk.wholeTracks.push_back (track);
        }
    }

    if (hasDisk && FullSendDisk::IsBlank (ioDisk.image, ioDisk.wholeTracks, system))
    {
        hr = ProbeBlank (drive, ioDisk, isBlank);
        CHR (hr);
    }

    if (isBlank)
    {
        MarkBlank (drive, ioDisk, system);
    }
    else
    {
        record.blankDisk.clear();
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDriveCheck::MarkBlank
//
////////////////////////////////////////////////////////////////////////////////

void FullSendDriveCheck::MarkBlank (int drive, FullSendCheckedDisk & ioDisk, const std::string & system)
{
    DriveRecord  & record = GetRecord (drive);



    ioDisk.check  = FullSendDiskCheck::Blank;
    ioDisk.system = system;
    record.blank  = true;
    record.repeat = true;

    m_context.screen.GetName (drive) = system;

    if (record.blankDisk != ioDisk.fingerprint)
    {
        record.blankDisk = ioDisk.fingerprint;
        m_context.status.AddBlank();
    }

    m_context.Report (std::format ("The disk in drive {} is formatted for {} but is blank, so it wasn't sent. Press {} on the Apple to send it anyway.", drive, system, drive), drive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDriveCheck::Eject
//
//  The drive's error from the eject is ignored: a disk that stays in is
//  found again by the next check, with the fingerprint ejected, and listed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendDriveCheck::Eject (int drive, const std::string & fingerprint)
{
    HRESULT        hr     = S_OK;
    DriveRecord  & record = GetRecord (drive);



    BAIL_OUT_IF (!FullSendDrive::IsBlockDrive (drive), S_OK);

    hr = m_context.link.EjectDisk (drive);
    CHR (hr);

    record.ejected = fingerprint;
    record.empty   = true;
    record.repeat  = false;
    record.blank   = false;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDriveCheck::GetEmptyDrives
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> FullSendDriveCheck::GetEmptyDrives (const std::vector<int> & drives) const
{
    std::vector<int>  empty;



    for (int drive : drives)
    {
        if (FullSendDrive::IsBlockDrive (drive) && GetRecord (drive).empty)
        {
            empty.push_back (drive);
        }
    }

    return empty;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDriveCheck::ProbeBlank
//
//  Whether a disk whose directory is empty is blank past it too: not
//  write-protected, and each probe track read whole and all zero.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendDriveCheck::ProbeBlank (int drive, FullSendCheckedDisk & ioDisk, bool & outBlank)
{
    HRESULT  hr      = S_OK;
    bool     hasDisk = true;
    bool     whole   = false;



    outBlank = !m_context.link.IsWriteProtected (drive);

    for (int track : FullSendDisk::kBlankProbeTracks)
    {
        if (!outBlank)
        {
            break;
        }

        if (!ioDisk.IsReadWhole (track))
        {
            hr = m_context.link.ReadTrack (drive, track, ioDisk.image, hasDisk, whole);
            CHR (hr);

            if (hasDisk && whole)
            {
                ioDisk.wholeTracks.push_back (track);
            }
        }

        outBlank = ioDisk.IsReadWhole (track) && FullSendDisk::IsTrackZero (ioDisk.image, track);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDriveCheck::ShowResult
//
//  The check's result on the Apple and in the Full Send window.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendDriveCheck::ShowResult (int drive, const FullSendCheckedDisk & disk)
{
    HRESULT  hr      = S_OK;
    bool     swapped = GetRecord (drive).swapped;



    m_context.screen.SetDriveState (drive, disk.check == FullSendDiskCheck::None   ? FullSendDriveState::Empty
                                         : swapped                                 ? FullSendDriveState::Changed
                                         : disk.check == FullSendDiskCheck::Repeat ? FullSendDriveState::Repeat
                                         : disk.check == FullSendDiskCheck::Blank  ? FullSendDriveState::Blank
                                                                                   : FullSendDriveState::Idle);

    m_context.status.ClearDisk (drive, disk.check == FullSendDiskCheck::None   ? FullSendDiskState::Empty
                                     : disk.check == FullSendDiskCheck::Repeat ? FullSendDiskState::Duplicate
                                     : disk.check == FullSendDiskCheck::Blank  ? FullSendDiskState::Blank
                                                                               : FullSendDiskState::None);

    if (disk.check == FullSendDiskCheck::Blank)
    {
        m_context.status.SetTitle (drive, "Blank disk", disk.system);
    }
    else if (disk.check == FullSendDiskCheck::Repeat && !swapped)
    {
        m_context.status.SetTitle (drive, m_context.screen.GetName (drive), disk.system);
    }

    hr = m_context.ShowScreen();
    CHR (hr);

Error:
    return hr;
}
