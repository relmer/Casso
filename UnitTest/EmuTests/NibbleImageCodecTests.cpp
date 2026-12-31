#include "Pch.h"
#include "../EhmTestHelper.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/SectorFieldWriter.h"
#include "Machines/Apple2/Common/Denibblizer.h"
#include "Machines/Apple2/Common/Disk2NibbleEngine.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "HResultAssert.h"

#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "GuestWriteFixtures.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  NibbleImageCodecTests
//
//  Bytes to bit streams and back, for headerless nibble images.
//
//  THE LOAD AND THE DERIVATION ARE EXACT INVERSES on an untouched track, and
//  that is the invariant most of this file leans on. Byte-concatenation packs
//  eight bits per byte; the derivation shifts until the high bit sets, which
//  for a byte that has one takes exactly eight shifts. So a track that goes in
//  comes back out, byte for byte, and any drift shows up as a mismatch rather
//  than as a plausible-looking difference.
//
//  Every fixture is synthesized in memory. No .nib file exists in the tree and
//  none is downloaded; the round-trip images here are GCR-encoded from sector
//  data by the code already under test elsewhere.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (NibbleImageCodecTests)
{
public:

    using Fixtures = GuestWriteFixtures;

    static constexpr Fixtures::TrackCodec  kNib = { NibbleImageCodec::Load, NibbleImageCodec::Serialize };



    //  A nibble image whose every byte is a legal nibble.
    //
    //  THE PERIOD IS 127 AND NOT 128 ON PURPOSE, and this cost a real defect
    //  to learn. The pattern was `0x80 | (i & 0x7F)`, period 128, and a track
    //  is 6,656 bytes -- exactly 52 periods. Rotating such a track by 128 is
    //  the identity, so a round-trip test over it could not see a rotation at
    //  all: deliberately breaking the rotation rule left every assertion green.
    //  127 is prime and does not divide either track size, so any rotation
    //  changes the bytes and the tests can tell.
    //
    //  The scattered sync bytes are what a gap-finding rotation keys on. The
    //  base pattern tops out at 0xFE and would otherwise contain none, which
    //  would leave the rotation untested for the opposite reason.
    static vector<Byte>  MakeImage (size_t trackSize)
    {
        vector<Byte>  raw (trackSize * NibbleImageCodec::kTrackCount, 0);
        size_t        i = 0;

        for (i = 0; i < raw.size(); i++)
        {
            raw[i] = static_cast<Byte> (0x80 | (i % 127));

            if ((i % 1000) == 3)
            {
                raw[i] = 0xFF;
            }
        }

        return raw;
    }



    //  Turns a track's bit stream so it begins `byBits` further round the
    //  circle. A real nibble image has an arbitrary rotational origin -- the
    //  tool that captured it started wherever the head happened to be -- and
    //  the encoder in this tree always starts at a sync gap, so without this
    //  no fixture here ever puts a field across the seam.
    static void  RotateTrackBits (DiskImage & img, int track, size_t byBits)
    {
        size_t        bits = img.GetTrackBitCount (track);
        vector<Byte>  turned ((bits + 7) / 8, 0);
        size_t        i    = 0;
        Byte          bit  = 0;

        for (i = 0; i < bits; i++)
        {
            bit = img.ReadBit (track, (i + byBits) % bits);

            if (bit != 0)
            {
                turned[i >> 3] = static_cast<Byte> (turned[i >> 3] | (1 << (7 - (i & 7))));
            }
        }

        img.ResizeTrack (track, bits);
        memcpy (img.GetTrackBitsForWrite (track).data(), turned.data(), turned.size());
        img.SetTrackBitCount (track, bits);
    }



    //  A 13-sector .nib file. Every track begins with the gap before its first
    //  address field, so sync at the end of the block makes that gap longer.
    static vector<Byte>  MakeThirteenSectorNib (const vector<Byte> & sectors)
    {
        DiskImage     built;
        vector<Byte>  nibbles;
        vector<Byte>  file;
        int           track = 0;

        AssertSucceeded (ThirteenSectorCodec::Nibblize (sectors, NibbleFormat::kDefaultVolume, built));

        for (track = 0; track < NibbleImageCodec::kTrackCount; track++)
        {
            AssertSucceeded (NibbleImageCodec::DeriveTrack (built, track, nibbles));
            Assert::IsTrue (nibbles.size() < NibbleImageCodec::kNibTrackSize);

            nibbles.resize (NibbleImageCodec::kNibTrackSize, NibbleImageCodec::kSyncNibble);
            file.insert (file.end(), nibbles.begin(), nibbles.end());
        }

        return file;
    }



    static vector<Byte>  MakeSixteenSectorNib (const vector<Byte> & sectors, size_t trackSize = NibbleImageCodec::kNibTrackSize)
    {
        DiskImage     built;
        vector<Byte>  file;

        AssertSucceeded (Nibblizer::NibblizeDsk (sectors, built));
        AssertSucceeded (NibbleImageCodec::Build (built, trackSize, file));

        return file;
    }



    TEST_METHOD (ResolveGeometry_AcceptsBothCirculatingSizes)
    {
        size_t   trackSize = 0;

        AssertSucceeded (NibbleImageCodec::ResolveGeometry (232960, trackSize));
        Assert::AreEqual ((size_t) 6656, trackSize, L"232,960 bytes is 35 tracks of 6,656");

        AssertSucceeded (NibbleImageCodec::ResolveGeometry (223440, trackSize));
        Assert::AreEqual ((size_t) 6384, trackSize, L"223,440 bytes is 35 tracks of 6,384");
    }



    TEST_METHOD (ResolveGeometry_RefusesEveryOtherLength)
    {
        //  Either side of both accepted totals, plus the sector-image size,
        //  which is the wrong-file case a user is most likely to hit.
        static constexpr size_t  kRejected[] = { 232959, 232961, 223439, 223441, 143360, 0 };

        size_t   trackSize = 0;
        size_t   count     = std::size (kRejected);
        size_t   i         = 0;
        HRESULT  hr        = S_OK;

        Assert::IsTrue (count > 0, L"the corpus must not be empty");

        for (i = 0; i < count; i++)
        {
            hr = NibbleImageCodec::ResolveGeometry (kRejected[i], trackSize);

            Assert::IsTrue (FAILED (hr), L"only the two circulating totals are a nibble image");
        }
    }



    TEST_METHOD (Load_PacksEveryTrackEightBitsPerByte)
    {
        DiskImage     img;
        vector<Byte>  raw   = MakeImage (NibbleImageCodec::kNibTrackSize);
        int           track = 0;

        AssertSucceeded (NibbleImageCodec::Load (raw, img));

        //  The count is asserted before anything loops over it, so a codec
        //  that produced nothing cannot pass by having nothing to check.
        Assert::AreEqual (NibbleImageCodec::kTrackCount, img.GetTrackCount(),
            L"a nibble image is 35 tracks");

        for (track = 0; track < NibbleImageCodec::kTrackCount; track++)
        {
            const vector<Byte>  &  bits   = img.GetTrackBits (track);
            size_t                 offset = static_cast<size_t> (track) * NibbleImageCodec::kNibTrackSize;

            Assert::AreEqual (NibbleImageCodec::kNibTrackSize * 8, img.GetTrackBitCount (track),
                L"every track is its block size in bits");

            Assert::AreEqual (0, memcmp (bits.data(), &raw[offset], NibbleImageCodec::kNibTrackSize),
                L"a track's packed bytes are the file's bytes for that track");
        }
    }



    TEST_METHOD (Load_AcceptsBytesWithTheHighBitClear)
    {
        DiskImage     img;
        vector<Byte>  raw (NibbleImageCodec::kNibImageSize, 0x00);

        //  Illegal on real media, present in real images, and refusing them
        //  would reject files that work.
        raw[0] = 0xD5;

        AssertSucceeded (NibbleImageCodec::Load (raw, img));
        Assert::IsTrue (img.GetTrackBitCount (0) > 0, L"a track of mostly zeros still loads");
    }



    TEST_METHOD (Load_RefusesAWrongSizedFile)
    {
        DiskImage     img;
        vector<Byte>  raw (1000, 0xFF);
        HRESULT       hr = NibbleImageCodec::Load (raw, img);

        Assert::IsTrue (FAILED (hr));
    }



    TEST_METHOD (HasAnyNibble_SeparatesBlankFromGarbage)
    {
        vector<Byte>  zeros (NibbleImageCodec::kNibImageSize, 0x00);
        vector<Byte>  ones  (NibbleImageCodec::kNibImageSize, 0xFF);

        Assert::IsFalse (NibbleImageCodec::HasAnyNibble (zeros),
            L"all-zero content assembles no nibble anywhere");
        Assert::IsTrue  (NibbleImageCodec::HasAnyNibble (ones));

        //  One high bit in the whole file is enough, which is the point: this
        //  test is deliberately weak because the format offers nothing else.
        zeros[NibbleImageCodec::kNibImageSize - 1] = 0x80;
        Assert::IsTrue (NibbleImageCodec::HasAnyNibble (zeros));
    }



    TEST_METHOD (Serialize_RoundTripsAnUntouchedImageExactly)
    {
        DiskImage     img;
        vector<Byte>  raw = MakeImage (NibbleImageCodec::kNibTrackSize);
        vector<Byte>  out;

        AssertSucceeded (NibbleImageCodec::Load (raw, img));
        AssertSucceeded (NibbleImageCodec::Serialize (img, raw, out));

        Assert::AreEqual (raw.size(), out.size(), L"the file keeps its length");
        Assert::AreEqual (0, memcmp (raw.data(), out.data(), raw.size()),
            L"an image nothing wrote to comes back byte for byte");
    }



    TEST_METHOD (Serialize_DerivationIsTheExactInverseOfTheLoad)
    {
        DiskImage     img;
        vector<Byte>  raw = MakeImage (NibbleImageCodec::kNibTrackSize);
        vector<Byte>  out;

        //  Passing no source bytes forces every track down the DERIVATION path
        //  rather than the copy path, which is the whole point: the previous
        //  test would pass on a codec whose derivation was broken, because it
        //  copies. Here nothing is copied.
        AssertSucceeded (NibbleImageCodec::Load (raw, img));
        AssertSucceeded (NibbleImageCodec::Serialize (img, vector<Byte>(), out));

        Assert::AreEqual (raw.size(), out.size());
        Assert::AreEqual (0, memcmp (raw.data(), out.data(), raw.size()),
            L"a track of legal nibbles derives back to exactly its own bytes");
    }



    TEST_METHOD (Serialize_RoundTripsTheSmallerTrackSizeToo)
    {
        DiskImage     img;
        vector<Byte>  raw = MakeImage (NibbleImageCodec::kNb2TrackSize);
        vector<Byte>  out;

        AssertSucceeded (NibbleImageCodec::Load (raw, img));
        AssertSucceeded (NibbleImageCodec::Serialize (img, raw, out));

        Assert::AreEqual (NibbleImageCodec::kNb2ImageSize, out.size());
        Assert::AreEqual (0, memcmp (raw.data(), out.data(), raw.size()));
    }



    TEST_METHOD (Serialize_LeavesCleanTracksAloneWhenOneIsDirtied)
    {
        DiskImage     img;
        vector<Byte>  raw         = MakeImage (NibbleImageCodec::kNibTrackSize);
        vector<Byte>  out;
        size_t        dirtyOffset = 5 * NibbleImageCodec::kNibTrackSize;
        int           track       = 0;

        AssertSucceeded (NibbleImageCodec::Load (raw, img));

        //  Flip one bit on track 5 through the public write path, so the
        //  dirty bookkeeping is the real one rather than a test fiction.
        img.WriteBit (5, 0, 0);

        AssertSucceeded (NibbleImageCodec::Serialize (img, raw, out));

        for (track = 0; track < NibbleImageCodec::kTrackCount; track++)
        {
            size_t  offset = static_cast<size_t> (track) * NibbleImageCodec::kNibTrackSize;

            if (track == 5)
            {
                continue;
            }

            Assert::AreEqual (0, memcmp (&raw[offset], &out[offset], NibbleImageCodec::kNibTrackSize),
                L"a track the guest did not write is copied, not re-derived");
        }

        Assert::AreEqual (NibbleImageCodec::kNibImageSize, out.size());
        Assert::IsTrue (dirtyOffset < out.size());
    }



    //  A write a quarter track above track 5 moves the track to a new slot,
    //  and the file gets what was written there.
    TEST_METHOD (Serialize_SavesATrackMovedToANewSlot)
    {
        constexpr int   kTrack  = 5;
        constexpr Byte  kNibble = 0xD5;
        DiskImage       img;
        vector<Byte>    raw     = MakeImage (NibbleImageCodec::kNibTrackSize);
        vector<Byte>    out;
        size_t          offset  = kTrack * NibbleImageCodec::kNibTrackSize;
        int             slot    = 0;



        AssertSucceeded (NibbleImageCodec::Load (raw, img));

        slot = img.PrepareQuarterTrackWrite (kTrack * 4 + 1, NibbleImageCodec::kNibTrackSize * 8);

        Assert::AreNotEqual (kTrack, slot);
        Assert::AreEqual    (slot, img.ResolveWholeTrack (kTrack));

        std::fill (img.GetTrackBitsForWrite (slot).begin(), img.GetTrackBitsForWrite (slot).end(), kNibble);

        AssertSucceeded (NibbleImageCodec::Serialize (img, raw, out));

        Assert::IsTrue (std::all_of (out.begin() + offset, out.begin() + offset + NibbleImageCodec::kNibTrackSize, [] (Byte each) { return each == kNibble; }));
        Assert::AreEqual (0, memcmp (raw.data(), out.data(), offset), L"the tracks below are copied");
    }



    TEST_METHOD (Serialize_DerivedTrackNeverOverflowsItsBlock)
    {
        DiskImage     img;
        vector<Byte>  sectors (NibbleFormat::kImageByteSize, 0xE7);
        vector<Byte>  out;

        //  Real GCR tracks, self-sync and all: 50,624 bits carrying 6,224
        //  bytes, which is the shape a guest write leaves behind and the case
        //  where the derived count falls well short of the 6,656-byte block.
        AssertSucceeded (Nibblizer::NibblizeDsk (sectors, img));
        AssertSucceeded (NibbleImageCodec::Serialize (img, vector<Byte>(), out));

        Assert::AreEqual (NibbleImageCodec::kNibImageSize, out.size(),
            L"a file written from nothing takes the standard block size");
    }



    TEST_METHOD (RoundTrip_ARealDiskSurvivesTheContainerAtSectorLevel)
    {
        //  THE END-TO-END CLAIM, and the one a user would recognize: a disk
        //  goes into a nibble image and comes back out with every sector
        //  intact. Sectors -> GCR -> nib bytes -> GCR -> sectors, with the
        //  comparison at the two ends. Every step is the production path.
        DiskImage           written;
        DiskImage           reloaded;
        vector<Byte>        sectors (NibbleFormat::kImageByteSize, 0);
        vector<Byte>        nibFile;
        vector<Byte>        recovered;
        SectorDecodeReport  report;
        size_t              i = 0;

        //  Varied rather than a constant fill: a sector landing in the wrong
        //  place is invisible when every sector holds the same byte.
        for (i = 0; i < sectors.size(); i++)
        {
            sectors[i] = static_cast<Byte> ((i * 7 + (i / 256)) & 0xFF);
        }

        AssertSucceeded (Nibblizer::NibblizeDsk (sectors, written));
        AssertSucceeded (NibbleImageCodec::Serialize (written, vector<Byte>(), nibFile));

        Assert::AreEqual (NibbleImageCodec::kNibImageSize, nibFile.size(),
            L"the container is a whole nibble image");

        AssertSucceeded (NibbleImageCodec::Load (nibFile, reloaded));
        AssertSucceeded (Denibblizer::Denibblize (reloaded, DiskFormat::Dsk, recovered, report));

        //  Assert there was something to decode before comparing it, or a
        //  codec that produced an empty disk would compare equal to nothing.
        Assert::AreEqual (NibbleFormat::kTrackCount, report.GetTrackCount(),
            L"every track must have been examined");

        Assert::AreEqual (sectors.size(), recovered.size());
        Assert::AreEqual (0, memcmp (sectors.data(), recovered.data(), sectors.size()),
            L"every sector survives the trip through the nibble container");
    }



    TEST_METHOD (Serialize_KeepsAllSixteenSectorsMarkersOnATrack)
    {
        //  The padding-placement proof. A rotate-and-pad that landed inside a
        //  field would destroy one, and the sector count is how that shows.
        //
        //  ALL SIXTEEN ARE FINDABLE BY A BYTE SEARCH HERE, unlike in a packed
        //  bit stream where self-sync bytes occupy ten cells and leave half the
        //  prologues off the byte boundary. In a nibble image every nibble IS a
        //  byte, which is the one place the format is easier to inspect.
        DiskImage     img;
        vector<Byte>  sectors (NibbleFormat::kImageByteSize, 0x5A);
        vector<Byte>  nibFile;
        size_t        i        = 0;
        int           addrs    = 0;
        int           datas    = 0;

        AssertSucceeded (Nibblizer::NibblizeDsk (sectors, img));
        AssertSucceeded (NibbleImageCodec::Serialize (img, vector<Byte>(), nibFile));

        for (i = 0; i + 2 < NibbleImageCodec::kNibTrackSize; i++)
        {
            if (nibFile[i] == 0xD5 && nibFile[i + 1] == 0xAA && nibFile[i + 2] == 0x96)
            {
                addrs++;
            }

            if (nibFile[i] == 0xD5 && nibFile[i + 1] == 0xAA && nibFile[i + 2] == 0xAD)
            {
                datas++;
            }
        }

        Assert::AreEqual (16, addrs, L"all sixteen address prologues survive the padding");
        Assert::AreEqual (16, datas, L"all sixteen data prologues survive the padding");
    }



    TEST_METHOD (Serialize_PaddingMissesTheFieldsWhenTheSeamIsInside_One)
    {
        //  THE CASE THE ROTATION EXISTS FOR, and the only one that can tell
        //  whether it works. Every track this tree encodes begins at a sync
        //  gap, so the derivation seam already sits somewhere harmless and
        //  padding appended there destroys nothing -- which means the other
        //  tests here pass just as happily with the rotation disabled. Turning
        //  the bit stream first puts a data field across the seam, which is
        //  what a nibble image captured by another tool looks like.
        //
        //  Sector-level comparison rather than a marker count: a splice
        //  through the middle of a data field can leave both prologues intact
        //  and still lose the sector.
        DiskImage           written;
        DiskImage           reloaded;
        vector<Byte>        sectors (NibbleFormat::kImageByteSize, 0);
        vector<Byte>        nibFile;
        vector<Byte>        recovered;
        SectorDecodeReport  report;
        size_t              i     = 0;
        int                 track = 0;

        for (i = 0; i < sectors.size(); i++)
        {
            sectors[i] = static_cast<Byte> ((i * 11 + (i / 256)) & 0xFF);
        }

        AssertSucceeded (Nibblizer::NibblizeDsk (sectors, written));

        //  Far enough in to land inside a field rather than in the gap the
        //  encoder starts with.
        for (track = 0; track < NibbleImageCodec::kTrackCount; track++)
        {
            RotateTrackBits (written, track, 1500);
        }

        AssertSucceeded (NibbleImageCodec::Serialize (written, vector<Byte>(), nibFile));
        AssertSucceeded (NibbleImageCodec::Load (nibFile, reloaded));
        AssertSucceeded (Denibblizer::Denibblize (reloaded, DiskFormat::Dsk, recovered, report));

        Assert::AreEqual (NibbleFormat::kTrackCount, report.GetTrackCount(),
            L"every track must have been examined");
        Assert::AreEqual (0, memcmp (sectors.data(), recovered.data(), sectors.size()),
            L"padding must land in the gap, not in the field the seam runs through");
    }



    TEST_METHOD (Serialize_KeepsAnEditMadeByTheBulkRewriter)
    {
        //  THE SILENT WRITE LOSS, PINNED. `disk put` on a nibble image
        //  reported success and changed nothing: the file went into the sector
        //  buffer, RenibblizeTracks re-encoded the affected tracks through
        //  GetTrackBitsForWrite -- which bypasses WriteBit and so recorded
        //  nothing -- and this serializer, seeing every track clean, copied all
        //  thirty-five back out of the original bytes over the top of the edit.
        //
        //  It was invisible for as long as the only bit-stream writer rebuilt
        //  every track regardless of dirty state. Nothing about the WOZ path
        //  exercises it, which is why no existing test caught it and a hand
        //  round-trip through the command line did.
        DiskImage           img;
        DiskImage           reloaded;
        vector<Byte>        sectors (NibbleFormat::kImageByteSize, 0x00);
        vector<Byte>        edited;
        vector<Byte>        original;
        vector<Byte>        rewritten;
        vector<Byte>        recovered;
        SectorDecodeReport  report;
        vector<int>         changed;

        AssertSucceeded (Nibblizer::NibblizeDsk (sectors, img));
        AssertSucceeded (NibbleImageCodec::Build (img, NibbleImageCodec::kNibTrackSize, original));

        //  Reload exactly as a command would, then edit one sector.
        AssertSucceeded (NibbleImageCodec::Load (original, reloaded));

        edited = sectors;
        edited[3 * 16 * NibbleFormat::kSectorByteSize] = 0x5A;
        changed.push_back (3);

        AssertSucceeded (Nibblizer::RenibblizeTracks (edited, DiskFormat::Dsk,
                                                              changed, reloaded));
        AssertSucceeded (NibbleImageCodec::Serialize (reloaded, original, rewritten));

        Assert::IsTrue (memcmp (original.data(), rewritten.data(), original.size()) != 0,
            L"a re-encoded track must reach the file, not be copied over");

        //  And the edit is the one that arrived, not merely some difference.
        AssertSucceeded (NibbleImageCodec::Load (rewritten, img));
        AssertSucceeded (Denibblizer::Denibblize (img, DiskFormat::Dsk, recovered, report));

        Assert::AreEqual ((int) 0x5A,
                          (int) recovered[3 * 16 * NibbleFormat::kSectorByteSize],
            L"the edited byte must read back from the rewritten container");
    }



    TEST_METHOD (Serialize_PadsAShortTrackWithSyncBytes)
    {
        DiskImage     img;
        vector<Byte>  sectors (NibbleFormat::kImageByteSize, 0x00);
        vector<Byte>  out;
        size_t        i       = 0;
        size_t        syncRun = 0;
        size_t        longest = 0;

        AssertSucceeded (Nibblizer::NibblizeDsk (sectors, img));
        AssertSucceeded (NibbleImageCodec::Serialize (img, vector<Byte>(), out));

        Assert::AreEqual (NibbleImageCodec::kNibImageSize, out.size());

        //  Every byte written must be a legal nibble, or the head stalls over
        //  the padding on the next mount.
        for (i = 0; i < NibbleImageCodec::kNibTrackSize; i++)
        {
            Assert::IsTrue ((out[i] & 0x80) != 0, L"padding must have the high bit set");

            syncRun = (out[i] == 0xFF) ? syncRun + 1 : 0;

            if (syncRun > longest)
            {
                longest = syncRun;
            }
        }

        Assert::IsTrue (longest > 0, L"a padded track ends in a run of sync bytes");
    }



    //  A DOS 3.3 disk written as a nibble image, sectors varied so a misplaced
    //  one is visible.
    static void  MakeDosNibble (vector<Byte> & outSectors, vector<Byte> & outNibFile)
    {
        DiskImage  written;
        size_t     i       = 0;

        outSectors.assign (NibbleFormat::kImageByteSize, 0);

        for (i = 0; i < outSectors.size(); i++)
        {
            outSectors[i] = static_cast<Byte> ((i * 7 + (i / 256)) & 0xFF);
        }

        AssertSucceeded (Nibblizer::NibblizeDsk (outSectors, written));
        AssertSucceeded (NibbleImageCodec::Serialize (written, vector<Byte>(), outNibFile));
    }



    //  The sync of each gap is laid down with the two zero cells a drive
    //  writes after it, so the field after a guest write that ends between
    //  two of the file's bytes is readable. The shift register skips the
    //  zeros, so each track derives back to exactly the bytes of its block.
    TEST_METHOD (Load_LaysAGapsSyncDownAsSelfSyncAndDerivesBackExactly)
    {
        DiskImage     img;
        vector<Byte>  sectors;
        vector<Byte>  nibFile;
        vector<Byte>  out;
        int           track   = 0;

        MakeDosNibble (sectors, nibFile);

        AssertSucceeded (NibbleImageCodec::Load (nibFile, img));

        for (track = 0; track < NibbleImageCodec::kTrackCount; track++)
        {
            Assert::IsTrue (img.GetTrackBitCount (track) > NibbleImageCodec::kNibTrackSize * NibbleImageCodec::kBitsPerNibble,
                L"each gap's sync has its zero cells");
        }

        AssertSucceeded (NibbleImageCodec::Serialize (img, vector<Byte>(), out));

        Assert::IsTrue (out == nibFile, L"and every track derives back to the bytes of its block");
    }



    //  After a guest write of eight-cell nibbles over a gap's ten-cell sync, a
    //  track can derive more bytes than its block has room for. The surplus
    //  comes off the longest gap, here the one that wraps from the end of the
    //  track to its start, and every field on the track stays.
    TEST_METHOD (Serialize_ASurplusComesOffTheLongestGap)
    {
        constexpr size_t    kSurplus  = 30;
        constexpr size_t    kTrack0   = static_cast<size_t> (NibbleFormat::kSectorsPerTrack * NibbleFormat::kSectorByteSize);
        DiskImage           img;
        DiskImage           reloaded;
        vector<Byte>        sectors;
        vector<Byte>        nibFile;
        vector<Byte>        longer;
        vector<Byte>        out;
        vector<Byte>        recovered;
        SectorDecodeReport  report;

        MakeDosNibble (sectors, nibFile);

        AssertSucceeded (NibbleImageCodec::Load (nibFile, img));

        //  Track 0 at eight cells a byte with kSurplus more sync bytes at the
        //  end of its block: more nibbles than the block has room for.
        longer.assign (nibFile.begin(), nibFile.begin() + NibbleImageCodec::kNibTrackSize);
        longer.insert (longer.end(), kSurplus, NibbleImageCodec::kSyncNibble);

        img.ResizeTrack (0, longer.size() * NibbleImageCodec::kBitsPerNibble);
        memcpy (img.GetTrackBitsForWrite (0).data(), longer.data(), longer.size());
        img.MarkTrackDirty (0);

        AssertSucceeded (NibbleImageCodec::Serialize (img, nibFile, out), L"the track saves");

        Assert::AreEqual (NibbleImageCodec::kNibImageSize, out.size(), L"in its block");
        Assert::IsTrue   (std::equal (out.begin(), out.begin() + NibbleImageCodec::kNibTrackSize, nibFile.begin()),
            L"with the surplus taken off the gap that ends it");

        AssertSucceeded (NibbleImageCodec::Load (out, reloaded));
        AssertSucceeded (Denibblizer::Denibblize (reloaded, DiskFormat::Dsk, recovered, report));

        Assert::IsTrue (report.GetOutcome (0) == TrackDecodeOutcome::Complete, L"track 0 has all sixteen sectors");
        Assert::IsTrue (std::equal (recovered.begin(), recovered.begin() + kTrack0, sectors.begin()), L"with their bytes");
    }



    //  The bit stream to compare a loaded track with, computed the slow way: a
    //  byte is gap sync when it is $FF and the next byte on the circle either starts a
    //  field or is gap sync too. Each byte is eight cells, MSB first, with two
    //  zero cells after a gap sync byte. Returns the bit count.
    static size_t  MakeReferenceTrack (const vector<Byte> & raw, size_t trackSize, int track, vector<Byte> & outBits)
    {
        const Byte  * block    = &raw[static_cast<size_t> (track) * trackSize];
        size_t        bitCount = 0;
        size_t        i        = 0;
        size_t        at       = 0;
        size_t        next     = 0;
        int           bit      = 0;
        bool          isField  = false;
        vector<char>  isSync (trackSize, 0);

        //  Twice around, so a run that wraps is marked from its far side.
        for (i = 2 * trackSize; i > 0; i--)
        {
            at      = (i - 1) % trackSize;
            next    = i % trackSize;
            isField = block[next]                   == 0xD5 &&
                      block[(next + 1) % trackSize] == 0xAA &&
                      (block[(next + 2) % trackSize] == 0x96 || block[(next + 2) % trackSize] == 0xB5 || block[(next + 2) % trackSize] == 0xAD);

            isSync[at] = block[at] == 0xFF && (isField || isSync[next] != 0);
        }

        outBits.assign (trackSize * 10 / 8, 0);

        for (i = 0; i < trackSize; i++)
        {
            for (bit = 7; bit >= 0; bit--, bitCount++)
            {
                if (((block[i] >> bit) & 1) != 0)
                {
                    outBits[bitCount / 8] = static_cast<Byte> (outBits[bitCount / 8] | (0x80 >> (bitCount % 8)));
                }
            }

            bitCount += (isSync[i] != 0) ? 2 : 0;
        }

        outBits.resize ((bitCount + 7) / 8);

        return bitCount;
    }



    static void  AssertLoadMatchesReference (const vector<Byte> & raw, size_t trackSize, DiskImage & img)
    {
        vector<Byte>  expected;
        size_t        bitCount = 0;
        int           track    = 0;

        AssertSucceeded (NibbleImageCodec::Load (raw, img));
        Assert::AreEqual (NibbleImageCodec::kTrackCount, img.GetTrackCount());

        for (track = 0; track < NibbleImageCodec::kTrackCount; track++)
        {
            bitCount = MakeReferenceTrack (raw, trackSize, track, expected);

            Assert::AreEqual (bitCount, img.GetTrackBitCount (track), std::format (L"bit count of track {}", track).c_str());
            Assert::IsTrue   (expected == img.GetTrackBits (track),   std::format (L"bits of track {}", track).c_str());
        }
    }



    //  Writes bytes into one track's block, wrapping at the end of the block.
    static void  PutBytes (vector<Byte> & raw, size_t trackSize, int track, size_t offset, const vector<Byte> & bytes)
    {
        size_t  i = 0;

        for (i = 0; i < bytes.size(); i++)
        {
            raw[static_cast<size_t> (track) * trackSize + (offset + i) % trackSize] = bytes[i];
        }
    }



    TEST_METHOD (Load_GapSyncIsTenCellsAndEveryOtherByteIsEight)
    {
        constexpr size_t  kTrackSize   = NibbleImageCodec::kNibTrackSize;
        constexpr size_t  kAddressSync = 20;
        constexpr size_t  kDataSync    = 5;
        DiskImage         img;
        vector<Byte>      raw          = MakeImage (kTrackSize);
        vector<Byte>      tenCells     = { 0xFF, 0x3F, 0xCF, 0xF3, 0xFC };

        PutBytes (raw, kTrackSize, 0, 0,                vector<Byte> (kAddressSync, 0xFF));
        PutBytes (raw, kTrackSize, 0, kAddressSync,     { 0xD5, 0xAA, 0x96 });
        PutBytes (raw, kTrackSize, 0, 100,              vector<Byte> (kDataSync, 0xFF));
        PutBytes (raw, kTrackSize, 0, 100 + kDataSync,  { 0xD5, 0xAA, 0xAD });

        AssertLoadMatchesReference (raw, kTrackSize, img);

        Assert::AreEqual (kTrackSize * 8 + (kAddressSync + kDataSync) * 2, img.GetTrackBitCount (0));
        Assert::IsTrue   (std::equal (tenCells.begin(), tenCells.end(), img.GetTrackBits (0).begin()),
            L"four sync bytes are forty cells");
    }



    TEST_METHOD (Load_ATrackWithNoGapSyncIsTheBytesOfItsBlock)
    {
        constexpr size_t  kTrackSize = NibbleImageCodec::kNibTrackSize;
        DiskImage         img;
        vector<Byte>      raw        = MakeImage (kTrackSize);

        //  Sync before data, sync before a prologue this format does not use,
        //  sync before two bytes of a prologue, and a prologue with no sync.
        PutBytes (raw, kTrackSize, 0,  50, { 0xFF, 0xFF, 0xFF, 0x96 });
        PutBytes (raw, kTrackSize, 0, 100, { 0xFF, 0xFF, 0xD5, 0xAA, 0xB6 });
        PutBytes (raw, kTrackSize, 0, 150, { 0xFF, 0xFF, 0xD5, 0xAA, 0xFF });
        PutBytes (raw, kTrackSize, 0, 200, { 0x97, 0xD5, 0xAA, 0x96 });

        //  Sync all the way around, with no field.
        PutBytes (raw, kTrackSize, 1, 0, vector<Byte> (kTrackSize, 0xFF));

        AssertLoadMatchesReference (raw, kTrackSize, img);

        Assert::AreEqual (kTrackSize * 8, img.GetTrackBitCount (0));
        Assert::AreEqual (kTrackSize * 8, img.GetTrackBitCount (1));
        Assert::AreEqual (0, memcmp (raw.data(), img.GetTrackBits (0).data(), kTrackSize));
    }



    TEST_METHOD (Load_AGapThatWrapsTheEndOfTheBlockIsAllSelfSync)
    {
        constexpr size_t  kTrackSize = NibbleImageCodec::kNb2TrackSize;
        constexpr size_t  kSync      = 10;
        DiskImage         img;
        vector<Byte>      raw        = MakeImage (kTrackSize);
        vector<Byte>      gap        (kSync, 0xFF);
        size_t            start      = 0;
        int               track      = 0;

        gap.insert (gap.end(), { 0xD5, 0xAA, 0xAD });

        //  One track for each place the end of the block can fall in the gap
        //  and the prologue after it.
        for (track = 0; track <= static_cast<int> (gap.size()); track++)
        {
            start = kTrackSize - static_cast<size_t> (track);

            //  The bytes at both ends of the gap are not sync.
            PutBytes (raw, kTrackSize, track, start - 1, { 0x97 });
            PutBytes (raw, kTrackSize, track, start,     gap);
        }

        AssertLoadMatchesReference (raw, kTrackSize, img);

        for (track = 0; track <= static_cast<int> (gap.size()); track++)
        {
            Assert::AreEqual (kTrackSize * 8 + kSync * 2, img.GetTrackBitCount (track));
        }
    }



    TEST_METHOD (Load_UnusualTracksMatchTheReference)
    {
        constexpr size_t  kTrackSize = NibbleImageCodec::kNibTrackSize;
        DiskImage         img;
        vector<Byte>      raw        = MakeImage (kTrackSize);

        //  All sync but one prologue, so the run goes all the way around.
        PutBytes (raw, kTrackSize, 0, 0,    vector<Byte> (kTrackSize, 0xFF));
        PutBytes (raw, kTrackSize, 0, 3000, { 0xD5, 0xAA, 0x96 });

        //  A field right after a field, and a $D5 right before one.
        PutBytes (raw, kTrackSize, 1, 100, { 0xFF, 0xD5, 0xAA, 0x96, 0xD5, 0xAA, 0xAD, 0xFF, 0xD5, 0xD5, 0xAA, 0x96 });

        //  Bytes with the high bit clear around a gap.
        PutBytes (raw, kTrackSize, 2, 0,   vector<Byte> (kTrackSize, 0x00));
        PutBytes (raw, kTrackSize, 2, 100, { 0x7F, 0xFF, 0xFF, 0xFF, 0xD5, 0xAA, 0x96, 0x01 });

        AssertLoadMatchesReference (raw, kTrackSize, img);

        Assert::AreEqual (kTrackSize * 8 + (kTrackSize - 3) * 2, img.GetTrackBitCount (0));
        Assert::AreEqual (kTrackSize * 8 + 1 * 2,                img.GetTrackBitCount (1));
        Assert::AreEqual (kTrackSize * 8 + 3 * 2,                img.GetTrackBitCount (2));
    }



    TEST_METHOD (Load_ScrambledPrologueBytesMatchTheReference)
    {
        //  Mostly the bytes that matter to a gap, in a fixed scrambled order,
        //  so sync, prologues and parts of prologues are next to each other often.
        static constexpr Byte  kBytes[] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xD5, 0xD5, 0xAA, 0xAA, 0x96, 0xAD, 0xB5, 0x00 };

        DiskImage     img;
        vector<Byte>  raw (NibbleImageCodec::kNb2ImageSize, 0);
        uint32_t      seed = 1;
        size_t        i    = 0;

        for (i = 0; i < raw.size(); i++)
        {
            seed   = seed * 1664525 + 1013904223;
            raw[i] = kBytes[(seed >> 16) % std::size (kBytes)];

            //  Whole prologues, often enough that each track has many gaps.
            if ((seed >> 28) == 0 && i >= 2)
            {
                raw[i - 2] = 0xD5;
                raw[i - 1] = 0xAA;
                raw[i]     = (seed & 0x10000) != 0 ? 0x96 : 0xAD;
            }
        }

        AssertLoadMatchesReference (raw, NibbleImageCodec::kNb2TrackSize, img);

        Assert::IsTrue (img.GetTrackBitCount (0) > NibbleImageCodec::kNb2TrackSize * 8 + 100, L"the track has gaps");
    }



    TEST_METHOD (Load_ADosDiskMatchesTheReferenceOverAnEarlierLoad)
    {
        DiskImage     img;
        vector<Byte>  sectors;
        vector<Byte>  nibFile;

        MakeDosNibble (sectors, nibFile);

        //  The second load goes over the tracks of the first.
        AssertSucceeded (NibbleImageCodec::Load (vector<Byte> (NibbleImageCodec::kNibImageSize, 0xFF), img));
        AssertLoadMatchesReference (nibFile, NibbleImageCodec::kNibTrackSize, img);
    }



    TEST_METHOD (Build_EverySectorOfAThirteenSectorDiskReadsBack)
    {
        DiskImage     written;
        DiskImage     reloaded;
        vector<Byte>  sectors = Fixtures::MakeThirteenSectorBytes();
        vector<Byte>  nibFile;

        AssertSucceeded (ThirteenSectorCodec::Nibblize (sectors, NibbleFormat::kDefaultVolume, written));
        AssertSucceeded (NibbleImageCodec::Build (written, NibbleImageCodec::kNibTrackSize, nibFile));
        Assert::AreEqual (NibbleImageCodec::kNibImageSize, nibFile.size());

        AssertSucceeded (NibbleImageCodec::Load (nibFile, reloaded));

        Fixtures::AssertThirteenSectorDiskReads (reloaded, sectors);
    }



    TEST_METHOD (Serialize_ThirteenSectorTrackSurvivesRepeatedGuestWrites)
    {
        //  Each cycle is one mount: a guest rewrites all but two sectors of a
        //  track, the disk is saved, and the saved file is loaded again. A save
        //  adds sync bytes when the track has too few nibbles for its block. In
        //  the gap between an address field and its data field, they would
        //  accumulate in the two sectors the guest never writes, until those
        //  data fields were too far from their address fields.
        static constexpr int     kCycles      = 8;
        static constexpr int     kTrack       = 17;
        static constexpr int     kFirstSector = 2;
        static constexpr size_t  kTrackBase   = kTrack * ThirteenSectorCodec::kSectorsPerTrack * ThirteenSectorCodec::kSectorByteSize;

        DiskImage     built;
        vector<Byte>  sectors = Fixtures::MakeThirteenSectorBytes();
        vector<Byte>  source  = MakeThirteenSectorNib (sectors);
        vector<Byte>  saved;
        int           cycle   = 0;
        int           sector  = 0;
        size_t        base    = 0;
        size_t        i       = 0;

        for (cycle = 0; cycle < kCycles; cycle++)
        {
            DiskImage             mounted;
            vector<LocatedField>  fields;

            AssertSucceeded (NibbleImageCodec::Load (source, mounted));

            fields = Fixtures::LocateFields (mounted, kTrack);

            for (sector = kFirstSector; sector < ThirteenSectorCodec::kSectorsPerTrack; sector++)
            {
                base = kTrackBase + (size_t) sector * ThirteenSectorCodec::kSectorByteSize;

                for (i = 0; i < ThirteenSectorCodec::kSectorByteSize; i++)
                {
                    sectors[base + i] = static_cast<Byte> (i * 3 + sector + cycle);
                }

                Fixtures::WriteGuestSector (mounted, kTrack, fields, Fixtures::kDos32Write, (Byte) sector,
                                            std::span<const Byte> (sectors.data() + base, ThirteenSectorCodec::kSectorByteSize));
            }

            AssertSucceeded (NibbleImageCodec::Serialize (mounted, source, saved));
            source = saved;
        }

        AssertSucceeded (NibbleImageCodec::Load (source, built));

        Fixtures::AssertThirteenSectorDiskReads (built, sectors);
    }



    TEST_METHOD (Serialize_ThirteenSectorRewriteOnEveryMountReadsBack)
    {
        static constexpr int     kTrack  = 17;
        static constexpr int     kSector = 4;
        static constexpr size_t  kBase   = (kTrack * ThirteenSectorCodec::kSectorsPerTrack + kSector) * ThirteenSectorCodec::kSectorByteSize;

        DiskImage     reloaded;
        vector<Byte>  sectors = Fixtures::MakeThirteenSectorBytes();
        vector<Byte>  file    = MakeThirteenSectorNib (sectors);

        Fixtures::RewriteSectorOnEveryMount (kNib, file, std::span<Byte> (sectors.data() + kBase, ThirteenSectorCodec::kSectorByteSize), kTrack, Fixtures::kDos32Write, (Byte) kSector, Fixtures::kRewriteCycles);

        AssertSucceeded (NibbleImageCodec::Load (file, reloaded));

        Fixtures::AssertThirteenSectorDiskReads (reloaded, sectors);
    }



    TEST_METHOD (Serialize_SixteenSectorRewriteOnEveryMountReadsBack)
    {
        //  Sector 0 is the same sector in the drive's order and in the file's.
        static constexpr int     kTrack = 17;
        static constexpr size_t  kBase  = kTrack * NibbleFormat::kSectorsPerTrack * NibbleFormat::kSectorByteSize;

        DiskImage     reloaded;
        vector<Byte>  sectors = Fixtures::MakeSixteenSectorBytes();
        vector<Byte>  file    = MakeSixteenSectorNib (sectors);

        Fixtures::RewriteSectorOnEveryMount (kNib, file, std::span<Byte> (sectors.data() + kBase, NibbleFormat::kSectorByteSize), kTrack, Fixtures::kDos33Write, 0, Fixtures::kRewriteCycles);

        AssertSucceeded (NibbleImageCodec::Load (file, reloaded));

        Fixtures::AssertSixteenSectorDiskReads (reloaded, sectors);
    }



    TEST_METHOD (Serialize_RewrittenFieldAcrossTheStartOfTheBlockReadsBack)
    {
        //  The block starts partway into the data field the guest rewrites, so
        //  the field's last nibbles start off a byte boundary at the first cell
        //  of the track.
        static constexpr int     kTrack      = 17;
        static constexpr int     kCycles     = 3;
        static constexpr size_t  kIntoField  = 100;
        static constexpr size_t  kTrackStart = kTrack * NibbleImageCodec::kNibTrackSize;
        static constexpr size_t  kBase       = kTrack * NibbleFormat::kSectorsPerTrack * NibbleFormat::kSectorByteSize;

        DiskImage             built;
        DiskImage             reloaded;
        vector<Byte>          sectors   = Fixtures::MakeSixteenSectorBytes();
        vector<Byte>          file      = MakeSixteenSectorNib (sectors);
        vector<LocatedField>  fields;
        size_t                fieldByte = 0;

        AssertSucceeded (NibbleImageCodec::Load (file, built));

        fields    = Fixtures::LocateFields (built, kTrack);
        fieldByte = fields[Fixtures::FindAddress (fields, DiskFieldKind::Sixteen, 0).pairedField].startCell / NibbleImageCodec::kBitsPerNibble;

        std::rotate (file.begin() + kTrackStart,
                     file.begin() + kTrackStart + fieldByte + kIntoField,
                     file.begin() + kTrackStart + NibbleImageCodec::kNibTrackSize);

        Fixtures::RewriteSectorOnEveryMount (kNib, file, std::span<Byte> (sectors.data() + kBase, NibbleFormat::kSectorByteSize), kTrack, Fixtures::kDos33Write, 0, kCycles);

        AssertSucceeded (NibbleImageCodec::Load (file, reloaded));

        Fixtures::AssertSixteenSectorDiskReads (reloaded, sectors);
    }



    TEST_METHOD (Serialize_InspectorEditAfterASavedGuestWriteWritesWholeNibbles)
    {
        //  After a guest write the track has 9-cell sync in it, and a save clears
        //  the dirty flags. An inspector edit of the same track in the same mount
        //  is then the only change since the save.
        static constexpr int     kTrack        = 17;
        static constexpr int     kGuestSector  = 4;
        static constexpr int     kEditedSector = 9;
        static constexpr Byte    kGuestFill    = 0x3C;
        static constexpr Byte    kEditFill     = 0xA5;
        static constexpr size_t  kTrackBase    = kTrack * ThirteenSectorCodec::kSectorsPerTrack * ThirteenSectorCodec::kSectorByteSize;
        static constexpr size_t  kGuestBase    = kTrackBase + kGuestSector  * ThirteenSectorCodec::kSectorByteSize;
        static constexpr size_t  kEditedBase   = kTrackBase + kEditedSector * ThirteenSectorCodec::kSectorByteSize;

        DiskImage                 mounted;
        DiskImage                 reloaded;
        vector<Byte>              sectors    = Fixtures::MakeThirteenSectorBytes();
        vector<Byte>              source     = MakeThirteenSectorNib (sectors);
        vector<Byte>              saved;
        vector<SectorWriteError>  errors;
        SectorWrite               edit;
        size_t                    trackStart = kTrack * NibbleImageCodec::kNibTrackSize;
        size_t                    i          = 0;

        mounted.LoadFromBytes (DiskFormat::Nib, source, "disk.nib");
        Assert::IsTrue (mounted.IsLoaded());

        std::fill_n (sectors.begin() + kGuestBase, ThirteenSectorCodec::kSectorByteSize, kGuestFill);
        Fixtures::WriteGuestSector (mounted, kTrack, Fixtures::LocateFields (mounted, kTrack), Fixtures::kDos32Write, (Byte) kGuestSector,
                                    std::span<const Byte> (sectors.data() + kGuestBase, ThirteenSectorCodec::kSectorByteSize));

        AssertSucceeded (mounted.Serialize (saved));
        mounted.MarkSaved (saved);

        std::fill_n (sectors.begin() + kEditedBase, ThirteenSectorCodec::kSectorByteSize, kEditFill);
        edit.track  = kTrack;
        edit.sector = (Byte) kEditedSector;
        edit.bytes.fill (kEditFill);

        AssertSucceeded (SectorFieldWriter::Write (mounted, std::span (&edit, 1), SectorWritePolicy::Strict, errors));
        AssertSucceeded (mounted.Serialize (saved));

        //  Every nibble has its high bit set, and a .nib byte is one nibble.
        for (i = 0; i < NibbleImageCodec::kNibTrackSize; i++)
        {
            Assert::IsTrue ((saved[trackStart + i] & 0x80) != 0,
                std::format (L"byte {} of the track is ${:02X}, which is not a nibble", i, saved[trackStart + i]).c_str());
        }

        AssertSucceeded (NibbleImageCodec::Load (saved, reloaded));

        Fixtures::AssertThirteenSectorDiskReads (reloaded, sectors);
    }


    TEST_METHOD (GuestWrite_SixteenSectorTrackReadsOnFromTheWrite)
    {
        Fixtures::CheckNextSectorAfterGuestWrite (kNib, MakeSixteenSectorNib (Fixtures::MakeSixteenSectorBytes()), Fixtures::kDos33Write, NibbleFormat::kSectorsPerTrack, false);
    }



    TEST_METHOD (GuestWrite_ThirteenSectorTrackReadsOnFromTheWrite)
    {
        Fixtures::CheckNextSectorAfterGuestWrite (kNib, MakeThirteenSectorNib (Fixtures::MakeThirteenSectorBytes()), Fixtures::kDos32Write, ThirteenSectorCodec::kSectorsPerTrack, false);
    }



    TEST_METHOD (GuestWrite_SixteenSectorTrackReadsAfterEveryWriteInOneMount)
    {
        Fixtures::CheckNextSectorAfterGuestWrite (kNib, MakeSixteenSectorNib (Fixtures::MakeSixteenSectorBytes()), Fixtures::kDos33Write, NibbleFormat::kSectorsPerTrack, true);
    }



    TEST_METHOD (GuestWrite_ThirteenSectorTrackReadsAfterEveryWriteInOneMount)
    {
        Fixtures::CheckNextSectorAfterGuestWrite (kNib, MakeThirteenSectorNib (Fixtures::MakeThirteenSectorBytes()), Fixtures::kDos32Write, ThirteenSectorCodec::kSectorsPerTrack, true);
    }



    TEST_METHOD (GuestWrite_Nb2TrackReadsAfterEveryWriteInOneMount)
    {
        vector<Byte>  file = MakeSixteenSectorNib (Fixtures::MakeSixteenSectorBytes(), NibbleImageCodec::kNb2TrackSize);

        Assert::AreEqual (NibbleImageCodec::kNb2ImageSize, file.size());

        Fixtures::CheckNextSectorAfterGuestWrite (kNib, file, Fixtures::kDos33Write, NibbleFormat::kSectorsPerTrack, true);
    }



    TEST_METHOD (Serialize_Nb2RewriteOnEveryMountReadsBack)
    {
        //  Sector 0 is the same sector in the drive's order and in the file's.
        static constexpr int     kTrack = 17;
        static constexpr size_t  kBase  = kTrack * NibbleFormat::kSectorsPerTrack * NibbleFormat::kSectorByteSize;

        DiskImage     reloaded;
        vector<Byte>  sectors = Fixtures::MakeSixteenSectorBytes();
        vector<Byte>  file    = MakeSixteenSectorNib (sectors, NibbleImageCodec::kNb2TrackSize);

        Fixtures::RewriteSectorOnEveryMount (kNib, file, std::span<Byte> (sectors.data() + kBase, NibbleFormat::kSectorByteSize), kTrack, Fixtures::kDos33Write, 0, Fixtures::kRewriteCycles);

        Assert::AreEqual (NibbleImageCodec::kNb2ImageSize, file.size(), L"the file has 6,384-byte tracks after a save");
        AssertSucceeded  (NibbleImageCodec::Load (file, reloaded));

        Fixtures::AssertSixteenSectorDiskReads (reloaded, sectors);
    }



    TEST_METHOD (GuestWrite_AtAHalfTrackErasesOnlyWhatItOverlaps)
    {
        Fixtures::CheckTracksBesideHalfTrack (kNib, MakeSixteenSectorNib (Fixtures::MakeSixteenSectorBytes()), Fixtures::kDos33Write, NibbleFormat::kSectorsPerTrack);
    }



    TEST_METHOD (GuestWrite_AtAHalfTrackOfAThirteenSectorDiskErasesOnlyWhatItOverlaps)
    {
        Fixtures::CheckTracksBesideHalfTrack (kNib, MakeThirteenSectorNib (Fixtures::MakeThirteenSectorBytes()), Fixtures::kDos32Write, ThirteenSectorCodec::kSectorsPerTrack);
    }



    TEST_METHOD (GuestWrite_AtAHalfTrackOfAnNb2ErasesOnlyWhatItOverlaps)
    {
        vector<Byte>  file = MakeSixteenSectorNib (Fixtures::MakeSixteenSectorBytes(), NibbleImageCodec::kNb2TrackSize);

        Assert::AreEqual (NibbleImageCodec::kNb2ImageSize, file.size());

        Fixtures::CheckTracksBesideHalfTrack (kNib, file, Fixtures::kDos33Write, NibbleFormat::kSectorsPerTrack);
    }



    TEST_METHOD (GuestWrite_BesideAHalfTrackErasesOnlyWhatItOverlaps)
    {
        Fixtures::CheckHalfTrackBesideWholeTrack (kNib, MakeSixteenSectorNib (Fixtures::MakeSixteenSectorBytes()), Fixtures::kDos33Write);
    }



    TEST_METHOD (GuestWrite_BesideAHalfTrackOfAnNb2ErasesOnlyWhatItOverlaps)
    {
        Fixtures::CheckHalfTrackBesideWholeTrack (kNib, MakeSixteenSectorNib (Fixtures::MakeSixteenSectorBytes(), NibbleImageCodec::kNb2TrackSize), Fixtures::kDos33Write);
    }



    TEST_METHOD (GuestWrite_NextSectorReadsHoweverTheWriteEnds)
    {
        static constexpr size_t  kStartOffset = 3;

        struct WriteEnd
        {
            const wchar_t *  label;
            void          (* end) (Disk2NibbleEngine & drive);
        };

        static constexpr WriteEnd  kEnds[] =
        {
            { L"write mode off", [] (Disk2NibbleEngine & drive) { drive.SetWriteMode (false); } },
            { L"motor off",      [] (Disk2NibbleEngine & drive) { drive.SetMotorOn (false); } },
            { L"head step",      [] (Disk2NibbleEngine & drive) { drive.SetCurrentTrack (0); } },
            { L"reset",          [] (Disk2NibbleEngine & drive) { drive.Reset(); } },
            { L"IWM read cell",  [] (Disk2NibbleEngine & drive) { (void) drive.StepCell (false, 0); } },
        };

        vector<Byte>  file = MakeSixteenSectorNib (Fixtures::MakeSixteenSectorBytes());

        for (const WriteEnd & writeEnd : kEnds)
        {
            Disk2NibbleEngine      drive;
            DiskImage              mounted;
            vector<LocatedField>   fields;
            vector<Byte>           sector (NibbleFormat::kSectorByteSize, 0x3C);
            vector<Byte>           nibbles;
            vector<Byte>           next;
            size_t                 start  = 0;
            size_t                 bitPos = 0;

            AssertSucceeded (NibbleImageCodec::Load (file, mounted));

            fields = Fixtures::LocateFields (mounted, Fixtures::kDriveTrack);
            next   = Fixtures::GetNextSectorBytes (mounted, Fixtures::kDriveTrack, fields, Fixtures::kDos33Write.kind, Fixtures::kDriveSector);
            start  = Fixtures::GetWriteStart (mounted, Fixtures::kDriveTrack, fields, Fixtures::kDos33Write.kind, Fixtures::kDriveSector);

            Fixtures::InsertInDrive    (drive, mounted, Fixtures::kDriveTrack);
            Fixtures::LatchGuestSector (drive, start + kStartOffset, Fixtures::kDos33Write, sector);

            bitPos = drive.GetBitPosition();
            writeEnd.end (drive);

            while (nibbles.size() < 2 * next.size())
            {
                nibbles.push_back (TrackBitReader::ReadNibbleAt (mounted, Fixtures::kDriveTrack, bitPos));
            }

            Assert::IsTrue (Fixtures::HasSequence (nibbles, next), writeEnd.label);
        }
    }
};
