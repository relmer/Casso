#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CaptureTestTracks.h"
#include "CassoLink/Session/FatTrackWrite.h"
#include "CassoLink/Session/RawWriteStream.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskFieldFormat.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using UnitTestHelpers::ExpectedEhmAssert;





////////////////////////////////////////////////////////////////////////////////
//
//  FatTrackWriteTests
//
//  A raw write's tracks for WOZ images with a fat track, built in memory,
//  the steps of the fat-track experiment, the parse of its positions, and the count of verified sectors in a track of nibbles.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FatTrackWriteTests)
{
public:

    static constexpr Byte    kVolume      = 254;
    static constexpr Byte    kSync        = 0xFF;
    static constexpr size_t  kSyncRun     = 5;
    static constexpr int     kRingTrack   = 5;
    static constexpr int     kBadSector   = 7;
    static constexpr int     kTurn        = 51200;
    static constexpr int     kTooShort    = 1000;
    static constexpr int     kOutOfRange  = RawWriteStream::kWritablePositions;
    static constexpr size_t  kWozSectors  = 16;
    static constexpr size_t  kWozSyncs    = 20;
    static constexpr size_t  kWozNibbles  = 340;
    static constexpr size_t  kNoiseZeros  = 5;
    static constexpr size_t  kNoiseEvery  = 10;
    static constexpr int     kLowTrack    = 0;
    static constexpr int     kHalfBelow   = 18;
    static constexpr int     kHalfAbove   = 22;
    static constexpr int     kTrackSix    = 24;
    static constexpr int     kOtherTrack  = 9;

    static constexpr size_t  kLaterStart  = 12345;
    static constexpr size_t  kDataStep    = 7;
    static constexpr size_t  kOtherStep   = 13;

    //  The erases of tracks 5 and 6: from 4.5 to 6.5, a half track apart.
    inline static const std::vector<int>  kBandErases = { kHalfBelow, FatTrackWrite::kRingTrack, kHalfAbove, kTrackSix, 26 };

    using Bits = std::vector<uint8_t>;


    ////////////////////////////////////////////////////////////////////////
    //
    //  Nibble tracks
    //
    ////////////////////////////////////////////////////////////////////////

    static void AppendSync (std::vector<Byte> & ioNibbles)
    {
        ioNibbles.insert (ioNibbles.end(), kSyncRun, kSync);
    }


    static void Append44 (Byte value, std::vector<Byte> & ioNibbles)
    {
        Byte  odd  = 0;
        Byte  even = 0;



        DiskFieldFormat::Encode44 (value, odd, even);
        ioNibbles.push_back (odd);
        ioNibbles.push_back (even);
    }


    static void AppendAddressField (Byte track, Byte sector, std::vector<Byte> & ioNibbles)
    {
        AppendSync (ioNibbles);
        ioNibbles.insert (ioNibbles.end(), { NibbleFormat::kProlog0, NibbleFormat::kProlog1, NibbleFormat::kAddressProlog2 });
        Append44 (kVolume, ioNibbles);
        Append44 (track,   ioNibbles);
        Append44 (sector,  ioNibbles);
        Append44 ((Byte) (kVolume ^ track ^ sector), ioNibbles);
        ioNibbles.insert (ioNibbles.end(), { 0xDE, 0xAA, 0xEB });
    }


    static void AppendDataField (Byte seed, size_t step, bool isSpoiled, std::vector<Byte> & ioNibbles)
    {
        std::vector<Byte>  sector (NibbleFormat::kSectorByteSize, 0);
        std::vector<Byte>  body;
        Byte               checksum = 0;



        for (size_t i = 0; i < sector.size(); i++)
        {
            sector[i] = (Byte) (seed + i * step);
        }

        DiskFieldFormat::EncodeData (DiskFieldKind::Sixteen, sector, body, checksum);

        if (isSpoiled)
        {
            checksum = DiskFieldFormat::TranslateValue (DiskFieldKind::Sixteen, (Byte) (DiskFieldFormat::TranslateNibble (DiskFieldKind::Sixteen, checksum) + 1));
        }

        AppendSync (ioNibbles);
        ioNibbles.insert (ioNibbles.end(), { NibbleFormat::kProlog0, NibbleFormat::kProlog1, NibbleFormat::kDataProlog2 });
        ioNibbles.insert (ioNibbles.end(), body.begin(), body.end());
        ioNibbles.push_back (checksum);
        ioNibbles.insert (ioNibbles.end(), { 0xDE, 0xAA, 0xEB });
    }


    //  A 16-sector track. As on the ring's track 6, every address field has
    //  track 5. The data field of `badSector` has a bad checksum.
    //  Each byte of a sector's data is `step` more than the one before it.
    static std::vector<Byte> MakeNibbleTrack (int badSector, int repeats, int track = kRingTrack, size_t step = kDataStep)
    {
        std::vector<Byte>  nibbles;



        for (int repeat = 0; repeat < repeats; repeat++)
        {
            for (int sector = 0; sector < NibbleFormat::kSectorsPerTrack; sector++)
            {
                AppendAddressField ((Byte) track, (Byte) sector, nibbles);
                AppendDataField    ((Byte) sector, step, sector == badSector, nibbles);
            }
        }

        AppendSync (nibbles);

        return nibbles;
    }


    ////////////////////////////////////////////////////////////////////////
    //
    //  WOZ files
    //
    ////////////////////////////////////////////////////////////////////////

    static void AppendByte (Byte value, size_t zeros, Bits & ioBits)
    {
        for (int bit = 7; bit >= 0; bit--)
        {
            ioBits.push_back ((uint8_t) ((value >> bit) & 1));
        }

        ioBits.insert (ioBits.end(), zeros, 0);
    }


    //  A bit track at one quarter-track position: sync bytes, then nibbles
    //  that differ with the seed, for each of 16 sectors. With `noiseEvery`,
    //  one nibble in that many has more zero bits after it than a drive can
    //  read, as between two tracks.
    static WozSyntheticTrack MakeWozTrack (uint32_t seed, int quarterTrack, size_t noiseEvery = 0)
    {
        Bits               bits;
        std::vector<Byte>  packed;
        WozSyntheticTrack  track;



        for (size_t sector = 0; sector < kWozSectors; sector++)
        {
            for (size_t sync = 0; sync < kWozSyncs; sync++)
            {
                AppendByte (kSync, RawWriteStream::kSyncZeros, bits);
            }

            for (size_t nibble = 0; nibble < kWozNibbles; nibble++)
            {
                seed = seed * 1103515245 + 12345;
                AppendByte ((Byte) (0x96 | (seed >> 16)), noiseEvery > 0 && nibble % noiseEvery == 0 ? kNoiseZeros : 0, bits);
            }
        }

        packed.assign ((bits.size() + 7) / 8, 0);

        for (size_t at = 0; at < bits.size(); at++)
        {
            packed[at / 8] = (Byte) (packed[at / 8] | (bits[at] << (7 - at % 8)));
        }

        track.isFlux        = false;
        track.bitCount      = bits.size();
        track.data          = packed;
        track.quarterTracks = { quarterTrack };

        return track;
    }


    //  The tracks of the fat-track disk: 0, 4, the half tracks 4.5 and 5.5,
    //  5, 6 and 7, each with a distinct seed. Without the ring, track 5 is
    //  left out.
    static std::vector<Byte> MakeFatWoz (bool hasRing)
    {
        HRESULT                         hr   = S_OK;
        std::vector<WozSyntheticTrack>  tracks;
        std::vector<Byte>               file;
        uint32_t                        seed = 1;



        for (int position : { kLowTrack, FatTrackWrite::kBelow, kHalfBelow, FatTrackWrite::kRingTrack, kHalfAbove, kTrackSix, FatTrackWrite::kAbove })
        {
            bool  isRing = position == FatTrackWrite::kRingTrack;

            if (!isRing || hasRing)
            {
                tracks.push_back (MakeWozTrack (seed, position));
            }

            seed++;
        }

        hr = WozLoader::BuildSyntheticV21 (tracks, file);
        Assert::IsTrue (SUCCEEDED (hr));

        return file;
    }


    static std::vector<int> GetPositions (const std::vector<FatTrackStep> & steps, FatTrackStep::Kind kind)
    {
        std::vector<int>  positions;



        for (const FatTrackStep & step : steps)
        {
            if (step.kind == kind)
            {
                positions.push_back (step.position);
            }
        }

        return positions;
    }


    static std::vector<int> GetRange (int first, int last)
    {
        std::vector<int>  positions;



        for (int position = first; position <= last; position++)
        {
            positions.push_back (position);
        }

        return positions;
    }


    //  One stream with 16 sectors, at every quarter track of a range.
    static WozSyntheticTrack MakeSectorTrack (int first, int last, int track = kRingTrack)
    {
        Bits  bits;



        for (Byte nibble : MakeNibbleTrack (-1, 1, track))
        {
            AppendByte (nibble, nibble == kSync ? RawWriteStream::kSyncZeros : 0, bits);
        }

        return CaptureTestTracks::MakeTrack (bits, GetRange (first, last));
    }


    //  A stream of nibbles that starts `start` bits into the track, as another
    //  read of it does, at every quarter track of a range.
    static WozSyntheticTrack MakeRead (const std::vector<Byte> & nibbles, size_t start, int first, int last)
    {
        Bits  bits;



        for (Byte nibble : nibbles)
        {
            AppendByte (nibble, nibble == kSync ? RawWriteStream::kSyncZeros : 0, bits);
        }

        std::rotate (bits.begin(), bits.begin() + (ptrdiff_t) start, bits.end());

        return CaptureTestTracks::MakeTrack (bits, GetRange (first, last));
    }


    static std::vector<Byte> MakeWoz (const std::vector<WozSyntheticTrack> & tracks)
    {
        std::vector<Byte>  file;



        AssertSucceeded (WozLoader::BuildSyntheticV21 (tracks, file));

        return file;
    }


    //  The tracks a raw write has, and those the image has.
    static std::vector<RawWriteTrack> GetTracks (const std::vector<Byte> & file, std::vector<RawWriteTrack> & outSeparate)
    {
        std::vector<RawWriteTrack>  tracks;
        std::vector<RawWriteSkip>   skipped;
        DiskImage                   image;
        int                         tooLong = -1;



        AssertSucceeded (RawWriteStream::ListImageTracks (file, image, outSeparate, skipped, tooLong));
        AssertSucceeded (RawWriteStream::GetImageTracks  (file, tracks, skipped, tooLong));

        return tracks;
    }


    static std::vector<int> GetPositions (const std::vector<RawWriteTrack> & tracks)
    {
        std::vector<int>  positions;



        for (const RawWriteTrack & track : tracks)
        {
            positions.push_back (track.position);
        }

        return positions;
    }


    static void AssertSamePlan (const std::vector<RawWriteTrack> & expected, const std::vector<RawWriteTrack> & actual)
    {
        Assert::AreEqual (expected.size(), actual.size());

        for (size_t at = 0; at < expected.size(); at++)
        {
            Assert::AreEqual (expected[at].position, actual[at].position);
            Assert::AreEqual (expected[at].isErase,  actual[at].isErase);
            Assert::IsTrue   (expected[at].stream.values == actual[at].stream.values);
            Assert::IsTrue   (expected[at].stream.zeros  == actual[at].stream.zeros);
            Assert::IsFalse  (FatTrackWrite::IsBandStep (actual[at]));
        }
    }


    ////////////////////////////////////////////////////////////////////////
    //
    //  TryParsePositions
    //
    ////////////////////////////////////////////////////////////////////////

    TEST_METHOD (TryParsePositions_ReadsOneOrMoreNumbers)
    {
        std::vector<int>  one;
        std::vector<int>  two;



        Assert::IsTrue (FatTrackWrite::TryParsePositions ("22", one));
        Assert::IsTrue (one == std::vector<int> ({ 22 }));

        Assert::IsTrue (FatTrackWrite::TryParsePositions ("19,22", two));
        Assert::IsTrue (two == std::vector<int> ({ 19, 22 }));
    }


    TEST_METHOD (TryParsePositions_RejectsAnEmptyListAndABadEntry)
    {
        std::vector<int>  positions = { 1, 2, 3 };



        for (const char * pszText : { "", "a", "19,,22", "19,a", ",19", "19 22" })
        {
            Assert::IsFalse (FatTrackWrite::TryParsePositions (pszText, positions), std::format (L"'{}' is a bad list", TextEncoding::NarrowToWide (pszText)).c_str());
            Assert::IsTrue  (positions.empty(), L"a bad list has no positions");
        }
    }


    ////////////////////////////////////////////////////////////////////////
    //
    //  CountSectors
    //
    ////////////////////////////////////////////////////////////////////////

    TEST_METHOD (CountSectors_CountsEachVerifiedSector)
    {
        std::vector<Byte>  track = MakeNibbleTrack (-1, 1);



        Assert::AreEqual (NibbleFormat::kSectorsPerTrack, FatTrackWrite::CountSectors (track));
    }


    TEST_METHOD (CountSectors_LeavesOutASectorWhoseDataIsBad)
    {
        std::vector<Byte>  track = MakeNibbleTrack (kBadSector, 1);



        Assert::AreEqual (NibbleFormat::kSectorsPerTrack - 1, FatTrackWrite::CountSectors (track));
    }


    TEST_METHOD (CountSectors_CountsASectorOnceInTwoTurns)
    {
        std::vector<Byte>  track = MakeNibbleTrack (-1, 2);



        Assert::AreEqual (NibbleFormat::kSectorsPerTrack, FatTrackWrite::CountSectors (track));
    }


    TEST_METHOD (CountSectors_OfNoNibbles_IsZero)
    {
        std::vector<Byte>  nothing;
        std::vector<Byte>  noise (NibbleFormat::kSectorByteSize, 0x96);



        Assert::AreEqual (0, FatTrackWrite::CountSectors (nothing));
        Assert::AreEqual (0, FatTrackWrite::CountSectors (noise));
    }


    ////////////////////////////////////////////////////////////////////////
    //
    //  PlanImage
    //
    ////////////////////////////////////////////////////////////////////////

    //  Archon's layout: one stream from 4.75 to 6.5, and a track to either
    //  side of it. The erases are a half track apart, and the ring is once at
    //  the middle, ahead of tracks 4 and 7.
    TEST_METHOD (GetImageTracks_WritesAFatTrackOfTwoTracks_AsErasesAndOneRing)
    {
        std::vector<Byte>           file     = MakeWoz ({ MakeWozTrack (1, kLowTrack), MakeWozTrack (2, FatTrackWrite::kBelow), MakeSectorTrack (19, 26), MakeWozTrack (3, FatTrackWrite::kAbove) });
        std::vector<RawWriteTrack>  separate;
        std::vector<RawWriteTrack>  tracks   = GetTracks (file, separate);
        const std::vector<int>      expected ({ 18, 20, 22, 24, 26, 22, kLowTrack, FatTrackWrite::kBelow, FatTrackWrite::kAbove });
        const size_t                ring   = 5;



        Assert::IsTrue (GetPositions (tracks) == expected, L"the erases, the ring at 5.5, and then the other tracks");

        for (size_t at = 0; at < tracks.size(); at++)
        {
            FatTrackPart  part = at < ring ? FatTrackPart::Erase : at == ring ? FatTrackPart::Ring : FatTrackPart::None;

            Assert::IsTrue (tracks[at].fatPart == part, std::format (L"the part of step {}", at).c_str());
        }

        Assert::IsTrue (GetPositions (separate) == std::vector<int> ({ kLowTrack, FatTrackWrite::kBelow, FatTrackWrite::kRingTrack, kTrackSix, FatTrackWrite::kAbove }));
        Assert::IsTrue (tracks[ring].stream.values == separate[2].stream.values, L"the ring is the image's track 5");
        Assert::IsTrue (tracks[ring].stream.zeros  == separate[2].stream.zeros,  L"the ring's zeros");

        Assert::AreEqual (std::string ("Tracks 5 and 6 are one extra-wide track. They will be written as one track at 5.5."), FatTrackWrite::DescribeRings (tracks));
        Assert::AreEqual (std::string(), FatTrackWrite::DescribeLeftOut (tracks));
    }


    //  No position is below track 0, so a fat track of tracks 0 and 1 has no
    //  erase there.
    TEST_METHOD (GetImageTracks_OfAFatTrackAtTrackZero_ErasesFromTrackZero)
    {
        std::vector<Byte>           file     = MakeWoz ({ MakeSectorTrack (0, 6), MakeWozTrack (1, 8) });
        std::vector<RawWriteTrack>  separate;
        std::vector<RawWriteTrack>  tracks   = GetTracks (file, separate);



        Assert::IsTrue (GetPositions (tracks) == std::vector<int> ({ 0, 2, 4, 6, 2, 8 }));
    }


    //  An ordinary track is at the quarter tracks beside it too, and some
    //  images have one up to the next track's first quarter.
    TEST_METHOD (GetImageTracks_OfTracksOneTrackWide_HasOnlyThoseTracks)
    {
        for (int last : { 21, 22, 23 })
        {
            std::vector<Byte>           file     = MakeWoz ({ MakeWozTrack (1, FatTrackWrite::kBelow), MakeSectorTrack (FatTrackWrite::kRingTrack, last), MakeWozTrack (2, kTrackSix), MakeWozTrack (3, FatTrackWrite::kAbove) });
            std::vector<RawWriteTrack>  separate;
            std::vector<RawWriteTrack>  tracks   = GetTracks (file, separate);



            Assert::IsTrue (GetPositions (tracks) == std::vector<int> ({ FatTrackWrite::kBelow, FatTrackWrite::kRingTrack, kTrackSix, FatTrackWrite::kAbove }), std::format (L"a track up to {}", last).c_str());
            AssertSamePlan (separate, tracks);
            Assert::AreEqual (std::string(), FatTrackWrite::DescribeRings   (tracks));
            Assert::AreEqual (std::string(), FatTrackWrite::DescribeLeftOut (tracks));
        }
    }


    //  One ring reads at two whole tracks only.
    TEST_METHOD (GetImageTracks_OfAFatTrackOfThreeTracks_WritesThemSeparately_WithAWarning)
    {
        std::vector<Byte>           file     = MakeWoz ({ MakeWozTrack (1, FatTrackWrite::kBelow), MakeSectorTrack (19, 30), MakeWozTrack (2, 32) });
        std::vector<RawWriteTrack>  separate;
        std::vector<RawWriteTrack>  tracks   = GetTracks (file, separate);



        AssertSamePlan (separate, tracks);
        Assert::AreEqual (std::string(), FatTrackWrite::DescribeRings (tracks));
        Assert::AreEqual (std::string ("Tracks 5 to 7 are one extra-wide track, which can't be accurately written by a normal drive. This copy may not pass its copy protection check."), FatTrackWrite::DescribeLeftOut (tracks));
    }


    //  Hard Hat Mack's layout: a stream of tracks 5 and 6, and another at
    //  6.5, which a ring's erases would destroy.
    TEST_METHOD (GetImageTracks_OfAFatTrackWithAnotherStreamInIt_WritesThemSeparately_WithNoWarning)
    {
        std::vector<Byte>           file     = MakeWoz ({ MakeWozTrack (1, FatTrackWrite::kBelow), MakeSectorTrack (19, 25), MakeSectorTrack (26, 26, kOtherTrack), MakeWozTrack (3, FatTrackWrite::kAbove) });
        std::vector<RawWriteTrack>  separate;
        std::vector<RawWriteTrack>  tracks   = GetTracks (file, separate);



        Assert::IsTrue (GetPositions (separate) == std::vector<int> ({ FatTrackWrite::kBelow, FatTrackWrite::kRingTrack, kTrackSix, 26, FatTrackWrite::kAbove }), L"6.5 is a track of the image");
        AssertSamePlan (separate, tracks);
        Assert::AreEqual (std::string(), FatTrackWrite::DescribeRings (tracks));
        Assert::AreEqual (std::string(), FatTrackWrite::DescribeLeftOut (tracks));
    }


    //  A capture stores what the head reads between two tracks. With no
    //  sectors in it and unreadable bytes all through it, a raw write drops
    //  it, and the erases can cover it.
    TEST_METHOD (GetImageTracks_OfAFatTrackBesideNoise_HasOneRing)
    {
        std::vector<Byte>           file     = MakeWoz ({ MakeWozTrack (1, FatTrackWrite::kBelow), MakeSectorTrack (19, 25), MakeWozTrack (2, 26, kNoiseEvery), MakeWozTrack (3, FatTrackWrite::kAbove) });
        std::vector<RawWriteTrack>  separate;
        std::vector<RawWriteTrack>  tracks   = GetTracks (file, separate);



        Assert::IsTrue (GetPositions (tracks) == std::vector<int> ({ 18, 20, 22, 24, 26, 22, FatTrackWrite::kBelow, FatTrackWrite::kAbove }));
        Assert::AreEqual (std::string(), FatTrackWrite::DescribeLeftOut (tracks));
    }


    //  A capture of Arcticfox: the head read the ring twice, from different
    //  places on it, and a sector of the second read is damaged.
    TEST_METHOD (GetImageTracks_OfAFatTrackReadTwice_HasOneRing)
    {
        std::vector<Byte>           file     = MakeWoz ({ MakeWozTrack (1, FatTrackWrite::kBelow), MakeRead (MakeNibbleTrack (-1, 1), 0, 19, 23), MakeRead (MakeNibbleTrack (kBadSector, 1), kLaterStart, 24, 26), MakeWozTrack (3, FatTrackWrite::kAbove) });
        std::vector<RawWriteTrack>  separate;
        std::vector<RawWriteTrack>  tracks   = GetTracks (file, separate);
        const size_t                ring     = 5;



        Assert::IsTrue (GetPositions (separate) == std::vector<int> ({ FatTrackWrite::kBelow, FatTrackWrite::kRingTrack, kTrackSix, FatTrackWrite::kAbove }));
        Assert::IsTrue (GetPositions (tracks)   == std::vector<int> ({ 18, 20, 22, 24, 26, 22, FatTrackWrite::kBelow, FatTrackWrite::kAbove }));
        Assert::IsTrue (tracks[ring].stream.values == separate[1].stream.values, L"the ring is the image's track 5");

        Assert::AreEqual (std::string ("Tracks 5 and 6 are one extra-wide track. They will be written as one track at 5.5."), FatTrackWrite::DescribeRings (tracks));
        Assert::AreEqual (std::string(), FatTrackWrite::DescribeLeftOut (tracks));
    }


    TEST_METHOD (GetImageTracks_OfAFatTrackReadTwice_WritesTheReadWithMoreGoodSectors)
    {
        std::vector<Byte>           file     = MakeWoz ({ MakeRead (MakeNibbleTrack (kBadSector, 1), 0, 19, 23), MakeRead (MakeNibbleTrack (-1, 1), kLaterStart, 24, 26) });
        std::vector<RawWriteTrack>  separate;
        std::vector<RawWriteTrack>  tracks   = GetTracks (file, separate);
        const size_t                ring     = 5;



        Assert::AreEqual (ring + 1, tracks.size());
        Assert::IsTrue   (tracks[ring].fatPart == FatTrackPart::Ring);
        Assert::IsTrue   (tracks[ring].stream.values == separate[1].stream.values, L"the ring is the image's track 6");
    }


    //  A capture that reads each half track has a third read, at 5.5.
    TEST_METHOD (GetImageTracks_OfAFatTrackReadAtTheHalfTrackToo_HasOneRing)
    {
        std::vector<Byte>           nibbles  = MakeNibbleTrack (-1, 1);
        std::vector<Byte>           file     = MakeWoz ({ MakeWozTrack (1, FatTrackWrite::kBelow), MakeRead (nibbles, 0, 19, 21), MakeRead (nibbles, kLaterStart, kHalfAbove, kHalfAbove), MakeRead (nibbles, 2 * kLaterStart, 23, 26), MakeWozTrack (3, FatTrackWrite::kAbove) });
        std::vector<RawWriteTrack>  separate;
        std::vector<RawWriteTrack>  tracks   = GetTracks (file, separate);



        Assert::IsTrue (GetPositions (tracks) == std::vector<int> ({ 18, 20, 22, 24, 26, 22, FatTrackWrite::kBelow, FatTrackWrite::kAbove }));
    }


    TEST_METHOD (GetImageTracks_OfAFatTrackOfThreeTracksReadThreeTimes_HasAWarning)
    {
        std::vector<Byte>           nibbles  = MakeNibbleTrack (-1, 1);
        std::vector<Byte>           file     = MakeWoz ({ MakeRead (nibbles, 0, 19, 22), MakeRead (nibbles, kLaterStart, 23, 26), MakeRead (nibbles, 2 * kLaterStart, 27, 30) });
        std::vector<RawWriteTrack>  separate;
        std::vector<RawWriteTrack>  tracks   = GetTracks (file, separate);



        AssertSamePlan (separate, tracks);
        Assert::AreEqual (std::string ("Tracks 5 to 7 are one extra-wide track, which can't be accurately written by a normal drive. This copy may not pass its copy protection check."), FatTrackWrite::DescribeLeftOut (tracks));
    }


    //  Two tracks with nothing readable between them, two with the same data
    //  but different track numbers, as a disk with empty sectors has, and two
    //  with the same track number but different data.
    TEST_METHOD (GetImageTracks_OfTwoTracksThatArentOneFatTrack_HasOnlyThoseTracks)
    {
        const std::vector<Byte>  nibbles   = MakeNibbleTrack (-1, 1);
        const WozSyntheticTrack  seconds[] =
        {
            MakeRead (nibbles,                                         kLaterStart, 23, 26),
            MakeRead (MakeNibbleTrack (-1, 1, kRingTrack + 1),         kLaterStart, 22, 26),
            MakeRead (MakeNibbleTrack (-1, 1, kRingTrack, kOtherStep), kLaterStart, 22, 26),
        };



        for (const WozSyntheticTrack & second : seconds)
        {
            std::vector<RawWriteTrack>  separate;
            std::vector<RawWriteTrack>  tracks = GetTracks (MakeWoz ({ MakeRead (nibbles, 0, 19, 21), second }), separate);

            Assert::IsTrue (GetPositions (tracks) == std::vector<int> ({ FatTrackWrite::kRingTrack, kTrackSix }));
            AssertSamePlan (separate, tracks);
            Assert::AreEqual (std::string(), FatTrackWrite::DescribeRings   (tracks));
            Assert::AreEqual (std::string(), FatTrackWrite::DescribeLeftOut (tracks));
        }
    }


    //  Blank or noisy tracks of an image can all be one stream.
    TEST_METHOD (GetImageTracks_OfAWideStreamWithNoSectors_HasOnlyItsTracks)
    {
        WozSyntheticTrack           wide = MakeWozTrack (1, 19);
        std::vector<RawWriteTrack>  separate;
        std::vector<RawWriteTrack>  tracks;



        wide.quarterTracks = GetRange (19, 26);
        tracks             = GetTracks (MakeWoz ({ wide, MakeWozTrack (2, FatTrackWrite::kAbove) }), separate);

        AssertSamePlan (separate, tracks);
        Assert::AreEqual (std::string(), FatTrackWrite::DescribeRings   (tracks));
        Assert::AreEqual (std::string(), FatTrackWrite::DescribeLeftOut (tracks));
    }


    ////////////////////////////////////////////////////////////////////////
    //
    //  FitTrack
    //
    ////////////////////////////////////////////////////////////////////////

    TEST_METHOD (FitTrack_MakesAnEraseForTheTurn)
    {
        RawWriteTrack   erase;
        RawWriteStream  expected;
        RawWriteFit     fit;



        erase.position = kHalfBelow;
        erase.fatPart  = FatTrackPart::Erase;

        RawWriteStream::MakeNoFluxErase (kTurn, expected);

        Assert::IsTrue   (FatTrackWrite::FitTrack (erase, kTurn, fit));
        Assert::IsTrue   (fit.fits);
        Assert::AreEqual ((size_t) kTurn, fit.turn);
        Assert::IsTrue   (erase.stream.values == expected.values);
        Assert::IsTrue   (erase.stream.zeros  == expected.zeros);
        Assert::IsTrue   (FatTrackWrite::IsBandStep (erase));
        Assert::AreEqual (std::string ("Raw write of track 4.5: erased."), RawWriteStream::DescribeTrack (erase, fit));
    }


    ////////////////////////////////////////////////////////////////////////
    //
    //  BuildSteps
    //
    ////////////////////////////////////////////////////////////////////////

    //  Erases from 4.5 to 6.5, then the ring at each position in the order
    //  given, then the tracks of the image outside the ring: none from 17 to
    //  27.
    TEST_METHOD (BuildSteps_ErasesThenRingsThenTheOtherTracks)
    {
        HRESULT                    hr    = S_OK;
        std::vector<Byte>          file  = MakeFatWoz (true);
        std::vector<int>           rings = { 19, 22 };
        std::vector<FatTrackStep>  steps;
        size_t                     at    = 0;



        hr = FatTrackWrite::BuildSteps (file, rings, kTurn, steps);

        Assert::AreEqual (S_OK, hr);

        //  Step by step, in order: erases, rings, tracks.
        for (FatTrackStep::Kind kind : { FatTrackStep::Kind::Erase, FatTrackStep::Kind::Ring, FatTrackStep::Kind::Track })
        {
            while (at < steps.size() && steps[at].kind == kind)
            {
                at++;
            }
        }

        Assert::AreEqual (steps.size(), at, L"the kinds of step come in the order erase, ring, track");
        Assert::IsTrue   (GetPositions (steps, FatTrackStep::Kind::Erase) == kBandErases, L"the erase positions");
        Assert::IsTrue   (GetPositions (steps, FatTrackStep::Kind::Ring)  == rings,       L"the ring positions");
        Assert::IsTrue   (steps[kBandErases.size()].kind == FatTrackStep::Kind::Ring,      L"the first ring follows the erases");
    }


    //  Archon's layout, with a ring at 5.5 and no erases given: every step is
    //  the one a raw write of the image has.
    TEST_METHOD (BuildSteps_OfArchonsLayout_MatchesARawWrite)
    {
        std::vector<Byte>           file     = MakeWoz ({ MakeWozTrack (1, kLowTrack), MakeWozTrack (2, FatTrackWrite::kBelow), MakeSectorTrack (19, 26), MakeWozTrack (3, FatTrackWrite::kAbove) });
        std::vector<int>            rings    = { kHalfAbove };
        std::vector<FatTrackStep>   steps;
        std::vector<RawWriteTrack>  separate;
        std::vector<RawWriteTrack>  tracks   = GetTracks (file, separate);



        AssertSucceeded (FatTrackWrite::BuildSteps (file, rings, kTurn, steps));

        Assert::IsTrue   (GetPositions (steps, FatTrackStep::Kind::Erase) == kBandErases, L"the erases");
        Assert::AreEqual (tracks.size(), steps.size());

        for (size_t at = 0; at < steps.size(); at++)
        {
            FatTrackPart  part = steps[at].kind == FatTrackStep::Kind::Erase ? FatTrackPart::Erase
                               : steps[at].kind == FatTrackStep::Kind::Ring  ? FatTrackPart::Ring
                               :                                               FatTrackPart::None;
            std::wstring  step = std::format (L"step {}", at);
            RawWriteFit   fit;

            Assert::IsTrue   (FatTrackWrite::FitTrack (tracks[at], kTurn, fit),    step.c_str());
            Assert::IsTrue   (tracks[at].fatPart == part,                          step.c_str());
            Assert::AreEqual (tracks[at].position, steps[at].position,             step.c_str());
            Assert::IsTrue   (tracks[at].stream.values == steps[at].stream.values, step.c_str());
            Assert::IsTrue   (tracks[at].stream.zeros  == steps[at].stream.zeros,  step.c_str());
        }
    }


    TEST_METHOD (BuildSteps_WithErasesGiven_HasThoseErases)
    {
        std::vector<Byte>          file   = MakeFatWoz (true);
        std::vector<int>           rings  = { kHalfAbove };
        std::vector<int>           erases = { 19, 21, 23, 25 };
        std::vector<FatTrackStep>  steps;



        AssertSucceeded (FatTrackWrite::BuildSteps (file, rings, kTurn, steps, erases));

        Assert::IsTrue (GetPositions (steps, FatTrackStep::Kind::Erase) == erases);
        Assert::IsTrue (GetPositions (steps, FatTrackStep::Kind::Ring)  == rings);
    }


    TEST_METHOD (BuildSteps_LeavesOutTheTracksBetweenFourAndSeven_AndKeepsFourAndSeven)
    {
        std::vector<Byte>          file  = MakeFatWoz (true);
        std::vector<int>           rings = { 19, 22 };
        std::vector<FatTrackStep>  steps;
        std::vector<int>           tracks;



        Assert::AreEqual (S_OK, FatTrackWrite::BuildSteps (file, rings, kTurn, steps));

        tracks = GetPositions (steps, FatTrackStep::Kind::Track);

        Assert::IsTrue (!tracks.empty());

        for (int position : tracks)
        {
            Assert::IsTrue (position <= FatTrackWrite::kBelow || position >= FatTrackWrite::kAbove, L"a track written between track 4 and track 7");
        }

        Assert::IsTrue (std::find (tracks.begin(), tracks.end(), FatTrackWrite::kBelow) != tracks.end(), L"track 4 is written");
        Assert::IsTrue (std::find (tracks.begin(), tracks.end(), FatTrackWrite::kAbove) != tracks.end(), L"track 7 is written");
        Assert::IsTrue (tracks == std::vector<int> ({ kLowTrack, FatTrackWrite::kBelow, FatTrackWrite::kAbove }), L"the tracks, after the rings");
    }


    //  Every erase has no flux, and every ring is the image's track 5 fitted
    //  to the turn, whatever position it is written at.
    TEST_METHOD (BuildSteps_EraseHasNoFlux_AndEachRingIsTrackFiveFittedToTheTurn)
    {
        std::vector<Byte>           file       = MakeFatWoz (true);
        std::vector<int>            rings      = { 19, 22 };
        std::vector<FatTrackStep>   steps;
        std::vector<RawWriteTrack>  image;
        std::vector<RawWriteSkip>   skipped;
        RawWriteStream              fittedRing;
        RawWriteFit                 fit;
        int                         tooLong    = -1;
        bool                        isFound    = false;



        Assert::AreEqual (S_OK, RawWriteStream::GetImageTracks (file, image, skipped, tooLong));

        for (const RawWriteTrack & track : image)
        {
            if (track.position == FatTrackWrite::kRingTrack)
            {
                fittedRing = track.stream;
                isFound    = true;
            }
        }

        Assert::IsTrue (isFound, L"the image has a track 5");
        Assert::IsTrue (fittedRing.FitToTurn (kTurn, fit));
        Assert::AreEqual (S_OK, FatTrackWrite::BuildSteps (file, rings, kTurn, steps));

        for (const FatTrackStep & step : steps)
        {
            if (step.kind == FatTrackStep::Kind::Erase)
            {
                Assert::IsTrue (std::all_of (step.stream.values.begin(), step.stream.values.end(), [] (Byte value) { return value == 0; }), L"an erase has only $00 bytes");
                Assert::IsTrue (step.stream.GetCellCount() + RawWriteStream::kBitsPerByte >= (size_t) kTurn);
                Assert::IsTrue (step.fit.fits);
            }
            else if (step.kind == FatTrackStep::Kind::Ring)
            {
                Assert::IsTrue   (step.stream.values == fittedRing.values, L"the ring's bytes");
                Assert::IsTrue   (step.stream.zeros  == fittedRing.zeros,  L"the ring's zeros");
                Assert::AreEqual (fit.written, step.fit.written);
                Assert::AreEqual ((size_t) kTurn, step.fit.turn);
                Assert::IsTrue   (step.fit.fits);
            }
        }
    }


    TEST_METHOD (BuildSteps_WithNoRing_IsInvalidArg)
    {
        HRESULT                    hr   = S_OK;
        std::vector<Byte>          file = MakeFatWoz (true);
        std::vector<int>           none;
        std::vector<FatTrackStep>  steps;



        {
            ExpectedEhmAssert  scope;

            hr = FatTrackWrite::BuildSteps (file, none, kTurn, steps);
        }

        Assert::AreEqual (E_INVALIDARG, hr);
        Assert::IsTrue   (steps.empty());
    }


    TEST_METHOD (BuildSteps_WithARingPastThePositions_IsInvalidArg)
    {
        HRESULT                    hr    = S_OK;
        std::vector<Byte>          file  = MakeFatWoz (true);
        std::vector<int>           rings = { 22, kOutOfRange };
        std::vector<FatTrackStep>  steps;



        {
            ExpectedEhmAssert  scope;

            hr = FatTrackWrite::BuildSteps (file, rings, kTurn, steps);
        }

        Assert::AreEqual (E_INVALIDARG, hr);
    }


    TEST_METHOD (BuildSteps_WithNoTrackFive_IsInvalidData)
    {
        std::vector<Byte>          file  = MakeFatWoz (false);
        std::vector<int>           rings = { 22 };
        std::vector<FatTrackStep>  steps;



        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), FatTrackWrite::BuildSteps (file, rings, kTurn, steps));
    }


    TEST_METHOD (BuildSteps_WithARingThatDoesntFitTheTurn_IsInvalidData)
    {
        std::vector<Byte>          file  = MakeFatWoz (true);
        std::vector<int>           rings = { 22 };
        std::vector<FatTrackStep>  steps;



        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), FatTrackWrite::BuildSteps (file, rings, kTooShort, steps));
    }


    ////////////////////////////////////////////////////////////////////////
    //
    //  DescribeStep
    //
    ////////////////////////////////////////////////////////////////////////

    TEST_METHOD (DescribeStep_HasTheKindThePositionAndTheCells)
    {
        std::vector<Byte>          file  = MakeFatWoz (true);
        std::vector<int>           rings = { 22 };
        std::vector<FatTrackStep>  steps;
        std::string                erase;
        std::string                ring;



        Assert::AreEqual (S_OK, FatTrackWrite::BuildSteps (file, rings, kTurn, steps));

        erase = FatTrackWrite::DescribeStep (steps.front());
        ring  = FatTrackWrite::DescribeStep (steps[kBandErases.size()]);

        Assert::IsTrue (erase.starts_with ("erase with no flux at 4.5: "),  TextEncoding::NarrowToWide (erase).c_str());
        Assert::IsTrue (ring.starts_with  ("ring at 5.5: "),               TextEncoding::NarrowToWide (ring).c_str());
        Assert::IsTrue (ring.find (std::format (" for a turn of {}", kTurn)) != std::string::npos, TextEncoding::NarrowToWide (ring).c_str());
    }
};
