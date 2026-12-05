#include "Pch.h"
#include "../EhmTestHelper.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/Denibblizer.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/TrackstarImageCodec.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TrackstarImageCodecTests
//
//  Trackstar (.app) files to bit streams and back. Every fixture is built in
//  memory.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (TrackstarImageCodecTests)
{
public:

    static constexpr size_t  kBlock       = TrackstarImageCodec::kTrackBlockSize;
    static constexpr size_t  kDataOffset  = TrackstarImageCodec::kDataOffset;
    static constexpr size_t  kLengthAt    = TrackstarImageCodec::kLengthOffset;
    static constexpr size_t  kBaseLength  = 6000;
    static constexpr Byte    kJunk        = 0x11;
    static constexpr int     kDirtyTrack  = 5;



    //  The data length of a fixture track, different on every track so a
    //  track loaded into the wrong slot fails the length check.
    static size_t  GetFixtureLength (int track)
    {
        return kBaseLength + static_cast<size_t> (track) * 3;
    }



    //  The forward-order nibble at position i of a fixture track. The period
    //  of 127 doesn't divide any fixture length, so a reversal or an offset
    //  changes the bytes.
    static Byte  GetFixtureNibble (int track, size_t i)
    {
        return static_cast<Byte> (0x80 | ((i + static_cast<size_t> (track) * 5) % 127));
    }



    static size_t  ReadLength (const vector<Byte> & raw, int track)
    {
        size_t  offset = static_cast<size_t> (track) * kBlock;

        return raw[offset + kLengthAt] | (static_cast<size_t> (raw[offset + kLengthAt + 1]) << 8);
    }



    //  A Trackstar file of `trackCount` tracks, each with its fixture nibbles
    //  in descending order, followed by junk that a loader must skip.
    static vector<Byte>  MakeImage (int trackCount)
    {
        vector<Byte>  raw (static_cast<size_t> (trackCount) * kBlock, 0);
        const char  * description = "CASSO TEST DISK";
        int           track       = 0;
        size_t        i           = 0;

        for (track = 0; track < trackCount; track++)
        {
            size_t  offset = static_cast<size_t> (track) * kBlock;
            size_t  length = GetFixtureLength (track);

            memset (&raw[offset], TrackstarImageCodec::kDescriptionPad, TrackstarImageCodec::kDescriptionSize);
            memcpy (&raw[offset], description, strlen (description));

            raw[offset + TrackstarImageCodec::kTrackFlagOffset] = (trackCount == TrackstarImageCodec::kEightyTracks)
                                                                      ? TrackstarImageCodec::kEightyTrackFlag
                                                                      : TrackstarImageCodec::kFortyTrackFlag;

            memset (&raw[offset + kDataOffset], kJunk, TrackstarImageCodec::kMaxDataSize);

            for (i = 0; i < length; i++)
            {
                raw[offset + kDataOffset + length - i - 1] = GetFixtureNibble (track, i);
            }

            raw[offset + kLengthAt]     = static_cast<Byte> (length & 0xFF);
            raw[offset + kLengthAt + 1] = static_cast<Byte> (length >> 8);
        }

        return raw;
    }



    static vector<Byte>  MakeSectors()
    {
        vector<Byte>  sectors (NibbleFormat::kImageByteSize, 0);
        size_t        i = 0;

        for (i = 0; i < sectors.size(); i++)
        {
            sectors[i] = static_cast<Byte> ((i * 7 + (i / 256)) & 0xFF);
        }

        return sectors;
    }



    TEST_METHOD (IsTrackstarImage_AcceptsBothTrackCounts)
    {
        Assert::IsTrue (TrackstarImageCodec::IsTrackstarImage (MakeImage (TrackstarImageCodec::kFortyTracks)));
        Assert::IsTrue (TrackstarImageCodec::IsTrackstarImage (MakeImage (TrackstarImageCodec::kEightyTracks)));
    }



    TEST_METHOD (IsTrackstarImage_AcceptsFilledReservedBytes)
    {
        vector<Byte>  raw = MakeImage (TrackstarImageCodec::kFortyTracks);



        for (size_t i = TrackstarImageCodec::kDescriptionSize + 1; i < TrackstarImageCodec::kTrackFlagOffset; i += 2)
        {
            raw[i] = 0xFF;
        }

        Assert::IsTrue (TrackstarImageCodec::IsTrackstarImage (raw), L"real images have $00 $FF pairs in the reserved bytes");
    }



    TEST_METHOD (IsTrackstarImage_RefusesAWrongFlagLengthOrSize)
    {
        vector<Byte>  badFlag   = MakeImage (TrackstarImageCodec::kFortyTracks);
        vector<Byte>  badLength = MakeImage (TrackstarImageCodec::kFortyTracks);
        vector<Byte>  badSize   = MakeImage (TrackstarImageCodec::kFortyTracks);

        badFlag[7 * kBlock + TrackstarImageCodec::kTrackFlagOffset] = TrackstarImageCodec::kEightyTrackFlag;
        badLength[9 * kBlock + kLengthAt + 1]                        = 0xFF;
        badSize.pop_back();

        Assert::IsFalse (TrackstarImageCodec::IsTrackstarImage (badFlag),   L"a track's flag must match the file's track count");
        Assert::IsFalse (TrackstarImageCodec::IsTrackstarImage (badLength), L"a stored length can't exceed the data area");
        Assert::IsFalse (TrackstarImageCodec::IsTrackstarImage (badSize),   L"only the two Trackstar sizes are accepted");
    }



    TEST_METHOD (Load_ReversesEachTrackIntoForwardOrder)
    {
        DiskImage     img;
        vector<Byte>  raw   = MakeImage (TrackstarImageCodec::kFortyTracks);
        int           track = 0;
        size_t        i     = 0;

        AssertSucceeded (TrackstarImageCodec::Load (raw, img));

        Assert::IsTrue (DiskFormat::App == img.GetSourceFormat(), L"the source format is App after a Trackstar load");

        for (track = 0; track < TrackstarImageCodec::kFortyTracks; track++)
        {
            const vector<Byte>  &  bits   = img.GetTrackBits (track);
            size_t                 length = GetFixtureLength (track);

            Assert::AreEqual (length * 8, img.GetTrackBitCount (track), L"a track is its stored length, not the block size");

            for (i = 0; i < length; i++)
            {
                if (bits[i] != GetFixtureNibble (track, i))
                {
                    Assert::Fail (L"a track's bytes load in forward order");
                }
            }
        }
    }



    TEST_METHOD (Load_ZeroLengthTakesTheWholeDataArea)
    {
        DiskImage     img;
        vector<Byte>  raw = MakeImage (TrackstarImageCodec::kFortyTracks);

        raw[36 * kBlock + kLengthAt]     = 0;
        raw[36 * kBlock + kLengthAt + 1] = 0;

        AssertSucceeded (TrackstarImageCodec::Load (raw, img));

        Assert::AreEqual (TrackstarImageCodec::kMaxDataSize * 8, img.GetTrackBitCount (36));
    }



    TEST_METHOD (Load_EightyTracksMapHalfTracksToTheirOwnSlots)
    {
        DiskImage     img;
        vector<Byte>  raw = MakeImage (TrackstarImageCodec::kEightyTracks);

        AssertSucceeded (TrackstarImageCodec::Load (raw, img));

        Assert::AreEqual (TrackstarImageCodec::kEightyTracks, img.GetTrackCount());
        Assert::AreEqual (0,  img.ResolveQuarterTrack (0),   L"track 0");
        Assert::AreEqual (0,  img.ResolveQuarterTrack (1),   L"a quarter track rounds down to its whole track");
        Assert::AreEqual (1,  img.ResolveQuarterTrack (2),   L"track 0.5 is the second entry");
        Assert::AreEqual (2,  img.ResolveQuarterTrack (4),   L"track 1 is the third entry");
        Assert::AreEqual (79, img.ResolveQuarterTrack (159), L"the last quarter track maps to the last entry");
    }



    TEST_METHOD (Load_FortyTracksMapEveryQuarterTrackToItsWholeTrack)
    {
        DiskImage     img;
        vector<Byte>  raw = MakeImage (TrackstarImageCodec::kFortyTracks);

        AssertSucceeded (TrackstarImageCodec::Load (raw, img));

        Assert::AreEqual (1,  img.ResolveQuarterTrack (4));
        Assert::AreEqual (1,  img.ResolveQuarterTrack (6));
        Assert::AreEqual (39, img.ResolveQuarterTrack (159));
    }



    TEST_METHOD (Serialize_RoundTripsAnUntouchedImageExactly)
    {
        DiskImage     forty;
        DiskImage     eighty;
        vector<Byte>  rawForty  = MakeImage (TrackstarImageCodec::kFortyTracks);
        vector<Byte>  rawEighty = MakeImage (TrackstarImageCodec::kEightyTracks);
        vector<Byte>  out;

        AssertSucceeded (TrackstarImageCodec::Load (rawForty, forty));
        AssertSucceeded (TrackstarImageCodec::Serialize (forty, rawForty, out));

        Assert::IsTrue (out == rawForty, L"an untouched 40-track image comes back byte for byte, junk included");

        AssertSucceeded (TrackstarImageCodec::Load (rawEighty, eighty));
        AssertSucceeded (TrackstarImageCodec::Serialize (eighty, rawEighty, out));

        Assert::IsTrue (out == rawEighty, L"an untouched 80-track image comes back byte for byte");
    }



    TEST_METHOD (Serialize_RewritesOnlyTheTrackTheGuestWrote)
    {
        DiskImage     img;
        DiskImage     reloaded;
        vector<Byte>  raw   = MakeImage (TrackstarImageCodec::kFortyTracks);
        vector<Byte>  out;
        int           track = 0;

        AssertSucceeded (TrackstarImageCodec::Load (raw, img));

        //  Clears the top bit of the first nibble: one byte changes.
        img.WriteBit (kDirtyTrack, 0, 0);

        AssertSucceeded (TrackstarImageCodec::Serialize (img, raw, out));

        Assert::AreEqual (raw.size(), out.size());

        for (track = 0; track < TrackstarImageCodec::kFortyTracks; track++)
        {
            size_t  offset = static_cast<size_t> (track) * kBlock;

            if (track == kDirtyTrack)
            {
                continue;
            }

            Assert::AreEqual (0, memcmp (&raw[offset], &out[offset], kBlock), L"a track the guest did not write is copied");
        }

        Assert::IsTrue (memcmp (&raw[kDirtyTrack * kBlock], &out[kDirtyTrack * kBlock], kBlock) != 0,
            L"the written track is in the file");
        Assert::AreEqual (0, memcmp (&raw[kDirtyTrack * kBlock], &out[kDirtyTrack * kBlock], TrackstarImageCodec::kDescriptionSize),
            L"the rewritten block has the description");
        Assert::IsTrue (TrackstarImageCodec::IsTrackstarImage (out), L"the rewritten file is a Trackstar image");
        AssertSucceeded (TrackstarImageCodec::Load (out, reloaded));
    }



    TEST_METHOD (Serialize_BuildsAFortyTrackImageThatReadsBack)
    {
        DiskImage           written;
        DiskImage           reloaded;
        vector<Byte>        sectors = MakeSectors();
        vector<Byte>        file;
        vector<Byte>        recovered;
        SectorDecodeReport  report;
        int                 track   = 0;

        AssertSucceeded (Nibblizer::NibblizeDsk (sectors, written));
        AssertSucceeded (TrackstarImageCodec::Serialize (written, vector<Byte>(), file));

        Assert::AreEqual (TrackstarImageCodec::kFortyTrackSize, file.size());
        Assert::IsTrue   (TrackstarImageCodec::IsTrackstarImage (file));
        Assert::AreEqual (string(), TrackstarImageCodec::GetDescription (file), L"a new image has a blank description");

        for (track = NibbleFormat::kTrackCount; track < TrackstarImageCodec::kFortyTracks; track++)
        {
            Assert::AreEqual (TrackstarImageCodec::kMaxDataSize, ReadLength (file, track), L"tracks past 35 are filled with $FF");
            Assert::AreEqual ((int) TrackstarImageCodec::kPadByte, (int) file[track * kBlock + kDataOffset]);
        }

        AssertSucceeded (TrackstarImageCodec::Load (file, reloaded));
        AssertSucceeded (Denibblizer::Denibblize (reloaded, DiskFormat::Dsk, recovered, report));

        Assert::AreEqual (NibbleFormat::kTrackCount, report.GetTrackCount(), L"every track must have been examined");
        Assert::IsTrue   (sectors == recovered, L"every sector survives the trip through the Trackstar container");
    }



    TEST_METHOD (Serialize_KeepsASectorEditAcrossTwoSaves)
    {
        //  The source bytes stay as the disk was inserted while the dirty flags
        //  clear on every save. A writer that copied "clean" tracks from the
        //  source would drop the first edit on the second save.
        DiskImage           img;
        DiskImage           reloaded;
        vector<Byte>        sectors  = MakeSectors();
        vector<Byte>        edited;
        vector<Byte>        original;
        vector<Byte>        first;
        vector<Byte>        second;
        vector<Byte>        recovered;
        SectorDecodeReport  report;
        vector<int>         changed  = { 3 };

        AssertSucceeded (Nibblizer::NibblizeDsk (sectors, img));
        AssertSucceeded (TrackstarImageCodec::Serialize (img, vector<Byte>(), original));
        AssertSucceeded (TrackstarImageCodec::Load (original, reloaded));

        edited = sectors;
        edited[3 * 16 * NibbleFormat::kSectorByteSize] = 0x5A;

        AssertSucceeded (Nibblizer::RenibblizeTracks (edited, DiskFormat::Dsk, changed, reloaded));
        AssertSucceeded (TrackstarImageCodec::Serialize (reloaded, original, first));

        reloaded.ClearDirty();

        AssertSucceeded (TrackstarImageCodec::Serialize (reloaded, original, second));

        Assert::IsTrue (first == second, L"a second save writes the same file as the first");

        AssertSucceeded (TrackstarImageCodec::Load (second, img));
        AssertSucceeded (Denibblizer::Denibblize (img, DiskFormat::Dsk, recovered, report));

        Assert::AreEqual ((int) 0x5A, (int) recovered[3 * 16 * NibbleFormat::kSectorByteSize], L"the edit reads back");
    }



    TEST_METHOD (Description_ReadsAndWritesEveryTrack)
    {
        vector<Byte>  raw       = MakeImage (TrackstarImageCodec::kFortyTracks);
        int           track     = 0;
        HRESULT       hrLong    = S_OK;
        HRESULT       hrControl = S_OK;

        Assert::AreEqual (string ("CASSO TEST DISK"), TrackstarImageCodec::GetDescription (raw));

        AssertSucceeded (TrackstarImageCodec::SetDescription ("CHOPLIFTER", raw));

        for (track = 0; track < TrackstarImageCodec::kFortyTracks; track++)
        {
            vector<Byte>  block (raw.begin() + static_cast<ptrdiff_t> (track) * kBlock, raw.begin() + static_cast<ptrdiff_t> (track + 1) * kBlock);

            Assert::AreEqual (string ("CHOPLIFTER"), TrackstarImageCodec::GetDescription (block));
        }

        hrLong    = TrackstarImageCodec::SetDescription (string (TrackstarImageCodec::kDescriptionSize + 1, 'X'), raw);
        hrControl = TrackstarImageCodec::SetDescription ("TAB\tHERE", raw);

        Assert::IsTrue (FAILED (hrLong),    L"a description longer than the field fails");
        Assert::IsTrue (FAILED (hrControl), L"a description outside printable ASCII fails");
    }
};
