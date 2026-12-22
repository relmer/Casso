#include "Pch.h"

#include "CassoLink/Session/CassoLinkFullSend.h"
#include "CassoLink/Session/CassoLinkDiskStatus.h"
#include "CassoLink/Session/CassoLinkCapture.h"
#include "CassoLink/Session/CassoLinkDiskTransfer.h"
#include "CassoLink/Session/CassoLinkThirteenSector.h"
#include "CassoLink/Session/TrackMeasures.h"
#include "CassoLink/FullSend/FullSendDisk.h"
#include "CassoLink/FullSend/FullSendSession.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "CassoLink/CassoLinkSession.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::CassoLinkFullSend
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkFullSend::CassoLinkFullSend (CassoLinkSession & session)
    : m_session (session)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::DescribeEnd
//
//  A session that ended well has its counts; one that failed has its reason
//  first and no duplicate count, as the line has CassoLinkCodec::
//  kLogLength characters after ERR.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkFullSend::DescribeEnd (FullSendSession::EndReason reason, int sent, int bad, int duplicates)
{
    std::string  text;



    switch (reason)
    {
        case FullSendSession::EndReason::Canceled:        text = std::format ("Ended on PC: {} sent, {} bad, {} dup", sent, bad, duplicates); break;
        case FullSendSession::EndReason::LinkFailed:      text = std::format ("Link failed: {} sent, {} bad", sent, bad);                     break;
        case FullSendSession::EndReason::ManifestDamaged: text = std::format ("Manifest damaged: {} sent", sent);                             break;
        case FullSendSession::EndReason::FileFailed:      text = std::format ("File failed: {} sent, {} bad", sent, bad);                     break;
        default:                                          text = std::format ("Full Send: {} sent, {} bad, {} dup", sent, bad, duplicates);   break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::Run
//
//  Q ends the session as Cancel does. The Apple's screen is cleared on
//  the way out unless the line is gone, and the drives' sectors and listings
//  are dropped, as the disks in them have changed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkFullSend::Run (LinkOperation & operation)
{
    HRESULT            hr      = S_OK;
    HRESULT            cleared = S_OK;
    FullSendSession    session (*this, m_session.m_fileIo, GetUtcTime, operation.imagePath, operation.newName, operation.imagePrefix, &m_status);



    m_canceled  = false;
    m_operation = &operation;
    m_verifying = operation.verifyReads;

    session.SetProtection (operation.protection);

    //  A long wait for the Apple's reply is the window's state line.
    m_session.m_host->SetWaitObserver ([this] (bool waiting) { m_status.SetWaiting (waiting); });

    hr = session.Run();

    m_session.m_host->SetWaitObserver (nullptr);

    operation.message         = session.GetMessage();
    operation.imagePrefix     = session.GetPrefix();
    //  The Apple's history line: how the session ended and its counts. The
    //  line is short, so a failure's reason is first, where it isn't cut.
    operation.fullSendSummary = DescribeEnd (session.GetEndReason(), session.GetScreen().sent, session.GetScreen().bad, session.GetScreen().duplicates);
    m_operation       = nullptr;

    for (size_t i = 0; i < CassoLinkSessionTypes::kDriveCount; i++)
    {
        m_session.m_disks[i]->Clear();
        m_session.m_listings[i].reset();
    }

    if (!CassoLinkSession::IsLineLost (hr))
    {
        m_session.m_host->SetProgress (0, 0);

        cleared = m_session.m_host->SendSessionScreen (false, (Byte) FullSendTone::None, {});
        IGNORE_RETURN_VALUE (cleared, S_OK);
    }

    if (hr == kQuit)
    {
        hr = HRESULT_FROM_WIN32 (ERROR_CANCELLED);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::CheckStop
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkFullSend::CheckStop()
{
    HRESULT  hr      = S_OK;
    bool     quit    = m_session.m_host->TakeQuit();



    CBREx (!quit,       kQuit);
    CBREx (!m_canceled, HRESULT_FROM_WIN32 (ERROR_CANCELLED));

    //  V takes effect at the next track, and the screen says so at once.
    if (m_session.m_host->TakeVerifyToggle())
    {
        m_verifying         = !m_verifying;
        m_lastScreen.verify = m_verifying;

        hr = m_session.m_host->SendSessionScreen (true, (Byte) FullSendTone::None, m_lastScreen.GetRows());
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::HasDrive
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkFullSend::HasDrive (int drive)
{
    if (FullSendDrive::IsBlockDrive (drive))
    {
        return FindDevice (drive) != nullptr;
    }

    return (m_session.GetDriveMap() & (1 << (drive - 1))) != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::GetBlockDrives
//
//  The block module's devices, numbered as the session's drives from
//  CassoLinkBlockDevices::kFirstDrive, less any that isn't a 3.5-inch
//  drive. When the list fails, the Full Send reads the Apple's Disk II
//  drives only.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<FullSendDrive> CassoLinkFullSend::GetBlockDrives()
{
    HRESULT                            hr     = S_OK;
    std::vector<CassoLinkBlockDevice>  devices;
    std::vector<FullSendDrive>         drives;
    FullSendDrive                      drive;
    int                                number = 0;



    static_assert (CassoLinkBlockDevices::kFirstDrive == FullSendDrive::kFirstBlockDrive);

    m_disks35.clear();

    hr = m_session.m_blockDevices.List (*m_operation);
    CHR (hr);

    devices = m_session.m_blockDevices.GetDevices();

    for (size_t i = 0; i < devices.size(); i++)
    {
        number = CassoLinkBlockDevices::kFirstDrive + (int) i;

        if (!IsDisk35 (devices[i]) || number > FullSendDrive::kMaxDrives)
        {
            continue;
        }

        drive.number = number;
        drive.slot   = devices[i].slot;
        drive.unit   = devices[i].unit;
        drive.blocks = devices[i].blocks;

        drives.push_back (drive);
        m_disks35[number] = devices[i];
    }

Error:
    if (FAILED (hr))
    {
        Report ("The Apple's block devices could not be listed, so only its 5.25-inch drives are sent.");
        drives.clear();
        m_disks35.clear();
    }

    return drives;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::GetBlockCount
//
//  The Apple's block devices listed again, for the blocks of the disk in the
//  drive now. The drive's device is the one listed, so the reads' runs are
//  the new disk's.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkFullSend::GetBlockCount (int drive, uint32_t & outBlocks)
{
    HRESULT                            hr      = S_OK;
    std::vector<CassoLinkBlockDevice>  devices;
    size_t                             index   = (size_t) (drive - CassoLinkBlockDevices::kFirstDrive);



    outBlocks = 0;

    hr = m_session.m_blockDevices.List (*m_operation);
    CHR (hr);

    devices = m_session.m_blockDevices.GetDevices();

    if (drive >= CassoLinkBlockDevices::kFirstDrive && index < devices.size() && IsDisk35 (devices[index]))
    {
        outBlocks        = devices[index].blocks;
        m_disks35[drive] = devices[index];
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::IsDisk35
//
//  A SmartPort unit of type $01, a 3.5-inch drive, with a 400K or 800K disk.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkFullSend::IsDisk35 (const CassoLinkBlockDevice & device)
{
    constexpr Byte  kKindDisk35 = 0x01;



    return device.isSmartPort && device.kind == kKindDisk35 && (device.blocks == 800 || device.blocks == 1600);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::FindDevice
//
////////////////////////////////////////////////////////////////////////////////

const CassoLinkBlockDevice * CassoLinkFullSend::FindDevice (int drive) const
{
    auto  found = m_disks35.find (drive);



    return found == m_disks35.end() ? nullptr : &found->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::ReadBlocks
//
//  Blocks through the block module, with the session's verified reads, in
//  the requests CassoLinkBlockDevice::GetRunCount returns. The data has the
//  blocks read before any error.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkFullSend::ReadBlocks (int drive, uint32_t first, uint32_t count, std::vector<Byte> & outData, Byte & outError)
{
    HRESULT                       hr     = S_OK;
    const CassoLinkBlockDevice  * device = FindDevice (drive);
    CassoLinkStatus               status;
    uint32_t                      done   = 0;
    bool                          whole  = true;



    outData.clear();
    outError = 0;

    CBRAEx (device != nullptr && count >= 1 && count <= 0xFF, E_INVALIDARG);

    hr = m_session.m_blockDevices.EnsureModule();
    CHR (hr);

    while (done < count && outError == 0 && whole)
    {
        std::vector<Byte>  data;
        Byte               run = device->GetRunCount (first + done, count - done);

        CBRAEx (run != 0, E_INVALIDARG);

        hr = CheckStop();
        CHR (hr);

        //  A disk's read, not a check's, has the progress on the drive's row.
        if (count > (uint32_t) FullSendDrive::kBootBlocks)
        {
            m_session.m_host->SetProgress ((Byte) ((first + done) * 100 / device->blocks), (Byte) ((first + done + run) * 100 / device->blocks));
            m_session.m_host->SetBarDrive ((Byte) drive);
        }

        hr = m_session.m_host->ReadBlocks (*device, first + done, run, m_verifying, data, status);
        m_session.m_host->SetProgress (0, 0);
        m_session.m_host->SetBarDrive (0);
        CHR (hr);

        outData.insert (outData.end(), data.begin(), data.end());
        outError  = status.error;
        whole     = status.done == run;
        done     += run;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::ReadTrack
//
//  A drive with no disk fails the whole track's request after several
//  revolutions, as a damaged track does, but a damaged track returns the
//  sectors it has. Those that are missing are then requested again as for
//  Read disk to image.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkFullSend::ReadTrack (int drive, int track, std::vector<Byte> & ioImage, bool & outHasDisk, bool & outWhole)
{
    HRESULT            hr        = S_OK;
    std::vector<Byte>  physicals;
    std::vector<Byte>  data;
    std::vector<bool>  read;
    CassoLinkStatus    status;
    size_t             to        = 0;



    outHasDisk                    = false;
    outWhole                      = false;
    m_operation->drive            = drive;
    m_operation->fullSendChecking = true;

    m_session.Report (*m_operation, 0);

    hr = CheckStop();
    CHR (hr);

    for (int physical = 0; physical < NibbleFormat::kSectorsPerTrack; physical++)
    {
        physicals.push_back ((Byte) physical);
    }

    //  No share of the operation, so the drive's bar is left as it is, except
    //  just after a disk's read.
    if (!m_barFull)
    {
        m_session.m_host->SetProgress (0, 0);
    }

    m_barFull = false;

    hr = m_session.m_host->ReadSectors ((Byte) drive, (Byte) track, physicals, data, read, status);
    CHR (hr);

    BAIL_OUT_IF (status.error == CassoLinkHost::kErrorDrive, S_OK);

    outWhole = status.error == CassoLinkHost::kErrorNone;

    hr = CassoLinkSession::FromStatusError (status.error);
    BAIL_OUT_IF (!outWhole && !CassoLinkDiskTransfer::IsDamaged (status.error), hr);

    hr = S_OK;

    outHasDisk = std::find (read.begin(), read.end(), true) != read.end();
    BAIL_OUT_IF (!outHasDisk, S_OK);

    hr = CassoLinkDiskTransfer::ReadMissing (*m_session.m_host, (Byte) drive, (Byte) track, physicals, data, read, status);
    CHR (hr);

    for (int physical = 0; physical < NibbleFormat::kSectorsPerTrack; physical++)
    {
        if (read[(size_t) physical])
        {
            to = (size_t) (track * NibbleFormat::kSectorsPerTrack + CassoLinkSession::GetLogicalSector (physical)) * LinkedDisk::kSectorSize;

            std::copy_n (data.begin() + (ptrdiff_t) ((size_t) physical * LinkedDisk::kSectorSize), LinkedDisk::kSectorSize, ioImage.begin() + (ptrdiff_t) to);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::ReadDisk
//
//  Read disk to image's track reads, with an unreadable sector listed and left
//  as zeros, and the check for Q and Cancel between tracks. The session
//  writes the file only when every track has been read. The operation's drive
//  is the one being read, for the status bar. When measuring, every track is
//  measured, the tracks the check read too.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkFullSend::ReadDisk (int drive, std::vector<Byte> & ioImage, std::span<const int> haveTracks, std::vector<std::pair<int, int>> & outUnreadable, FullSendReadReport & outReport)
{
    HRESULT                                   hr          = S_OK;
    size_t                                    before      = 0;
    size_t                                    marked      = 0;
    bool                                      stop        = false;
    int                                       damaged     = 0;
    std::vector<CassoLinkHost::TrackMeasure>  measures;
    int                                       bitsPerTurn = 0;



    m_operation->drive            = drive;
    m_operation->fullSendChecking = false;

    if (m_measuring)
    {
        hr = m_session.m_diskTransfer.TimeDriveForLayout (drive, bitsPerTurn);
        CHR (hr);
    }

    for (int track = 0; track < NibbleFormat::kTrackCount; track++)
    {
        hr = CheckStop();
        CHR (hr);

        //  The measure has the track's share of the bar, the read's share, so
        //  the Apple draws the bar the same for both.
        if (m_measuring)
        {
            m_session.m_host->SetProgress ((Byte) (track * 100 / NibbleFormat::kTrackCount), (Byte) ((track + 1) * 100 / NibbleFormat::kTrackCount));

            hr = m_session.m_diskTransfer.MeasureTrack (drive, track, measures);
            CHR (hr);
        }

        //  A track the check read once still has its three reads when verifying.
        if (!m_verifying && std::find (haveTracks.begin(), haveTracks.end(), track) != haveTracks.end())
        {
            continue;
        }

        m_session.Report (*m_operation, track * 100 / NibbleFormat::kTrackCount);
        m_session.m_host->SetProgress ((Byte) (track * 100 / NibbleFormat::kTrackCount), (Byte) ((track + 1) * 100 / NibbleFormat::kTrackCount));

        before = outUnreadable.size();
        marked = outReport.marks.size();

        //  With no file system and a track with unreadable sectors, the rest is
        //  read once. Retries don't recover a copy-protected disk's nonstandard
        //  tracks, and a protected track can have a few readable sectors among
        //  its others, so it is never whole and never wholly empty.
        stop = damaged >= FullSendDisk::kDamagedTracksToStop && VolumeImage::DetectFilesystem (ioImage) == VolumeKind::Unknown;

        if (stop)
        {
            hr = ReadTrackOnce (drive, track, ioImage, outUnreadable);
        }
        else if (m_verifying)
        {
            hr = m_session.m_diskTransfer.ReadVerifiedTrack (drive, track, ioImage, outUnreadable, outReport.marks);
            outReport.tracksVerified++;
        }
        else
        {
            hr = m_session.m_diskTransfer.ReadTrack (drive, track, ioImage, outUnreadable, m_operation->autoVerify, &outReport.marks);
        }

        CHR (hr);

        m_status.MarkTrack (drive, track, CassoLinkDiskStatus::GetTrackMark (outUnreadable.size() - before, outReport.marks.size() - marked, m_verifying));

        outReport.emptyTracks += outUnreadable.size() - before == NibbleFormat::kSectorsPerTrack ? 1 : 0;
        damaged               += outUnreadable.size() > before ? 1 : 0;
    }

    //  The last track's share ends at 100 only when its request succeeds, so a
    //  disk whose last track has errors would be left short of it. The read
    //  after this one draws the bar full.
    m_session.m_host->SetProgress (100, 100);
    m_barFull = true;

    if (m_measuring)
    {
        outReport.layouts = TrackMeasures::ToLayouts (measures, bitsPerTurn);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::ReadThirteenDisk
//
//  The 13-sector module's read of every track, as Read disk to image reads a
//  .d13, with each track marked as it is read. It stops at the
//  first track that lacks an address field or has a data field with a bad
//  checksum. A sector with an address field and no data field is zeros, as
//  in the ordinary read, and a track of 16-sector fields has no 13-sector
//  address field. The disk is complete only when all 35 tracks have all 13
//  sectors.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkFullSend::ReadThirteenDisk (int drive, std::vector<Byte> & outSectors, std::vector<Word> & outBlanks, bool & outIsComplete)
{
    HRESULT             hr     = S_OK;
    std::vector<Byte>   module;
    SectorDecodeReport  report;
    CassoLinkStatus     status;
    bool                quit   = false;
    int                 track  = 0;



    outSectors.clear();
    outBlanks.clear();
    outIsComplete                 = false;
    m_operation->drive            = drive;
    m_operation->fullSendChecking = false;

    hr = CheckStop();
    CHR (hr);

    hr = m_session.m_host->BuildThirteenSectorModule (module);
    CHR (hr);

    hr = m_session.m_host->EnsureModule (module);
    CHR (hr);

    hr = CassoLinkThirteenSector::ReadDisk (*m_session.m_host, (Byte) drive, [this, drive, &report] (int each)
    {
        bool  isWhole = (report.GetCoverage (each) & ThirteenSectorCodec::kAllSectors) == ThirteenSectorCodec::kAllSectors;

        m_session.Report (*m_operation, (each + 1) * 100 / ThirteenSectorCodec::kTrackCount);
        m_status.MarkTrack (drive, each, isWhole ? FullSendTrackMark::Read : FullSendTrackMark::Unreadable);
    }, [this, &quit] ()
    {
        quit = quit || m_session.m_host->TakeQuit();

        return quit || m_canceled.load();
    }, outSectors, report, status, true, &outBlanks);

    CBREx (!quit, kQuit);
    CHR (hr);

    //  A drive error, as with no disk, ends the read, and is not a 13-sector disk.
    BAIL_OUT_IF (status.error != CassoLinkHost::kErrorNone, S_OK);

    outIsComplete = true;

    for (track = 0; track < ThirteenSectorCodec::kTrackCount; track++)
    {
        outIsComplete = outIsComplete && (report.GetCoverage (track) & ThirteenSectorCodec::kAllSectors) == ThirteenSectorCodec::kAllSectors;
    }

Error:
    if (!outIsComplete)
    {
        outSectors.clear();
        outBlanks.clear();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::MeasureLayouts
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkFullSend::MeasureLayouts (int drive, int tracks, std::vector<TrackLayout> & outLayouts)
{
    HRESULT                                   hr          = S_OK;
    std::vector<CassoLinkHost::TrackMeasure>  measures;
    int                                       bitsPerTurn = 0;



    outLayouts.clear();

    hr = m_session.m_diskTransfer.TimeDriveForLayout (drive, bitsPerTurn);
    CHR (hr);

    for (int track = 0; track < tracks; track++)
    {
        hr = CheckStop();
        CHR (hr);

        hr = m_session.m_diskTransfer.MeasureTrack (drive, track, measures);
        CHR (hr);
    }

    outLayouts = TrackMeasures::ToLayouts (measures, bitsPerTurn);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::ReadTrackOnce
//
//  One request for the track, with no retries. Sectors not read are left
//  as zeros and listed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkFullSend::ReadTrackOnce (int drive, int track, std::vector<Byte> & ioImage, std::vector<std::pair<int, int>> & outUnreadable)
{
    HRESULT            hr        = S_OK;
    std::vector<Byte>  physicals;
    std::vector<Byte>  data;
    std::vector<bool>  read;
    CassoLinkStatus    status;



    for (int physical = 0; physical < NibbleFormat::kSectorsPerTrack; physical++)
    {
        physicals.push_back ((Byte) physical);
    }

    hr = m_session.m_host->ReadSectors ((Byte) drive, (Byte) track, physicals, data, read, status);
    CHR (hr);

    for (int physical = 0; physical < NibbleFormat::kSectorsPerTrack; physical++)
    {
        int  logical = CassoLinkSession::GetLogicalSector (physical);

        if (read[(size_t) physical])
        {
            std::copy_n (data.begin() + (ptrdiff_t) ((size_t) physical * LinkedDisk::kSectorSize), LinkedDisk::kSectorSize,
                         ioImage.begin() + (ptrdiff_t) ((size_t) (track * NibbleFormat::kSectorsPerTrack + logical) * LinkedDisk::kSectorSize));
        }
        else
        {
            outUnreadable.push_back ({ track, logical });
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::ShowScreen
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkFullSend::ShowScreen (const FullSendScreen & screen)
{
    HRESULT         hr    = S_OK;
    FullSendScreen  shown = screen;



    m_lastScreen      = screen;
    m_lastScreen.tone = FullSendTone::None;

    hr = CheckStop();
    CHR (hr);

    m_lastScreen.verify = m_verifying;

    shown.verify = m_verifying;

    hr = m_session.m_host->SendSessionScreen (true, (Byte) screen.tone, shown.GetRows());
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::WaitForKey
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkFullSend::WaitForKey (const std::vector<std::string> & lines, FullSendKey & outKey)
{
    HRESULT  hr   = S_OK;
    Byte     code = 0;



    hr = CheckStop();
    CHR (hr);

    m_operation->fullSendWaiting = true;
    m_session.Report (*m_operation, m_operation->progress);

    hr = m_session.m_host->WaitForKey (lines, code);
    CHR (hr);

    outKey = ToKey (code);

Error:
    m_operation->fullSendWaiting = false;
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::ToKey
//
////////////////////////////////////////////////////////////////////////////////

FullSendKey CassoLinkFullSend::ToKey (Byte code)
{
    return code == CassoLinkCodec::kKeyQuit  ? FullSendKey::Quit
         : code == CassoLinkCodec::kKeyDrive1 ? FullSendKey::Drive1
         : code == CassoLinkCodec::kKeyDrive2 ? FullSendKey::Drive2
         : code >= CassoLinkCodec::kKeyDrive2 + 1 && code <= CassoLinkCodec::kKeyDrive2 + 6 ? (FullSendKey) ((int) FullSendKey::Drive3 + (code - CassoLinkCodec::kKeyDrive2 - 1))
         : code == CassoLinkCodec::kKeyVerify ? FullSendKey::Verify
         : code == CassoLinkCodec::kKeyPrefix ? FullSendKey::Prefix
         : code == CassoLinkCodec::kKeyRawDrive1 ? FullSendKey::RawDrive1
         : code == CassoLinkCodec::kKeyRawDrive2 ? FullSendKey::RawDrive2
                                              : FullSendKey::Space;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::WaitForDiskOrKey
//
//  The block module's Wait for a disk or a key, over the drives' units. With
//  none of them a 3.5-inch drive, Wait for key.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkFullSend::WaitForDiskOrKey (const std::vector<int> & drives, const std::vector<std::string> & lines, FullSendKey & outKey, int & outDrive)
{
    HRESULT                            hr    = S_OK;
    std::vector<CassoLinkBlockDevice>  units;
    std::vector<int>                   numbers;
    Byte                               code  = 0;
    Byte                               place = 0;



    outDrive = 0;

    for (int drive : drives)
    {
        const CassoLinkBlockDevice  * device = FindDevice (drive);

        if (device != nullptr)
        {
            units.push_back (*device);
            numbers.push_back (drive);
        }
    }

    if (units.empty())
    {
        hr = WaitForKey (lines, outKey);
        CHR (hr);
        BAIL_OUT_IF (true, hr);
    }

    hr = CheckStop();
    CHR (hr);

    hr = m_session.m_blockDevices.EnsureModule();
    CHR (hr);

    m_operation->fullSendWaiting = true;
    m_session.Report (*m_operation, m_operation->progress);

    hr = m_session.m_host->WaitForDiskOrKey (units, lines, code, place);
    CHR (hr);

    outKey   = ToKey (code);
    outDrive = place >= 1 && place <= numbers.size() ? numbers[place - 1] : 0;

Error:
    m_operation->fullSendWaiting = false;
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::EjectDisk
//
//  The drive's error is ignored: a drive that can't eject its disk is read
//  until the disk changes.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkFullSend::EjectDisk (int drive)
{
    HRESULT                       hr     = S_OK;
    const CassoLinkBlockDevice  * device = FindDevice (drive);
    CassoLinkStatus               status;



    CBRAEx (device != nullptr, E_INVALIDARG);

    hr = CheckStop();
    CHR (hr);

    hr = m_session.m_blockDevices.EnsureModule();
    CHR (hr);

    hr = m_session.m_host->EjectDisk (*device, status);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::WaitForAnyKey
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkFullSend::WaitForAnyKey (const std::vector<std::string> & lines, Byte & outCode)
{
    HRESULT  hr = S_OK;



    hr = CheckStop();
    CHR (hr);

    hr = m_session.m_host->WaitForAnyKey (lines, outCode);
    CHR (hr);

Error:
    return hr;
}




//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkFullSend::IsBootstrapped()
{
    return m_session.m_connector.WasBootstrapped();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::ProbeRaw
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkFullSend::ProbeRaw (int drive, const std::vector<Byte> & previous, std::vector<Byte> & outRevolution, bool & outSame)
{
    HRESULT            hr = S_OK;
    std::vector<Byte>  module;



    outRevolution.clear();
    outSame            = false;
    m_operation->drive = drive;

    hr = CheckStop();
    CHR (hr);

    hr = m_session.m_host->BuildCaptureModule (module);
    CHR (hr);

    hr = CassoLinkCapture::ProbeRevolution (*m_session.m_host, (Byte) drive, module, previous, outRevolution, outSame);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::CaptureRaw
//
//  The status bar has the capture's track, pass and time left, as for
//  Capture raw disk.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkFullSend::CaptureRaw (int drive, bool withEarlier, std::vector<Byte> & outWoz, std::vector<Byte> & outReads, std::string & outMarks)
{
    HRESULT                   hr     = S_OK;
    std::vector<Byte>         module;
    CassoLinkCapture::Result  result;
    std::string               date   = std::format ("{:%Y-%m-%dT%H:%M:%SZ}", std::chrono::floor<std::chrono::seconds> (std::chrono::system_clock::now()));



    outWoz.clear();
    outReads.clear();
    outMarks.clear();
    m_operation->drive = drive;

    hr = CheckStop();
    CHR (hr);

    hr = m_session.m_host->BuildCaptureModule (module);
    CHR (hr);

    hr = CassoLinkCapture::Capture (*m_session.m_host, (Byte) drive, module, date,
                                    [this, drive] (const CassoLinkCapture::Progress & where) { NoteCapture (drive, where); }, result,
                                    CassoLinkCapture::kTracks - 1, [this] () { return m_canceled.load(); });
    CHR (hr);

    //  A disk captured again has the reads of both captures for each
    //  position, this capture's first, and its image is built from them all.
    {
        std::vector<CassoLinkCapture::Position>  & earlier = m_lastReads[drive == 2 ? 1 : 0];

        if (withEarlier && !earlier.empty())
        {
            m_status.AddLine (std::format ("Combining the reads of both captures of the disk in drive {} to build its image", drive), drive);

            CassoLinkCapture::MergeReads (result.positions, earlier);

            hr = CassoLinkCapture::BuildWoz (result.positions, CassoLinkCapture::kLastPosition, date, (Byte) drive, result);
            CHR (hr);
        }

        earlier = result.positions;
    }

    CassoLinkDiskStatus::NoteCaptureResult (m_status, drive, result);

    outMarks = CassoLinkCapture::FormatMarks (result);

    if (m_session.m_sink.HasFullSendReadsOn())
    {
        CassoLinkCapture::SerializeReads (result.positions, outReads);
    }

    m_operation->SetDetail (std::string());
    m_session.m_sink.OnActivity (CassoLinkDiskTransfer::FormatCaptureTimes (result));

    outWoz = std::move (result.woz);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::NoteImage
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkFullSend::NoteImage (const std::string & path)
{
    return m_session.m_sink.OnImageWritten (path, TextEncoding::WideToNarrow (m_session.GetModelName()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::HasBootTones
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkFullSend::HasBootTones()
{
    return m_session.m_sink.HasAppleBootSounds();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::IsWriteProtected
//
//  As the program sensed it when it began the drive's latest read.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkFullSend::IsWriteProtected (int drive)
{
    return m_session.m_host->IsWriteProtected ((Byte) drive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::GetModelName
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkFullSend::GetModelName()
{
    return TextEncoding::WideToNarrow (m_session.GetModelName());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::AwaitBoot
//
//  The result arrives from the thread that boots the image. With none by the
//  time limit, the session goes on, and the result is in the window when it
//  arrives. Each slice checks for a stop and sends the busy Idle and the
//  heartbeats that are due (CassoLinkHost::AnswerBusy): the program counts the
//  PC as gone after a few seconds with nothing from it, and a boot can take
//  longer.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkFullSend::AwaitBoot (const std::string & file)
{
    return AwaitBootResult (m_status, file, s_kBootWaitMs, [this] (DWORD sliceMs)
    {
        HRESULT  hr = S_OK;



        hr = CheckStop();
        CHR (hr);

        hr = m_session.m_host->AnswerBusy (sliceMs);
        CHR (hr);

    Error:
        return hr;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::AwaitBootResult
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkFullSend::AwaitBootResult (const FullSendStatus & status, const std::string & file, DWORD limitMs, const std::function<HRESULT (DWORD)> & keepAlive)
{
    HRESULT    hr    = S_OK;
    ULONGLONG  began = GetTickCount64();



    while (!status.HasBoot (file) && GetTickCount64() - began < limitMs)
    {
        hr = keepAlive (s_kBootPollMs);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::NoteCapture
//
//  A capture's progress to the status bar and the Full Send window.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkFullSend::NoteCapture (int drive, const CassoLinkCapture::Progress & where)
{
    m_session.m_diskTransfer.ReportCapture (*m_operation, where);
    CassoLinkDiskStatus::NoteCapture (m_status, drive, where);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::GetSeconds
//
////////////////////////////////////////////////////////////////////////////////

double CassoLinkFullSend::GetSeconds()
{
    return (double) GetTickCount64() / 1000.0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::GetClockTime
//
//  The time of an activity line, as 14:05:09.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkFullSend::GetClockTime()
{
    SYSTEMTIME  now = {};



    ::GetLocalTime (&now);

    return std::format ("{:02}:{:02}:{:02}", now.wHour, now.wMinute, now.wSecond);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::Report
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkFullSend::Report (const std::string & text)
{
    m_session.m_sink.OnActivity (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend::GetUtcTime
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkFullSend::GetUtcTime()
{
    SYSTEMTIME  now = {};



    GetSystemTime (&now);

    return std::format ("{:04}-{:02}-{:02}T{:02}:{:02}:{:02}Z", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
}
