#include "Pch.h"
#include "../EhmTestHelper.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/Denibblizer.h"
#include "Machines/Apple2/Common/Disk2NibbleEngine.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "Machines/Apple2/Common/TrackstarImageCodec.h"
#include "GuestWriteFixtures.h"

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

    using Fixtures = GuestWriteFixtures;

    static constexpr Fixtures::TrackCodec  kTrackstar = { TrackstarImageCodec::Load, TrackstarImageCodec::Serialize };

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



    static vector<Byte>  MakeSixteenSectorApp (const vector<Byte> & sectors)
    {
        DiskImage     built;
        vector<Byte>  file;

        AssertSucceeded (Nibblizer::NibblizeDsk (sectors, built));
        AssertSucceeded (TrackstarImageCodec::Serialize (built, vector<Byte>(), file));

        return file;
    }



    static vector<Byte>  MakeThirteenSectorApp (const vector<Byte> & sectors)
    {
        DiskImage     built;
        vector<Byte>  file;

        AssertSucceeded (ThirteenSectorCodec::Nibblize (sectors, NibbleFormat::kDefaultVolume, built));
        AssertSucceeded (TrackstarImageCodec::Serialize (built, vector<Byte>(), file));

        return file;
    }



    //  A 40-track file as 80 tracks. Each half track is a copy of the whole
    //  track before it.
    static vector<Byte>  MakeEightyTrackApp (const vector<Byte> & forty)
    {
        vector<Byte>  eighty;
        int           track = 0;

        for (track = 0; track < TrackstarImageCodec::kEightyTracks; track++)
        {
            auto  block = forty.begin() + static_cast<ptrdiff_t> (track / 2) * kBlock;

            eighty.insert (eighty.end(), block, block + kBlock);
            eighty[static_cast<size_t> (track) * kBlock + TrackstarImageCodec::kTrackFlagOffset] = TrackstarImageCodec::kEightyTrackFlag;
        }

        return eighty;
    }



    //  A 40-track file whose drive track has a stored length of 0.
    static vector<Byte>  MakeZeroLengthApp (const vector<Byte> & sectors)
    {
        static constexpr size_t  kLengthByte = Fixtures::kDriveTrack * kBlock + kLengthAt;

        vector<Byte>  file = MakeSixteenSectorApp (sectors);

        file[kLengthByte]     = 0;
        file[kLengthByte + 1] = 0;

        return file;
    }



    TEST_METHOD (GuestWrite_EightyTrackImageReadsOnFromTheWrite)
    {
        static constexpr int  kSlotsPerTrack = 2;

        vector<Byte>  file = MakeEightyTrackApp (MakeSixteenSectorApp (Fixtures::MakeSixteenSectorBytes()));

        Assert::IsTrue (TrackstarImageCodec::IsTrackstarImage (file));

        Fixtures::CheckNextSectorAfterGuestWrite (kTrackstar, file, Fixtures::kDos33Write, NibbleFormat::kSectorsPerTrack, true, kSlotsPerTrack);
    }



    //  A write on a whole track overlaps the half track to either side of it.
    TEST_METHOD (GuestWrite_EightyTrackImageChangesOnlyTheTracksItOverlaps)
    {
        static constexpr int     kSlot        = Fixtures::kDriveTrack * 2;
        static constexpr size_t  kStartOffset = 3;

        Disk2NibbleEngine     drive;
        DiskImage             mounted;
        vector<Byte>          file   = MakeEightyTrackApp (MakeSixteenSectorApp (Fixtures::MakeSixteenSectorBytes()));
        vector<Byte>          sector (NibbleFormat::kSectorByteSize, 0x3C);
        vector<Byte>          saved;
        vector<LocatedField>  fields;
        size_t                start  = 0;
        int                   track  = 0;

        AssertSucceeded (TrackstarImageCodec::Load (file, mounted));

        fields = Fixtures::LocateFields  (mounted, kSlot);
        start  = Fixtures::GetWriteStart (mounted, kSlot, fields, Fixtures::kDos33Write.kind, Fixtures::kDriveSector);

        Fixtures::InsertInDrive    (drive, mounted, Fixtures::kDriveTrack);
        Fixtures::LatchGuestSector (drive, start + kStartOffset, Fixtures::kDos33Write, sector);
        drive.SetWriteMode (false);

        AssertSucceeded  (TrackstarImageCodec::Serialize (mounted, file, saved));
        Assert::AreEqual (TrackstarImageCodec::kEightyTrackSize, saved.size());
        Assert::AreEqual (ReadLength (file, kSlot), ReadLength (saved, kSlot), L"the written track is as long as the one it replaces");

        for (track = 0; track < TrackstarImageCodec::kEightyTracks; track++)
        {
            size_t  offset = static_cast<size_t> (track) * kBlock;
            bool    isSame = memcmp (&file[offset], &saved[offset], kBlock) == 0;
            bool    isNear = std::abs (track - kSlot) <= 1;

            Assert::AreEqual (!isNear, isSame, std::format (L"track entry {}", track).c_str());
        }
    }



    //  The half tracks beside the written track are as the file has them, with
    //  no write to them since the disk was inserted.
    TEST_METHOD (GuestWrite_BesideLoadedHalfTracksErasesOnlyWhatItOverlaps)
    {
        static constexpr int     kSlot         = Fixtures::kDriveTrack * 2;
        static constexpr int     kQuarterTrack = Fixtures::kDriveTrack * DiskImage::kQuarterTracksPerWholeTrack;
        static constexpr int     kReach        = DiskImage::kQuarterTracksPerWholeTrack / 2;
        static constexpr size_t  kStartOffset  = 3;

        DiskImage             before;
        DiskImage             mounted;
        DiskImage             reloaded;
        vector<Byte>          file    = MakeEightyTrackApp (MakeSixteenSectorApp (Fixtures::MakeSixteenSectorBytes()));
        vector<Byte>          sector (NibbleFormat::kSectorByteSize, 0x3C);
        vector<Byte>          saved;
        vector<LocatedField>  fields;
        size_t                start   = 0;
        size_t                length  = Fixtures::GetWriteLength (Fixtures::kDos33Write, sector);
        size_t                outside = 0;

        AssertSucceeded (TrackstarImageCodec::Load (file, before));
        AssertSucceeded (TrackstarImageCodec::Load (file, mounted));

        fields = Fixtures::LocateFields  (before, kSlot);
        start  = Fixtures::GetWriteStart (before, kSlot, fields, Fixtures::kDos33Write.kind, Fixtures::kDriveSector) + kStartOffset;

        Fixtures::WriteAtQuarterTrack (mounted, kQuarterTrack, start, Fixtures::kDos33Write, sector);

        AssertSucceeded (TrackstarImageCodec::Serialize (mounted, file, saved));
        AssertSucceeded (TrackstarImageCodec::Load (saved, reloaded));
        Fixtures::AssertEveryByteIsANibble (reloaded);

        for (int quarterTrack = kQuarterTrack - kReach; quarterTrack <= kQuarterTrack + kReach; quarterTrack += 2 * kReach)
        {
            outside = Fixtures::AssertLosesOnlyWhatIsErased (before, mounted, &reloaded, quarterTrack, start, length, L"write at the whole track");

            Assert::AreEqual ((size_t) NibbleFormat::kSectorsPerTrack - 1, outside, L"the write must erase part of one sector");
        }
    }



    TEST_METHOD (GuestWrite_AtAHalfTrackOfAnEightyTrackImageErasesOnlyWhatItOverlaps)
    {
        static constexpr int  kSlotsPerTrack = 2;

        Fixtures::CheckTracksBesideHalfTrack (kTrackstar, MakeEightyTrackApp (MakeSixteenSectorApp (Fixtures::MakeSixteenSectorBytes())),
                                              Fixtures::kDos33Write, NibbleFormat::kSectorsPerTrack, kSlotsPerTrack);
    }



    TEST_METHOD (GuestWrite_AtAHalfTrackOfAFortyTrackImageErasesOnlyWhatItOverlaps)
    {
        Fixtures::CheckTracksBesideHalfTrack (kTrackstar, MakeSixteenSectorApp (Fixtures::MakeSixteenSectorBytes()), Fixtures::kDos33Write, NibbleFormat::kSectorsPerTrack);
    }



    TEST_METHOD (GuestWrite_BesideAHalfTrackOfAnEightyTrackImageErasesOnlyWhatItOverlaps)
    {
        static constexpr int  kSlotsPerTrack = 2;

        Fixtures::CheckHalfTrackBesideWholeTrack (kTrackstar, MakeEightyTrackApp (MakeSixteenSectorApp (Fixtures::MakeSixteenSectorBytes())),
                                                  Fixtures::kDos33Write, kSlotsPerTrack);
    }



    //  A write at a half track for more than a turn. The whole tracks beside it
    //  have no nibble left, and each is saved at the length it was loaded with.
    TEST_METHOD (Serialize_AnErasedTrackHasTheLengthItWasLoadedWith)
    {
        static constexpr int  kErasedTracks[] = { Fixtures::kDriveTrack, Fixtures::kDriveTrack + 1 };

        Disk2NibbleEngine  drive;
        DiskImage          mounted;
        DiskImage          reloaded;
        vector<Byte>       file = MakeSixteenSectorApp (Fixtures::MakeSixteenSectorBytes());
        vector<Byte>       saved;
        size_t             cell = 0;

        AssertSucceeded (TrackstarImageCodec::Load (file, mounted));

        Fixtures::InsertAt (drive, mounted, Fixtures::kHalfTrack);
        drive.SetWriteMode (true);

        for (cell = 0; cell <= mounted.GetTrackBitCount (Fixtures::kDriveTrack); cell++)
        {
            (void) drive.StepCell (true, 1);
        }

        drive.SetWriteMode (false);

        AssertSucceeded (TrackstarImageCodec::Serialize (mounted, file, saved));
        Assert::IsTrue  (TrackstarImageCodec::IsTrackstarImage (saved), L"the saved file must be a Trackstar image");
        AssertSucceeded (TrackstarImageCodec::Load (saved, reloaded));
        Fixtures::AssertEveryByteIsANibble (reloaded);

        for (int track : kErasedTracks)
        {
            const vector<Byte> &  bits = mounted.GetTrackBits (track);

            Assert::IsTrue   (std::ranges::all_of (bits, [] (Byte value) { return value == 0; }), L"the whole track must be erased");
            Assert::AreEqual (ReadLength (file, track), ReadLength (saved, track), std::format (L"the stored length of track {}", track).c_str());
        }
    }



    //  A copy-protected track with nonstandard prologues. A guest writes sync
    //  wider than 8 cells and some nibbles in one of its gaps, on each mount.
    TEST_METHOD (Serialize_ATrackWithNoStandardFieldHasTheLengthItWasLoadedWith)
    {
        static constexpr int     kTrack      = Fixtures::kDriveTrack;
        static constexpr size_t  kFieldBytes = 400;
        static constexpr size_t  kGapBytes   = 24;
        static constexpr size_t  kStart      = (kFieldBytes + 4) * NibbleImageCodec::kBitsPerNibble;
        const vector<Byte>       written     = { 0xD4, 0xAA, 0x96, 0xB7 };

        vector<Byte>  file   = MakeSixteenSectorApp (Fixtures::MakeSixteenSectorBytes());
        vector<Byte>  saved;
        size_t        offset = kTrack * kBlock + kDataOffset;
        size_t        length = ReadLength (file, kTrack);
        size_t        i      = 0;
        int           cycle  = 0;

        for (i = 0; i < length; i++)
        {
            file[offset + length - i - 1] = (i % (kFieldBytes + kGapBytes) < kFieldBytes) ? static_cast<Byte> (i % 2 == 0 ? 0xD4 : 0xAB) : NibbleImageCodec::kSyncNibble;
        }

        for (cycle = 0; cycle < Fixtures::kRewriteCycles; cycle++)
        {
            Disk2NibbleEngine  drive;
            DiskImage          mounted;
            DiskImage          reloaded;

            AssertSucceeded (TrackstarImageCodec::Load (file, mounted));

            Fixtures::InsertInDrive (drive, mounted, kTrack);

            while (drive.GetBitPosition() != kStart)
            {
                drive.Tick (Disk2NibbleEngine::kCyclesPerBit);
            }

            drive.SetWriteMode (true);

            for (i = 0; i < 5; i++)
            {
                Fixtures::LatchGuestNibble (drive, NibbleImageCodec::kSyncNibble, 10);
            }

            for (Byte nibble : written)
            {
                Fixtures::LatchGuestNibble (drive, nibble, 8);
            }

            drive.SetWriteMode (false);

            AssertSucceeded  (TrackstarImageCodec::Serialize (mounted, file, saved));
            AssertSucceeded  (TrackstarImageCodec::Load (saved, reloaded));
            Assert::AreEqual (length, ReadLength (saved, kTrack), std::format (L"the stored length after save {}", cycle + 1).c_str());
            Assert::IsTrue   (Fixtures::HasSequence (reloaded.GetTrackBits (kTrack), written), L"the nibbles written must be in the file");
            Fixtures::AssertEveryByteIsANibble (reloaded);

            file = saved;
        }
    }



    TEST_METHOD (GuestWrite_ZeroLengthTrackReadsOnFromTheWrite)
    {
        Fixtures::CheckNextSectorAfterGuestWrite (kTrackstar, MakeZeroLengthApp (Fixtures::MakeSixteenSectorBytes()), Fixtures::kDos33Write, NibbleFormat::kSectorsPerTrack, false);
    }



    TEST_METHOD (Serialize_ZeroLengthTrackRewriteOnEveryMountReadsBack)
    {
        //  Sector 0 is the same sector in the drive's order and in the file's.
        static constexpr size_t  kBase = Fixtures::kDriveTrack * NibbleFormat::kSectorsPerTrack * NibbleFormat::kSectorByteSize;

        DiskImage     reloaded;
        vector<Byte>  sectors = Fixtures::MakeSixteenSectorBytes();
        vector<Byte>  file    = MakeZeroLengthApp (sectors);

        Fixtures::RewriteSectorOnEveryMount (kTrackstar, file, std::span<Byte> (sectors.data() + kBase, NibbleFormat::kSectorByteSize), Fixtures::kDriveTrack, Fixtures::kDos33Write, 0, Fixtures::kRewriteCycles);

        Assert::AreEqual (TrackstarImageCodec::kMaxDataSize, ReadLength (file, Fixtures::kDriveTrack), L"the rewritten track has the length it was loaded with");
        AssertSucceeded  (TrackstarImageCodec::Load (file, reloaded));

        Fixtures::AssertSixteenSectorDiskReads (reloaded, sectors);
    }



    TEST_METHOD (GuestWrite_SixteenSectorTrackReadsOnFromTheWrite)
    {
        Fixtures::CheckNextSectorAfterGuestWrite (kTrackstar, MakeSixteenSectorApp (Fixtures::MakeSixteenSectorBytes()), Fixtures::kDos33Write, NibbleFormat::kSectorsPerTrack, false);
    }



    TEST_METHOD (GuestWrite_ThirteenSectorTrackReadsOnFromTheWrite)
    {
        Fixtures::CheckNextSectorAfterGuestWrite (kTrackstar, MakeThirteenSectorApp (Fixtures::MakeThirteenSectorBytes()), Fixtures::kDos32Write, ThirteenSectorCodec::kSectorsPerTrack, false);
    }



    TEST_METHOD (Serialize_SixteenSectorRewriteOnEveryMountReadsBack)
    {
        //  Sector 0 is the same sector in the drive's order and in the file's.
        static constexpr int     kTrack = 17;
        static constexpr size_t  kBase  = kTrack * NibbleFormat::kSectorsPerTrack * NibbleFormat::kSectorByteSize;

        DiskImage     reloaded;
        vector<Byte>  sectors = Fixtures::MakeSixteenSectorBytes();
        vector<Byte>  file    = MakeSixteenSectorApp (sectors);
        size_t        length  = ReadLength (file, kTrack);

        Fixtures::RewriteSectorOnEveryMount (kTrackstar, file, std::span<Byte> (sectors.data() + kBase, NibbleFormat::kSectorByteSize), kTrack, Fixtures::kDos33Write, 0, Fixtures::kRewriteCycles);

        Assert::AreEqual (length, ReadLength (file, kTrack), L"a rewritten track is as long as the one it replaces");
        AssertSucceeded  (TrackstarImageCodec::Load (file, reloaded));

        Fixtures::AssertEveryByteIsANibble     (reloaded);
        Fixtures::AssertSixteenSectorDiskReads (reloaded, sectors);
    }



    TEST_METHOD (Serialize_ThirteenSectorRewriteOnEveryMountReadsBack)
    {
        static constexpr int     kTrack  = 17;
        static constexpr int     kSector = 4;
        static constexpr size_t  kBase   = (kTrack * ThirteenSectorCodec::kSectorsPerTrack + kSector) * ThirteenSectorCodec::kSectorByteSize;

        DiskImage     reloaded;
        vector<Byte>  sectors = Fixtures::MakeThirteenSectorBytes();
        vector<Byte>  file    = MakeThirteenSectorApp (sectors);
        size_t        length  = ReadLength (file, kTrack);

        Fixtures::RewriteSectorOnEveryMount (kTrackstar, file, std::span<Byte> (sectors.data() + kBase, ThirteenSectorCodec::kSectorByteSize), kTrack, Fixtures::kDos32Write, (Byte) kSector, Fixtures::kRewriteCycles);

        Assert::AreEqual (length, ReadLength (file, kTrack), L"a rewritten track is as long as the one it replaces");
        AssertSucceeded  (TrackstarImageCodec::Load (file, reloaded));

        Fixtures::AssertEveryByteIsANibble      (reloaded);
        Fixtures::AssertThirteenSectorDiskReads (reloaded, sectors);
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
