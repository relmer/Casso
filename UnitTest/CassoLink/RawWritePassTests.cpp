#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CassoLink/Session/RawWritePass.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePassTests
//
//  A plan's arcs as the one stream the raw write module takes: the arcs, the
//  stretches the drive doesn't write between them, and the arm's steps.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RawWritePassTests)
{
public:

    static constexpr size_t  kTurn     = 51200;
    static constexpr size_t  kArcBytes = 800;
    static constexpr size_t  kPage     = 256;
    static constexpr size_t  kMaxBytes = RawWriteStream::kMaxBytes;
    static constexpr int     kLow      = 8;
    static constexpr int     kHigh     = 10;


    //  An arc of bytes that differ from seed to seed, at a percentage of
    //  the turn.
    static RawWriteArcPlan::Arc MakeArc (int position, size_t percent, uint32_t seed)
    {
        RawWriteArcPlan::Arc  arc;



        for (size_t i = 0; i < kArcBytes; i++)
        {
            seed = seed * 1103515245 + 12345;
            arc.stream.values.push_back ((Byte) (0x96 | (seed >> 16)));
            arc.stream.zeros.push_back (0);
        }

        arc.position = position;
        arc.start    = kTurn * percent / 100;
        arc.cells    = arc.stream.GetCellCount();

        return arc;
    }


    //  Two arcs at track 2 and two at 2.5, as Karateka's are.
    static RawWriteArcPlan MakePlan()
    {
        RawWriteArcPlan  plan;



        plan.turn = kTurn;
        plan.arcs = { MakeArc (kLow, 55, 1), MakeArc (kLow, 0, 2), MakeArc (kHigh, 27, 3), MakeArc (kHigh, 82, 4) };

        return plan;
    }


    //  The places in the stream of the stretches the drive doesn't write.
    static std::vector<size_t> FindStretches (const RawWritePass & pass)
    {
        std::vector<size_t>  found;



        for (size_t at = 0; at < pass.count; at++)
        {
            if (pass.stream[kMaxBytes + at] == RawWritePass::kGapZeros)
            {
                found.push_back (at);
            }
        }

        return found;
    }


    //  A wait is within a few cycles of the cycles given, with one round of
    //  256 at least, from the shortest to more than a turn.
    TEST_METHOD (GetWait_IsWithinAFewCycles)
    {
        static constexpr size_t  kLeast     = 1287;
        static constexpr size_t  kMost      = 300000;
        static constexpr size_t  kStep      = 7;
        static constexpr size_t  kTolerance = 8;

        Byte    longRounds  = 0;
        Byte    shortRounds = 0;
        size_t  waited      = 0;



        for (size_t cycles = kLeast; cycles < kMost; cycles += kStep)
        {
            size_t  ones = 0;

            RawWritePass::GetWait (cycles, longRounds, shortRounds, waited);

            ones = shortRounds == 0 ? kPage : shortRounds;

            Assert::IsTrue (longRounds >= 1);
            Assert::AreEqual (longRounds * (size_t) 1284 + ones * 5 - 2, waited);
            Assert::IsTrue ((waited > cycles ? waited - cycles : cycles - waited) <= kTolerance, std::format (L"{} cycles for {}", waited, cycles).c_str());
        }
    }


    //  The arcs at the lower position are written first, then the arm steps
    //  up a half track and the others are written, each as far around the
    //  turn from the one before as its angle is.
    TEST_METHOD (Build_WritesEachPositionsArcs_AtTheirAngles)
    {
        static constexpr size_t  kTolerance = 2;

        RawWriteArcPlan      plan = MakePlan();
        RawWritePass         pass;
        std::vector<size_t>  stretches;



        Assert::IsTrue (pass.Build (plan, kTurn));

        Assert::AreEqual (kLow, pass.position);
        Assert::AreEqual (plan.arcs.size(), pass.arcs.size());
        Assert::AreEqual (kLow,  pass.arcs[0].position);
        Assert::AreEqual (kLow,  pass.arcs[1].position);
        Assert::AreEqual (kHigh, pass.arcs[2].position);
        Assert::AreEqual (kHigh, pass.arcs[3].position);

        for (size_t i = 1; i < pass.arcs.size(); i++)
        {
            size_t  angle  = (plan.arcs[pass.arcs[i].index].start + kTurn - plan.arcs[pass.arcs[0].index].start) % kTurn;
            size_t  around = pass.arcs[i].cell % kTurn;
            size_t  apart  = (around + kTurn - angle) % kTurn;

            Assert::IsTrue (pass.arcs[i].cell > pass.arcs[i - 1].cell + pass.arcs[i - 1].cells, L"An arc is written after the one before ends");
            Assert::IsTrue (std::min (apart, kTurn - apart) <= kTolerance, std::format (L"Arc {} is {} cells around, for {}", i, around, angle).c_str());
        }

        stretches = FindStretches (pass);
        Assert::AreEqual (plan.arcs.size() - 1, stretches.size());
    }


    //  The stretch between the two positions turns the next phase on, the
    //  last one off, counts the arm a half track up, turns the phase off
    //  once the arm has settled, and then writes; the others only write.
    TEST_METHOD (Build_StepsTheArm_BetweenPositions)
    {
        RawWriteArcPlan      plan      = MakePlan();
        RawWritePass         pass;
        std::vector<size_t>  stretches;
        std::vector<Byte>    steps     = { 3, 0, RawWritePass::kArmUp, 2, RawWritePass::kWrite };
        std::vector<Byte>    followed;



        Assert::IsTrue (pass.Build (plan, kTurn));

        stretches = FindStretches (pass);
        Assert::AreEqual ((size_t) 3, stretches.size());

        Assert::AreEqual (RawWritePass::kWrite, pass.stream[stretches[0] + 3]);
        Assert::AreEqual (RawWritePass::kWrite, pass.stream[stretches[2] + 3]);

        for (size_t part = 0; part < steps.size(); part++)
        {
            followed.push_back (pass.stream[stretches[1] + 3 * (part + 1)]);
        }

        Assert::IsTrue (followed == steps);
    }


    //  A stretch's bytes are all in one page of the stream, short of its
    //  last byte, wherever the arcs' lengths put them.
    TEST_METHOD (Build_KeepsAStretchsBytes_InOnePage)
    {
        static constexpr size_t  kLengths = 300;

        for (size_t extra = 0; extra < kLengths; extra++)
        {
            RawWriteArcPlan  plan = MakePlan();
            RawWritePass     pass;

            for (RawWriteArcPlan::Arc & arc : plan.arcs)
            {
                arc.stream.values.resize (kArcBytes - extra, 0x96);
                arc.stream.zeros.resize  (kArcBytes - extra, 0);
                arc.cells = arc.stream.GetCellCount();
            }

            Assert::IsTrue (pass.Build (plan, kTurn));

            for (size_t at : FindStretches (pass))
            {
                size_t  end = at;

                while (pass.stream[end + 3] != RawWritePass::kWrite)
                {
                    end += 3;
                }

                end += 3;

                Assert::AreEqual (at / kPage, end / kPage, std::format (L"A stretch at {} with arcs {} bytes shorter", at, extra).c_str());
                Assert::IsTrue (end % kPage != kPage - 1);
            }
        }
    }


    //  Two arcs at one position with too little of the turn between them
    //  for the drive to stop writing and start again can't be written.
    TEST_METHOD (Build_Fails_ForArcsTooNearAtOnePosition)
    {
        RawWriteArcPlan  plan;
        RawWritePass     pass;



        plan.turn = kTurn;
        plan.arcs = { MakeArc (kLow, 0, 1), MakeArc (kLow, 13, 2) };

        Assert::IsFalse (pass.Build (plan, kTurn));
    }


    static constexpr size_t  kCellCycles   = 4;
    static constexpr size_t  kTurnCycles   = kTurn * kCellCycles;
    static constexpr size_t  kSource       = 50000;
    static constexpr size_t  kMarkerCycles = 44;    // rfind in RawWrite.s
    static constexpr size_t  kWriteCycles  = 104;   // rgwrite in RawWrite.s

    //  A wait's cycles as the module counts them (rgseg).
    static size_t GetWaited (Byte longRounds, Byte shortRounds)
    {
        return longRounds * (size_t) 1284 + (shortRounds == 0 ? kPage : shortRounds) * 5 - 2;
    }


    //  A track's stream of `count` bytes that differ.
    static RawWriteStream MakeTrack (size_t count)
    {
        RawWriteStream  track;



        for (size_t i = 0; i < count; i++)
        {
            track.values.push_back ((Byte) (0x96 + i % 100));
            track.zeros.push_back  (0);
        }

        return track;
    }


    //  At the marker's position, the stream is a wait as long as puts the
    //  track's first byte at the cycles given, write mode, and the track.
    TEST_METHOD (BuildAfterMarker_WaitsForTheCycles_ThenWritesTheTrack)
    {
        static constexpr size_t  kTolerance = 3;
        static constexpr size_t  kBytes     = 100;

        RawWriteStream  track = MakeTrack (kBytes);
        RawWritePass    pass;



        for (size_t cycles : { (size_t) 5000, (size_t) 100000, kTurnCycles + 777 })
        {
            size_t  stored = 0;

            Assert::IsTrue (pass.BuildAfterMarker (track, kLow, kLow, cycles));

            Assert::AreEqual (kLow, pass.position);
            Assert::AreEqual (kLow, pass.markerPosition);
            Assert::AreEqual (kBytes + 3, pass.count);
            Assert::AreEqual (RawWritePass::kWrite, pass.stream[2]);
            Assert::IsTrue   (std::equal (track.values.begin(), track.values.end(), pass.stream.begin() + 3));

            stored = kMarkerCycles + GetWaited (pass.stream[0], pass.stream[1]) + kWriteCycles;

            Assert::IsTrue ((stored > cycles ? stored - cycles : cycles - stored) <= kTolerance, std::format (L"Stored at {} for {}", stored, cycles).c_str());
        }
    }


    //  From another position, the arm's steps come first, then the wait.
    TEST_METHOD (BuildAfterMarker_StepsTheArm_ThenWaits)
    {
        RawWriteStream     track = MakeTrack (10);
        RawWritePass       pass;
        std::vector<Byte>  steps = { 3, 0, RawWritePass::kArmUp, 2 };



        Assert::IsTrue (pass.BuildAfterMarker (track, kLow, kHigh, kTurnCycles));

        Assert::AreEqual (kHigh, pass.position);
        Assert::AreEqual (kLow,  pass.markerPosition);
        Assert::AreEqual ((size_t) 10 + 3 * (steps.size() + 1), pass.count);

        for (size_t part = 0; part < steps.size(); part++)
        {
            Assert::AreEqual (steps[part], pass.stream[3 * part + 2]);
        }

        Assert::AreEqual (RawWritePass::kWrite, pass.stream[3 * steps.size() + 2]);
    }


    //  Cycles too few for the arm to step and settle can't be built.
    TEST_METHOD (BuildAfterMarker_Fails_SoonerThanTheArmSettles)
    {
        RawWriteStream  track = MakeTrack (10);
        RawWritePass    pass;
        size_t          least = RawWritePass::GetLeastAfterMarker (kLow, kHigh);



        Assert::IsTrue  (least > RawWritePass::GetLeastAfterMarker (kLow, kLow));
        Assert::IsTrue  (pass.BuildAfterMarker (track, kLow, kHigh, least));
        Assert::IsFalse (pass.BuildAfterMarker (track, kLow, kHigh, least - 1));
        Assert::AreEqual ((size_t) 0, pass.count);
    }


    //  The cycles after a marker are the difference of the two tracks' source
    //  angles, less the marker's end and the lead of the track after, as a
    //  fraction of a turn, and whole turns more to the least.
    TEST_METHOD (GetCyclesAfterMarker_IsTheAngleBetweenTheSeams)
    {
        //  The same angle: a whole turn.
        Assert::AreEqual (kTurnCycles, RawWritePass::GetCyclesAfterMarker (0, kSource, 0, 0, kSource, 0, 0, kTurn, 1000));

        //  A quarter turn after.
        Assert::AreEqual (kTurnCycles / 4, RawWritePass::GetCyclesAfterMarker (0, kSource, 0, kSource / 4, kSource, 0, 0, kTurn, 0));

        //  Less a marker ending a fifth of a turn in, then a turn more to the least.
        Assert::AreEqual (kTurnCycles / 20 + kTurnCycles, RawWritePass::GetCyclesAfterMarker (0, kSource, 0, kSource / 4, kSource, 0, kTurn / 5, kTurn, 20000));

        //  The track after's lead is written ahead of its seam.
        Assert::AreEqual (kTurnCycles / 4 - 512 * kCellCycles, RawWritePass::GetCyclesAfterMarker (0, kSource, 0, kSource / 4, kSource, 512, 0, kTurn, 0));

        //  And the track before's lead puts its seam later.
        Assert::AreEqual (kTurnCycles / 4 + 512 * kCellCycles, RawWritePass::GetCyclesAfterMarker (0, kSource, 512, kSource / 4, kSource, 0, 0, kTurn, 0));

        //  A seam before the one before is most of a turn after it.
        Assert::AreEqual (kTurnCycles * 3 / 4, RawWritePass::GetCyclesAfterMarker (kSource / 2, kSource, 0, kSource / 4, kSource, 0, 0, kTurn, 0));
    }


    //  `count` bytes that differ, from `ioNext` on.
    static void AppendFiller (size_t count, Byte & ioNext, RawWriteStream & ioWritten)
    {
        static constexpr Byte  kFirst = 0x96;
        static constexpr Byte  kLast  = 0xFE;



        for (size_t i = 0; i < count; i++)
        {
            ioWritten.values.push_back (ioNext);
            ioWritten.zeros.push_back  (0);

            ioNext = ioNext == kLast ? kFirst : (Byte) (ioNext + 1);
        }
    }


    //  A track as written: `lead` bytes, then for each marker a run of sync
    //  bytes and the marker, each followed by `gap` bytes that differ.
    static RawWriteStream MakeWritten (size_t lead, const std::vector<std::vector<Byte>> & markers, size_t gap)
    {
        static constexpr size_t  kSyncs = 6;

        RawWriteStream  written;
        Byte            next    = 0x96;



        AppendFiller (lead, next, written);

        for (const std::vector<Byte> & marker : markers)
        {
            written.values.insert (written.values.end(), kSyncs, (Byte) 0xFF);
            written.zeros.insert  (written.zeros.end(),  kSyncs, (Byte) RawWriteStream::kSyncZeros);
            written.values.insert (written.values.end(), marker.begin(), marker.end());
            written.zeros.insert  (written.zeros.end(),  marker.size(), (Byte) 0);

            AppendFiller (gap, next, written);
        }

        return written;
    }

    //  A fit with its seam at a source track's start.
    static RawWriteFit MakeFit()
    {
        RawWriteFit  fit;



        fit.sourceCells = kSource;

        return fit;
    }


    static constexpr size_t  kGap = 40;

    //  Of two markers, the one with the least wait to the track after: the
    //  last bytes read in frame after the second's sync run.
    TEST_METHOD (TryChooseMarker_ChoosesTheLeastWait)
    {
        std::vector<Byte>  first  = { 0xD5, 0xAA, 0x96, 0xFF - 1, 0xEB };
        std::vector<Byte>  second = { 0xD4, 0xD5, 0xD6, 0xBA, 0xEA };
        RawWriteStream     before = MakeWritten (kGap, { first, second }, kGap);
        std::vector<Byte>  marker;
        size_t             cycles = 0;
        size_t             last   = 2 * kGap + 5 + 12 + RawWritePass::kMarkerSkip;



        Assert::IsTrue (RawWritePass::TryChooseMarker (before, MakeFit(), MakeFit(), kTurn, 0, marker, cycles));
        Assert::IsTrue (std::equal (marker.begin(), marker.end(), before.values.begin() + (ptrdiff_t) last));

        //  The marker ends past the gaps, the first's bytes, the two runs of
        //  six sync bytes and the marker.
        Assert::AreEqual (kTurnCycles - ((last - 12 + 5) * 8 + 12 * 10) * kCellCycles, cycles);
    }


    //  A marker found twice in the track, or with zero bits after a byte, or
    //  near the track's start or end, isn't chosen.
    TEST_METHOD (TryChooseMarker_ChoosesOnlyAMarkerFoundOnce_AwayFromTheEnds)
    {
        std::vector<Byte>  once   = { 0xD4, 0xD5, 0xD6, 0xBA, 0xEA };
        std::vector<Byte>  twice  = { 0xD5, 0xAA, 0x96, 0xBB, 0xEB };
        std::vector<Byte>  marker;
        RawWriteStream     before;
        size_t             cycles = 0;



        before = MakeWritten (kGap, { once, twice, twice }, kGap);
        Assert::IsTrue (RawWritePass::TryChooseMarker (before, MakeFit(), MakeFit(), kTurn, 0, marker, cycles));
        Assert::IsTrue (marker != twice);

        before = MakeWritten (kGap, { once }, kGap);
        before.zeros[kGap + 6]     = 3;
        Assert::IsFalse (RawWritePass::TryChooseMarker (before, MakeFit(), MakeFit(), kTurn, 0, marker, cycles));

        before = MakeWritten (RawWritePass::kSpliceBytes - 7 - RawWritePass::kMarkerSkip, { once }, kGap);
        Assert::IsFalse (RawWritePass::TryChooseMarker (before, MakeFit(), MakeFit(), kTurn, 0, marker, cycles));

        before = MakeWritten (kGap, { once }, RawWritePass::kSpliceBytes - 1);
        Assert::IsFalse (RawWritePass::TryChooseMarker (before, MakeFit(), MakeFit(), kTurn, 0, marker, cycles));

        before = MakeWritten (kGap, { once }, RawWritePass::kSpliceBytes);
        Assert::IsTrue (RawWritePass::TryChooseMarker (before, MakeFit(), MakeFit(), kTurn, 0, marker, cycles));
    }


    //  The Apple starts a marker over at its first byte after a byte that
    //  differs, so it misses AE AE BE AA DE after AE AE: the third AE
    //  matches the first byte, not the second's BE. The marker chosen is
    //  the one that starts at the first AE.
    TEST_METHOD (TryChooseMarker_ChoosesOnlyAMarkerTheAppleFinds)
    {
        std::vector<Byte>  field  = { 0xAE, 0xAE, 0xAE, 0xBE, 0xAA, 0xDE };
        std::vector<Byte>  found  = { 0xAE, 0xAE, 0xAE, 0xBE, 0xAA };
        RawWriteStream     before = MakeWritten (kGap, { field }, kGap);
        std::vector<Byte>  marker;
        size_t             cycles = 0;



        //  Zero bits after the byte past DE, so no marker ends later.
        before.zeros[kGap + 6 + field.size()] = 2;

        Assert::IsTrue (RawWritePass::TryChooseMarker (before, MakeFit(), MakeFit(), kTurn, 0, marker, cycles));
        Assert::IsTrue (marker == found);
    }


    //  A plan after a marker is laid out as Build lays it out, after a wait
    //  that puts the first arc's first byte at the cycles given.
    TEST_METHOD (BuildAfterMarker_PutsAPlansFirstArc_AtTheCycles)
    {
        static constexpr size_t  kTolerance  = 3;
        static constexpr size_t  kSyncCycles = 40;

        RawWriteArcPlan  plan = MakePlan();
        RawWritePass     built;
        RawWritePass     pass;



        Assert::IsTrue (built.Build (plan, kTurn));

        for (size_t cycles : { (size_t) 100000, kTurnCycles + 777 })
        {
            size_t  syncs  = 0;
            size_t  stored = 0;

            Assert::IsTrue (pass.BuildAfterMarker (plan, kTurn, kLow, cycles));

            Assert::AreEqual (kLow, pass.markerPosition);
            Assert::AreEqual (RawWritePass::kWrite, pass.stream[2]);
            Assert::AreEqual (built.arcs.size(), pass.arcs.size());

            for (size_t i = 0; i < built.arcs.size(); i++)
            {
                Assert::AreEqual (built.arcs[i].cell, pass.arcs[i].cell);
            }

            while (pass.stream[3 + syncs] == 0xFF && pass.stream[kMaxBytes + 3 + syncs] == RawWriteStream::kSyncZeros)
            {
                syncs++;
            }

            stored = kMarkerCycles + GetWaited (pass.stream[0], pass.stream[1]) + kWriteCycles + syncs * kSyncCycles;

            Assert::IsTrue ((stored > cycles ? stored - cycles : cycles - stored) <= kTolerance, std::format (L"First arc at {} for {}", stored, cycles).c_str());
        }

        Assert::IsFalse (pass.BuildAfterMarker (plan, kTurn, kLow, RawWritePass::GetLeastAfterMarker (kLow, kLow)));
    }


    //  The cycles to a piece are its angle from the arc before, as a
    //  fraction of the drive's turn, less the marker's end, and a turn more
    //  when the arm can't step and settle sooner.
    TEST_METHOD (GetCyclesToPiece_IsTheAngleLessTheMarker)
    {
        RawWriteArcPlan  plan;



        plan.turn  = kTurn;
        plan.after = kTurn / 4;

        Assert::AreEqual (kTurnCycles / 4, RawWritePass::GetCyclesToPiece (plan, 0, kTurn, 0));
        Assert::AreEqual (kTurnCycles / 4 - 1000 * kCellCycles, RawWritePass::GetCyclesToPiece (plan, 1000, kTurn, 0));

        //  A drive's turn twice the plan's is twice the cycles to the angle.
        Assert::AreEqual (kTurnCycles / 2 - 1000 * kCellCycles, RawWritePass::GetCyclesToPiece (plan, 1000, 2 * kTurn, 0));

        //  The arm's step doesn't fit in the angle.
        Assert::AreEqual (kTurnCycles / 4 + kTurnCycles, RawWritePass::GetCyclesToPiece (plan, 0, kTurn, kTurnCycles / 4 + 1));

        //  A marker past the angle is most of a turn before.
        Assert::AreEqual (kTurnCycles / 4 - kTurn / 2 * kCellCycles + kTurnCycles, RawWritePass::GetCyclesToPiece (plan, kTurn / 2, kTurn, 0));
    }


    //  A marker in an arc that the arc a half track below has too isn't
    //  chosen, as the head reads part of that arc.
    TEST_METHOD (TryChooseArcMarker_DoesntChooseAMarkerInTheArcBelow)
    {
        static constexpr size_t  kSecond = kGap + 6 + 5 + kGap;    // the second marker's sync run

        std::vector<Byte>  early = { 0xD4, 0xD5, 0xD6, 0xBA, 0xEA };
        std::vector<Byte>  late  = { 0xD5, 0xAA, 0x96, 0xBB, 0xEB };
        RawWriteStream     arc   = MakeWritten (kGap, { early, late }, kGap);
        RawWriteStream     below;
        std::vector<Byte>  marker;
        size_t             end   = 0;



        Assert::IsTrue (RawWritePass::TryChooseArcMarker (arc, RawWriteStream(), marker, end));
        Assert::IsTrue (std::search (arc.values.begin() + kSecond, arc.values.end(), marker.begin(), marker.end()) != arc.values.end());

        //  Below, the bytes from the second marker's sync run on.
        below.values.assign (arc.values.begin() + kSecond, arc.values.end());
        below.zeros.assign  (arc.zeros.begin()  + kSecond, arc.zeros.end());

        Assert::IsTrue (RawWritePass::TryChooseArcMarker (arc, below, marker, end));
        Assert::IsTrue (end <= (2 * kGap + 5) * 8 + 6 * 10, std::format (L"The marker ends at {}", end).c_str());

        Assert::IsFalse (RawWritePass::TryChooseArcMarker (arc, arc, marker, end));
    }};
