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
    static TrackAngle  MakeAngle (double turn, int from)
    {
        static constexpr double  kMinNibbles = 20.0;

        TrackAngle  angle;
        double      after   = from / 16.0 + TrackAngles::kStepCycles / TrackAngles::kCyclesPerTurn;
        double      minimum = kMinNibbles * TrackAngles::kCyclesPerNibble / TrackAngles::kCyclesPerTurn;
        int         to      = (int) std::ceil ((after + minimum - turn) * 16.0);
        double      wait    = to / 16.0 + turn - after;



        angle.fromSector = (Byte) from;
        angle.toSector   = (Byte) (((to % 16) + 16) % 16);
        angle.nibbles    = (Word) std::lround (wait * TrackAngles::kCyclesPerTurn / TrackAngles::kCyclesPerNibble);

        return angle;
    }


    TEST_METHOD (GetTurnBetween_ReturnsTheAngle_WhicheverSectorWasRead)
    {
        for (int from = 0; from < 16; from++)
        {
            for (double turn : { 0.0, 0.1, 0.45, 0.9 })
            {
                double  found = TrackAngles::GetTurnBetween (MakeAngle (turn, from));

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
        turns     = TrackAngles::GetTurns (angles);

        Assert::AreEqual (TrackAngles::kTrackCount - 2, TrackAngles::CountTimed (angles));

        for (int track = 0; track < TrackAngles::kTrackCount; track++)
        {
            Assert::AreEqual (0.0, TrackAngles::GetDifference (track * kSkew, turns[(size_t) track]), 0.01, std::format (L"track {}", track).c_str());
        }
    }


    TEST_METHOD (GetTurns_WithNoneTimed_AlignsTheTracks)
    {
        TrackAngles::TurnList  turns = TrackAngles::GetTurns (TrackAngles::AngleList());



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





