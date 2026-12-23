#include "Pch.h"

#include "CassoLink/Session/CassoLinkCapture.h"
#include "CassoLink/Session/TrackMeasures.h"
#include "Machines/Apple2/Common/TrackLayoutWriter.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TrackMeasuresTests
//
//  The layouts the host computes from the measures of a disk's tracks.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (TrackMeasuresTests)
{
public:

    //  A turn's bits: the revolution's cycles at 4 a bit, and a turn at 300
    //  rpm for a revolution far from it.
    TEST_METHOD (BitsPerTurn_AreTheRevolutionsCyclesOver4)
    {
        Assert::AreEqual (51024, TrackMeasures::GetBitsPerTurn (200.0));
        Assert::AreEqual (52045, TrackMeasures::GetBitsPerTurn (204.0));
        Assert::AreEqual (TrackLayoutWriter::kDefaultBits, TrackMeasures::GetBitsPerTurn (0.0));
        Assert::AreEqual (TrackLayoutWriter::kDefaultBits, TrackMeasures::GetBitsPerTurn (2.0));
        Assert::AreEqual (TrackLayoutWriter::kDefaultBits, TrackMeasures::GetBitsPerTurn (230.0));
    }

    //  A turn counted in the Apple's cycles, as a //c counted its drive on
    //  2026-12-17: 203,740 and 203,656 cycles, 199.65 and 199.57 ms at
    //  kCyclesPerMs, within 0.1% of the 199.58 to 199.78 ms timed by the
    //  PC's clock that day. The bits are the cycles over 4 whatever the
    //  clock, and a count far from a turn is the default.
    TEST_METHOD (BitsPerTurn_FromACycleCount_AreTheCyclesOver4)
    {
        Assert::AreEqual (199.65, std::round (203740.0 / TrackMeasures::kCyclesPerMs * 100.0) / 100.0);
        Assert::AreEqual (199.57, std::round (203656.0 / TrackMeasures::kCyclesPerMs * 100.0) / 100.0);
        Assert::AreEqual (50935, TrackMeasures::GetBitsPerTurn (203740.0 / TrackMeasures::kCyclesPerMs));
        Assert::AreEqual (50914, TrackMeasures::GetBitsPerTurn (203656.0 / TrackMeasures::kCyclesPerMs));
        Assert::AreEqual (TrackLayoutWriter::kDefaultBits, TrackMeasures::GetBitsPerTurn (0.0 / TrackMeasures::kCyclesPerMs));
        Assert::AreEqual (TrackLayoutWriter::kDefaultBits, TrackMeasures::GetBitsPerTurn (102000.0 / TrackMeasures::kCyclesPerMs), L"A count of half a turn");
        Assert::AreEqual (TrackLayoutWriter::kDefaultBits, TrackMeasures::GetBitsPerTurn (408000.0 / TrackMeasures::kCyclesPerMs), L"A count of two turns");
    }

    //  A track whose second read didn't wait on a marker from its first, as on
    //  a blank disk's track 0, isn't timed.
    TEST_METHOD (ATrackWithNoMarker_IsntTimed)
    {
        CassoLinkCapture::Position  track;

        track.reads    = { std::vector<Byte> (13000, 0xFF), std::vector<Byte> (13000, 0xFF), std::vector<Byte> (13000, 0xFF) };
        track.delays   = { 0, 1, 0 };
        track.syncFrom = -1;

        Assert::AreEqual (0.0, CassoLinkCapture::TimeTrack (track));

        track.syncFrom = 0;
        Assert::AreEqual (0.0, CassoLinkCapture::TimeTrack (track), L"A marker to wait on is needed too");
    }

    //  A track with no sector 0 and a track whose turn can't fit 16 sectors
    //  have no layout and the volume of the track before, and the tracks
    //  after them are placed from the measures.
    TEST_METHOD (Layouts_OfAnUnmeasuredOrImpossibleTrack_AreTheDefault)
    {
        std::vector<CassoLinkHost::TrackMeasure>  measures = { { 0, 6330, 7 }, { 0, 0, 0 }, { 1000, 4000, 7 }, { 1000, 6330, 9 } };
        std::vector<TrackLayout>                  layouts  = TrackMeasures::ToLayouts (measures, TrackLayoutWriter::kDefaultBits);

        Assert::AreEqual ((size_t) 4, layouts.size());
        Assert::AreEqual (6334, layouts[0].nibbles);
        Assert::AreEqual (0, layouts[1].nibbles);
        Assert::AreEqual ((Byte) 7, layouts[1].volume);
        Assert::AreEqual (0, layouts[2].nibbles);
        Assert::AreEqual ((Byte) 7, layouts[2].volume);
        Assert::AreEqual (6334, layouts[3].nibbles);
        Assert::AreEqual ((Byte) 9, layouts[3].volume);
        Assert::IsTrue (layouts[3].sector0 > 0, L"Placed from the measures");
    }

    //  A drive 2% slow has more of its bits in a turn than the disk has: each
    //  track fits 16 sectors, its bits follow its nibbles, and the step covers
    //  less of the turn.
    TEST_METHOD (Layouts_FromASlowDrive_HaveTheDisksLengths)
    {
        std::vector<CassoLinkHost::TrackMeasure>  measures = { { 0, 6337, 0 }, { 3000, 6337, 0 } };
        std::vector<TrackLayout>                  normal   = TrackMeasures::ToLayouts (measures, TrackLayoutWriter::kDefaultBits);
        std::vector<TrackLayout>                  slow     = TrackMeasures::ToLayouts (measures, TrackLayoutWriter::kDefaultBits * 102 / 100);

        Assert::AreEqual (6341, slow[1].nibbles, L"The track fits 16 sectors");
        Assert::AreEqual (normal[1].bits, slow[1].bits, L"The track's length");
        Assert::IsTrue (slow[1].sector0 < normal[1].sector0, L"The step covers less of a slow turn");
    }
};
