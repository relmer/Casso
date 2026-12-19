#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CassoLink/Session/RawWriteArcs.h"
#include "CassoLink/Session/RawWritePass.h"
#include "CassoLink/Session/RawWriteStream.h"
#include "Machines/Apple2/Common/WozChunkWalker.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcsTests
//
//  The arcs of tracks less than a full track apart, as Karateka has at
//  tracks 2 to 3.25: found by their bytes, at whatever angle each position's
//  stream starts.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RawWriteArcsTests)
{
public:

    using Bits = std::vector<uint8_t>;

    static constexpr size_t  kArcBytes   = 1000;
    static constexpr size_t  kSyncs      = 16;
    static constexpr size_t  kSyncCells  = 10;
    static constexpr size_t  kArcCells   = kSyncs * kSyncCells + (kArcBytes - kSyncs) * 8;
    static constexpr size_t  kLongBlank  = 120 + 128 * 42;
    static constexpr size_t  kShortBlank = 120 + 128 * 6;
    static constexpr size_t  kTolerance  = 200;

    //  The seeds of the four arcs, in the order they are in around the turn.
    static constexpr uint32_t  kFirstLow  = 11;
    static constexpr uint32_t  kFirstWide = 22;
    static constexpr uint32_t  kNextLow   = 33;
    static constexpr uint32_t  kNextWide  = 44;


    static void AppendByte (Byte value, size_t zeros, Bits & ioBits)
    {
        for (int bit = 7; bit >= 0; bit--)
        {
            ioBits.push_back ((uint8_t) ((value >> bit) & 1));
        }

        ioBits.insert (ioBits.end(), zeros, 0);
    }


    //  An arc's bytes after its sync bytes, which differ from seed to seed.
    static std::vector<Byte> MakeData (uint32_t seed)
    {
        std::vector<Byte>  data;



        for (size_t i = kSyncs; i < kArcBytes; i++)
        {
            seed = seed * 1103515245 + 12345;
            data.push_back ((Byte) (0x96 | (seed >> 16)));
        }

        return data;
    }


    //  The bytes of an arc from `from` on, after sync bytes when it is the
    //  whole arc.
    static void AppendArc (uint32_t seed, size_t from, Bits & ioBits)
    {
        std::vector<Byte>  data = MakeData (seed);



        for (size_t i = 0; from == 0 && i < kSyncs; i++)
        {
            AppendByte (0xFF, kSyncCells - 8, ioBits);
        }

        for (size_t i = from; i < data.size(); i++)
        {
            AppendByte (data[i], 0, ioBits);
        }
    }


    static void AppendBlank (size_t cells, Bits & ioBits)
    {
        ioBits.insert (ioBits.end(), cells, 0);
    }


    //  A track with some of the four arcs, each where it is in the turn,
    //  with the stream's bits starting at the arc or blank `first`.
    static RawWriteStream MakeTrack (bool firstLow, bool firstWide, bool nextLow, bool nextWide, size_t first)
    {
        static constexpr size_t  kSlots = 4;

        Bits            bits;
        RawWriteStream  stream;
        bool            has[kSlots]    = { firstLow, firstWide, nextLow, nextWide };
        uint32_t        seeds[kSlots]  = { kFirstLow, kFirstWide, kNextLow, kNextWide };
        size_t          blanks[kSlots] = { kLongBlank, kLongBlank, kLongBlank, kShortBlank };



        for (size_t i = 0; i < kSlots; i++)
        {
            size_t  slot = (first + i) % kSlots;

            if (has[slot])
            {
                AppendArc (seeds[slot], 0, bits);
            }
            else
            {
                AppendBlank (kArcCells, bits);
            }

            AppendBlank (blanks[slot], bits);
        }

        RawWriteStream::FromBits (bits, stream);

        return stream;
    }


    //  The track with all four arcs, as Karateka's track 2 has, and the
    //  track above with the two wide arcs alone, as its track 3.
    static RawWriteStream MakeLowTrack()  { return MakeTrack (true, true, true, true, 0); }
    static RawWriteStream MakeHighTrack() { return MakeTrack (false, true, false, true, 3); }


    //  The track between, as track 2.5: the two wide arcs and the last half
    //  of one of the others, from another angle.
    static RawWriteStream MakeMiddleTrack()
    {
        Bits            bits;
        RawWriteStream  stream;



        AppendArc   (kFirstWide, 0, bits);
        AppendBlank (2 * kLongBlank + kArcCells, bits);
        AppendArc   (kNextWide, 0, bits);
        AppendBlank (kShortBlank + kArcCells / 2, bits);
        AppendArc   (kFirstLow, (kArcBytes - kSyncs) / 2, bits);
        AppendBlank (kLongBlank, bits);

        RawWriteStream::FromBits (bits, stream);

        return stream;
    }


    //  A track with data all the way around.
    static RawWriteStream MakeFullTrack (uint32_t seed)
    {
        static constexpr size_t  kBytes = 6000;

        Bits            bits;
        RawWriteStream  stream;



        for (size_t i = 0; i < kBytes; i++)
        {
            seed = seed * 1103515245 + 12345;
            AppendByte ((Byte) (0x96 | (seed >> 16)), i % 400 < kSyncs ? 2 : 0, bits);
        }

        RawWriteStream::FromBits (bits, stream);

        return stream;
    }


    //  The arc of a group with a seed's bytes, or null.
    static const RawWriteArc * FindArc (const RawWriteArcGroup & group, uint32_t seed)
    {
        static constexpr ptrdiff_t  kBytes = 64;

        std::vector<Byte>  data = MakeData (seed);



        for (const RawWriteArc & arc : group.arcs)
        {
            if (std::search (arc.stream.values.begin(), arc.stream.values.end(), data.begin(), data.begin() + kBytes) != arc.stream.values.end())
            {
                return &arc;
            }
        }

        return nullptr;
    }


    static void AssertNear (size_t expected, size_t actual, const wchar_t * what)
    {
        size_t  apart = expected > actual ? expected - actual : actual - expected;



        Assert::IsTrue (apart <= kTolerance, std::format (L"{}: {} for {}", what, actual, expected).c_str());
    }


    //  Two arcs at tracks 2 and 2.25 only and two from 2 to 3.25, with a part
    //  of one of the first two at 2.5: four arcs, each with its positions,
    //  its length and its place in the turn.
    TEST_METHOD (Find_ListsEachArcOnce_WithThePositionsItIsFoundAt)
    {
        RawWriteStream                     low    = MakeLowTrack();
        RawWriteStream                     middle = MakeMiddleTrack();
        RawWriteStream                     high   = MakeHighTrack();
        RawWriteStream                     below  = MakeFullTrack (5);
        RawWriteStream                     above  = MakeFullTrack (6);
        std::vector<RawWriteArcs::Source>  sources;
        std::vector<RawWriteArcGroup>      groups;
        std::vector<int>                   all    = { 8, 9, 10, 11, 12, 13 };
        std::vector<int>                   lowAt  = { 8, 9 };
        std::vector<int>                   part   = { 10 };

        const RawWriteArc                * firstLow  = nullptr;
        const RawWriteArc                * firstWide = nullptr;
        const RawWriteArc                * nextLow   = nullptr;
        const RawWriteArc                * nextWide  = nullptr;
        size_t                             apart     = kArcCells + kLongBlank;
        size_t                             turn      = 0;



        sources = { { 4, &below }, { 8, &low }, { 9, &low }, { 10, &middle }, { 11, &high }, { 12, &high }, { 13, &high }, { 16, &above } };

        RawWriteArcs::Find (sources, groups);

        Assert::AreEqual ((size_t) 1, groups.size());
        Assert::AreEqual ((size_t) 4, groups[0].arcs.size());
        Assert::IsTrue (groups[0].positions == all);

        firstLow  = FindArc (groups[0], kFirstLow);
        firstWide = FindArc (groups[0], kFirstWide);
        nextLow   = FindArc (groups[0], kNextLow);
        nextWide  = FindArc (groups[0], kNextWide);
        turn      = groups[0].turn;

        Assert::IsTrue (firstLow != nullptr && firstWide != nullptr && nextLow != nullptr && nextWide != nullptr);
        _Analysis_assume_ (firstLow != nullptr && firstWide != nullptr && nextLow != nullptr && nextWide != nullptr);

        Assert::IsTrue (firstLow->positions  == lowAt && firstLow->partPositions == part);
        Assert::IsTrue (nextLow->positions   == lowAt && nextLow->partPositions.empty());
        Assert::IsTrue (firstWide->positions == all   && firstWide->partPositions.empty());
        Assert::IsTrue (nextWide->positions  == all   && nextWide->partPositions.empty());

        AssertNear (4 * kArcCells + 3 * kLongBlank + kShortBlank, turn, L"The turn");

        for (const RawWriteArc * arc : { firstLow, firstWide, nextLow, nextWide })
        {
            AssertNear (kArcCells, arc->cells, L"An arc's cells");
        }

        AssertNear (apart,     (firstWide->start + turn - firstLow->start) % turn, L"The second arc's place");
        AssertNear (2 * apart, (nextLow->start   + turn - firstLow->start) % turn, L"The third arc's place");
        AssertNear (3 * apart, (nextWide->start  + turn - firstLow->start) % turn, L"The fourth arc's place");
    }


    //  An arc the track with the most arcs doesn't have is placed from a
    //  track that has it and an arc already placed.
    TEST_METHOD (Find_PlacesAnArc_FromATrackItSharesWithOneAlreadyPlaced)
    {
        RawWriteStream                     two    = MakeTrack (true, true, false, false, 1);
        RawWriteStream                     three  = MakeTrack (false, true, true, true, 2);
        std::vector<RawWriteArcs::Source>  sources;
        std::vector<RawWriteArcGroup>      groups;

        const RawWriteArc                * firstLow  = nullptr;
        const RawWriteArc                * firstWide = nullptr;
        size_t                             turn      = 0;



        sources = { { 8, &two }, { 10, &three } };

        RawWriteArcs::Find (sources, groups);

        Assert::AreEqual ((size_t) 1, groups.size());
        Assert::AreEqual ((size_t) 4, groups[0].arcs.size());

        firstLow  = FindArc (groups[0], kFirstLow);
        firstWide = FindArc (groups[0], kFirstWide);
        turn      = groups[0].turn;

        Assert::IsTrue (firstLow != nullptr && firstWide != nullptr);
        _Analysis_assume_ (firstLow != nullptr && firstWide != nullptr);
        AssertNear (kArcCells + kLongBlank, (firstWide->start + turn - firstLow->start) % turn, L"The arc's place");
    }


    //  Tracks with data all the way around have no arcs, at a full track
    //  apart or closer.
    TEST_METHOD (Find_HasNoGroups_ForTracksWithDataAllTheWayAround)
    {
        RawWriteStream                     first  = MakeFullTrack (1);
        RawWriteStream                     second = MakeFullTrack (2);
        RawWriteStream                     third  = MakeFullTrack (3);
        std::vector<RawWriteArcs::Source>  sources;
        std::vector<RawWriteArcGroup>      groups;



        sources = { { 0, &first }, { 1, &first }, { 2, &second }, { 4, &third } };

        RawWriteArcs::Find (sources, groups);

        Assert::IsTrue (groups.empty());
    }


    //  The same arcs a full track apart are two tracks, not a group, and a
    //  track of arcs found nowhere else isn't one either.
    TEST_METHOD (Find_HasNoGroups_ForArcsAFullTrackApart)
    {
        RawWriteStream                     low    = MakeLowTrack();
        RawWriteStream                     high   = MakeHighTrack();
        std::vector<RawWriteArcs::Source>  sources;
        std::vector<RawWriteArcGroup>      groups;



        sources = { { 8, &low }, { 12, &high } };

        RawWriteArcs::Find (sources, groups);

        Assert::IsTrue (groups.empty());
    }


    //  The Karateka layout: the two low arcs are written at track 2 and the
    //  two wide ones at 2.5, with tracks 2, 2.5 and 3 erased first, and no
    //  arc is written over another.
    TEST_METHOD (Plan_WritesEachArcAtTheMiddleOfItsPositions)
    {
        RawWriteStream                     low    = MakeLowTrack();
        RawWriteStream                     middle = MakeMiddleTrack();
        RawWriteStream                     high   = MakeHighTrack();
        RawWriteStream                     below  = MakeFullTrack (5);
        std::vector<RawWriteArcs::Source>  sources;
        std::vector<RawWriteArcGroup>      groups;
        RawWriteArcPlan                    plan;
        std::vector<int>                   erased = { 8, 10, 12 };
        std::vector<Byte>                  lowData;
        bool                               isLow  = false;



        sources = { { 3, &below }, { 4, &below }, { 5, &below }, { 8, &low }, { 9, &low }, { 10, &middle }, { 11, &high }, { 12, &high }, { 13, &high } };

        RawWriteArcs::Find (sources, groups);

        Assert::AreEqual ((size_t) 1, groups.size());
        Assert::AreEqual (0.0, RawWriteArcs::GetLean (sources), 0.001);
        Assert::IsTrue (RawWriteArcs::Plan (groups[0], 0.0, plan));

        Assert::AreEqual ((size_t) 4, plan.arcs.size());
        Assert::IsTrue (plan.erased == erased);
        Assert::IsTrue (plan.lost.empty());

        for (const RawWriteArcPlan::Arc & arc : plan.arcs)
        {
            isLow = false;

            for (uint32_t seed : { kFirstLow, kNextLow })
            {
                lowData = MakeData (seed);
                isLow   = isLow || std::search (arc.stream.values.begin(), arc.stream.values.end(), lowData.begin(), lowData.begin() + 64) != arc.stream.values.end();
            }

            Assert::AreEqual (isLow ? 8 : 10, arc.position);
        }
    }


    //  A drive that reads every track a quarter track low finds the arcs a
    //  quarter track low too, and they are written where they were.
    TEST_METHOD (Plan_TakesOffTheLeanOfTheDriveThatReadTheImage)
    {
        RawWriteStream                     low    = MakeLowTrack();
        RawWriteStream                     middle = MakeMiddleTrack();
        RawWriteStream                     high   = MakeHighTrack();
        RawWriteStream                     below  = MakeFullTrack (5);
        std::vector<RawWriteArcs::Source>  sources;
        std::vector<RawWriteArcGroup>      groups;
        RawWriteArcPlan                    plan;
        double                             lean   = 0.0;



        sources = { { 3, &below }, { 4, &below }, { 7, &low }, { 8, &low }, { 9, &middle }, { 10, &high }, { 11, &high }, { 12, &high } };

        RawWriteArcs::Find (sources, groups);
        lean = RawWriteArcs::GetLean (sources);

        Assert::AreEqual (-0.5, lean, 0.001);
        Assert::AreEqual ((size_t) 1, groups.size());
        Assert::IsTrue (RawWriteArcs::Plan (groups[0], lean, plan));

        Assert::AreEqual (8,  plan.arcs.front().position);
        Assert::AreEqual (10, plan.arcs.back().position);
    }


    //  Two arcs at one angle, a half track apart, can't both be written, and
    //  the plan has their positions.
    TEST_METHOD (Plan_ListsArcsAtOneAngle_AHalfTrackApart)
    {
        RawWriteArcGroup  group;
        RawWriteArcPlan   plan;



        group.turn      = 50000;
        group.positions = { 8, 9, 10, 11 };
        group.arcs.resize (3);

        group.arcs[0].start     = 1000;
        group.arcs[0].cells     = 8000;
        group.arcs[0].positions = { 8, 9 };
        group.arcs[1].start     = 8500;
        group.arcs[1].cells     = 8000;
        group.arcs[1].positions = { 10, 11 };
        group.arcs[2].start     = 30000;
        group.arcs[2].cells     = 8000;
        group.arcs[2].positions = { 10, 11 };

        for (RawWriteArc & arc : group.arcs)
        {
            arc.stream.values = MakeData (kFirstLow);
            arc.stream.zeros.assign (arc.stream.values.size(), 0);
        }

        Assert::IsTrue (RawWriteArcs::Plan (group, 0.0, plan));
        Assert::AreEqual ((size_t) 1, plan.lost.size());
        Assert::IsTrue (plan.lost[0] == std::pair<int, int> (8, 10));
        Assert::AreEqual ((size_t) 2, plan.arcs.size());
    }


    //  Arcs all found at the same positions are one track's, written as a
    //  track.
    TEST_METHOD (Plan_IsNotUsed_ForArcsAtOnePosition)
    {
        RawWriteArcGroup  group;
        RawWriteArcPlan   plan;



        group.turn      = 50000;
        group.positions = { 8, 9 };
        group.arcs.resize (2);

        group.arcs[0].start     = 1000;
        group.arcs[0].cells     = 8000;
        group.arcs[0].positions = { 8, 9 };
        group.arcs[1].start     = 20000;
        group.arcs[1].cells     = 8000;
        group.arcs[1].positions = { 8, 9 };

        for (RawWriteArc & arc : group.arcs)
        {
            arc.stream.values = MakeData (kFirstLow);
            arc.stream.zeros.assign (arc.stream.values.size(), 0);
        }

        Assert::IsFalse (RawWriteArcs::Plan (group, 0.0, plan));
    }


    //  A short blank stretch, as at a track's seam, doesn't make arcs of a
    //  track, and a track of four arcs has four.
    TEST_METHOD (Split_TakesATrackWithLittleBlankAsOneTrack)
    {
        Bits                      bits;
        RawWriteStream            seamed;
        RawWriteStream            low    = MakeLowTrack();
        std::vector<RawWriteArc>  arcs;
        size_t                    turn   = 0;



        for (size_t i = 0; i < 5; i++)
        {
            AppendArc (kFirstLow + (uint32_t) i, 0, bits);
        }

        AppendBlank (kShortBlank, bits);
        RawWriteStream::FromBits (bits, seamed);

        RawWriteArcs::Split (seamed, arcs, turn);
        Assert::IsTrue (arcs.empty());

        RawWriteArcs::Split (low, arcs, turn);
        Assert::AreEqual ((size_t) 4, arcs.size());
    }


    //  The first bytes of a ring's sectors, in order around the turn: two at
    //  the lower position, two at the upper, and again, as Lode Runner has.
    static constexpr Byte    kRingKeys[]     = { 0x96, 0x9A, 0x9E, 0x97, 0x9D, 0x9F, 0xCB, 0x9B };
    static constexpr size_t  kRingBytes      = 520;
    static constexpr size_t  kRingGapSyncs   = 200;
    static constexpr size_t  kRingLeadSyncs  = 8;
    static constexpr size_t  kRingGoodBytes  = 40;

    static bool IsUpperKey (size_t index) { return (index / 2) % 2 == 1; }


    //  A ring's turn: each sector after sync bytes and one 8-bit $FF, with
    //  sync bytes between. A sector of the other position, read off center,
    //  turns to bad bytes after kRingGoodBytes when `isOffCenterBad`. The
    //  sector with first byte `missing` is sync bytes, as a read that lacks it,
    //  or other data after the first byte `standIn` when that is set.
    static RawWriteStream MakeRingTrack (bool isUpper, bool isOffCenterBad, uint32_t seed, Byte missing = 0, Byte standIn = 0)
    {
        Bits            bits;
        RawWriteStream  stream;



        for (size_t i = 0; i < std::size (kRingKeys); i++)
        {
            std::vector<Byte>  data   = MakeData (seed + (uint32_t) i);
            bool               isBad  = isOffCenterBad && IsUpperKey (i) != isUpper;
            bool               isFake = kRingKeys[i] == missing && standIn != 0;
            bool               isGone = kRingKeys[i] == missing && !isFake;
            std::vector<Byte>  other  = MakeData (seed + 99);

            for (size_t s = 0; s < kRingLeadSyncs; s++)
            {
                AppendByte (0xFF, kSyncCells - 8, bits);
            }

            AppendByte (0xFF,                              0, bits);
            AppendByte (isGone ? (Byte) 0xFF : isFake ? standIn : kRingKeys[i], isGone ? kSyncCells - 8 : 0, bits);

            for (size_t at = 0; at < kRingBytes; at++)
            {
                AppendByte (isGone ? (Byte) 0xFF : isFake ? other[at % other.size()] : isBad && at >= kRingGoodBytes ? (Byte) 0x80 : data[at % data.size()], 0, bits);
            }

            for (size_t s = 0; s < kRingGapSyncs; s++)
            {
                AppendByte (0xFF, kSyncCells - 8, bits);
            }
        }

        RawWriteStream::FromBits (bits, stream);

        return stream;
    }


    //  The first byte of an arc after its sync bytes.
    static Byte GetArcKey (const RawWriteArcPlan::Arc & arc)
    {
        auto  key = std::find_if (arc.stream.values.begin(), arc.stream.values.end(), [] (Byte value) { return value != 0xFF; });

        return key == arc.stream.values.end() ? (Byte) 0 : *key;
    }


    //  Each sector of a ring is written at the position that reads all of it,
    //  an arc to a sector when long sync runs are between them, and a ring whose positions read alike is split
    //  the same way. No arc is at the angle of one at the other position.
    TEST_METHOD (PlanRings_WritesEachSectorAtThePositionThatReadsItWhole)
    {
        RawWriteStream                     lowA  = MakeRingTrack (false, true,  100);
        RawWriteStream                     highA = MakeRingTrack (true,  true,  100);
        RawWriteStream                     lowB  = MakeRingTrack (false, false, 200);
        RawWriteStream                     highB = MakeRingTrack (true,  false, 200);
        std::vector<RawWriteArcs::Source>  sources;
        std::vector<RawWriteArcPlan>       plans;



        sources = { { 52, &lowA }, { 54, &highA }, { 58, &lowB }, { 60, &highB } };

        RawWriteArcs::PlanRings (sources, plans);

        Assert::AreEqual ((size_t) 2, plans.size());

        for (const RawWriteArcPlan & plan : plans)
        {
            int  lower = plan.positions.front();

            Assert::AreEqual (std::size (kRingKeys), plan.arcs.size());
            Assert::IsTrue (plan.erased == std::vector<int> { lower, lower + 2 });

            for (const RawWriteArcPlan::Arc & arc : plan.arcs)
            {
                size_t  index = (size_t) (std::find (std::begin (kRingKeys), std::end (kRingKeys), GetArcKey (arc)) - std::begin (kRingKeys));

                Assert::IsTrue (index < std::size (kRingKeys));
                Assert::AreEqual (IsUpperKey (index) ? lower + 2 : lower, arc.position);

                for (const RawWriteArcPlan::Arc & other : plan.arcs)
                {
                    size_t  after = (other.start + plan.turn - arc.start) % plan.turn;

                    Assert::IsTrue (&other == &arc || after >= arc.cells, L"An arc starts inside another");
                }
            }
        }
    }


    //  An upper read that lacks the sector after one of its arcs, as Lode
    //  Runner's track 28.5 lacks 9D, has that arc end after its sectors,
    //  with room before the next arc at either position.
    TEST_METHOD (PlanRings_EndsAnArc_BeforeTheNextArc_WhenTheReadLacksTheSectorAfterIt)
    {
        RawWriteStream                     low   = MakeRingTrack (false, true, 100);
        RawWriteStream                     high  = MakeRingTrack (true,  true, 100, 0x9D);
        RawWriteStream                     lowB  = MakeRingTrack (false, true, 200);
        RawWriteStream                     highB = MakeRingTrack (true,  true, 200);
        std::vector<RawWriteArcs::Source>  sources;
        std::vector<RawWriteArcPlan>       plans;



        sources = { { 52, &low }, { 54, &high }, { 58, &lowB }, { 60, &highB } };

        RawWriteArcs::PlanRings (sources, plans);

        Assert::AreEqual ((size_t) 2, plans.size());

        for (const RawWriteArcPlan & plan : plans)
        {
            Assert::IsTrue (plan.crowded.empty(), L"Every arc ends before the next");

            for (const RawWriteArcPlan::Arc & arc : plan.arcs)
            {
                for (const RawWriteArcPlan::Arc & other : plan.arcs)
                {
                    size_t  after = (other.start + plan.turn - arc.start) % plan.turn;

                    Assert::IsTrue (&other == &arc || after >= arc.cells + 320, L"An arc ends less than a handoff before another starts");
                }
            }
        }
    }


    //  An upper read with a second 9F where 9D is, with other data, as Lode
    //  Runner's track 18 has, is aligned by the sectors whose bytes match:
    //  each upper arc goes at its sector's angle in the lower turn, and no
    //  arc overlaps another.
    TEST_METHOD (PlanRings_AlignsARing_BySectorsWithTheSameBytes)
    {
        RawWriteStream                     low   = MakeRingTrack (false, true, 100);
        RawWriteStream                     high  = MakeRingTrack (true,  true, 100, 0x9D, 0x9F);
        RawWriteStream                     lowB  = MakeRingTrack (false, true, 200);
        RawWriteStream                     highB = MakeRingTrack (true,  true, 200);
        std::vector<RawWriteArcs::Source>  sources;
        std::vector<RawWriteArcPlan>       plans;



        sources = { { 52, &low }, { 54, &high }, { 58, &lowB }, { 60, &highB } };

        RawWriteArcs::PlanRings (sources, plans);

        Assert::AreEqual ((size_t) 2, plans.size());

        for (const RawWriteArcPlan::Arc & arc : plans[0].arcs)
        {
            for (const RawWriteArcPlan::Arc & other : plans[0].arcs)
            {
                size_t  after = (other.start + plans[0].turn - arc.start) % plans[0].turn;

                Assert::IsTrue (&other == &arc || after >= arc.cells, L"An arc overlaps another");
            }

            //  Both reads have the same layout, so every arc starts where
            //  its sector starts in the lower read.
            if (arc.position == 54)
            {
                const RawWriteArcPlan::Arc *  twin = nullptr;

                for (const RawWriteArcPlan::Arc & other : plans[1].arcs)
                {
                    twin = GetArcKey (other) == GetArcKey (arc) ? &other : twin;
                }

                Assert::IsNotNull (twin);
                Assert::IsTrue (arc.start + 2 * 80 >= twin->start && arc.start <= twin->start + 2 * 80, L"An upper arc is at its sector's angle");
            }
        }
    }


    //  Positions a track apart, or a ring with one turn's data, aren't rings.
    TEST_METHOD (PlanRings_HasNoPlans_ForTracksATrackApart)
    {
        RawWriteStream                     low  = MakeRingTrack (false, true, 100);
        RawWriteStream                     high = MakeRingTrack (true,  true, 100);
        std::vector<RawWriteArcs::Source>  sources;
        std::vector<RawWriteArcPlan>       plans;



        sources = { { 52, &low }, { 56, &high } };

        RawWriteArcs::PlanRings (sources, plans);
        Assert::IsTrue (plans.empty());

        sources = { { 52, &low }, { 54, &low } };

        RawWriteArcs::PlanRings (sources, plans);
        Assert::IsTrue (plans.empty());
    }


    //  A long arc and a part of another arc at its angle, the part found at
    //  more positions, as at Lode Runner's track 30: the part is dropped.
    TEST_METHOD (Plan_DropsAPartOfAnArc_ForAWholeArcAtItsAngle)
    {
        RawWriteArcGroup  group;
        RawWriteArcPlan   plan;



        group.turn      = 50000;
        group.positions = { 118, 119, 120, 121, 122 };
        group.arcs.resize (3);

        group.arcs[0].start     = 40000;
        group.arcs[0].cells     = 8600;
        group.arcs[0].positions = { 118, 119 };
        group.arcs[1].start     = 46000;
        group.arcs[1].cells     = 2400;
        group.arcs[1].positions = { 120, 121, 122 };
        group.arcs[2].start     = 10000;
        group.arcs[2].cells     = 8600;
        group.arcs[2].positions = { 120, 121, 122 };

        for (RawWriteArc & arc : group.arcs)
        {
            arc.stream.values = MakeData (kFirstLow);
            arc.stream.values.resize (std::min (arc.stream.values.size(), arc.cells / 8));
            arc.stream.zeros.assign (arc.stream.values.size(), 0);
        }

        Assert::IsTrue (RawWriteArcs::Plan (group, 0.0, plan));
        Assert::AreEqual ((size_t) 2, plan.arcs.size());
        Assert::AreEqual ((size_t) 40000, plan.arcs.front().start);
    }


    //  A spiral: arc k at half track 2 + k/2, a little more than a third of a
    //  turn after arc k - 1,
    //  read there and a quarter track above. The quarter tracks above arcs 2
    //  and 5 read the arcs beside them too, three arcs with 13% of the turn
    //  blank, and each other quarter track above an arc doesn't share an arc with
    //  the position above it.
    static constexpr size_t    kSpiralArcs     = 10;
    static constexpr int       kSpiralFirst    = 8;
    static constexpr size_t    kSpiralTurn     = 27700;
    static constexpr size_t    kSpiralStep     = 9420;
    static constexpr uint32_t  kSpiralSeed     = 100;
    static constexpr size_t    kSynchronizedAt = 23;     // the INFO chunk's synchronized flag, in the file

    static bool IsThreeArcRead (size_t arc) { return arc == 2 || arc == 5; }


    //  The arcs read at a position.
    static std::set<size_t> GetSpiralReads (int position)
    {
        std::set<size_t>  arcs;



        for (size_t k = 0; k < kSpiralArcs; k++)
        {
            int  home = kSpiralFirst + 2 * (int) k;

            if (position == home || position == home + 1)
            {
                arcs.insert (k);
            }

            if (position == home + 1 && IsThreeArcRead (k))
            {
                arcs.insert (k - 1);
                arcs.insert (k + 1);
            }
        }

        return arcs;
    }


    //  A position's bits from the index, with each arc read there at its angle.
    static void MakeSpiralBits (int position, Bits & outBits)
    {
        std::set<size_t>  arcs = GetSpiralReads (position);
        Bits              arc;



        outBits.assign (kSpiralTurn, 0);

        for (size_t k : arcs)
        {
            arc.clear();
            AppendArc (kSpiralSeed + (uint32_t) k, 0, arc);

            for (size_t at = 0; at < arc.size(); at++)
            {
                outBits[(k * kSpiralStep + at) % kSpiralTurn] = arc[at];
            }
        }
    }


    static void MakeSpiralSources (std::vector<RawWriteStream> & outStreams, std::vector<RawWriteArcs::Source> & outSources)
    {
        Bits  bits;



        outStreams.clear();
        outSources.clear();
        outStreams.reserve (2 * kSpiralArcs);

        for (int position = kSpiralFirst; position < kSpiralFirst + 2 * (int) kSpiralArcs; position++)
        {
            MakeSpiralBits (position, bits);
            outStreams.emplace_back();
            RawWriteStream::FromBits (bits, outStreams.back());
            outSources.push_back ({ position, &outStreams.back() });
        }
    }


    //  Which spiral arc a plan's arc has the bytes of, or -1.
    static int GetSpiralArc (const RawWriteArcPlan::Arc & arc)
    {
        static constexpr ptrdiff_t  kBytes = 64;



        for (size_t k = 0; k < kSpiralArcs; k++)
        {
            std::vector<Byte>  data = MakeData (kSpiralSeed + (uint32_t) k);

            if (std::search (arc.stream.values.begin(), arc.stream.values.end(), data.begin(), data.begin() + kBytes) != arc.stream.values.end())
            {
                return (int) k;
            }
        }

        return -1;
    }


    //  Every arc is written once, in order, a half track above the one before.
    TEST_METHOD (PlanSpirals_WritesEachArcOnce_AtSuccessiveHalfTracks)
    {
        std::vector<RawWriteStream>        streams;
        std::vector<RawWriteArcs::Source>  sources;
        std::vector<RawWriteArcPlan>       plans;
        size_t                             count = 0;



        MakeSpiralSources (streams, sources);
        RawWriteArcs::PlanSpirals (sources, 0.0, plans);

        Assert::IsFalse (plans.empty());

        for (const RawWriteArcPlan & plan : plans)
        {
            for (const RawWriteArcPlan::Arc & arc : plan.arcs)
            {
                Assert::AreEqual ((int) count, GetSpiralArc (arc));
                Assert::AreEqual (kSpiralFirst + 2 * (int) count, arc.position);
                AssertNear (count * kSpiralStep % kSpiralTurn, arc.start, L"An arc's angle");
                count++;
            }
        }

        Assert::AreEqual (kSpiralArcs, count);
    }


    //  A spiral too long for one pass is written in pieces that each fit
    //  one, with the whole run erased before the first.
    TEST_METHOD (PlanSpirals_WritesPiecesThatFitAPass_ErasingBeforeTheFirst)
    {
        std::vector<RawWriteStream>        streams;
        std::vector<RawWriteArcs::Source>  sources;
        std::vector<RawWriteArcPlan>       plans;
        std::vector<int>                   erased;
        RawWritePass                       pass;



        MakeSpiralSources (streams, sources);
        RawWriteArcs::PlanSpirals (sources, 0.0, plans);

        for (int position = kSpiralFirst; position < kSpiralFirst + 2 * (int) kSpiralArcs; position += 2)
        {
            erased.push_back (position);
        }

        Assert::IsTrue (plans.size() > 1);
        Assert::IsTrue (plans[0].erased == erased);

        for (size_t at = 0; at < plans.size(); at++)
        {
            const RawWriteArcPlan  & plan = plans[at];

            Assert::IsTrue (pass.Build (plan, plan.turn));
            Assert::AreEqual (at, plan.piece);
            Assert::AreEqual (plans.size(), plan.pieces);
            Assert::IsTrue (at == 0 || plan.erased.empty());
            Assert::IsTrue (plan.positions == plans[0].positions);

            if (at > 0)
            {
                Assert::AreEqual ((plan.arcs.front().start + plan.turn - plans[at - 1].arcs.back().start) % plan.turn, plan.after);
            }
        }
    }


    //  The same spiral in an image whose tracks aren't marked as starting at
    //  the index doesn't get spiral plans.
    //  The spiral as a WOZ, with a whole track below it.
    static void MakeSpiralImage (std::vector<Byte> & outFile)
    {
        std::vector<WozSyntheticTrack>  tracks;
        Bits                            bits;



        static constexpr int  kWholeBelow = kSpiralFirst - 4;

        for (int position = kWholeBelow; position < kSpiralFirst + 2 * (int) kSpiralArcs; position++)
        {
            WozSyntheticTrack  track;
            uint32_t           seed  = kSpiralSeed + (uint32_t) kSpiralArcs;

            if (position > kWholeBelow && position < kSpiralFirst)
            {
                continue;
            }

            MakeSpiralBits (position, bits);

            //  The whole track is arcs end to end, to the turn.
            if (position == kWholeBelow)
            {
                bits.clear();

                while (bits.size() + 8 * kArcBytes < kSpiralTurn)
                {
                    AppendArc (seed++, 0, bits);
                }
            }

            track.bitCount      = bits.size();
            track.quarterTracks = { position };
            track.data.assign ((bits.size() + 7) / 8, 0);

            for (size_t at = 0; at < bits.size(); at++)
            {
                track.data[at / 8] |= (Byte) (bits[at] << (7 - at % 8));
            }

            tracks.push_back (std::move (track));
        }

        AssertSucceeded (WozLoader::BuildSyntheticV21 (tracks, outFile));
    }


    //  A synchronized image's spiral: no whole track is left at the band's
    //  positions, and the pieces follow the erases in order.
    TEST_METHOD (GetImageTracks_WithASpiral_WritesThePiecesInOrder_AfterTheErases)
    {
        std::vector<Byte>               file;
        std::vector<RawWriteTrack>      tracks;
        std::vector<RawWriteSkip>       skipped;
        const RawWriteArcPlan         * first   = nullptr;
        size_t                          pieces  = 0;
        int                             tooLong = -1;



        MakeSpiralImage (file);
        file[kSynchronizedAt] = 1;
        WozChunkWalker::UpdateCrc (file);

        AssertSucceeded (RawWriteStream::GetImageTracks (file, tracks, skipped, tooLong));

        for (const RawWriteTrack & track : tracks)
        {
            if (track.plan != nullptr && track.plan->pieces > 1)
            {
                Assert::AreEqual (pieces, track.plan->piece);
                first = first == nullptr ? track.plan.get() : first;
                pieces++;
                continue;
            }

            if (first == nullptr)
            {
                continue;
            }

            Assert::IsFalse (track.isErase, L"No erase after the first piece");
        }

        Assert::IsNotNull (first);
        Assert::AreEqual (first->pieces, pieces);

        for (const RawWriteTrack & track : tracks)
        {
            bool  inBand = std::ranges::find (first->positions, track.position) != first->positions.end();

            Assert::IsTrue (track.plan != nullptr || track.isErase || !inBand, std::format (L"No whole track at {}", track.position).c_str());
        }
    }

    TEST_METHOD (PlanImage_HasNoSpiral_ForAnImageNotSynchronized)
    {
        std::vector<Byte>               file;
        std::vector<RawWriteArcPlan>    plans;
        std::vector<RawWriteArcGroup>   groups;



        MakeSpiralImage (file);
        Assert::AreEqual ((Byte) 0, file[kSynchronizedAt]);
        AssertSucceeded (RawWriteArcs::PlanImage (file, plans, groups));

        for (const RawWriteArcPlan & plan : plans)
        {
            Assert::AreEqual ((size_t) 1, plan.pieces);
        }
    }


    //  Karateka's arcs, two positions of arcs with no step of angle between
    //  them, aren't a spiral.
    TEST_METHOD (PlanSpirals_HasNoPlans_ForKaratekasArcs)
    {
        RawWriteStream                     low    = MakeLowTrack();
        RawWriteStream                     middle = MakeMiddleTrack();
        RawWriteStream                     high   = MakeHighTrack();
        std::vector<RawWriteArcs::Source>  sources;
        std::vector<RawWriteArcPlan>       plans;



        sources = { { 8, &low }, { 9, &low }, { 10, &middle }, { 11, &high }, { 12, &high }, { 13, &high } };

        RawWriteArcs::PlanSpirals (sources, 0.0, plans);

        Assert::IsTrue (plans.empty());
    }
};
