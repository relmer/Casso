#pragma once

#include "Pch.h"





class CassoLinkHost;
struct CassoLinkStatus;





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCaptureResult
//
//  One captured quarter-track position as a version 2 WOZ file: the position,
//  the file's bytes, the bytes of the revolution, and its bits. readCount is
//  how many times the track was read, and matchCount how many of those reads
//  were the same as this one, with itself. goodSectors counts the sectors that
//  pass their checksum, when the track has standard ones. A capture saved
//  before these were added has no reads.
//
////////////////////////////////////////////////////////////////////////////////

struct TrackCaptureResult
{
    int                position    = 0;
    std::vector<Byte>  woz;
    size_t             nibbleCount = 0;
    size_t             bitCount    = 0;
    int                readCount   = 0;
    int                matchCount  = 0;
    int                seconds     = 0;
    bool               hasSectors  = false;
    int                goodSectors = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCaptureTest
//
//  The raw track capture. It runs the capture module (CMDCAPTURE) at one
//  quarter-track position, 0 to 139, finds the revolution in the read, and
//  saves it as the only track of a WOZ 2 image. The TMAP entry for the
//  position is that track, and every other entry is unmapped.
//
//  Capture is the host-facing call. IsPositionValid, BuildWoz, ChooseRead
//  and GetCaptureResult are the parts that run without a host.
//
////////////////////////////////////////////////////////////////////////////////

class TrackCaptureTest
{
public:
    static constexpr int   kFirstPosition = 0;
    static constexpr int   kLastPosition  = 139;
    static constexpr int   kReads         = 3;

    //  The id a saved capture's results area has. No Apple module sends it.
    static constexpr Byte  kTestId        = 8;

    static bool     IsPositionValid   (int position);

    //  Loads the capture module when it isn't loaded, and reads the position
    //  kReads times, with the arm moved to track 0 before each.
    static HRESULT  Capture           (CassoLinkHost & host, Byte drive, int position, TrackCaptureResult & outResult);

    //  The outcome of a CaptureQuarterTrack call: its HRESULT, then its
    //  Status's error, then the WOZ built from its bytes.
    static HRESULT  GetCaptureResult  (HRESULT captureResult, const CassoLinkStatus & status, int position, std::span<const Byte> raw, TrackCaptureResult & outResult);

    //  ERROR_INVALID_DATA for a read in which no revolution repeats, as an
    //  unformatted track or an empty drive reads.
    static HRESULT  BuildWoz          (int position, std::span<const Byte> raw, TrackCaptureResult & outResult);

    //  The WOZ of the read that the most reads are the same as, with how many
    //  there are and the sectors that pass. ERROR_INVALID_DATA when no read has
    //  a revolution that repeats.
    static HRESULT  ChooseRead        (int position, const std::vector<std::vector<Byte>> & reads, TrackCaptureResult & outResult);

    //  The results area of a saved capture: a header laid out as the
    //  diagnostic modules' is, with the status, slot, drive, and position, and
    //  the reads and matches, the seconds, and the sectors in a byte each,
    //  then the nibble count and the bit count as 32-bit words, then the WOZ
    //  file. A capture that failed has no WOZ file and no counts.
    static constexpr size_t  kResultsHeaderSize = 8;

    static void     BuildResults      (const TrackCaptureResult & result, Byte status, Byte slot, Byte drive, std::vector<Byte> & outResults);

    //  ERROR_INVALID_DATA for an area that has no header, is another test's,
    //  has a position outside 0 to 139, or ends in part of the counts.
    static HRESULT  DecodeResults     (std::span<const Byte> results, TrackCaptureResult & outResult);

private:
    static bool     FindTurn          (std::span<const Byte> raw, std::span<const Byte> & outTurn);
    static void     CountSectors      (std::span<const Byte> raw, TrackCaptureResult & ioResult);

    static constexpr size_t  kOffsetTestId      = 0;
    static constexpr size_t  kOffsetStatus      = 1;
    static constexpr size_t  kOffsetSlot        = 2;
    static constexpr size_t  kOffsetDrive       = 3;
    static constexpr size_t  kOffsetPosition    = 4;
    static constexpr size_t  kOffsetReads       = 5;
    static constexpr size_t  kOffsetSeconds     = 6;
    static constexpr size_t  kOffsetSectors     = 7;
    static constexpr int     kMatchShift        = 4;
    static constexpr Byte    kReadMask          = 0x0F;
    static constexpr Byte    kHasSectors        = 0x80;
    static constexpr Byte    kSectorMask        = 0x1F;
    static constexpr int     kPositionsPerTrack = 4;
    static constexpr size_t  s_kWozHeaderBytes  = 12;
    static constexpr size_t  s_kWozCrcOffset    = 8;
    static constexpr int     s_kByteBits        = 8;
};
