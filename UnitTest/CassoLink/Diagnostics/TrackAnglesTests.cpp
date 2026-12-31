#include "Pch.h"

#include "CassoLink/Diagnostics/TrackAngles.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TrackAnglesTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (TrackAnglesTests)
{
public:

    //  The angle an Apple reports for a track whose sector 0 is `turn` past
    //  the one of the track before, with sector `from` under the head first.
    static TrackAngle  MakeAngle (double turn, int from, double pitch = SectorPitch::kEvenTurn)
    {
        static constexpr double  kMinNibbles = 20.0;

        TrackAngle  angle;
        double      after   = from * pitch + TrackAngles::kStepCycles / TrackAngles::kCyclesPerTurn;
        double      minimum = kMinNibbles * TrackAngles::kCyclesPerNibble / TrackAngles::kCyclesPerTurn;
        double      wait    = 1.0;
        int         to      = 0;



        for (int sector = 0; sector < 16; sector++)
        {
            double  until = minimum + TrackAngles::Wrap (turn + sector * pitch - after - minimum);

            to   = until < wait ? sector : to;
            wait = (std::min) (wait, until);
        }

        angle.fromSector = (Byte) from;
        angle.toSector   = (Byte) to;
        angle.nibbles    = (Word) std::lround (wait * TrackAngles::kCyclesPerTurn / TrackAngles::kCyclesPerNibble);

        return angle;
    }


    TEST_METHOD (GetTurnBetween_ReturnsTheAngle_WhicheverSectorWasRead)
    {
        for (int from = 0; from < 16; from++)
        {
            for (double turn : { 0.0, 0.1, 0.45, 0.9 })
            {
                double  found = TrackAngles::GetTurnBetween (MakeAngle (turn, from), SectorPitch());

                Assert::AreEqual (0.0, TrackAngles::GetDifference (turn, found), 0.001, std::format (L"turn {} from sector {}", turn, from).c_str());
            }
        }
    }


    TEST_METHOD (GetTurns_AddsTheAngles_AndUsesTheMedianWhereNoneWasTimed)
    {
        static constexpr double  kSkew = 0.3;

        TrackAngles::AngleList  angles = {};
        TrackAngles::TurnList   turns;



        for (int track = 1; track < TrackAngles::kTrackCount; track++)
        {
            angles[(size_t) track] = MakeAngle (kSkew, track % 16);
        }

        angles[7] = TrackAngle();
        turns     = TrackAngles::GetTurns (angles, SectorPitch());

        Assert::AreEqual (TrackAngles::kTrackCount - 2, TrackAngles::CountTimed (angles));

        for (int track = 0; track < TrackAngles::kTrackCount; track++)
        {
            Assert::AreEqual (0.0, TrackAngles::GetDifference (track * kSkew, turns[(size_t) track]), 0.01, std::format (L"track {}", track).c_str());
        }
    }


    //  A disk whose format has a large gap after sector 15, read twice, with
    //  other sectors under the head at each step. Both reads have the disk's
    //  angles. With even sectors they would be a tenth of a turn apart.
    TEST_METHOD (GetTurns_SectorsNotEven_TwoReadsAreTheSame)
    {
        static constexpr double  kSkew = 0.7;

        SectorPitch             pitch  { 3088, 6262 };
        TrackAngles::AngleList  first  = {};
        TrackAngles::AngleList  second = {};
        TrackAngles::TurnList   turns;
        TrackAngles::TurnList   others;
        double                  widest = 0.0;



        for (int track = 1; track < TrackAngles::kTrackCount; track++)
        {
            first[(size_t) track]  = MakeAngle (kSkew, 2,  pitch.GetTurn());
            second[(size_t) track] = MakeAngle (kSkew, 12, pitch.GetTurn());
        }

        turns  = TrackAngles::GetTurns (first,  pitch);
        others = TrackAngles::GetTurns (second, pitch);

        for (int track = 0; track < TrackAngles::kTrackCount; track++)
        {
            Assert::AreEqual (0.0, TrackAngles::GetDifference (track * kSkew, turns[(size_t) track]),  0.01, std::format (L"track {}", track).c_str());
            Assert::AreEqual (0.0, TrackAngles::GetDifference (track * kSkew, others[(size_t) track]), 0.01, std::format (L"track {}", track).c_str());
        }

        turns  = TrackAngles::GetTurns (first,  SectorPitch());
        others = TrackAngles::GetTurns (second, SectorPitch());

        for (int track = 0; track < TrackAngles::kTrackCount; track++)
        {
            widest = (std::max) (widest, std::abs (TrackAngles::GetDifference (turns[(size_t) track], others[(size_t) track])));
        }

        Assert::IsTrue (widest > 0.1, L"even sectors put the two reads apart");
    }


    TEST_METHOD (SectorPitch_NotCountedOrOutOfRange_IsEven)
    {
        std::array<Byte, TrackAngle::kEncodedSize>  bytes = {};
        SectorPitch                                 pitch { 3088, 6262 };



        Assert::IsFalse  (SectorPitch().IsTimed());
        Assert::AreEqual (1.0 / 16.0, SectorPitch().GetTurn());
        Assert::AreEqual (1.0 / 16.0, SectorPitch { 6000, 6262 }.GetTurn(), L"no format has sectors this far apart");
        Assert::AreEqual (3088.0 / 8.0 / 6262.0, pitch.GetTurn());

        pitch.Encode (bytes);
        Assert::AreEqual<int> (3088, SectorPitch::Decode (bytes).halfNibbles);
        Assert::AreEqual<int> (6262, SectorPitch::Decode (bytes).turnNibbles);

        SectorPitch().Encode (bytes);
        Assert::IsFalse (SectorPitch::Decode (bytes).IsTimed());
        Assert::IsFalse (SectorPitch::Decode ({}).IsTimed());
    }


    //  A read whose tracks come one at a time, with an angle that isn't exact
    //  and one track that couldn't be timed.
    TEST_METHOD (GetTurnsSoFar_AsTracksAreRead_OnlyMovesTheTrackThatWasRead)
    {
        TrackAngles::AngleList  angles = {};
        TrackAngles::TurnList   before = TrackAngles::GetTurnsSoFar (angles, SectorPitch());
        TrackAngles::TurnList   turns;



        for (int read = 1; read < TrackAngles::kTrackCount; read++)
        {
            if (read != 7)
            {
                angles[(size_t) read] = MakeAngle (0.3 + (read % 5) * 0.01, read % 16);
            }

            turns = TrackAngles::GetTurnsSoFar (angles, SectorPitch());

            for (int track = 0; track < TrackAngles::kTrackCount; track++)
            {
                bool  isRead = track == read || (track == 7 && read == 8);

                Assert::IsTrue (isRead || before[(size_t) track] == turns[(size_t) track], std::format (L"track {} after track {} was read", track, read).c_str());
            }

            before = turns;
        }

        Assert::AreEqual (0.0, TrackAngles::GetDifference (TrackAngles::GetTurns (angles, SectorPitch())[34], turns[34]), 0.03);
    }


    TEST_METHOD (GetTurns_WithNoneTimed_AlignsTheTracks)
    {
        TrackAngles::TurnList  turns = TrackAngles::GetTurns (TrackAngles::AngleList(), SectorPitch());



        Assert::IsTrue (std::all_of (turns.begin(), turns.end(), [] (double each) { return each == 0.0; }));
    }


    TEST_METHOD (Encode_ThenDecode_ReturnsTheSameAngle)
    {
        std::array<Byte, TrackAngle::kEncodedSize>  bytes = {};
        TrackAngle                                  angle { 5, 11, 0x1234 };
        TrackAngle                                  found;



        angle.Encode (bytes);
        found = TrackAngle::Decode (bytes);

        Assert::AreEqual<int> (angle.fromSector, found.fromSector);
        Assert::AreEqual<int> (angle.toSector,   found.toSector);
        Assert::AreEqual<int> (angle.nibbles,    found.nibbles);
        Assert::IsFalse (TrackAngle::Decode ({}).IsTimed());
    }
};





