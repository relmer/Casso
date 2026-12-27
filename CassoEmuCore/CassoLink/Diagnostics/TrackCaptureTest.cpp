#include "Pch.h"

#include "CassoLink/Diagnostics/TrackCaptureTest.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/ResultsBytes.h"
#include "CassoLink/Session/CaptureStream.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Update/ZipArchive.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCaptureTest::IsPositionValid
//
////////////////////////////////////////////////////////////////////////////////

bool TrackCaptureTest::IsPositionValid (int position)
{
    return position >= kFirstPosition && position <= kLastPosition;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCaptureTest::BuildResults
//
//  A result with no WOZ file has the header only.
//
////////////////////////////////////////////////////////////////////////////////

void TrackCaptureTest::BuildResults (const TrackCaptureResult & result, Byte status, Byte slot, Byte drive, std::vector<Byte> & outResults)
{
    bool  hasImage = !result.woz.empty();



    outResults.assign (kResultsHeaderSize, 0);

    outResults[kOffsetTestId]   = kTestId;
    outResults[kOffsetStatus]   = status;
    outResults[kOffsetSlot]     = slot;
    outResults[kOffsetDrive]    = drive;
    outResults[kOffsetPosition] = (Byte) result.position;

    if (hasImage)
    {
        ResultsBytes::AppendWord (outResults, (uint32_t) result.nibbleCount);
        ResultsBytes::AppendWord (outResults, (uint32_t) result.bitCount);

        outResults.insert (outResults.end(), result.woz.begin(), result.woz.end());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCaptureTest::DecodeResults
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TrackCaptureTest::DecodeResults (std::span<const Byte> results, TrackCaptureResult & outResult)
{
    HRESULT  hr            = S_OK;
    size_t   countsSize    = 2 * ResultsBytes::kWordSize;
    bool     hasHeader     = results.size() >= kResultsHeaderSize;
    bool     isCapture     = hasHeader && results[kOffsetTestId] == kTestId;
    bool     isInRange     = hasHeader && IsPositionValid (results[kOffsetPosition]);
    bool     isWhole       = hasHeader && (results.size() == kResultsHeaderSize || results.size() >= kResultsHeaderSize + countsSize);



    outResult = TrackCaptureResult {};

    CBREx (isCapture, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (isInRange, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (isWhole,   HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outResult.position = results[kOffsetPosition];

    if (results.size() > kResultsHeaderSize)
    {
        outResult.nibbleCount = ResultsBytes::ReadWord (results, kResultsHeaderSize);
        outResult.bitCount    = ResultsBytes::ReadWord (results, kResultsHeaderSize + ResultsBytes::kWordSize);

        outResult.woz.assign (results.begin() + (std::ptrdiff_t) (kResultsHeaderSize + countsSize), results.end());
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCaptureTest::BuildWoz
//
//  The revolution's bits are the image's only track, and the TMAP maps the
//  position to it. The header's CRC covers everything after the header.
//  ERROR_INVALID_PARAMETER for a position outside 0 to 139.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TrackCaptureTest::BuildWoz (int position, std::span<const Byte> raw, TrackCaptureResult & outResult)
{
    HRESULT               hr        = S_OK;
    bool                  isValid   = IsPositionValid (position);
    bool                  hasRepeat = false;
    size_t                start     = 0;
    size_t                length    = 0;
    DiskImage             image;
    std::vector<uint8_t>  bits;
    std::vector<Byte>   * packed    = nullptr;
    uint32_t              crc       = 0;



    outResult = {};

    CBREx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_PARAMETER));

    hasRepeat = CaptureStream::FindRevolution (raw, length) || CaptureStream::FindUnevenRevolution (raw, start, length);
    CBREx (hasRepeat, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    CaptureStream::BuildRevolution (raw.subspan (start), length, bits);

    image.ClearQuarterTrackMap();
    image.EnsureTrackSlots (1);
    image.ResizeTrack (0, bits.size());

    packed = &image.GetTrackBitsForWrite (0);

    std::fill (packed->begin(), packed->end(), (Byte) 0);

    for (size_t bit = 0; bit < bits.size(); bit++)
    {
        (*packed)[bit / s_kByteBits] |= (Byte) (bits[bit] << (s_kByteBits - 1 - (int) (bit % s_kByteBits)));
    }

    image.SetQuarterTrackSlot (position, 0);

    hr = WozLoader::Serialize (image, outResult.woz);
    CHR (hr);

    crc = ZipArchive::ComputeCrc32 (std::span<const Byte> (outResult.woz).subspan (s_kWozHeaderBytes));

    for (size_t at = 0; at < sizeof (crc); at++)
    {
        outResult.woz[s_kWozCrcOffset + at] = (Byte) (crc >> (s_kByteBits * at));
    }

    outResult.position    = position;
    outResult.nibbleCount = length;
    outResult.bitCount    = bits.size();

Error:
    if (FAILED (hr))
    {
        outResult = {};
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCaptureTest::GetCaptureResult
//
//  A failed call returns its HRESULT. A Status with an error is
//  ERROR_READ_FAULT, with no WOZ built from the bytes.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TrackCaptureTest::GetCaptureResult (HRESULT captureResult, const CassoLinkStatus & status, int position, std::span<const Byte> raw, TrackCaptureResult & outResult)
{
    HRESULT  hr      = captureResult;
    bool     isClean = status.error == 0;



    outResult = {};

    CHR (hr);

    CBREx (isClean, HRESULT_FROM_WIN32 (ERROR_READ_FAULT));

    hr = BuildWoz (position, raw, outResult);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCaptureTest::Capture
//
//  A read in which no revolution repeats is read again, up to kReads times.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TrackCaptureTest::Capture (CassoLinkHost & host, Byte drive, int position, TrackCaptureResult & outResult)
{
    HRESULT            hr      = S_OK;
    bool               isValid = IsPositionValid (position);
    HRESULT            readHr  = S_OK;
    std::vector<Byte>  module;
    std::vector<Byte>  raw;
    CassoLinkStatus    status;
    CaptureTiming      timing;



    outResult = {};

    CBREx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_PARAMETER));

    hr = host.BuildCaptureModule (module);
    CHR (hr);

    hr = host.EnsureModule (module);
    CHR (hr);

    for (int read = 0; read < kReads; read++)
    {
        readHr = host.CaptureQuarterTrack (drive, (Byte) position, CassoLinkHost::kRecalibrate, 0, 100, CassoLinkHost::kNoSync, {}, raw, status, timing);

        hr = GetCaptureResult (readHr, status, position, raw, outResult);

        if (hr != HRESULT_FROM_WIN32 (ERROR_INVALID_DATA))
        {
            break;
        }
    }

    CHR (hr);

Error:
    return hr;
}
