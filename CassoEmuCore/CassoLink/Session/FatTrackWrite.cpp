#include "Pch.h"

#include "CassoLink/Session/FatTrackWrite.h"
#include "CassoLink/Session/RawWriteArcs.h"
#include "Devices/Disk/DiskImage.h"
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
    DiskImage                   image;
    std::vector<RawWriteTrack>  tracks;
    std::vector<RawWriteTrack>  band;
    std::vector<RawWriteSkip>   skipped;
    const RawWriteTrack       * ring     = nullptr;
    int                         tooLong  = -1;
    bool                        hasRings = !rings.empty();
    std::vector<int>            erased (erases.begin(), erases.end());



    outSteps.clear();
    CBRAEx (hasRings, E_INVALIDARG);

    for (int position : rings)
    {
        CBRAEx (position >= 0 && position < RawWriteStream::kWritablePositions, E_INVALIDARG);
    }

    hr = RawWriteStream::ListImageTracks (fileBytes, image, tracks, skipped, tooLong);
    CHR (hr);

    for (const RawWriteTrack & track : tracks)
    {
        if (track.plan == nullptr && !track.isErase && track.position == kRingTrack)
        {
            ring = &track;
        }
    }

    CBREx (ring != nullptr, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (erases.empty())
    {
        ListErases (kRingTrack, kTopTrack, erased);
    }

    for (int position : erased)
    {
        CBRAEx (position >= 0 && position < RawWriteStream::kWritablePositions, E_INVALIDARG);
    }

    AddBandSteps (*ring, erased, rings, band);

    for (RawWriteTrack & part : band)
    {
        FatTrackStep  step;
        bool          fits = FitTrack (part, turn, step.fit);

        CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        step.kind     = part.fatPart == FatTrackPart::Erase ? FatTrackStep::Kind::Erase : FatTrackStep::Kind::Ring;
        step.position = part.position;
        step.stream   = std::move (part.stream);
        outSteps.push_back (std::move (step));
    }

    for (RawWriteTrack & track : tracks)
    {
        FatTrackStep  step;
        int           first = 0;
        int           last  = 0;
        bool          fits  = false;

        GetReach (track, first, last);

        if (first > kBelow && last < kAbove)
        {
            continue;
        }

        CBREx (track.plan == nullptr, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        step.kind     = FatTrackStep::Kind::Track;
        step.position = track.position;
        step.stream   = std::move (track.stream);

        fits = step.stream.FitToTurn (turn, step.fit);
        IGNORE_RETURN_VALUE (fits, false);
        outSteps.push_back (std::move (step));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FatTrackWrite::PlanImage
//
////////////////////////////////////////////////////////////////////////////////

void FatTrackWrite::PlanImage (const DiskImage & image, std::vector<RawWriteTrack> & ioTracks)
{
    std::vector<Band>           bands;
    std::vector<RawWriteTrack>  steps;



    FindBands (image, bands);

    for (const Band & band : bands)
    {
        int   first  = band.first * kFullTrack;
        int   last   = band.last  * kFullTrack;
        auto  isIn   = [first, last] (const RawWriteTrack & track) { return track.position >= first && track.position <= last; };
        auto  marked = std::ranges::find_if (ioTracks, isIn);
        int   best   = 0;

        if (CanWriteAsRing (band, ioTracks))
        {
            const int         ring[] = { (first + last) / 2 };
            std::vector<int>  erases;
            RawWriteTrack     source = *marked;

            for (const RawWriteTrack & track : ioTracks)
            {
                int  good = isIn (track) ? CountSectors (track.stream.values) : 0;

                if (good > best)
                {
                    source = track;
                    best   = good;
                }
            }

            source.fatFirst = band.first;
            source.fatLast  = band.last;

            ListErases   (first, last, erases);
            AddBandSteps (source, erases, ring, steps);
            std::erase_if (ioTracks, isIn);
        }
        else if (band.last - band.first + 1 > kRingTracks && !ioTracks.empty())
        {
            //  Arcs in the band can start below it.
            marked = marked == ioTracks.end() ? ioTracks.begin() : marked;

            marked->fatPart  = FatTrackPart::LeftOut;
            marked->fatFirst = band.first;
            marked->fatLast  = band.last;
        }
    }

    ioTracks.insert (ioTracks.begin(), std::make_move_iterator (steps.begin()), std::make_move_iterator (steps.end()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  FatTrackWrite::ListErases
//
//  The erases are a half track apart, from a half track below the first whole
//  track to a half track above the last. After a write at an odd quarter
//  track, the arm is between two phases.
//
////////////////////////////////////////////////////////////////////////////////

void FatTrackWrite::ListErases (int first, int last, std::vector<int> & outErases)
{
    outErases.clear();

    for (int position = first - kHalfTrack; position <= last + kHalfTrack; position += kHalfTrack)
    {
        if (position >= 0 && position < RawWriteStream::kWritablePositions)
        {
            outErases.push_back (position);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FatTrackWrite::FindBands
//
//  A stream with no address field isn't a fat track: blank tracks of an image
//  can all be one stream. A position with no data ends a band, since a fat
//  track reads at each one.
//
////////////////////////////////////////////////////////////////////////////////

void FatTrackWrite::FindBands (const DiskImage & image, std::vector<Band> & outBands)
{
    int  position = 0;



    outBands.clear();

    while (position < RawWriteStream::kWritablePositions)
    {
        int                        slot    = image.ResolveQuarterTrack (position);
        int                        end     = FindEnd (image, position);
        Band                       band;
        RawWriteStream             stream;
        std::vector<AddressField>  fields;
        bool                       varied  = false;
        bool                       isTrack = slot >= 0 && RawWriteStream::TryFromSlot (image, slot, stream, varied);

        if (isTrack)
        {
            ListAddressFields (stream, fields);
            isTrack = !fields.empty();
        }

        while (isTrack && end < RawWriteStream::kWritablePositions && IsSameTrack (image, stream, end))
        {
            end = FindEnd (image, end);
        }

        band.first = (position + kFullTrack - 1) / kFullTrack;
        band.last  = (end - 1) / kFullTrack;

        if (isTrack && band.last > band.first)
        {
            outBands.push_back (band);
        }

        position = end;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FatTrackWrite::FindEnd
//
////////////////////////////////////////////////////////////////////////////////

int FatTrackWrite::FindEnd (const DiskImage & image, int position)
{
    int  slot = image.ResolveQuarterTrack (position);
    int  end  = position + 1;



    while (end < RawWriteStream::kWritablePositions && image.ResolveQuarterTrack (end) == slot)
    {
        end++;
    }

    return end;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FatTrackWrite::IsSameTrack
//
//  The address fields are compared as well as the data, since tracks with
//  empty sectors can all have the same data.
//
////////////////////////////////////////////////////////////////////////////////

bool FatTrackWrite::IsSameTrack (const DiskImage & image, const RawWriteStream & stream, int position)
{
    RawWriteStream  other;
    int             slot   = image.ResolveQuarterTrack (position);
    bool            varied = false;



    return slot >= 0
           && RawWriteStream::TryFromSlot (image, slot, other, varied)
           && HasSameFields (stream, other)
           && HasSameFields (other, stream)
           && !RawWriteStream::HasOtherData (stream, &other, nullptr)
           && !RawWriteStream::HasOtherData (other, &stream, nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FatTrackWrite::HasSameFields
//
//  Whether most of a stream's address fields are in the other. A damaged
//  sector can have its address field misread.
//
////////////////////////////////////////////////////////////////////////////////

bool FatTrackWrite::HasSameFields (const RawWriteStream & stream, const RawWriteStream & other)
{
    std::vector<AddressField>  fields;
    std::vector<AddressField>  others;
    ptrdiff_t                  found = 0;



    ListAddressFields (stream, fields);
    ListAddressFields (other,  others);

    found = std::ranges::count_if (fields, [&others] (const AddressField & field) { return std::ranges::find (others, field) != others.end(); });

    return found * 2 > std::ssize (fields);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FatTrackWrite::ListAddressFields
//
////////////////////////////////////////////////////////////////////////////////

void FatTrackWrite::ListAddressFields (const RawWriteStream & stream, std::vector<AddressField> & outFields)
{
    constexpr size_t  kPrologBytes = 3;



    const std::vector<Byte>  & values = stream.values;
    size_t                     count  = values.size();



    outFields.clear();

    for (size_t at = 0; at < count; at++)
    {
        AddressField  field = {};
        Byte          third = values[(at + 2) % count];

        if (values[at] != NibbleFormat::kProlog0 || values[(at + 1) % count] != NibbleFormat::kProlog1 || (third != NibbleFormat::kAddressProlog2 && third != kThirteenProlog2))
        {
            continue;
        }

        for (size_t i = 0; i < field.size(); i++)
        {
            field[i] = values[(at + kPrologBytes + i) % count];
        }

        outFields.push_back (field);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FatTrackWrite::CanWriteAsRing
//
////////////////////////////////////////////////////////////////////////////////

bool FatTrackWrite::CanWriteAsRing (const Band & band, const std::vector<RawWriteTrack> & tracks)
{
    int   below = (band.first - 1) * kFullTrack;
    int   above = (band.last  + 1) * kFullTrack;
    int   whole = 0;
    bool  only  = band.last - band.first + 1 == kRingTracks;



    for (const RawWriteTrack & track : tracks)
    {
        int  first = 0;
        int  last  = 0;

        GetReach (track, first, last);

        if (last > below && first < above)
        {
            only = only && track.plan == nullptr && !track.isErase && track.position % kFullTrack == 0;
            whole++;
        }
    }

    return only && whole == kRingTracks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FatTrackWrite::GetReach
//
////////////////////////////////////////////////////////////////////////////////

void FatTrackWrite::GetReach (const RawWriteTrack & track, int & outFirst, int & outLast)
{
    outFirst = track.position;
    outLast  = track.position;

    if (track.plan != nullptr)
    {
        outFirst = track.plan->positions.front();
        outLast  = track.plan->positions.back();

        if (!track.plan->erased.empty())
        {
            outFirst = std::min (outFirst, track.plan->erased.front());
            outLast  = std::max (outLast,  track.plan->erased.back());
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FatTrackWrite::AddBandSteps
//
//  The drive's turn isn't known here, so an erase is as long as the ring's
//  stream until FitTrack.
//
////////////////////////////////////////////////////////////////////////////////

void FatTrackWrite::AddBandSteps (const RawWriteTrack & ring, std::span<const int> erases, std::span<const int> rings, std::vector<RawWriteTrack> & ioSteps)
{
    for (int position : erases)
    {
        RawWriteTrack  erase;

        erase.position = position;
        erase.fatPart  = FatTrackPart::Erase;

        RawWriteStream::MakeNoFluxErase (ring.stream.GetCellCount(), erase.stream);
        ioSteps.push_back (std::move (erase));
    }

    for (int position : rings)
    {
        RawWriteTrack  step = ring;

        step.position = position;
        step.fatPart  = FatTrackPart::Ring;
        ioSteps.push_back (std::move (step));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FatTrackWrite::IsBandStep
//
////////////////////////////////////////////////////////////////////////////////

bool FatTrackWrite::IsBandStep (const RawWriteTrack & track)
{
    return track.fatPart == FatTrackPart::Erase || track.fatPart == FatTrackPart::Ring;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FatTrackWrite::FitTrack
//
////////////////////////////////////////////////////////////////////////////////

bool FatTrackWrite::FitTrack (RawWriteTrack & ioTrack, size_t turn, RawWriteFit & outFit)
{
    if (ioTrack.fatPart != FatTrackPart::Erase)
    {
        return ioTrack.stream.FitToTurn (turn, outFit);
    }

    RawWriteStream::MakeNoFluxErase (turn, ioTrack.stream);

    outFit         = RawWriteFit();
    outFit.cells   = ioTrack.stream.GetCellCount();
    outFit.written = outFit.cells;
    outFit.turn    = turn;
    outFit.fits    = true;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FatTrackWrite::DescribeRings
//
////////////////////////////////////////////////////////////////////////////////

std::string FatTrackWrite::DescribeRings (const std::vector<RawWriteTrack> & tracks)
{
    std::string  text;



    for (const RawWriteTrack & track : tracks)
    {
        if (track.fatPart == FatTrackPart::Ring)
        {
            text += std::format ("{}Tracks {} and {} are one extra-wide track. They will be written as one track at {:g}.", text.empty() ? "" : " ", track.fatFirst, track.fatLast, track.position / (double) kFullTrack);
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FatTrackWrite::DescribeLeftOut
//
////////////////////////////////////////////////////////////////////////////////

std::string FatTrackWrite::DescribeLeftOut (const std::vector<RawWriteTrack> & tracks)
{
    std::string  text;



    for (const RawWriteTrack & track : tracks)
    {
        if (track.fatPart == FatTrackPart::LeftOut)
        {
            text += std::format ("{}Tracks {} to {} are one extra-wide track, which can't be accurately written by a normal drive.", text.empty() ? "" : " ", track.fatFirst, track.fatLast);
        }
    }

    return text.empty() ? text : text + " This copy may not pass its copy protection check.";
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
