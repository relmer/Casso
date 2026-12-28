#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "CassoLink/Diagnostics/SectorRecovery.h"
#include "CassoLink/Diagnostics/TrackAngles.h"

class IDiskRecoveryLink;
struct CassoLinkPacket;
struct CassoLinkStatus;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskSectorReader
//
//  One read of a range of tracks by the disk scan module (CMDDSREAD), decoded.
//  Read is on the link's thread, and so are its callbacks: `onPage` for each
//  sector's data as it arrives, and `onTrack` for each read of a track, after
//  its pages.
//
//  A page has only the low four bits of its track. The track `onPage` gets is
//  the first with those bits from the last one read on, which is right in
//  the first pass. A retry can move the arm further than that, so the pages
//  `onTrack` gets have the track the module reports.
//
////////////////////////////////////////////////////////////////////////////////

class DiskSectorReader
{
public:
    static constexpr int     kSectorsPerTrack  = NibbleFormat::kSectorsPerTrack;

    //  CMDDSTRACK's payload: the track, its 16 results, the retry, and the
    //  angle from the track before.
    static constexpr size_t  kTrackPayloadSize = 1 + kSectorsPerTrack + 1 + TrackAngle::kEncodedSize;

    //  A sector's result.
    static constexpr Byte    kResultRead       = 0;
    static constexpr Byte    kResultNoAddress  = 1;    // no address field for the sector on its track
    static constexpr Byte    kResultNoData     = 4;    // a good address field with no data field after it
    static constexpr Byte    kResultNotRead    = 0xFF;

    struct Request
    {
        Byte  drive      = 1;
        int   firstTrack = 0;
        int   lastTrack  = NibbleFormat::kTrackCount - 1;
        int   retries    = 0;
    };

    struct Page
    {
        int                         track  = 0;
        int                         sector = 0;
        SectorRecovery::SectorData  data   = {};
    };

    struct TrackRead
    {
        int                                 track   = 0;
        int                                 retry   = 0;
        std::array<Byte, kSectorsPerTrack>  results = {};
        TrackAngle                          angle;
        SectorPitch                         pitch;
        std::vector<Page>                   pages;
    };

    //  How a read ended. status is Running for one that read the range, and
    //  NoDisk or NoDrive for one that couldn't start.
    struct Outcome
    {
        bool              isCanceled = false;
        DiagnosticStatus  status     = DiagnosticStatus::Running;
    };

    using PageFn  = std::function<void (const Page & page)>;
    using TrackFn = std::function<void (const TrackRead & read)>;
    using StopFn  = std::function<bool()>;

    static HRESULT  Read      (IDiskRecoveryLink & link, const Request & request, const StopFn & isStopRequested, const PageFn & onPage, const TrackFn & onTrack, Outcome & outOutcome);

    //  No nibble from the drive is no disk. ERROR_READ_FAULT for an error that
    //  is neither that nor a missing drive.
    static HRESULT  GetStatus (const CassoLinkStatus & status, DiagnosticStatus & outStatus);

private:
    static constexpr int     kTrackBits  = 4;
    static constexpr Byte    kNibbleMask = 0x0F;
    static constexpr size_t  kPageSize   = 256;
    static constexpr size_t  kCrcBytes   = 2;

    static bool     TryDecodePage (std::span<const Byte> payload, int lowestTrack, Page & outPage);
    static HRESULT  DecodeTrack   (std::span<const Byte> payload, const Request & request, TrackRead & ioRead);
};

