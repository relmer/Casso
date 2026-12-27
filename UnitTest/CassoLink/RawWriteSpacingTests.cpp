#include "Pch.h"

#include "CassoLink/Session/RawWriteArcs.h"
#include "CassoLink/Session/RawWriteSpacing.h"
#include "CassoLink/Session/RawWriteStream.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteSpacingTests
//
//  The warning for tracks a quarter or a half track apart. Positions are in
//  quarter tracks.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RawWriteSpacingTests)
{
public:

    static constexpr size_t  kBytes       = 6000;
    static constexpr size_t  kSectorBytes = 400;
    static constexpr size_t  kMisreadStep = 100;      // a misread copy has a run of other bytes this often
    static constexpr size_t  kMisreadRun  = 20;
    static constexpr Byte    kSync        = 0xFF;


    //  A track of sectors, each a D5 AA and then disk bytes that differ with
    //  the seed.
    static RawWriteTrack MakeTrack (int position, uint32_t seed)
    {
        static constexpr Byte  kValues[] = { 0x96, 0x97, 0x9A, 0x9B, 0x9D, 0x9E, 0x9F, 0xA6, 0xA7, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF, 0xB2, 0xB3 };

        RawWriteTrack  track;



        track.position = position;
        track.stream.zeros.assign (kBytes, 0);

        for (size_t at = 0; at < kBytes; at++)
        {
            size_t  inSector = at % kSectorBytes;

            seed = seed * 1664525u + 1013904223u;
            track.stream.values.push_back (inSector == 0 ? (Byte) 0xD5 : inSector == 1 ? (Byte) 0xAA : kValues[seed >> 28]);
        }

        return track;
    }


    //  The track read off center: runs of its bytes are misread, among them
    //  the bytes after each D5 AA, so it is written and not dropped.
    static RawWriteTrack MakeMisread (int position, uint32_t seed)
    {
        RawWriteTrack  track = MakeTrack (position, seed);
        RawWriteTrack  other = MakeTrack (position, seed + 100);



        for (size_t at = 0; at < kBytes; at++)
        {
            if (at % kMisreadStep >= 2 && at % kMisreadStep < 2 + kMisreadRun)
            {
                track.stream.values[at] = other.stream.values[at];
            }
        }

        return track;
    }


    //  The message for tracks of different data at these positions.
    static std::string Describe (std::initializer_list<int> positions)
    {
        std::vector<RawWriteTrack>  tracks;
        uint32_t                    seed = 1;



        for (int position : positions)
        {
            tracks.push_back (MakeTrack (position, seed++));
        }

        return Describe (tracks);
    }


    static std::string Describe (const std::vector<RawWriteTrack> & tracks)
    {
        std::vector<RawWriteSpacing::Range>  ranges;



        RawWriteSpacing::Find (tracks, ranges);

        return RawWriteSpacing::Describe (ranges);
    }


    static void AreSame (const char * pszExpected, const std::string & text)
    {
        Assert::AreEqual (std::string (pszExpected), text, TextEncoding::NarrowToWide (text).c_str());
    }


    TEST_METHOD (Describe_HasTracksAQuarterOrAHalfTrackApart)
    {
        AreSame ("Tracks 15.75 and 16 have data closer together than a normal drive can write. This copy may not work.", Describe ({ 63, 64, 68 }));
        AreSame ("Tracks 15.5 and 16 have data closer together than a normal drive can write. This copy may not work.",  Describe ({ 62, 64, 68 }));
    }


    TEST_METHOD (Describe_IsEmpty_ForTracksThreeQuartersOfATrackApartOrMore)
    {
        AreSame ("", Describe ({ 61, 64 }));
        AreSame ("", Describe ({ 60, 64, 68, 72 }));
        AreSame ("", Describe ({ 6, 10, 14 }));
    }


    //  Pairs next to each other are one range.
    TEST_METHOD (Describe_HasOneRange_ForNeighboringPairs)
    {
        AreSame ("Tracks 2 to 4 have data closer together than a normal drive can write. This copy may not work.", Describe ({ 0, 4, 8, 10, 12, 14, 16, 20 }));
    }


    TEST_METHOD (Describe_HasEveryRange_InOneSentence)
    {
        AreSame ("Tracks 2 to 2.5 and 15.75 to 16 have data closer together than a normal drive can write. This copy may not work.",             Describe ({ 8, 10, 63, 64 }));
        AreSame ("Tracks 2 to 2.5, 7 to 8, and 15.75 to 16 have data closer together than a normal drive can write. This copy may not work.", Describe ({ 8, 10, 28, 30, 32, 63, 64 }));
    }


    //  One stream at several positions is one track.
    TEST_METHOD (Describe_IsEmpty_ForOneStreamAtSeveralPositions)
    {
        AreSame ("", Describe ({ MakeTrack (5, 1), MakeTrack (6, 1), MakeTrack (7, 1) }));
    }


    TEST_METHOD (Describe_IsEmpty_ForAFatTracksErasesAndRing)
    {
        std::vector<RawWriteTrack>  tracks;



        for (int position : { 18, 20, 22, 24, 26, 22 })
        {
            tracks.push_back (MakeTrack (position, (uint32_t) tracks.size()));
            tracks.back().fatPart = tracks.size() == 6 ? FatTrackPart::Ring : FatTrackPart::Erase;
        }

        tracks.push_back (MakeTrack (16, 50));
        tracks.push_back (MakeTrack (28, 51));

        AreSame ("", Describe (tracks));
    }


    //  A whole track erased before the half track beside it isn't data.
    TEST_METHOD (Describe_IsEmpty_ForAnEraseBesideAHalfTrack)
    {
        std::vector<RawWriteTrack>  tracks = { MakeTrack (12, 1), MakeTrack (10, 2) };



        tracks[0].isErase = true;

        AreSame ("", Describe (tracks));
    }


    TEST_METHOD (Describe_IsEmpty_ForAPositionDroppedAsAnOffCenterRead)
    {
        std::vector<RawWriteTrack>  tracks = { MakeTrack (12, 1), MakeTrack (13, 1), MakeTrack (16, 2) };
        std::vector<RawWriteSkip>   skipped;



        RawWriteStream::DropOffCenterReads (tracks, skipped);

        Assert::AreEqual ((size_t) 1, skipped.size());
        AreSame ("", Describe (tracks));
    }


    //  A read half a track off center, with a few of its sector starts misread,
    //  as Hard Hat Mack's track 34.5 has. Its write would overwrite the track.
    TEST_METHOD (DropOffCenterReads_DropsAReadWithAFewStartsMisread)
    {
        constexpr size_t  kSectors = kBytes / kSectorBytes;



        for (size_t misread : { (size_t) 1, kSectors / 4, kSectors / 2 })
        {
            std::vector<RawWriteTrack>  tracks    = { MakeTrack (12, 1), MakeTrack (14, 1), MakeTrack (16, 2) };
            std::vector<RawWriteSkip>   skipped;
            bool                        isDropped = misread <= kSectors / 4;



            for (size_t sector = 0; sector < misread; sector++)
            {
                tracks[1].stream.values[sector * kSectorBytes + 2] = 0xF6;
            }

            RawWriteStream::DropOffCenterReads (tracks, skipped);

            Assert::AreEqual ((size_t) (isDropped ? 2 : 3), tracks.size());
            Assert::AreEqual ((size_t) (isDropped ? 1 : 0), skipped.size());
        }
    }


    //  A misread copy of the track beside it is written, but destroying that
    //  track with it, or it with that track, isn't a loss of other data.
    TEST_METHOD (Describe_IsEmpty_ForAMisreadCopyOfTheTrackBesideIt)
    {
        for (int misread : { 13, 14, 15 })
        {
            std::vector<RawWriteTrack>  tracks = { MakeTrack (12, 1), MakeMisread (misread, misread == 15 ? 2 : 1), MakeTrack (16, 2) };
            std::vector<RawWriteSkip>   skipped;



            RawWriteStream::DropOffCenterReads (tracks, skipped);

            Assert::AreEqual ((size_t) 3, tracks.size(), L"the misread copy is written");
            Assert::IsTrue   (tracks[1].isMostlyCopy);
            AreSame ("", Describe (tracks));
        }
    }


    //  Sectors of a half track that are in neither whole track beside it. The
    //  half track is written for even one, and the warning is only for most.
    TEST_METHOD (Describe_HasAHalfTrack_OnlyWhenMostOfItIsDifferent)
    {
        constexpr size_t  kSectors = kBytes / kSectorBytes;



        for (size_t different : { (size_t) 1, (size_t) 2, kSectors / 2 + 2 })
        {
            std::vector<RawWriteTrack>  tracks = { MakeTrack (12, 1), MakeTrack (14, 1), MakeTrack (16, 2) };
            std::vector<RawWriteSkip>   skipped;
            RawWriteTrack               other  = MakeTrack (14, 3);
            bool                        isMost = different > kSectors / 2;



            std::copy_n (other.stream.values.begin(), different * kSectorBytes, tracks[1].stream.values.begin());

            RawWriteStream::DropOffCenterReads (tracks, skipped);

            Assert::AreEqual ((size_t) 3, tracks.size(), L"the half track is written");
            Assert::IsTrue   (RawWriteStream::HasOtherData (tracks[1].stream, &tracks[0].stream, &tracks[2].stream));
            Assert::AreEqual (!isMost, tracks[1].isMostlyCopy);
            AreSame (isMost ? "Tracks 3 to 4 have data closer together than a normal drive can write. This copy may not work." : "", Describe (tracks));
        }
    }


    TEST_METHOD (Describe_HasAHalfTrackWithOtherData)
    {
        std::vector<RawWriteTrack>  tracks = { MakeTrack (12, 1), MakeTrack (14, 3), MakeTrack (17, 2) };
        std::vector<RawWriteSkip>   skipped;



        RawWriteStream::DropOffCenterReads (tracks, skipped);

        Assert::AreEqual ((size_t) 3, tracks.size());
        Assert::IsFalse  (tracks[1].isMostlyCopy);
        AreSame ("Tracks 3 and 3.5 have data closer together than a normal drive can write. This copy may not work.", Describe (tracks));
    }


    //  Of two tracks the lower is written first. Sync bytes there are no loss.
    TEST_METHOD (Describe_IsEmpty_ForSyncBytesBelowAHalfTrack)
    {
        std::vector<RawWriteTrack>  tracks = { MakeTrack (12, 1), MakeTrack (14, 2) };



        tracks[0].stream.values.assign (kBytes, kSync);
        tracks[0].stream.zeros.assign  (kBytes, RawWriteStream::kSyncZeros);

        AreSame ("", Describe (tracks));
    }


    //  RawWriteArcs finds the arcs of a plan that overlap. The plan is added
    //  only when an arc was lost.
    TEST_METHOD (Describe_HasAPlan_OnlyWhenItIsAdded)
    {
        std::vector<RawWriteTrack>           tracks = { MakeTrack (4, 1), MakeTrack (8, 2), MakeTrack (10, 3), MakeTrack (16, 4) };
        std::vector<RawWriteSpacing::Range>  ranges;
        RawWriteArcPlan                      plan;



        plan.positions = { 8, 9, 10, 12 };
        plan.arcs.push_back ({ 8,  0,    2000, {} });
        plan.arcs.push_back ({ 10, 4000, 2000, {} });
        tracks[1].plan = std::make_shared<const RawWriteArcPlan> (plan);
        tracks[2].plan = tracks[1].plan;

        RawWriteSpacing::Find (tracks, ranges);
        AreSame ("", RawWriteSpacing::Describe (ranges));

        RawWriteSpacing::AddPlan (plan, ranges);
        AreSame ("Tracks 2 to 3 have data closer together than a normal drive can write. This copy may not work.", RawWriteSpacing::Describe (ranges));
    }


    //  That the copy may not work is at the end once.
    TEST_METHOD (Describe_HasTheTracksThatDontFit_AfterTheRanges)
    {
        std::vector<RawWriteTrack>           tracks = { MakeTrack (63, 1), MakeTrack (64, 2) };
        std::vector<RawWriteSpacing::Range>  ranges;
        std::string                          unfit  = RawWriteStream::DescribeUnfitTracks ({ 4 }, {});



        AreSame (unfit.c_str(), RawWriteSpacing::Describe (ranges, unfit));

        RawWriteSpacing::Find (tracks, ranges);
        AreSame ("Tracks 15.75 and 16 have data closer together than a normal drive can write. Track 1 is too long for this drive and wrapped around. This copy may not work.", RawWriteSpacing::Describe (ranges, unfit));
    }
};
