#include "Pch.h"

#include "Machines/Apple2/Common/TrackstarImageCodec.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TrackstarImageCodec::ResolveTrackCount
//
//  Returns the track count for a file of this length. Trackstar always wrote
//  40 or 80 tracks, so no other length is a Trackstar image.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TrackstarImageCodec::ResolveTrackCount (size_t imageByteSize, int & outTrackCount)
{
    HRESULT   hr         = S_OK;
    bool      recognized = false;



    recognized = (imageByteSize == kFortyTrackSize) || (imageByteSize == kEightyTrackSize);

    CBREx (recognized, HRESULT_FROM_WIN32 (ERROR_BAD_LENGTH));

    outTrackCount = (imageByteSize == kFortyTrackSize) ? kFortyTracks : kEightyTracks;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackstarImageCodec::GetStoredLength
//
//  The little-endian data length at the end of a track block.
//
////////////////////////////////////////////////////////////////////////////////

size_t TrackstarImageCodec::GetStoredLength (const vector<Byte> & raw, size_t blockOffset)
{
    return raw[blockOffset + kLengthOffset] | (static_cast<size_t> (raw[blockOffset + kLengthOffset + 1]) << kBitsPerByte);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackstarImageCodec::IsTrackstarImage
//
//  Checks the size, then each track block's flag byte and stored length. The
//  size alone matches other formats, so the per-track bytes are what identify
//  the file. The reserved bytes before the flag are not checked: real images
//  have $00 $FF pairs there as well as zeros.
//
////////////////////////////////////////////////////////////////////////////////

bool TrackstarImageCodec::IsTrackstarImage (const vector<Byte> & raw)
{
    HRESULT   hr         = S_OK;   // vestigial, for the bail
    int       trackCount = 0;
    int       track      = 0;
    Byte      flag       = 0;
    bool      matches    = false;



    hr = ResolveTrackCount (raw.size(), trackCount);
    CHR (hr);

    flag = (trackCount == kFortyTracks) ? kFortyTrackFlag : kEightyTrackFlag;

    for (track = 0; track < trackCount; track++)
    {
        size_t  offset = static_cast<size_t> (track) * kTrackBlockSize;
        size_t  length = GetStoredLength (raw, offset);

        if (raw[offset + kTrackFlagOffset] != flag || length > kMaxDataSize)
        {
            break;
        }
    }

    matches = track == trackCount;

Error:
    return matches;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackstarImageCodec::GetQuarterTracksPerEntry
//
//  How far the head moves between one track entry and the next: a whole track
//  in a 40-track image, a half track in an 80-track one.
//
////////////////////////////////////////////////////////////////////////////////

int TrackstarImageCodec::GetQuarterTracksPerEntry (int trackCount)
{
    constexpr int  kQuarterTracksPerHalfTrack = 2;



    return (trackCount == kEightyTracks) ? kQuarterTracksPerHalfTrack : DiskImage::kQuarterTracksPerWholeTrack;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackstarImageCodec::Load
//
//  Each track entry becomes one slot, its bytes reversed into forward order
//  and packed as a .nib track's are, with the sync of each gap as self-sync.
//
//  In an 80-track image, entry 2N is whole track N and entry 2N+1 is the half
//  track after it. A quarter-track position maps to the entry at or below it,
//  the same rounding a 40-track image uses for whole tracks.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TrackstarImageCodec::Load (const vector<Byte> & raw, DiskImage & out)
{
    HRESULT       hr         = S_OK;
    int           trackCount = 0;
    int           track      = 0;
    int           qt         = 0;
    int           perEntry   = 0;
    size_t        length     = 0;
    bool          recognized = false;
    vector<Byte>  bytes;



    hr = ResolveTrackCount (raw.size(), trackCount);
    CHR (hr);

    recognized = IsTrackstarImage (raw);
    CBREx (recognized, HRESULT_FROM_WIN32 (ERROR_FILE_CORRUPT));

    out.EnsureTrackSlots (trackCount);

    for (track = 0; track < trackCount; track++)
    {
        length = GetSourceTrack (raw, static_cast<size_t> (track) * kTrackBlockSize, bytes);

        NibbleImageCodec::LoadTrack (bytes.data(), length, out, track);
    }

    perEntry = GetQuarterTracksPerEntry (trackCount);

    out.ClearQuarterTrackMap();

    for (qt = 0; qt < DiskImage::kQuarterTrackCount; qt++)
    {
        out.SetQuarterTrackSlot (qt, qt / perEntry);
    }

    out.SetSourceFormat (DiskFormat::App);
    out.ClearDirty();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackstarImageCodec::GetSourceTrack
//
//  A block's track bytes in forward order, and how many there are.
//
//  A stored length of zero marks a track the Trackstar software couldn't
//  analyze. The whole data area is used anyway, as in CiderPress II, since a
//  track that failed analysis can contain readable data.
//
////////////////////////////////////////////////////////////////////////////////

size_t TrackstarImageCodec::GetSourceTrack (const vector<Byte> & sourceBytes, size_t blockOffset, vector<Byte> & outBytes)
{
    size_t        length = GetStoredLength (sourceBytes, blockOffset);
    const Byte  * data   = &sourceBytes[blockOffset + kDataOffset];



    if (length == 0)
    {
        length = kMaxDataSize;
    }

    outBytes.resize   (length);
    std::reverse_copy (data, data + length, outBytes.begin());

    return length;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackstarImageCodec::DoesSourceMatch
//
//  Whether a slot's cells are exactly the ones its source block loads as, so
//  the block can be copied as it is, including the bytes past the stored
//  length and the header. The slot must have as many cells as the source.
//
//  A dirty flag can't answer this. The flag clears on every save while the
//  source bytes stay as the disk was inserted, so a track written and saved
//  once would read as clean and be copied back from the original.
//
////////////////////////////////////////////////////////////////////////////////

bool TrackstarImageCodec::DoesSourceMatch (const DiskImage & img, int slot, const vector<Byte> & sourceBits)
{
    const vector<Byte>  &  bits = img.GetTrackBits (slot);



    return bits.size() == sourceBits.size() && memcmp (bits.data(), sourceBits.data(), bits.size()) == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackstarImageCodec::WriteDerivedBlock
//
//  One track block built from the bytes a drive would read off the slot.
//
//  A track loaded from this block has the source's stored length again: sync
//  bytes are added to its widest gap or taken from it, as in a .nib. For any
//  other track the data length is the derived count, so the track has no
//  padding inside its data and isn't rotated. The unused end of the data area
//  is filled with $FF, as CiderPress II writes it. A slot with no data, or none
//  that reads as nibbles, is filled with $FF, as CiderPress II fills the tracks
//  past 35 on a new image. Its data length is the source's when it was loaded
//  from this block, and the whole data area otherwise.
//
//  `sourceLength` is 0 for a track that was not loaded from this block.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TrackstarImageCodec::WriteDerivedBlock (
    const DiskImage  &  img,
    int                 slot,
    size_t              sourceLength,
    Byte                trackFlag,
    const Byte       *  description,
    Byte             *  block)
{
    HRESULT       hr          = S_OK;
    size_t        count       = 0;
    size_t        i           = 0;
    bool          hasSlot     = slot >= 0 && slot < img.GetTrackCount();
    bool          fits        = false;
    vector<Byte>  nibbles;



    memcpy (block, description, kDescriptionSize);
    memset (block + kDescriptionSize, 0, kReservedSize);
    block[kTrackFlagOffset] = trackFlag;
    memset (block + kDataOffset, kPadByte, kMaxDataSize);

    if (hasSlot)
    {
        hr = NibbleImageCodec::DeriveTrack (img, slot, nibbles);
        CHR (hr);

        if (sourceLength != 0)
        {
            NibbleImageCodec::FitToLength (nibbles, sourceLength);
        }
    }

    count = nibbles.size();
    fits  = count <= kMaxDataSize;

    CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INSUFFICIENT_BUFFER));

    if (count == 0)
    {
        count = (sourceLength != 0) ? sourceLength : kMaxDataSize;
    }
    else
    {
        for (i = 0; i < count; i++)
        {
            block[kDataOffset + count - i - 1] = nibbles[i];
        }
    }

    block[kLengthOffset]     = static_cast<Byte> (count);
    block[kLengthOffset + 1] = static_cast<Byte> (count >> kBitsPerByte);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackstarImageCodec::Serialize
//
//  The image back to a Trackstar file, at the source's track count, or 40
//  tracks for an image with no source.
//
//  Each entry is written from the slot its quarter-track position maps to,
//  so a write that created a new slot for a position is written to the right
//  block. A slot whose bits equal its source block is copied whole; every
//  other slot is derived.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TrackstarImageCodec::Serialize (
    const DiskImage     &  img,
    const vector<Byte>  &  sourceBytes,
    vector<Byte>        &  out)
{
    HRESULT       hr         = S_OK;
    HRESULT       hrSource   = S_OK;
    int           trackCount = kFortyTracks;
    int           track      = 0;
    int           perEntry   = 0;
    bool          hasSource  = false;
    Byte          trackFlag  = kFortyTrackFlag;
    Byte          description[kDescriptionSize];
    vector<Byte>  bytes;
    vector<Byte>  bits;



    hrSource  = ResolveTrackCount (sourceBytes.size(), trackCount);
    hasSource = SUCCEEDED (hrSource) && IsTrackstarImage (sourceBytes);

    if (!hasSource)
    {
        trackCount = kFortyTracks;
    }

    trackFlag = (trackCount == kEightyTracks) ? kEightyTrackFlag : kFortyTrackFlag;
    perEntry  = GetQuarterTracksPerEntry (trackCount);

    if (hasSource)
    {
        memcpy (description, sourceBytes.data(), kDescriptionSize);
    }
    else
    {
        memset (description, kDescriptionPad, kDescriptionSize);
    }

    out.assign (static_cast<size_t> (trackCount) * kTrackBlockSize, 0);

    for (track = 0; track < trackCount; track++)
    {
        size_t  offset = static_cast<size_t> (track) * kTrackBlockSize;
        int     slot   = img.GetMappedSlot (track * perEntry);
        size_t  length = 0;

        if (hasSource && slot >= 0 && slot < img.GetTrackCount())
        {
            length = GetSourceTrack (sourceBytes, offset, bytes);

            //  A slot of another length was not loaded from this block.
            if (NibbleImageCodec::PackBlock (bytes.data(), length, bits) != img.GetTrackBitCount (slot))
            {
                length = 0;
            }
        }

        if (length != 0 && DoesSourceMatch (img, slot, bits))
        {
            memcpy (&out[offset], &sourceBytes[offset], kTrackBlockSize);
            continue;
        }

        hr = WriteDerivedBlock (img, slot, length, trackFlag, description, &out[offset]);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackstarImageCodec::HasWriteBetweenTracks
//
////////////////////////////////////////////////////////////////////////////////

bool TrackstarImageCodec::HasWriteBetweenTracks (const DiskImage & img, const vector<Byte> & sourceBytes)
{
    int  trackCount = (sourceBytes.size() == kEightyTrackSize) ? kEightyTracks : kFortyTracks;



    return img.HasWriteOutsideTracks (trackCount, GetQuarterTracksPerEntry (trackCount));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackstarImageCodec::GetDescription
//
//  The description from the first track block, trailing spaces removed.
//
////////////////////////////////////////////////////////////////////////////////

string TrackstarImageCodec::GetDescription (const vector<Byte> & raw)
{
    string  description;



    if (raw.size() < kDescriptionSize)
    {
        return description;
    }

    description.assign (reinterpret_cast<const char *> (raw.data()), kDescriptionSize);

    while (!description.empty() && description.back() == static_cast<char> (kDescriptionPad))
    {
        description.pop_back();
    }

    return description;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackstarImageCodec::SetDescription
//
//  Writes the description, padded with spaces, at the start of every track
//  block. Trackstar stored ASCII only, so other characters return
//  ERROR_INVALID_DATA.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TrackstarImageCodec::SetDescription (const string & description, vector<Byte> & inOut)
{
    constexpr char  kFirstPrintable = 0x20;
    constexpr char  kLastPrintable  = 0x7E;
    HRESULT         hr              = S_OK;
    int             trackCount      = 0;
    int             track           = 0;
    size_t          length          = description.size();
    bool            fits            = length <= kDescriptionSize;
    bool            printable       = true;
    Byte            field[kDescriptionSize];



    hr = ResolveTrackCount (inOut.size(), trackCount);
    CHR (hr);

    for (char ch : description)
    {
        if (ch < kFirstPrintable || ch > kLastPrintable)
        {
            printable = false;
        }
    }

    CBREx (fits,      HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (printable, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    memset (field, kDescriptionPad, kDescriptionSize);
    memcpy (field, description.data(), length);

    for (track = 0; track < trackCount; track++)
    {
        memcpy (&inOut[static_cast<size_t> (track) * kTrackBlockSize], field, kDescriptionSize);
    }

Error:
    return hr;
}
