#include "Pch.h"

#include "CassoLink/Session/CassoLinkDiskTransfer.h"
#include "CassoLink/Session/CassoLinkCapture.h"
#include "CassoLink/Session/CassoLinkDiskStatus.h"
#include "CassoLink/Session/CassoLinkThirteenSector.h"
#include "CassoLink/Session/FatTrackWrite.h"
#include "CassoLink/Session/LinkImageSource.h"
#include "CassoLink/Session/RawWritePass.h"
#include "CassoLink/Session/RawWriteSpacing.h"
#include "CassoLink/Session/RawWriteStream.h"
#include "CassoLink/Session/TrackMeasures.h"
#include "CassoLink/Session/TrackVerifier.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/FullSend/FullSendDisk.h"
#include "CassoLink/FullSend/FullSendFolder.h"
#include "CassoLink/FullSend/FullSendManifest.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/Inspector/DiskCopy.h"
#include "Devices/Disk/Store/DiskSourceFormat.h"
#include "Devices/Disk/DurableCommit.h"
#include "Machines/Apple2/Common/BlankDiskBuilder.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "Machines/Apple2/Common/WozLoader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::CassoLinkDiskTransfer
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkDiskTransfer::CassoLinkDiskTransfer (CassoLinkSession & session)
    : m_session (session)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::CaptureWholeDisk
//
//  The WOZ is written only once every position has been read. The message
//  lists the tracks with bytes that differ between reads, as a protection's
//  weak bits do, and those whose reads differ in length. With the reads
//  option on, as for a Full Send, the reads go beside the WOZ.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkDiskTransfer::CaptureWholeDisk (LinkOperation & operation)
{
    HRESULT                   hr       = S_OK;
    std::vector<Byte>         module;
    CassoLinkCapture::Result  result;
    std::vector<Byte>         reads;
    CommitPlan::Progress      progress;
    bool                      hasData  = false;
    std::string               date     = std::format ("{:%Y-%m-%dT%H:%M:%SZ}", std::chrono::floor<std::chrono::seconds> (std::chrono::system_clock::now()));
    auto                      listTracks = [] (const std::vector<int> & positions)
    {
        std::string  text;

        for (int position : positions)
        {
            text += (text.empty() ? "" : ", ") + FormatPosition (position);
        }

        return text;
    };



    hr = m_session.m_host->BuildCaptureModule (module);
    CHR (hr);

    BeginStatus (operation, true);

    //  A blank disk is reported in seconds, not after every track is read.
    hr = CassoLinkCapture::ProbeHasData (*m_session.m_host, (Byte) operation.drive, module, hasData);
    CHR (hr);

    if (!hasData)
    {
        operation.message = std::format ("Nothing was found on the disk in drive {}, so no image was written. The drive may be empty, or the disk unformatted.", operation.drive);
    }

    CBREx (hasData, HRESULT_FROM_WIN32 (ERROR_NOT_READY));

    hr = CassoLinkCapture::Capture (*m_session.m_host, (Byte) operation.drive, module, date, [this, &operation] (const CassoLinkCapture::Progress & where)
    {
        ReportCapture (operation, where);

        if (operation.status != nullptr)
        {
            CassoLinkDiskStatus::NoteCapture (*operation.status, operation.drive, where);
        }
    }, result, CassoLinkCapture::kTracks - 1, [this] () { return m_session.m_canceled.load(); });
    CHR (hr);

    if (operation.status != nullptr)
    {
        CassoLinkDiskStatus::NoteCaptureResult (*operation.status, operation.drive, result);
    }

    //  A capture with no track that repeats is an empty drive or a disk with
    //  nothing written on it, and no image is written for it.
    hasData = !result.streams.empty();

    if (!hasData)
    {
        operation.message = std::format ("Nothing was found on the disk in drive {}, so no image was written. The drive may be empty, or the disk unformatted.", operation.drive);
    }

    CBREx (hasData, HRESULT_FROM_WIN32 (ERROR_NOT_READY));

    m_session.Report (operation, 100);

    hr = DurableCommit::Commit (m_session.m_fileIo, operation.imagePath, result.woz, m_commitTag++, CommitMode::Replace, progress);
    CHR (hr);

    if (m_session.m_sink.HasFullSendReadsOn())
    {
        CassoLinkCapture::SerializeReads (result.positions, reads);

        hr = DurableCommit::Commit (m_session.m_fileIo, FullSendFolder::GetReadsName (operation.imagePath), reads, m_commitTag++, CommitMode::Replace, progress);
        CHR (hr);
    }

    m_session.m_sink.OnImageWritten (operation.imagePath, TextEncoding::WideToNarrow (m_session.GetModelName()));

    EndStatus (operation, FullSendManifest::kStatusRawCapture, result.woz.size());

    if (!result.weak.empty())
    {
        operation.message = "Tracks with weak bits, which read differently every time: " + listTracks (result.weak) + ".";
    }

    if (!result.unstable.empty())
    {
        operation.message += (operation.message.empty() ? "" : " ") + std::string ("Tracks whose reads differ in length: ") + listTracks (result.unstable) + ".";
    }

    if (!result.leftOut.empty())
    {
        operation.message += (operation.message.empty() ? "" : " ") + std::string ("Tracks that could not be read consistently and were not added to the image: ") + listTracks (result.leftOut) + ".";
    }

    operation.message += (operation.message.empty() ? "" : " ") + FormatCaptureTimes (result);
    operation.summary       = MakeCaptureSummary (result);
    operation.weakPositions = result.weak;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::ReportCapture
//
//  The status bar's text: the track and read, the pass, and the time left.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskTransfer::ReportCapture (LinkOperation & operation, const CassoLinkCapture::Progress & where)
{
    std::string  left;



    if (where.secondsLeft >= 0.0)
    {
        left = std::format (", about {} left", FormatDuration (where.secondsLeft));
    }

    operation.SetDetail (std::format ("{}, track {}, {} {} of {}{}", where.pass == 1 ? "whole tracks" : "between tracks",
                                      FormatPosition (where.position), where.read > CassoLinkCapture::kWholeReads ? "measuring timing" : "read",
                                      where.read, where.reads, left));

    m_session.Report (operation, where.percent);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::FormatCaptureTimes
//
//  The time on the disk and on the line, and the line's pace, so the slower
//  of the two is plain in a slow capture.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkDiskTransfer::FormatCaptureTimes (const CassoLinkCapture::Result & result)
{
    double  pace = (result.lineMs > 0.0) ? (double) result.sentBytes / (result.lineMs / 1000.0) : 0.0;



    return std::format ("{} reads: {} stepping and reading, {} sending {} KB encoded from {} KB at {:.1f} KB/s. {} of {} positions between tracks read.",
                        result.reads, FormatDuration (result.diskMs / 1000.0), FormatDuration (result.lineMs / 1000.0),
                        result.sentBytes / 1024, result.storedBytes / 1024, pace / 1024.0, result.betweenRead, result.betweenTotal);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::MakeCaptureSummary
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::pair<std::string, std::string>> CassoLinkDiskTransfer::MakeCaptureSummary (const CassoLinkCapture::Result & result)
{
    std::vector<std::pair<std::string, std::string>>  rows;
    double                                            pace  = (result.lineMs > 0.0) ? (double) result.sentBytes / (result.lineMs / 1000.0) : 0.0;
    auto                                              list  = [] (const std::vector<int> & positions)
    {
        std::string  text;

        for (int position : positions)
        {
            text += (text.empty() ? "" : ", ") + FormatPosition (position);
        }

        return text.empty() ? std::string ("None") : text;
    };



    rows.push_back ({ "Tracks with weak bits",          list (result.weak) });
    rows.push_back ({ "Tracks whose reads vary in length", list (result.unstable) });
    rows.push_back ({ "Tracks that could not be read", list (result.leftOut) });
    rows.push_back ({ "Reads",                          std::to_string (result.reads) });
    rows.push_back ({ "Stepping and reading",           FormatDuration (result.diskMs / 1000.0) });
    rows.push_back ({ "Sending",                        std::format ("{}, {} KB compressed to {} KB, at {:.1f} KB/s", FormatDuration (result.lineMs / 1000.0),
                                                                     result.storedBytes / 1024, result.sentBytes / 1024, pace / 1024.0) });
    rows.push_back ({ "Positions between tracks read",  std::format ("{} of {}", result.betweenRead, result.betweenTotal) });

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::FormatPosition
//
//  A whole track as its number, any other position with two decimals.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkDiskTransfer::FormatPosition (int position)
{
    return (position % 4 == 0) ? std::to_string (position / 4) : std::format ("{:.2f}", position / 4.0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::FormatDuration
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkDiskTransfer::FormatDuration (double seconds)
{
    int  whole = (int) std::lround (seconds);



    return (whole < 60) ? std::format ("{} s", whole) : std::format ("{} min {} s", whole / 60, whole % 60);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::IsMeasured
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkDiskTransfer::IsMeasured (DiskFormat format)
{
    return format == DiskFormat::Woz;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::BuildImage
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkDiskTransfer::BuildImage (
    const std::string                               & imagePath,
    DiskFormat                                        format,
    const std::vector<Byte>                         & sectors,
    const std::vector<CassoLinkHost::TrackMeasure>  & measures,
    int                                               bitsPerTurn,
    std::vector<Byte>                               & outBytes)
{
    HRESULT  hr = S_OK;



    if (IsMeasured (format))
    {
        hr = TrackLayoutWriter::BuildWoz (sectors, TrackMeasures::ToLayouts (measures, bitsPerTurn), outBytes);
        CHR (hr);
    }
    else
    {
        hr = BlankDiskBuilder::WrapInContainer (format, NibbleImageCodec::GetTrackSizeForPath (imagePath), false, 0, sectors, outBytes);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::ReadWholeDisk
//
//  The image is written only once every track has been read, so a failed or
//  canceled read writes nothing. A WOZ is built to each track's measured
//  layout, so a title that times the turn from track to track runs from it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkDiskTransfer::ReadWholeDisk (LinkOperation & operation)
{
    HRESULT                                   hr          = S_OK;
    DiskFormat                                format      = DiskFormat::Dsk;
    std::vector<Byte>                         sectors (NibbleFormat::kImageByteSize, 0);
    std::vector<Byte>                         bytes;
    CommitPlan::Progress                      progress;
    bool                                      complete    = false;
    std::vector<CassoLinkHost::TrackMeasure>  measures;
    int                                       bitsPerTurn = 0;
    bool                                      raw         = false;
    size_t                                    before      = 0;
    size_t                                    marked      = 0;



    if (!operation.automatic && _stricmp (std::filesystem::path (operation.imagePath).extension().string().c_str(), ".d13") == 0)
    {
        hr = ReadThirteenSectorDisk (operation);
        CHR (hr);
        BAIL_OUT_IF (true, S_OK);
    }

    if (!operation.automatic)
    {
        hr = DiskSourceFormat::GetSourceFormatByExtension (operation.imagePath, format);
        CHR (hr);
    }

    if (IsMeasured (format))
    {
        hr = TimeDriveForLayout (operation.drive, bitsPerTurn);
        CHR (hr);
    }

    BeginStatus (operation, false);

    for (int track = 0; track < NibbleFormat::kTrackCount; track++)
    {
        before = operation.unreadable.size();
        marked = operation.marks.size();

        m_session.Report (operation, track * 100 / NibbleFormat::kTrackCount);
        m_session.m_host->SetProgress ((Byte) (track * 100 / NibbleFormat::kTrackCount), (Byte) ((track + 1) * 100 / NibbleFormat::kTrackCount));

        hr = m_session.CheckCanceled();
        CHR (hr);

        if (IsMeasured (format))
        {
            hr = MeasureTrack (operation.drive, track, measures);
            CHR (hr);
        }

        if (operation.verifyReads)
        {
            hr = ReadVerifiedTrack (operation.drive, track, sectors, operation.unreadable, operation.marks);
        }
        else
        {
            hr = ReadTrack (operation.drive, track, sectors, operation.unreadable, operation.autoVerify, &operation.marks);
        }

        CHR (hr);

        NoteTrack (operation, track, operation.unreadable.size() - before, operation.marks.size() - marked);
    }

    hr = m_session.CheckCanceled();
    CHR (hr);

    if (operation.status != nullptr)
    {
        operation.status->SetTitle (operation.drive, FullSendDisk::GetCatalogTitle (sectors), std::string());
    }

    if (operation.automatic)
    {
        hr = ChooseAutomatic (operation, sectors, format, measures, bitsPerTurn, raw);
        CHR (hr);

        if (raw)
        {
            hr = CaptureWholeDisk (operation);
            CHR (hr);
            BAIL_OUT_IF (true, S_OK);
        }
    }

    complete = operation.unreadable.empty() || operation.blankUnreadable;

    if (!complete)
    {
        operation.message = std::format ("There are {} sectors that could not be read, the first on track {}, sector {}.",
                                         operation.unreadable.size(), operation.unreadable[0].first, operation.unreadable[0].second);
    }

    CBREx (complete, HRESULT_FROM_WIN32 (ERROR_CRC));

    hr = BuildImage (operation.imagePath, format, sectors, measures, bitsPerTurn, bytes);
    CHR (hr);

    if (!operation.unreadable.empty() || !operation.marks.empty())
    {
        hr = AddUnreadableMeta (bytes, operation.unreadable, operation.marks);
        CHR (hr);
    }

    hr = DurableCommit::Commit (m_session.m_fileIo, operation.imagePath, bytes, m_commitTag++, CommitMode::Replace, progress);
    CHR (hr);

    EndStatus (operation, FullSendManifest::kStatusSent, bytes.size());

    hr = SaveUnreadableList (operation);
    CHRF (hr, operation.message = std::format ("The image was written, but the list of its unreadable sectors could not be saved as {}.",
                                               GetUnreadableListPath (operation.imagePath)));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::BeginStatus
//
//  The job's status has its one drive, the other one left out, and a line
//  for how the disk is read.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskTransfer::BeginStatus (LinkOperation & operation, bool isCapture)
{
    FullSendStatus  * status = operation.status.get();
    int               drive  = operation.drive;



    if (status == nullptr || (drive != 1 && drive != 2))
    {
        return;
    }

    status->Begin();
    status->SetPresent (3 - drive, false);
    status->SetActivity (isCapture ? FullSendActivity::Capturing : FullSendActivity::Sending, drive);

    if (isCapture)
    {
        //  A raw capture has no catalog read, so the drive's title is the
        //  file's name.
        status->SetTitle (drive, std::filesystem::path (operation.imagePath).stem().string(), std::string());
        status->BeginCapture (drive);
        status->AddLine (std::format ("Capturing the disk in drive {} raw, every track and the positions between them", drive), drive);
        return;
    }

    status->BeginDisk (drive, operation.verifyReads, std::span<const int>());
    status->AddLine (std::format ("Reading the disk in drive {}{}", drive, operation.verifyReads ? ", verifying every track"
                                                                        : operation.autoVerify    ? ", verifying a track with read errors"
                                                                                                  : std::string()), drive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::NoteTrack
//
//  A track's mark once its read ends, and a line for a track with sectors
//  that couldn't be read.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskTransfer::NoteTrack (LinkOperation & operation, int track, size_t newUnreadable, size_t newMarks)
{
    FullSendStatus  * status = operation.status.get();



    if (status == nullptr || (operation.drive != 1 && operation.drive != 2))
    {
        return;
    }

    status->MarkTrack (operation.drive, track, CassoLinkDiskStatus::GetTrackMark (newUnreadable, newMarks, operation.verifyReads));

    if (newUnreadable > 0)
    {
        status->AddLine (std::format ("Track {}: {} sectors couldn't be read", track, newUnreadable), operation.drive);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::EndStatus
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskTransfer::EndStatus (LinkOperation & operation, const char * manifestStatus, size_t bytes)
{
    FullSendStatus  * status = operation.status.get();
    FullSendRow       row;



    if (status == nullptr || (operation.drive != 1 && operation.drive != 2))
    {
        return;
    }

    row.file       = std::filesystem::path (operation.imagePath).filename().string();
    row.drive      = operation.drive;
    row.status     = manifestStatus;
    row.unreadable = (int) operation.unreadable.size();

    status->EndDisk (operation.drive, row, bytes);
    status->AddLine ("Saved as " + row.file, operation.drive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::IsAutomaticRaw
//
//  The same signs as Full Send's: any unreadable sector, or a condition of
//  the Copy-protected disks section.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkDiskTransfer::IsAutomaticRaw (const std::vector<Byte> & sectors, const std::vector<std::pair<int, int>> & unreadable, const FullSendProtectionChoices & choices)
{
    std::array<int, NibbleFormat::kTrackCount>  perTrack    = {};
    int                                         emptyTracks = 0;
    bool                                        isDamage    = false;
    bool                                        readSign    = choices.readErrors && !unreadable.empty();
    ProtectionSigns                             signs       = FullSendProtection::Find (sectors);



    for (const auto & [track, sector] : unreadable)
    {
        if (track >= 0 && track < NibbleFormat::kTrackCount)
        {
            perTrack[(size_t) track]++;
        }
    }

    emptyTracks = (int) std::count (perTrack.begin(), perTrack.end(), NibbleFormat::kSectorsPerTrack);
    isDamage    = !unreadable.empty()
               && std::string (FullSendDisk::AssessDamage (sectors, emptyTracks, (int) unreadable.size())) != FullSendManifest::kStatusProtected;

    //  Scattered unreadable sectors are damage, and then a missing file
    //  system or an unknown boot loader isn't a sign: a custom boot disk
    //  has both.
    if (isDamage)
    {
        signs.isUnrecognized = false;
        signs.hasOtherBoot   = false;
    }

    return perTrack[0] == NibbleFormat::kSectorsPerTrack || (choices.captureRaw && (readSign || choices.IsMet (signs)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::ChooseAutomatic
//
//  A disk with signs of copy protection is captured raw. A disk whose track
//  0 has a volume other than the one a sector image is nibblized with is a
//  WOZ built to every track's measured layout, when the choices preserve the
//  volume. Any other is .po for ProDOS and Pascal, and .dsk otherwise.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkDiskTransfer::ChooseAutomatic (LinkOperation & operation, const std::vector<Byte> & sectors, DiskFormat & outFormat, std::vector<CassoLinkHost::TrackMeasure> & outMeasures,
                                                int & outBitsPerTurn, bool & outRaw)
{
    HRESULT                                   hr        = S_OK;
    const FullSendProtectionChoices         & choices   = *operation.automatic;
    std::string                               extension = FullSendDisk::GetImageExtension (sectors, std::string());
    std::vector<CassoLinkHost::TrackMeasure>  first;
    HRESULT                                   measured  = S_OK;
    Byte                                      volume    = 0;



    //  A read that writes the unreadable sectors as zeros always makes a
    //  sector image. The Capture raw button makes a WOZ.
    outRaw = !operation.blankUnreadable && IsAutomaticRaw (sectors, operation.unreadable, choices);

    if (outRaw)
    {
        extension = ".woz";

        if (operation.status != nullptr)
        {
            operation.status->AddLine (operation.unreadable.empty() ? "The disk shows signs of copy protection, so it's captured raw"
                                                                    : "The disk has unreadable sectors, so it's captured raw", operation.drive);
        }
    }
    else if (choices.volumeWoz)
    {
        hr = TimeDriveForLayout (operation.drive, outBitsPerTurn);
        CHR (hr);

        //  A track 0 that can't be measured is left to the sector image.
        measured = MeasureTrack (operation.drive, 0, first);
        volume   = (SUCCEEDED (measured) && !first.empty()) ? first[0].volume : (Byte) 0;

        if (volume != 0 && volume != Nibblizer::GetImageVolume (sectors))
        {
            extension = ".woz";
            outFormat = DiskFormat::Woz;

            if (operation.status != nullptr)
            {
                operation.status->AddLine (std::format ("The disk uses volume {}, which a sector image can't keep, so it's saved as a WOZ", volume), operation.drive);
            }

            for (int track = 0; track < NibbleFormat::kTrackCount; track++)
            {
                hr = MeasureTrack (operation.drive, track, outMeasures);
                CHR (hr);
            }
        }
    }

    operation.imagePath += extension;

    if (!outRaw && outFormat != DiskFormat::Woz)
    {
        hr = DiskSourceFormat::GetSourceFormatByExtension (operation.imagePath, outFormat);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::SaveUnreadableList
//
//  A blank sector in an image is indistinguishable from one read as zeros, so
//  the sectors written as zeros are listed beside the image, followed by the
//  sectors a verified read recovered or found unreliable. A clean read of
//  every sector removes a list from an earlier read of the same image.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkDiskTransfer::SaveUnreadableList (const LinkOperation & operation)
{
    HRESULT               hr    = S_OK;
    std::string           path  = GetUnreadableListPath (operation.imagePath);
    std::string           text;
    CommitPlan::Progress  progress;
    bool                  stale = false;



    if (operation.unreadable.empty() && operation.marks.empty())
    {
        stale = m_session.m_fileIo.Exists (path);

        if (stale)
        {
            hr = m_session.m_fileIo.Remove (path);
            CHR (hr);
        }
    }
    else
    {
        text = FormatUnreadableList (operation.unreadable, operation.marks);

        hr = DurableCommit::Commit (m_session.m_fileIo, path, std::vector<Byte> (text.begin(), text.end()), m_commitTag++, CommitMode::Replace, progress);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::GetUnreadableListPath
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkDiskTransfer::GetUnreadableListPath (const std::string & imagePath)
{
    return imagePath + DiskCopy::kListSuffix;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::FormatUnreadableList
//
//  DOS 3.3 sector numbers whatever the image's format, as a .dsk stores its
//  sectors in that order and the link reads them by it. The sectors are
//  listed by track and sector, not in the order of the reads.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkDiskTransfer::FormatUnreadableList (const std::vector<std::pair<int, int>> & unreadable, const std::vector<SectorMark> & marks)
{
    std::string                       text   = "# Sectors that could not be read when this image was made, written as zeros.\r\n"
                                               "# Each line is a sector's track and DOS 3.3 sector, in decimal.\r\n";
    std::vector<std::pair<int, int>>  sorted = unreadable;



    std::sort (sorted.begin(), sorted.end());

    for (const auto & [track, sector] : sorted)
    {
        text += std::format ("{} {}\r\n", track, sector);
    }

    for (const SectorMark & mark : marks)
    {
        if (mark.mark != 'X')
        {
            text += std::format ("# {} {} {}\r\n", mark.mark == 'R' ? "recovered" : "unreliable", mark.track, mark.sector);
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::AddUnreadableMeta
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkDiskTransfer::AddUnreadableMeta (std::vector<Byte> & ioWoz, const std::vector<std::pair<int, int>> & unreadable, const std::vector<SectorMark> & marks)
{
    HRESULT                           hr         = S_OK;
    WozLoader::Description            woz;
    WozLoader::Edits                  edits;
    std::vector<std::pair<int, int>>  sorted     = unreadable;
    std::string                       bad;
    std::string                       unreliable;



    WozLoader::Describe (ioWoz, woz);
    BAIL_OUT_IF (!woz.isWoz, S_OK);

    std::sort (sorted.begin(), sorted.end());

    for (const auto & [track, sector] : sorted)
    {
        bad += std::format ("{}{}.{}", bad.empty() ? "" : "|", track, sector);
    }

    for (const SectorMark & mark : marks)
    {
        if (mark.mark != 'X' && mark.mark != 'R')
        {
            unreliable += std::format ("{}{}.{}", unreliable.empty() ? "" : "|", mark.track, mark.sector);
        }
    }

    edits.writeProtected     = woz.writeProtected;
    edits.bootSectorFormat   = woz.bootSectorFormat;
    edits.compatibleHardware = woz.compatibleHardware;
    edits.requiredRamK       = woz.requiredRamK;

    for (const WozLoader::MetaField & field : woz.meta)
    {
        if (field.key != DiskCopy::kUnreadableKey && field.key != DiskCopy::kUnconfirmedKey)
        {
            edits.meta.push_back (field);
        }
    }

    if (!bad.empty())
    {
        edits.meta.push_back ({ DiskCopy::kUnreadableKey, bad });
    }

    if (!unreliable.empty())
    {
        edits.meta.push_back ({ DiskCopy::kUnconfirmedKey, unreliable });
    }

    hr = WozLoader::ApplyEdits (ioWoz, edits);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::ReadBootSector
//
//  Track 0's first sector against a link boot disk's: the universal disk's,
//  or the disk made for the link's chip. That sector is the loader, the same
//  at every speed and setting, and different only where the payload loads.
//  A drive whose track 0 cannot be read has no link disk.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkDiskTransfer::ReadBootSector (LinkOperation & operation)
{
    static constexpr Byte  kBootSector[] = { 0 };
    HRESULT                hr            = S_OK;
    std::vector<Byte>      sector;
    std::vector<bool>      read;
    std::vector<Byte>      boot;
    std::vector<Byte>      universal;
    CassoLinkStatus        status;
    LinkShimOptions        options;
    bool                   matches       = false;



    options.chip = CassoLinkSession::GetLinkChip (m_session.m_settings.transport);
    options.baud = m_session.m_settings.baud;

    hr = LinkProgram::BuildBootDisk (options, boot);
    CHR (hr);

    hr = LinkProgram::BuildUniversalBootDisk (options, universal);
    CHR (hr);

    //  Only sector 0 is read: a copy-protected disk's other sectors aren't
    //  found, and the Apple searching for each one took about a minute.
    hr = m_session.m_host->ReadSectors ((Byte) operation.drive, 0, kBootSector, sector, read, status);
    CHR (hr);

    matches = !read.empty() && read[0] && sector.size() >= NibbleFormat::kSectorByteSize
           && (std::equal (boot.begin(),      boot.begin()      + NibbleFormat::kSectorByteSize, sector.begin())
            || std::equal (universal.begin(), universal.begin() + NibbleFormat::kSectorByteSize, sector.begin()));

    operation.linkDisk = matches;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::ReadTrack
//
//  A track's sixteen sectors in one request. When the drive cannot read some
//  of them, those are requested again together, and those that fail again
//  are listed and written as zeros.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkDiskTransfer::ReadTrack (int drive, int track, std::vector<Byte> & sectors, std::vector<std::pair<int, int>> & unreadable, bool autoVerify, std::vector<SectorMark> * marks)
{
    HRESULT            hr        = S_OK;
    HRESULT            disk      = S_OK;
    std::vector<Byte>  physicals;
    std::vector<Byte>  data;
    std::vector<bool>  read;
    CassoLinkStatus    status;
    bool               damaged   = false;



    for (int physical = 0; physical < NibbleFormat::kSectorsPerTrack; physical++)
    {
        physicals.push_back ((Byte) physical);
    }

    hr = m_session.m_host->ReadSectors ((Byte) drive, (Byte) track, physicals, data, read, status);
    CHR (hr);

    disk    = CassoLinkSession::FromStatusError (status.error);
    damaged = IsDamaged (status.error);

    BAIL_OUT_IF (FAILED (disk) && !damaged, disk);

    if (damaged && autoVerify && marks != nullptr)
    {
        hr = ReadVerifiedTrack (drive, track, sectors, unreadable, *marks);
        BAIL_OUT_IF (true, hr);
    }

    hr = ReadMissing (*m_session.m_host, (Byte) drive, (Byte) track, physicals, data, read, status);
    CHR (hr);

    disk = CassoLinkSession::FromStatusError (status.error);
    BAIL_OUT_IF (FAILED (disk) && !IsDamaged (status.error), disk);

    for (int physical = 0; physical < NibbleFormat::kSectorsPerTrack; physical++)
    {
        int     logical = CassoLinkSession::GetLogicalSector (physical);
        size_t  to      = (size_t) (track * NibbleFormat::kSectorsPerTrack + logical) * LinkedDisk::kSectorSize;

        if (!read[(size_t) physical])
        {
            unreadable.push_back ({ track, logical });
            continue;
        }

        std::copy_n (data.begin() + (ptrdiff_t) ((size_t) physical * LinkedDisk::kSectorSize), LinkedDisk::kSectorSize, sectors.begin() + (ptrdiff_t) to);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::ReadMissing
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkDiskTransfer::ReadMissing (CassoLinkHost & host, Byte drive, Byte track, std::span<const Byte> sectors, std::vector<Byte> & ioData, std::vector<bool> & ioRead, CassoLinkStatus & ioStatus)
{
    HRESULT              hr    = S_OK;
    std::vector<Byte>    missing;
    std::vector<size_t>  places;
    std::vector<Byte>    data;
    std::vector<bool>    read;
    size_t               found = 0;



    for (int pass = 0; pass < kRetryPasses && IsDamaged (ioStatus.error); pass++)
    {
        missing.clear();
        places.clear();

        for (size_t i = 0; i < sectors.size(); i++)
        {
            if (!ioRead[i])
            {
                missing.push_back (sectors[i]);
                places.push_back (i);
            }
        }

        BAIL_OUT_IF (missing.empty(), S_OK);

        hr = host.ReadSectors (drive, track, missing, data, read, ioStatus);
        CHR (hr);

        found = 0;

        for (size_t i = 0; i < missing.size(); i++)
        {
            if (read[i])
            {
                std::copy_n (data.begin() + (ptrdiff_t) (i * LinkedDisk::kSectorSize), LinkedDisk::kSectorSize, ioData.begin() + (ptrdiff_t) (places[i] * LinkedDisk::kSectorSize));
                ioRead[places[i]] = true;
                found++;
            }
        }

        BAIL_OUT_IF (found == 0, S_OK);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::IsDamaged
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkDiskTransfer::IsDamaged (Byte error)
{
    return error == CassoLinkHost::kErrorNotFound || error == CassoLinkHost::kErrorData;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::ReadVerifiedTrack
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkDiskTransfer::ReadVerifiedTrack (int drive, int track, std::vector<Byte> & sectors, std::vector<std::pair<int, int>> & unreadable, std::vector<SectorMark> & marks)
{
    struct Io : ITrackVerifierIo
    {
        CassoLinkHost  & host;
        Byte             drive;
        Byte             track;

        Io (CassoLinkHost & hostIn, int driveIn, int trackIn) : host (hostIn), drive ((Byte) driveIn), track ((Byte) trackIn) {}

        //  The track's first read moves the Apple's percentage across the
        //  track, and every read after it holds it at the track's end, so the
        //  percentage and the bar never step back while a track is verified.
        void  Settle() { host.SetProgress (host.GetProgressEnd(), host.GetProgressEnd()); }

        HRESULT  ReadData (std::span<const Byte> list, std::vector<Byte> & outData, std::vector<bool> & outRead) override
        {
            HRESULT          hr = S_OK;
            CassoLinkStatus  status;

            hr = host.ReadSectors (drive, track, list, outData, outRead, status);
            Settle();
            CHR (hr);

            hr = CassoLinkSession::FromStatusError (status.error);
            BAIL_OUT_IF (FAILED (hr) && !IsDamaged (status.error), hr);

            hr = ReadMissing (host, drive, track, list, outData, outRead, status);
            Settle();
            CHR (hr);

            hr = CassoLinkSession::FromStatusError (status.error);
            BAIL_OUT_IF (FAILED (hr) && !IsDamaged (status.error), hr);

            hr = S_OK;

        Error:
            return hr;
        }

        HRESULT  ReadCrcs (std::span<const Byte> list, std::vector<Word> & outCrcs, std::vector<bool> & outRead) override
        {
            CassoLinkStatus  status;
            HRESULT          hr = host.ReadCrcs (drive, track, list, outCrcs, outRead, status);

            Settle();

            return hr;
        }

        HRESULT  MoveHead() override
        {
            const Byte         first[] = { 0 };
            std::vector<Word>  crcs;
            std::vector<bool>  read;
            CassoLinkStatus    status;
            HRESULT            hr      = host.ReadCrcs (drive, (Byte) (track == 0 ? 1 : track - 1), first, crcs, read, status);

            Settle();

            return hr;
        }
    };

    HRESULT                hr = S_OK;
    Io                     io (*m_session.m_host, drive, track);
    TrackVerifier::Result  result;



    hr = TrackVerifier::Verify (io, result);
    CHR (hr);

    for (int physical = 0; physical < NibbleFormat::kSectorsPerTrack; physical++)
    {
        int     logical = CassoLinkSession::GetLogicalSector (physical);
        size_t  to      = (size_t) (track * NibbleFormat::kSectorsPerTrack + logical) * LinkedDisk::kSectorSize;

        std::copy_n (result.data.begin() + (ptrdiff_t) ((size_t) physical * LinkedDisk::kSectorSize), LinkedDisk::kSectorSize, sectors.begin() + (ptrdiff_t) to);

        switch (result.outcomes[(size_t) physical])
        {
            case TrackVerifier::Outcome::Clean:
                break;

            case TrackVerifier::Outcome::Recovered:
                marks.push_back (SectorMark { track, logical, 'R' });
                break;

            case TrackVerifier::Outcome::Unreliable:
                marks.push_back (SectorMark { track, logical, 'U' });
                break;

            case TrackVerifier::Outcome::Unreadable:
                marks.push_back (SectorMark { track, logical, 'X' });
                unreadable.push_back ({ track, logical });
                break;
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::ReadThirteenSectorDisk
//
//  As ReadWholeDisk, the image is written only once every track is read; a
//  sector that didn't decode fails the read unless it is blanked.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkDiskTransfer::ReadThirteenSectorDisk (LinkOperation & operation)
{
    HRESULT               hr       = S_OK;
    std::vector<Byte>     module;
    std::vector<Byte>     sectors;
    SectorDecodeReport    report;
    CommitPlan::Progress  progress;
    CassoLinkStatus       status;
    bool                  complete = true;



    hr = m_session.m_host->BuildThirteenSectorModule (module);
    CHR (hr);

    hr = m_session.m_host->EnsureModule (module);
    CHR (hr);

    BeginStatus (operation, false);

    hr = CassoLinkThirteenSector::ReadDisk (*m_session.m_host, (Byte) operation.drive, [this, &operation, &report] (int track)
    {
        Word    coverage = (Word) (report.GetCoverage (track) & (Word) ~ThirteenSectorCodec::kUnusedCoverage);
        size_t  missing  = (size_t) ThirteenSectorCodec::kSectorsPerTrack - (size_t) std::popcount ((unsigned) coverage);

        m_session.Report (operation, (track + 1) * 100 / ThirteenSectorCodec::kTrackCount);
        NoteTrack (operation, track, missing, 0);
    }, [this] () { return m_session.m_canceled.load(); }, sectors, report, status);
    CHR (hr);

    hr = CassoLinkSession::FromStatusError (status.error);
    CHR (hr);

    for (int track = 0; track < ThirteenSectorCodec::kTrackCount; track++)
    {
        for (int sector = 0; sector < ThirteenSectorCodec::kSectorsPerTrack; sector++)
        {
            if ((report.GetCoverage (track) & (1u << sector)) == 0)
            {
                operation.unreadable.emplace_back (track, sector);
            }
        }
    }

    complete = operation.unreadable.empty();

    if (!complete && !operation.blankUnreadable)
    {
        operation.message = std::format ("There are {} sectors that could not be read, the first on track {}, sector {}.",
                                         operation.unreadable.size(), operation.unreadable[0].first, operation.unreadable[0].second);
    }

    CBREx (complete || operation.blankUnreadable, HRESULT_FROM_WIN32 (ERROR_CRC));

    hr = DurableCommit::Commit (m_session.m_fileIo, operation.imagePath, sectors, m_commitTag++, CommitMode::Replace, progress);
    CHR (hr);

    m_session.m_sink.OnImageWritten (operation.imagePath, TextEncoding::WideToNarrow (m_session.GetModelName()));

    EndStatus (operation, FullSendManifest::kStatusSent, sectors.size());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::WriteThirteenSectorDisk
//
//  The drive's sectors and listing are dropped after, as the disk is another
//  one.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkDiskTransfer::WriteThirteenSectorDisk (LinkOperation & operation, const std::vector<Byte> & sectors)
{
    HRESULT            hr     = S_OK;
    size_t             index  = (size_t) operation.drive - 1;
    std::vector<Byte>  module;
    CassoLinkStatus    status;



    hr = m_session.m_host->BuildThirteenSectorModule (module);
    CHR (hr);

    hr = m_session.m_host->EnsureModule (module);
    CHR (hr);

    hr = CassoLinkThirteenSector::WriteDisk (*m_session.m_host, (Byte) operation.drive, sectors,
                                             [this, &operation] (int track)
                                             {
                                                 m_session.Report (operation, (track + 1) * 100 / ThirteenSectorCodec::kTrackCount);
                                                 MarkWrittenTrack (operation, track);
                                             },
                                             [this] () { return m_session.m_canceled.load(); }, status);
    CHR (hr);

    hr = CassoLinkSession::FromStatusError (status.error);
    CHR (hr);

    m_session.m_disks[index]->Clear();
    m_session.m_listings[index].reset();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::WriteRawDisk
//
//  Each track is written at its position, in order, so a half or quarter
//  track is written after the whole track before it, as a disk mastered in
//  one pass across it was. A fat track's erases and ring are written first.
//  The drive's sectors and listing are dropped after, as the disk is another
//  one.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkDiskTransfer::WriteRawDisk (LinkOperation & operation, const std::vector<Byte> & fileBytes)
{
    HRESULT                                hr             = S_OK;
    size_t                                 index          = (size_t) operation.drive - 1;
    std::vector<Byte>                      module;
    std::vector<RawWriteTrack>             tracks;
    std::vector<RawWriteSkip>              skipped;
    RawWriteFit                            fit;
    CassoLinkStatus                        status;
    int                                    tooLong        = -1;
    int                                    turn           = 0;
    Byte                                   gap            = 0;
    bool                                   canceled       = false;
    std::vector<int>                       wrapped;
    std::vector<int>                       cut;
    std::vector<RawWriteSpacing::Range>    close;
    std::string                            closeMessage;
    std::string                            variedMessage;
    std::string                            overrunMessage;
    std::string                            ringMessage;
    std::string                            fatMessage;
    RawWritePass                           pass;
    bool                                   arcsFit        = true;
    RawWriteStream                         before;
    RawWriteFit                            fitBefore;
    int                                    beforeAt       = -1;
    bool                                   aligned        = false;
    std::string                            line;
    RawWriteStream                         whole;
    RawWriteFit                            fitWhole;
    int                                    wholeAt        = -1;
    const RawWriteArcPlan                * piece          = nullptr;



    hr = RawWriteStream::GetImageTracks (fileBytes, tracks, skipped, tooLong);

    if (FAILED (hr) && tooLong >= 0)
    {
        operation.message = std::format ("Track {} is too large to write.", tooLong / 4.0);
    }

    CHR (hr);

    //  Timing the drive uses the buffers the module is loaded on, so the
    //  module is loaded after. Track 0 is formatted to time the drive.
    hr = TimeDriveForFormat (operation.drive, gap);
    CHR (hr);

    turn = TrackMeasures::GetBitsPerTurn (m_revolutionMs[index]);

    hr = m_session.m_host->BuildRawWriteModule (module);
    CHR (hr);

    hr = m_session.m_host->EnsureModule (module);
    CHR (hr);

    m_session.m_disks[index]->Clear();
    m_session.m_listings[index].reset();

    if (!skipped.empty())
    {
        m_session.m_sink.OnActivity (RawWriteStream::DescribeSkipped (skipped));
    }

    variedMessage = RawWriteStream::DescribeVariedBitRate (tracks);

    if (!variedMessage.empty())
    {
        m_session.m_sink.OnActivity (variedMessage);
    }

    overrunMessage = RawWriteStream::DescribeOverruns (tracks, (size_t) turn);

    if (!overrunMessage.empty())
    {
        m_session.m_sink.OnActivity (overrunMessage);
    }

    ringMessage = FatTrackWrite::DescribeRings (tracks);

    if (!ringMessage.empty())
    {
        m_session.m_sink.OnActivity (ringMessage);
    }

    RawWriteSpacing::Find (tracks, close);
    closeMessage = RawWriteSpacing::Describe (close);

    if (!closeMessage.empty())
    {
        m_session.m_sink.OnActivity (closeMessage);
    }

    fatMessage = FatTrackWrite::DescribeLeftOut (tracks);

    if (!fatMessage.empty())
    {
        m_session.m_sink.OnActivity (fatMessage);
    }

    for (size_t i = 0; i < tracks.size(); i++)
    {
        RawWriteTrack  & track = tracks[i];

        canceled = m_session.m_canceled.load();
        CBREx (!canceled, HRESULT_FROM_WIN32 (ERROR_CANCELLED));

        m_session.Report (operation, (int) (i * 100 / tracks.size()));

        //  Arcs of positions less than a full track apart, in one pass.
        if (track.plan != nullptr)
        {
            //  A spiral's pieces are lined up each with the one before.
            aligned = pass.TryBuildLinedUp (piece, whole, fitWhole, wholeAt, *track.plan, (size_t) turn);
            arcsFit = aligned || pass.Build (*track.plan, (size_t) turn);
            piece   = arcsFit && track.plan->pieces > 1 ? track.plan.get() : nullptr;

            m_session.m_sink.OnActivity (RawWriteArcs::DescribePlan (*track.plan) + pass.DescribePiece (*track.plan, aligned));

            if (!arcsFit || !track.plan->lost.empty())
            {
                RawWriteSpacing::AddPlan (*track.plan, close);
            }

            if (!arcsFit)
            {
                continue;
            }

            hr = m_session.m_host->WriteRawPass ((Byte) operation.drive, pass, CassoLinkHost::GetStepPercents (i, tracks.size()), status);
            CHR (hr);

            hr = CassoLinkSession::FromStatusError (status.error);
            CHR (hr);

            if (aligned && status.done == RawWritePass::kMarkerMissed)
            {
                m_session.m_sink.OnActivity (RawWritePass::DescribeMarkerMissed (pass.markerPosition));
            }

            //  Once arcs are written over the track before, it has no marker.
            if (std::ranges::find (track.plan->positions, beforeAt) != track.plan->positions.end())
            {
                beforeAt = -1;
            }

            if (std::ranges::find (track.plan->positions, wholeAt) != track.plan->positions.end())
            {
                wholeAt = -1;
            }

            continue;
        }

        if (!FatTrackWrite::FitTrack (track, (size_t) turn, fit))
        {
            if (fit.cutBytes > 0)
            {
                cut.push_back (track.position);
            }
            else
            {
                wrapped.push_back (track.position);
            }
        }

        //  A whole or half track is written at its source angle from the one
        //  written before it, after a marker read from that one.
        aligned = track.position % RawWritePass::kEvenPositions == 0
                  && !FatTrackWrite::IsBandStep (track)
                  && beforeAt >= 0
                  && std::abs (track.position - beforeAt) <= RawWritePass::kMarkerReach
                  && pass.TryBuildAligned (before, fitBefore, beforeAt, track.stream, fit, track.position, (size_t) turn);

        line = RawWriteStream::DescribeTrack (track, fit);

        if (aligned)
        {
            line += RawWritePass::DescribeLinedUp (beforeAt);
        }

        m_session.m_sink.OnActivity (line);

        if (aligned)
        {
            hr = m_session.m_host->WriteRawPass ((Byte) operation.drive, pass, CassoLinkHost::GetStepPercents (i, tracks.size()), status);
        }
        else
        {
            hr = m_session.m_host->WriteRawTrack ((Byte) operation.drive, (Byte) track.position, track.stream, CassoLinkHost::GetStepPercents (i, tracks.size()), status);
        }

        CHR (hr);

        hr = CassoLinkSession::FromStatusError (status.error);
        CHR (hr);

        if (aligned && status.done == RawWritePass::kMarkerMissed)
        {
            m_session.m_sink.OnActivity (RawWritePass::DescribeMarkerMissed (beforeAt));
        }

        if (track.fatPart == FatTrackPart::Ring)
        {
            for (int covered = track.fatFirst; covered <= track.fatLast; covered++)
            {
                MarkWrittenTrack (operation, covered);
            }
        }

        if (FatTrackWrite::IsBandStep (track))
        {
            continue;
        }

        if (track.position % RawWritePass::kEvenPositions == 0)
        {
            before    = track.stream;
            fitBefore = fit;
            beforeAt  = track.position;
        }

        if (track.position % DiskImage::kQuarterTracksPerWholeTrack == 0 && !track.isErase)
        {
            whole    = track.stream;
            fitWhole = fit;
            wholeAt  = track.position;
        }

        piece = nullptr;

        if (track.position % DiskImage::kQuarterTracksPerWholeTrack == 0)
        {
            MarkWrittenTrack (operation, track.position / DiskImage::kQuarterTracksPerWholeTrack);
        }
    }

    //  A track the image has nothing on, as past the end of a disk that uses
    //  fewer than 35 tracks, is marked so, not left as not yet written.
    if (operation.status != nullptr && (operation.drive == 1 || operation.drive == 2))
    {
        std::array<bool, FullSendDriveStatus::kTracks>  hasData = {};

        for (const RawWriteTrack & track : tracks)
        {
            for (int covered = track.fatFirst; track.fatPart == FatTrackPart::Ring && covered <= track.fatLast && covered < FullSendDriveStatus::kTracks; covered++)
            {
                hasData[(size_t) covered] = true;
            }

            if (!FatTrackWrite::IsBandStep (track) && track.position / DiskImage::kQuarterTracksPerWholeTrack < FullSendDriveStatus::kTracks)
            {
                hasData[(size_t) (track.position / DiskImage::kQuarterTracksPerWholeTrack)] = true;
            }
        }

        for (int track = 0; track < FullSendDriveStatus::kTracks; track++)
        {
            if (!hasData[(size_t) track])
            {
                operation.status->MarkTrack (operation.drive, track, FullSendTrackMark::NotInImage);
            }
        }
    }

    if (!close.empty() || !wrapped.empty() || !cut.empty())
    {
        operation.message = RawWriteSpacing::Describe (close, RawWriteStream::DescribeUnfitTracks (wrapped, cut));
    }

    if (!fatMessage.empty())
    {
        operation.message += (operation.message.empty() ? "" : " ") + fatMessage;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::WriteWholeDisk
//
//  The image is decoded first, and nothing is written if any track is not
//  standard sectors. The volume number formatted into each address field
//  is the image's own for DOS 3.3, and 254 otherwise. The drive's sectors
//  and listing are then dropped, as the disk is another one.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkDiskTransfer::WriteWholeDisk (LinkOperation & operation)
{
    HRESULT             hr       = S_OK;
    size_t              index    = (size_t) operation.drive - 1;
    std::vector<Byte>   fileBytes;
    std::vector<Byte>   sectors;
    std::vector<Byte>   data;
    std::vector<int>    badTracks;
    std::string         list;
    SectorDecodeReport  report;
    VolumeListing       listing;
    CassoLinkStatus     status;
    Byte                volume   = 254;
    Byte                gap      = 0;
    bool                standard = false;
    HRESULT             listed   = S_OK;
    int                 retried  = 0;



    CBRAEx (operation.source != nullptr, E_INVALIDARG);

    hr = operation.source->ReadImage (fileBytes);
    CHR (hr);

    if (RawWriteStream::IsRawImage (fileBytes))
    {
        BeginWriteStatus (operation);

        hr = WriteRawDisk (operation, fileBytes);
        CHR (hr);

        EndWriteStatus (operation, fileBytes.size());
        BAIL_OUT_IF (true, S_OK);
    }

    hr = VolumeImage::Load (fileBytes, operation.source->GetName(), sectors, report);
    CHR (hr);

    BeginWriteStatus (operation);

    //  The drive's title is the image's, as a read's is the disk's.
    if (operation.status != nullptr && (operation.drive == 1 || operation.drive == 2))
    {
        operation.status->SetTitle (operation.drive, FullSendDisk::GetCatalogTitle (sectors), std::string());
    }

    if (sectors.size() == ThirteenSectorCodec::kImageByteSize)
    {
        hr = WriteThirteenSectorDisk (operation, sectors);
        CHR (hr);

        EndWriteStatus (operation, sectors.size());
        BAIL_OUT_IF (true, S_OK);
    }

    for (int track = 0; track < report.GetTrackCount(); track++)
    {
        if (report.GetOutcome (track) != TrackDecodeOutcome::Complete)
        {
            badTracks.push_back (track);
            list += std::format ("{}{}", list.empty() ? "" : ", ", track);
        }
    }

    if (!badTracks.empty())
    {
        operation.message = std::format ("Tracks {} of the image are not standard sectors, so nothing was written.", list);
    }

    standard = badTracks.empty();
    CBREx (standard, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (VolumeImage::DetectFilesystem (sectors) == VolumeKind::Dos33)
    {
        listed = Dos33Volume (sectors).Enumerate (listing);

        if (SUCCEEDED (listed) && listing.hasVolumeNumber)
        {
            volume = listing.volumeNumber;
        }
    }

    m_session.m_disks[index]->Clear();
    m_session.m_listings[index].reset();

    hr = TimeDriveForFormat (operation.drive, gap);
    CHR (hr);

    for (int track = 0; track < NibbleFormat::kTrackCount; track++)
    {
        m_session.Report (operation, track * 100 / NibbleFormat::kTrackCount);
        m_session.m_host->SetProgress ((Byte) (track * 100 / NibbleFormat::kTrackCount), (Byte) ((track + 1) * 100 / NibbleFormat::kTrackCount));

        data.clear();

        for (int physical = 0; physical < NibbleFormat::kSectorsPerTrack; physical++)
        {
            auto  from = sectors.begin() + (ptrdiff_t) ((size_t) (track * NibbleFormat::kSectorsPerTrack + CassoLinkSession::GetLogicalSector (physical)) * LinkedDisk::kSectorSize);

            data.insert (data.end(), from, from + (ptrdiff_t) LinkedDisk::kSectorSize);
        }

        //  A verified write rewrites a track that doesn't read back, up to twice.
        for (int attempt = 0; attempt <= (operation.verifyWrites ? kWriteRetries : 0); attempt++)
        {
            hr = m_session.CheckCanceled();
            CHR (hr);

            hr = m_session.m_host->WriteTrack ((Byte) operation.drive, (Byte) track, volume, data, status, gap);
            CHR (hr);

            hr = CassoLinkSession::FromStatusError (status.error);

            if (status.error != CassoLinkHost::kErrorVerify && status.error != CassoLinkHost::kErrorNotFound && status.error != CassoLinkHost::kErrorData)
            {
                break;
            }

            retried += attempt == 0 ? 1 : 0;
        }

        CHR (hr);

        MarkWrittenTrack (operation, track);
    }

    if (operation.verifyWrites)
    {
        hr = CompareWrittenDisk (operation, sectors);
        CHR (hr);

        if (retried != 0)
        {
            operation.message = std::format ("The image was written and matches, but {} tracks had to be written again, so this disk may not be reliable.", retried);
        }
    }


    EndWriteStatus (operation, sectors.size());

Error:
    //  A write that failed after it began stops its time on the jobs window.
    if (FAILED (hr) && operation.status != nullptr && (operation.drive == 1 || operation.drive == 2))
    {
        operation.status->FailDisk (operation.drive);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::BeginWriteStatus
//
//  As a read's: the job's one drive and a line for the write.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskTransfer::BeginWriteStatus (LinkOperation & operation)
{
    FullSendStatus  * status = operation.status.get();
    int               drive  = operation.drive;



    if (status == nullptr || (drive != 1 && drive != 2))
    {
        return;
    }

    status->Begin();
    status->SetPresent (3 - drive, false);
    status->SetActivity (FullSendActivity::Sending, drive);
    status->BeginDisk (drive, operation.verifyWrites, std::span<const int>());
    status->SetWriting (drive);

    //  The file's name is the title until a sector image's catalog title replaces it.
    status->SetTitle (drive, std::filesystem::path (operation.imagePath).stem().string(), std::string());
    status->AddLine (std::format ("Writing {} to the disk in drive {}{}", std::filesystem::path (operation.imagePath).filename().string(), drive,
                                  operation.verifyWrites ? ", then reading it back to compare" : ""), drive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::MarkWrittenTrack
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskTransfer::MarkWrittenTrack (LinkOperation & operation, int track)
{
    if (operation.status != nullptr && (operation.drive == 1 || operation.drive == 2))
    {
        operation.status->MarkTrack (operation.drive, track, FullSendTrackMark::Read);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::EndWriteStatus
//
//  A verified write's tracks are marked verified once the disk matches.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskTransfer::EndWriteStatus (LinkOperation & operation, size_t bytes)
{
    FullSendStatus  * status = operation.status.get();
    FullSendRow       row;



    if (status == nullptr || (operation.drive != 1 && operation.drive != 2))
    {
        return;
    }

    if (operation.verifyWrites)
    {
        for (int track = 0; track < NibbleFormat::kTrackCount; track++)
        {
            status->MarkTrack (operation.drive, track, FullSendTrackMark::Verified);
        }
    }

    row.file   = std::filesystem::path (operation.imagePath).filename().string();
    row.drive  = operation.drive;
    row.status = FullSendManifest::kStatusSent;

    status->EndDisk (operation.drive, row, bytes);
    status->AddLine (operation.verifyWrites ? "Wrote the disk, and it matches the image" : "Wrote the disk", operation.drive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::CompareWrittenDisk
//
//  Reads every track back after the last is written, to catch a track damaged by
//  a later write. Only CRCs cross the link.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkDiskTransfer::CompareWrittenDisk (LinkOperation & operation, const std::vector<Byte> & sectors)
{
    HRESULT            hr        = S_OK;
    std::vector<Byte>  physicals;
    std::vector<Word>  crcs;
    std::vector<bool>  read;
    CassoLinkStatus    status;
    std::string        list;
    bool               matches   = true;



    for (int physical = 0; physical < NibbleFormat::kSectorsPerTrack; physical++)
    {
        physicals.push_back ((Byte) physical);
    }

    for (int track = 0; track < NibbleFormat::kTrackCount; track++)
    {
        bool  same = true;

        m_session.Report (operation, track * 100 / NibbleFormat::kTrackCount);
        m_session.m_host->SetProgress ((Byte) (track * 100 / NibbleFormat::kTrackCount), (Byte) ((track + 1) * 100 / NibbleFormat::kTrackCount));

        hr = m_session.CheckCanceled();
        CHR (hr);

        hr = m_session.m_host->ReadCrcs ((Byte) operation.drive, (Byte) track, physicals, crcs, read, status);
        CHR (hr);

        for (int physical = 0; physical < NibbleFormat::kSectorsPerTrack; physical++)
        {
            size_t                 from = (size_t) (track * NibbleFormat::kSectorsPerTrack + CassoLinkSession::GetLogicalSector (physical)) * LinkedDisk::kSectorSize;
            std::span<const Byte>  data (sectors.data() + from, LinkedDisk::kSectorSize);

            same = same && read[(size_t) physical] && crcs[(size_t) physical] == CassoLinkCodec::ComputeCrc (data);
        }

        if (!same)
        {
            list   += std::format ("{}{}", list.empty() ? "" : ", ", track);
            matches = false;
        }
    }

    if (!matches)
    {
        operation.message = std::format ("The disk doesn't match the image: tracks {} read back differently after the whole disk was written.", list);
    }

    CBREx (matches, HRESULT_FROM_WIN32 (ERROR_CRC));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::TimeDriveForFormat
//
//  The drive's revolution timed on track 0, and the gap after each sector
//  that fits 16 sectors in it. Track 0 is formatted first with the
//  program's gap, which fits a drive up to about 4% fast, because the
//  timing counts the bits on track 0: only a track this drive wrote in one
//  pass has exactly one turn of this drive's bits. Every caller is about to
//  overwrite the disk. A drive that cannot be timed gets the program's gap.
//
//  A revolution timed earlier this connection is reused only when it was
//  timed on a track this drive formatted. A read times the disk as it is,
//  so its revolution is the turn of whichever drive wrote track 0.
//
//  Only a drive that can be a real Apple's is timed (IsTimed).
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkDiskTransfer::TimeDriveForFormat (int drive, Byte & outGap)
{
    HRESULT          hr          = S_OK;
    CassoLinkStatus  status;
    double           revolution  = 0.0;
    size_t           index       = (size_t) drive - 1;



    outGap = 0;

    BAIL_OUT_IF (!IsTimed(), S_OK);

    revolution = m_revolutionMs[index];
    BAIL_OUT_IF (revolution > 0.0 && m_isTimedOnWrittenTrack[index], S_OK);

    revolution = 0.0;

    hr = m_session.m_host->FormatTrack ((Byte) drive, 0, 254, status);
    CHR (hr);

    hr = CassoLinkSession::FromStatusError (status.error);
    CHR (hr);

    hr = TimeDriveByCycles (drive, revolution);
    CHR (hr);

    BAIL_OUT_IF (revolution == 0.0, S_OK);

    m_revolutionMs[index]          = revolution;
    m_isTimedOnWrittenTrack[index] = true;
    m_session.m_sink.OnActivity (DescribeDriveSpeed (drive, revolution));

Error:
    outGap = (revolution > 0.0) ? CassoLinkHost::ComputeFormatGap (revolution) : 0;

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::TimeDriveForLayout
//
//  The drive is timed on track 0 once a connection, and only on a real
//  Apple. A disk being read is never formatted, so the timing counts the
//  bits of track 0 as it is, and the result is the turn of whichever drive
//  wrote it. A revolution timed for a write is reused here. A drive whose
//  track 0 has no sector 0 gets the bits of a turn at 300 rpm.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkDiskTransfer::TimeDriveForLayout (int drive, int & outBitsPerTurn)
{
    HRESULT  hr         = S_OK;
    double   revolution = 0.0;



    BAIL_OUT_IF (!IsTimed(), S_OK);

    revolution = m_revolutionMs[(size_t) drive - 1];
    BAIL_OUT_IF (revolution > 0.0, S_OK);

    hr = TimeDriveByCycles (drive, revolution);
    CHR (hr);

    BAIL_OUT_IF (revolution == 0.0, S_OK);

    m_revolutionMs[(size_t) drive - 1] = revolution;
    m_session.m_sink.OnActivity (DescribeDriveSpeed (drive, revolution));

Error:
    outBitsPerTurn = TrackMeasures::GetBitsPerTurn (revolution);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::TimeDriveByCycles
//
//  The drive's revolution counted in the Apple's cycles by the capture
//  module (CassoLinkCapture::TimeDrive), as milliseconds at the Apple's
//  clock. The PC's clock isn't used: a serial adapter can pass a byte on as
//  late as its latency timer, 16 ms on an FTDI adapter, almost 1% of a turn
//  timed over ten.
//  0 when track 0 has no marker to time it by.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkDiskTransfer::TimeDriveByCycles (int drive, double & outRevolutionMs)
{
    HRESULT            hr     = S_OK;
    std::vector<Byte>  module;
    double             cycles = 0.0;



    outRevolutionMs = 0.0;

    hr = m_session.m_host->BuildCaptureModule (module);
    CHR (hr);

    hr = CassoLinkCapture::TimeDrive (*m_session.m_host, (Byte) drive, module, cycles);
    CHR (hr);

    outRevolutionMs = cycles / TrackMeasures::kCyclesPerMs;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::MeasureTrack
//
//  A track with no sector 0, as a copy-protected disk can have, is not a
//  failure: its layout is left to TrackLayoutWriter's default.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkDiskTransfer::MeasureTrack (int drive, int track, std::vector<CassoLinkHost::TrackMeasure> & ioMeasures)
{
    HRESULT                      hr      = S_OK;
    CassoLinkHost::TrackMeasure  measure;
    CassoLinkStatus              status;



    hr = m_session.CheckCanceled();
    CHR (hr);

    hr = m_session.m_host->MeasureTrack ((Byte) drive, (Byte) track, measure, status);
    CHR (hr);

    ioMeasures.push_back (measure);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::IsTimed
//
//  Only a drive that can be a real Apple's is timed: on a serial port, a
//  modem, or a network. The time is counted in the Apple's cycles, so the
//  line's speed isn't in it. An emulated Apple's drive on the other
//  connections is left at the default.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkDiskTransfer::IsTimed() const
{
    static constexpr LinkTransport  kTimed[] = { LinkTransport::Serial, LinkTransport::WifiModem, LinkTransport::Uthernet, LinkTransport::Udp };



    return std::ranges::find (kTimed, m_session.m_settings.transport) != std::end (kTimed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskTransfer::DescribeDriveSpeed
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkDiskTransfer::DescribeDriveSpeed (int drive, double revolutionMs)
{
    double       rpm     = 60000.0 / revolutionMs;
    double       percent = (rpm - 300.0) / 3.0;
    std::string  text    = std::format ("D{} turns at {:.1f} rpm", drive, rpm);



    if (std::abs (percent) >= 0.05)
    {
        text += std::format (", {:.1f}% {}", std::abs (percent), percent < 0.0 ? "slow" : "fast");
    }

    if (std::abs (percent) > 1.5)
    {
        text += "; drives are usually set within 1.5% of 300 rpm";
    }

    return text;
}
