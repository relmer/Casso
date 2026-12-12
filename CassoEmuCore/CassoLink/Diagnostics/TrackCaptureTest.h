#pragma once

#include "Pch.h"





class CassoLinkHost;
struct CassoLinkStatus;





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCaptureResult
//
//  One captured quarter-track position as a version 2 WOZ file: the position,
//  the file's bytes, the bytes of the revolution, and its bits.
//
////////////////////////////////////////////////////////////////////////////////

struct TrackCaptureResult
{
    int                position    = 0;
    std::vector<Byte>  woz;
    size_t             nibbleCount = 0;
    size_t             bitCount    = 0;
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
//  Capture is the host-facing call. IsPositionValid, BuildWoz and
//  GetCaptureResult are the parts that run without a host.
//
////////////////////////////////////////////////////////////////////////////////

class TrackCaptureTest
{
public:
    static constexpr int  kFirstPosition = 0;
    static constexpr int  kLastPosition  = 139;

    static bool     IsPositionValid   (int position);

    //  Moves the arm to track 0 first, loads the capture module when it
    //  isn't loaded, and reads the position.
    static HRESULT  Capture           (CassoLinkHost & host, Byte drive, int position, TrackCaptureResult & outResult);

    //  The outcome of a CaptureQuarterTrack call: its HRESULT, then its
    //  Status's error, then the WOZ built from its bytes.
    static HRESULT  GetCaptureResult  (HRESULT captureResult, const CassoLinkStatus & status, int position, std::span<const Byte> raw, TrackCaptureResult & outResult);

    //  ERROR_INVALID_DATA for a read in which no revolution repeats, as an
    //  unformatted track or an empty drive reads.
    static HRESULT  BuildWoz          (int position, std::span<const Byte> raw, TrackCaptureResult & outResult);

private:
    static constexpr size_t  s_kWozHeaderBytes = 12;
    static constexpr size_t  s_kWozCrcOffset   = 8;
    static constexpr int     s_kByteBits       = 8;
};
