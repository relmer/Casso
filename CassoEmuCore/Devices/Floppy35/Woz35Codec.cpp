#include "Pch.h"

#include "Devices/Disk/DiskImage.h"
#include "Devices/Floppy35/Gcr35Track.h"
#include "Devices/Floppy35/Woz35Codec.h"
#include "Machines/Apple2/Common/WozLoader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Woz35Codec::IsWoz35
//
////////////////////////////////////////////////////////////////////////////////

bool Woz35Codec::IsWoz35 (const std::vector<Byte> & fileBytes)
{
    WozLoader::Description  about;



    WozLoader::Describe (fileBytes, about);

    return about.isWoz && about.diskType == WozLoader::kDiskType35;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Woz35Codec::GetSides
//
////////////////////////////////////////////////////////////////////////////////

int Woz35Codec::GetSides (const std::vector<Byte> & fileBytes)
{
    WozLoader::Description  about;



    WozLoader::Describe (fileBytes, about);

    return (about.info.sides == 1) ? 1 : 2;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Woz35Codec::Load
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Woz35Codec::Load (const std::vector<Byte> & fileBytes, std::vector<Byte> & outBlocks)
{
    HRESULT                hr        = S_OK;
    bool                   isWhole   = false;
    std::vector<uint32_t>  missing;
    DiskImage              image;



    hr = WozLoader::Load (fileBytes, image);
    CHR (hr);

    Gcr35Track::DecodeWoz (image, GetSides (fileBytes), outBlocks, missing);

    isWhole = missing.empty();
    CBREx (isWhole, HRESULT_FROM_WIN32 (ERROR_FILE_CORRUPT));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Woz35Codec::Save
//
//  The new file is decoded and compared with the edited blocks before it is
//  returned, so an edit missing from the disk is a failure here and not a
//  damaged image.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Woz35Codec::Save (
    const std::vector<Byte>  & originalFileBytes,
    const std::vector<Byte>  & editedBlocks,
    std::vector<Byte>        & outFileBytes,
    std::string              & outRefusalReason)
{
    HRESULT            hr         = S_OK;
    int                sides      = GetSides (originalFileBytes);
    bool               isSameSize = false;
    bool               isReplaced = false;
    bool               isVerified = false;
    std::vector<Byte>  prior;
    std::vector<Byte>  written;
    std::vector<Byte>  serialized;
    DiskImage          image;



    outFileBytes.clear();
    outRefusalReason.clear();

    hr = Load (originalFileBytes, prior);
    CHRF (hr, outRefusalReason = "has blocks that don't decode, so it can't be changed");

    isSameSize = prior.size() == editedBlocks.size();
    CBREx (isSameSize, HRESULT_FROM_WIN32 (ERROR_BAD_LENGTH));

    hr = WozLoader::Load (originalFileBytes, image);
    CHR (hr);

    for (int track = 0; track < Gcr35Track::kTracks; track++)
    {
        for (int side = 0; side < sides; side++)
        {
            size_t                 first     = (size_t) Gcr35Track::GetFirstBlock (track, side, sides) * Gcr35Track::kDataBytes;
            size_t                 count     = (size_t) Gcr35Track::GetSectorsPerTrack (track) * Gcr35Track::kDataBytes;
            std::span<const Byte>  before    = std::span<const Byte> (prior).subspan (first, count);
            std::span<const Byte>  after     = std::span<const Byte> (editedBlocks).subspan (first, count);
            bool                   isChanged = !std::equal (before.begin(), before.end(), after.begin());



            if (!isChanged)
            {
                continue;
            }

            isReplaced = ReplaceSectors (image, track, side, before, after);
            CBRFEx (isReplaced, HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED),
                    outRefusalReason = std::format ("has a flux recording on track {} side {}, which Casso can't write files to", track, side));
        }
    }

    hr = WozLoader::Serialize (image, serialized);
    CHR (hr);

    hr = Load (serialized, written);
    CHR (hr);

    isVerified = written == editedBlocks;
    CBREx (isVerified, HRESULT_FROM_WIN32 (ERROR_WRITE_FAULT));

    outFileBytes = std::move (serialized);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Woz35Codec::ReplaceSectors
//
////////////////////////////////////////////////////////////////////////////////

bool Woz35Codec::ReplaceSectors (
    DiskImage              & image,
    int                      track,
    int                      side,
    std::span<const Byte>    prior,
    std::span<const Byte>    edited)
{
    int                       slot   = image.GetMappedSlot (track * 2 + side);
    std::vector<Byte>         bits;
    std::vector<Gcr35Sector>  sectors;



    if (slot < 0 || image.GetTrackKind (slot) == TrackKind::Flux)
    {
        return false;
    }

    ReadTrackBits (image, slot, bits);
    Gcr35Track::FindSectors (track, side, bits, sectors);

    for (size_t i = 0; i < sectors.size(); i++)
    {
        std::span<const Byte>  before = prior.subspan  (i * Gcr35Track::kDataBytes, Gcr35Track::kDataBytes);
        std::span<const Byte>  after  = edited.subspan (i * Gcr35Track::kDataBytes, Gcr35Track::kDataBytes);



        if (std::equal (before.begin(), before.end(), after.begin()))
        {
            continue;
        }

        if (!sectors[i].isFound)
        {
            return false;
        }

        Gcr35Track::ReplaceSectorData (sectors[i], after, bits);
    }

    WriteTrackBits (image, slot, bits);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Woz35Codec::ReadTrackBits
//
//  One bit to a byte.
//
////////////////////////////////////////////////////////////////////////////////

void Woz35Codec::ReadTrackBits (const DiskImage & image, int slot, std::vector<Byte> & outBits)
{
    outBits.resize (image.GetTrackBitCount (slot));

    for (size_t i = 0; i < outBits.size(); i++)
    {
        outBits[i] = image.ReadBit (slot, i);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Woz35Codec::WriteTrackBits
//
//  Into the packed bytes rather than through WriteBit, which does nothing on
//  an image with the write-protect flag set. The commit checks that flag and
//  reports it.
//
////////////////////////////////////////////////////////////////////////////////

void Woz35Codec::WriteTrackBits (DiskImage & image, int slot, const std::vector<Byte> & bits)
{
    constexpr size_t     kBitsPerByte = 8;
    std::vector<Byte>  & packed       = image.GetTrackBitsForWrite (slot);



    for (size_t i = 0; i < bits.size(); i++)
    {
        Byte  mask = (Byte) (0x80 >> (i % kBitsPerByte));



        packed[i / kBitsPerByte] = (Byte) (bits[i] != 0 ? (packed[i / kBitsPerByte] | mask) : (packed[i / kBitsPerByte] & ~mask));
    }

    image.MarkTrackDirty (slot);
}
