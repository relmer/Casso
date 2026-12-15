#include "Pch.h"

#include "CassoLink/Session/FatTrackWrite.h"
#include "CassoLink/Session/RawWriteArcs.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/TrackBitReader.h"
#include "Machines/Apple2/Common/TrackSectorDecoder.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FatTrackWrite::BuildSteps
//
//  The image's tracks between 4 and 7 are left out: the erases and the ring
//  take their place. Arcs there are left out with them, and arcs anywhere
//  else fail the build, since this experiment writes no pass of arcs.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FatTrackWrite::BuildSteps (std::span<const Byte> fileBytes, std::span<const int> rings, size_t turn, std::vector<FatTrackStep> & outSteps, std::span<const int> erases)
{
    HRESULT                     hr       = S_OK;
    std::vector<RawWriteTrack>  tracks;
    std::vector<RawWriteSkip>   skipped;
    const RawWriteStream      * ring     = nullptr;
    int                         tooLong  = -1;
    bool                        hasRings = !rings.empty();
    std::vector<int>            erased (erases.begin(), erases.end());



    outSteps.clear();
    CBRAEx (hasRings, E_INVALIDARG);

    for (int position : rings)
    {
        CBRAEx (position >= 0 && position < RawWriteStream::kWritablePositions, E_INVALIDARG);
    }

    hr = RawWriteStream::GetImageTracks (fileBytes, tracks, skipped, tooLong);
    CHR (hr);

    for (const RawWriteTrack & track : tracks)
    {
        if (track.plan == nullptr && !track.isErase && track.position == kRingTrack)
        {
            ring = &track.stream;
        }
    }

    CBREx (ring != nullptr,         HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (turn > kSeamMarginCells, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (int position = kFirstErase; erases.empty() && position <= kLastErase; position++)
    {
        erased.push_back (position);
    }

    for (int position : erased)
    {
        CBRAEx (position >= 0 && position < RawWriteStream::kWritablePositions, E_INVALIDARG);
    }

    for (int position : erased)
    {
        FatTrackStep  step;

        step.kind     = FatTrackStep::Kind::Erase;
        step.position = position;
        RawWriteStream::MakeNoFluxErase (turn, step.stream);
        step.fit.cells   = step.stream.GetCellCount();
        step.fit.written = step.fit.cells;
        step.fit.turn    = turn;
        step.fit.fits    = true;
        outSteps.push_back (std::move (step));
    }

    for (int position : rings)
    {
        FatTrackStep  step;
        bool          fits = false;

        step.kind     = FatTrackStep::Kind::Ring;
        step.position = position;
        step.stream   = *ring;

        fits = step.stream.FitToTurn (turn - kSeamMarginCells, step.fit);
        CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        outSteps.push_back (std::move (step));
    }

    for (RawWriteTrack & track : tracks)
    {
        FatTrackStep  step;
        int           first = track.position;
        int           last  = track.position;
        bool          fits  = false;

        if (track.plan != nullptr)
        {
            first = std::min (track.plan->positions.front(), track.plan->erased.front());
            last  = std::max (track.plan->positions.back(),  track.plan->erased.back());
        }

        if (first > kBelow && last < kAbove)
        {
            continue;
        }

        CBREx (track.plan == nullptr, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        step.kind     = FatTrackStep::Kind::Track;
        step.position = track.position;
        step.stream   = std::move (track.stream);

        fits = step.stream.FitToTurn (turn - kSeamMarginCells, step.fit);
        IGNORE_RETURN_VALUE (fits, false);
        outSteps.push_back (std::move (step));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FatTrackWrite::TryParsePositions
//
////////////////////////////////////////////////////////////////////////////////

bool FatTrackWrite::TryParsePositions (const std::string & text, std::vector<int> & outPositions)
{
    size_t  at = 0;



    outPositions.clear();

    while (at < text.size())
    {
        size_t  comma = std::min (text.find (',', at), text.size());
        int     value = 0;
        auto    end   = text.data() + comma;
        auto    found = std::from_chars (text.data() + at, end, value);

        if (found.ec != std::errc() || found.ptr != end)
        {
            outPositions.clear();
            return false;
        }

        outPositions.push_back (value);
        at = comma + 1;
    }

    if (!text.empty() && text.back() == ',')
    {
        outPositions.clear();
    }

    return !outPositions.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FatTrackWrite::CountSectors
//
////////////////////////////////////////////////////////////////////////////////

int FatTrackWrite::CountSectors (std::span<const Byte> nibbles)
{
    constexpr Byte  kNibbleBit = 0x80;



    std::vector<Byte>            bytes;
    TrackBitReader::TrackBits    src;
    std::array<bool, 256>        seen     = {};
    std::array<Byte, 256>        data     = {};
    SectorOutcome                outcome  = SectorOutcome::Lost;
    size_t                       bitPos   = 0;
    size_t                       field    = 0;
    size_t                       dataAt   = 0;
    Byte                         sector   = 0;
    int                          count    = 0;
    bool                         more     = !nibbles.empty();



    //  A capture clears the top bit of a nibble followed by an extra zero
    //  bit, as a sync byte is: $7F for $FF.
    for (Byte nibble : nibbles)
    {
        bytes.push_back ((Byte) (nibble | kNibbleBit));
    }

    src.bits     = &bytes;
    src.bitCount = bytes.size() * RawWriteStream::kBitsPerByte;

    while (more && bitPos < src.bitCount)
    {
        HRESULT  hr = TrackSectorDecoder::DecodeOneSector (src, bitPos, sector, data.data(), outcome, field, dataAt);

        more = SUCCEEDED (hr) && field < src.bitCount;

        if (more && outcome == SectorOutcome::Verified && sector < NibbleFormat::kSectorsPerTrack && !seen[sector])
        {
            seen[sector] = true;
            count++;
        }
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FatTrackWrite::DescribeStep
//
////////////////////////////////////////////////////////////////////////////////

std::string FatTrackWrite::DescribeStep (const FatTrackStep & step)
{
    const char  * pszKind = step.kind == FatTrackStep::Kind::Erase ? "erase with no flux"
                          : step.kind == FatTrackStep::Kind::Ring  ? "ring"
                          :                                          "track";



    return std::format ("{} at {}: {} cells for a turn of {}{}", pszKind, step.position / 4.0, step.fit.written, step.fit.turn, step.fit.fits ? "" : ", too long to fit");
}
