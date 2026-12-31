#include "Pch.h"

#include "CassoLink/Diagnostics/TrackCaptureTest.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/ResultsBytes.h"
#include "CassoLink/Diagnostics/SectorRecovery.h"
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
        outResults[kOffsetReads]   = (Byte) (result.readCount | (result.matchCount << kMatchShift));
        outResults[kOffsetSeconds] = (Byte) (std::min) (result.seconds, 255);
        outResults[kOffsetSectors] = (Byte) (result.goodSectors | (result.hasSectors ? kHasSectors : 0));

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
        outResult.readCount   = results[kOffsetReads] & kReadMask;
        outResult.matchCount  = results[kOffsetReads] >> kMatchShift;
        outResult.seconds     = results[kOffsetSeconds];
        outResult.hasSectors  = (results[kOffsetSectors] & kHasSectors) != 0;
        outResult.goodSectors = results[kOffsetSectors] & kSectorMask;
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
    size_t                length    = 0;
    std::span<const Byte> turn;
    DiskImage             image;
    std::vector<uint8_t>  bits;
    std::vector<Byte>   * packed    = nullptr;
    uint32_t              crc       = 0;



    outResult = {};

    CBREx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_PARAMETER));

    hasRepeat = FindTurn (raw, turn);
    CBREx (hasRepeat, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    length = turn.size();

    CaptureStream::BuildRevolution (raw.subspan ((size_t) (turn.data() - raw.data())), length, bits);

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
//  TrackCaptureTest::FindTurn
//
//  The bytes of one revolution in a read.
//
////////////////////////////////////////////////////////////////////////////////

bool TrackCaptureTest::FindTurn (std::span<const Byte> raw, std::span<const Byte> & outTurn)
{
    size_t  start    = 0;
    size_t  length   = 0;
    bool    hasFound = CaptureStream::FindRevolution (raw, length) || CaptureStream::FindUnevenRevolution (raw, start, length);



    outTurn = hasFound ? raw.subspan (start, length) : std::span<const Byte>();

    return hasFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCaptureTest::CountSectors
//
//  A position between tracks has the sectors of the nearest one.
//
////////////////////////////////////////////////////////////////////////////////

void TrackCaptureTest::CountSectors (std::span<const Byte> raw, TrackCaptureResult & ioResult)
{
    std::vector<CapturedField>  fields;
    SectorRecovery::SectorData  data;
    std::bitset<32>             good;
    int                         track  = (ioResult.position + 1) / kPositionsPerTrack;



    SectorRecovery::FindFields (raw, track, fields);

    for (const CapturedField & field : fields)
    {
        if (SectorRecovery::TryDecode (field.nibbles, data))
        {
            good.set ((size_t) field.sector);
        }
    }

    ioResult.hasSectors  = !fields.empty();
    ioResult.goodSectors = (int) good.count();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCaptureTest::ChooseRead
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TrackCaptureTest::ChooseRead (int position, const std::vector<std::vector<Byte>> & reads, TrackCaptureResult & outResult)
{
    HRESULT                             hr      = HRESULT_FROM_WIN32 (ERROR_INVALID_DATA);
    std::vector<std::span<const Byte>>  turns (reads.size());
    size_t                              best    = 0;
    int                                 most    = 0;



    outResult = {};

    for (size_t read = 0; read < reads.size(); read++)
    {
        FindTurn (reads[read], turns[read]);
    }

    for (size_t read = 0; read < reads.size(); read++)
    {
        int  matches = turns[read].empty() ? 0 : 1;

        for (size_t other = 0; other < reads.size() && matches > 0; other++)
        {
            matches += other != read && CaptureStream::IsSameRevolution (turns[read], turns[other]) ? 1 : 0;
        }

        if (matches > most)
        {
            most = matches;
            best = read;
        }
    }

    if (most > 0)
    {
        hr = BuildWoz (position, reads[best], outResult);
    }

    CHR (hr);

    outResult.readCount  = (int) reads.size();
    outResult.matchCount = most;

    CountSectors (reads[best], outResult);

Error:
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
//  A read that fails ends the capture, except for one in which no revolution
//  repeats.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TrackCaptureTest::Capture (CassoLinkHost & host, Byte drive, int position, TrackCaptureResult & outResult)
{
    HRESULT                         hr      = S_OK;
    bool                            isValid = IsPositionValid (position);
    HRESULT                         readHr  = S_OK;
    std::vector<Byte>               module;
    std::vector<Byte>               raw;
    CassoLinkStatus                 status;
    CaptureTiming                   timing;
    TrackCaptureResult              one;
    ULONGLONG                       startMs = GetTickCount64();
    std::vector<std::vector<Byte>>  reads;



    outResult = {};

    CBREx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_PARAMETER));

    hr = host.BuildCaptureModule (module);
    CHR (hr);

    hr = host.EnsureModule (module);
    CHR (hr);

    for (int read = 0; read < kReads; read++)
    {
        readHr = host.CaptureQuarterTrack (drive, (Byte) position, CassoLinkHost::kRecalibrate, 0, 100, CassoLinkHost::kNoSync, {}, raw, status, timing);

        hr = GetCaptureResult (readHr, status, position, raw, one);

        if (hr == HRESULT_FROM_WIN32 (ERROR_INVALID_DATA))
        {
            hr = S_OK;
        }

        CHR (hr);

        reads.push_back (raw);
    }

    hr = ChooseRead (position, reads, outResult);
    CHR (hr);

    outResult.seconds = (int) ((GetTickCount64() - startMs + 500) / 1000);

Error:
    return hr;
}
