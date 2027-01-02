#include "Pch.h"

#include "CassoLink/Diagnostics/DiskSectorReader.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/IDiskRecoveryLink.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskSectorReader::Read
//
//  A stop is sent to the Apple from a reply, on this thread, while the module
//  is running, so no other thread sends Cancel to an Apple that has gone on to
//  its next request.
//
//  A page that fails its CRC is dropped.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskSectorReader::Read (IDiskRecoveryLink & link, const Request & request, const StopFn & isStopRequested, const PageFn & onPage, const TrackFn & onTrack, Outcome & outOutcome)
{
    HRESULT          hr        = S_OK;
    HRESULT          hrReply   = S_OK;
    const Byte       bytes[]   = { request.drive, (Byte) request.firstTrack, (Byte) request.lastTrack, (Byte) request.retries };
    int              lowest    = request.firstTrack;
    TrackRead        read;
    CassoLinkStatus  status;
    bool             isStopped = false;



    outOutcome = Outcome();

    hr = link.ReadDiskSectors (bytes, [&] (const CassoLinkPacket & packet)
    {
        bool  isTrack = packet.command == CassoLinkCodec::kDiskScanTrack;
        bool  isPage  = packet.command == CassoLinkCodec::kDriveTestPage;
        Page  page;

        if (FAILED (hrReply))
        {
            return;
        }

        if (isPage && TryDecodePage (packet.payload, lowest, page))
        {
            read.pages.push_back (page);

            if (onPage)
            {
                onPage (page);
            }
        }
        else if (isTrack)
        {
            hrReply = DecodeTrack (packet.payload, request, read);

            if (SUCCEEDED (hrReply))
            {
                //  The second pass starts again at the first track.
                lowest = read.track == request.lastTrack && read.retry == 0 ? request.firstTrack : read.track;

                onTrack (read);
            }

            read.pages.clear();
        }
        else if (!isPage)
        {
            hrReply = HRESULT_FROM_WIN32 (ERROR_INVALID_DATA);
        }

        if (isTrack && !outOutcome.isCanceled && (isStopRequested() || FAILED (hrReply)))
        {
            HRESULT  hrCancel = link.CancelDiskRead();

            outOutcome.isCanceled = true;
            hrReply               = SUCCEEDED (hrReply) ? hrCancel : hrReply;
        }
    }, status);

    //  A stop between the request and the Apple's start is canceled by the
    //  host, before anything was read.
    isStopped             = isStopRequested();
    outOutcome.isCanceled = outOutcome.isCanceled || isStopped;
    BAIL_OUT_IF (isStopped && hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED), S_OK);
    CHR (hr);

    hr = hrReply;
    CHR (hr);

    hr = GetStatus (status, outOutcome.status);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskSectorReader::GetStatus
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskSectorReader::GetStatus (const CassoLinkStatus & status, DiagnosticStatus & outStatus)
{
    HRESULT  hr       = S_OK;
    bool     isNoDisk = status.error == CassoLinkHost::kErrorNotFound;
    bool     isNoUnit = status.error == CassoLinkHost::kErrorDrive;
    bool     isClean  = status.error == CassoLinkHost::kErrorNone;



    if (isNoDisk)
    {
        outStatus = DiagnosticStatus::NoDisk;
    }
    else if (isNoUnit)
    {
        outStatus = DiagnosticStatus::NoDrive;
    }

    CBREx (isClean || isNoDisk || isNoUnit, HRESULT_FROM_WIN32 (ERROR_READ_FAULT));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskSectorReader::TryDecodePage
//
//  The sequence number, 256 bytes, and their CRC, low byte first. The
//  sequence number's high four bits are the track's low four.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskSectorReader::TryDecodePage (std::span<const Byte> payload, int lowestTrack, Page & outPage)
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
        outPage.track  = lowestTrack + (((payload[0] >> kTrackBits) - lowestTrack) & kNibbleMask);
        outPage.sector = payload[0] & kNibbleMask;
        isGood         = outPage.track < NibbleFormat::kTrackCount;

        std::copy (bytes.begin(), bytes.end(), outPage.data.begin());
    }

    return isGood;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskSectorReader::DecodeTrack
//
//  The pages that aren't from the track are dropped from ioRead.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskSectorReader::DecodeTrack (std::span<const Byte> payload, const Request & request, TrackRead & ioRead)
{
    HRESULT  hr      = S_OK;
    bool     isWhole = payload.size() == kTrackPayloadSize;
    bool     isKnown = false;



    CBREx (isWhole, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    ioRead.track = payload[0];
    ioRead.retry = payload[1 + kSectorsPerTrack];
    ioRead.angle = TrackAngle::Decode (payload.subspan (2 + kSectorsPerTrack));

    std::copy_n (payload.begin() + 1, kSectorsPerTrack, ioRead.results.begin());

    isKnown = ioRead.track >= request.firstTrack && ioRead.track <= request.lastTrack;
    CBREx (isKnown, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    //  The first track has no track before it, and has the sector spacing.
    if (ioRead.track == request.firstTrack)
    {
        ioRead.pitch = SectorPitch::Decode (payload.subspan (2 + kSectorsPerTrack));
        ioRead.angle = TrackAngle();
    }

    std::erase_if (ioRead.pages, [&ioRead] (const Page & each) { return (each.track & kNibbleMask) != (ioRead.track & kNibbleMask); });

    for (Page & page : ioRead.pages)
    {
        page.track = ioRead.track;
    }

Error:
    return hr;
}





