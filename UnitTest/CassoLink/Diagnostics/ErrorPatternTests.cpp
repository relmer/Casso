#include "Pch.h"

#include "CassoLink/Diagnostics/ErrorPattern.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ErrorPatternTests
//
//  Each pattern, on a disk whose tracks are at different angles, so a line
//  toward the hub is on different sector numbers on each track.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ErrorPatternTests)
{
public:

    static constexpr int  kSkewSectors = 5;

    //  Every sector good, and sector 0 of each track kSkewSectors sectors past
    //  the one of the track before.
    static ReadTestData  MakeData()
    {
        ReadTestData  data;
        double        elapsed = TrackAngles::kStepCycles / TrackAngles::kCyclesPerTurn;
        int           to      = (int) std::ceil (elapsed * 16.0);
        double        wait    = to / 16.0 - elapsed;



        data.classes.fill (ReadClass::Good);

        for (int track = 1; track < ReadTestData::kTrackCount; track++)
        {
            data.angles[(size_t) track].fromSector = kSkewSectors;
            data.angles[(size_t) track].toSector   = (Byte) to;
            data.angles[(size_t) track].nibbles    = (Word) std::lround (wait * TrackAngles::kCyclesPerTurn / TrackAngles::kCyclesPerNibble);
        }

        return data;
    }


    //  The sector `place` sixteenths of a turn from track 0's sector 0.
    static void  SetAt (ReadTestData & ioData, int track, int place, ReadClass readClass = ReadClass::Unreadable)
    {
        int  sector = (((place - track * kSkewSectors) % 16) + 16) % 16;



        ioData.classes[ReadTestData::GetIndex (track, sector)] = readClass;
    }


    static void  AssertKind (ErrorKind expected, const ReadTestData & data)
    {
        Assert::AreEqual<int> ((int) expected, (int) ErrorPattern::Find (data).GetKind());
    }


    TEST_METHOD (NoErrors_HasNoPattern)
    {
        ErrorPattern  pattern = ErrorPattern::Find (MakeData());



        Assert::AreEqual<int> ((int) ErrorKind::None, (int) pattern.GetKind());
        Assert::IsTrue (pattern.GetAreas().empty());
    }


    TEST_METHOD (SameAngleOnNeighboringTracks_IsALine_WithOneArea)
    {
        ReadTestData  data = MakeData();
        ErrorPattern  pattern;



        for (int track = 28; track <= 34; track++)
        {
            SetAt (data, track, 6);
        }

        pattern = ErrorPattern::Find (data);

        Assert::AreEqual<int> ((int) ErrorKind::Line, (int) pattern.GetKind());
        Assert::AreEqual<size_t> (1, pattern.GetAreas().size());
        Assert::AreEqual (28, pattern.GetAreas()[0].firstTrack);
        Assert::AreEqual (34, pattern.GetAreas()[0].lastTrack);
        Assert::AreEqual (7,  pattern.GetAreas()[0].count);
        Assert::AreEqual (0.0, TrackAngles::GetDifference (6.0 / 16.0, pattern.GetAreas()[0].startTurn), 0.02);
        Assert::IsTrue (pattern.GetAreas()[0].sweep < 0.1);
    }


    TEST_METHOD (LineAcrossTheStartOfTheTurn_IsOneArea)
    {
        ReadTestData  data = MakeData();



        for (int track = 10; track <= 15; track++)
        {
            SetAt (data, track, track % 2 == 0 ? 15 : 0);
        }

        Assert::AreEqual<size_t> (1, ErrorPattern::Find (data).GetAreas().size());
        AssertKind (ErrorKind::Line, data);
    }


    TEST_METHOD (TwoLinesCloseTogether_AreOneArea)
    {
        ReadTestData  data = MakeData();
        ErrorPattern  pattern;



        for (int track = 28; track <= 34; track++)
        {
            SetAt (data, track, 4);
            SetAt (data, track, 7);
        }

        pattern = ErrorPattern::Find (data);

        Assert::AreEqual<int> ((int) ErrorKind::Line, (int) pattern.GetKind());
        Assert::AreEqual<size_t> (1, pattern.GetAreas().size());
        Assert::AreEqual (14, pattern.GetAreas()[0].count);
    }


    TEST_METHOD (SameSectorNumberOnNeighboringTracks_IsNotALine)
    {
        ReadTestData  data = MakeData();



        for (int track = 10; track <= 20; track++)
        {
            data.classes[ReadTestData::GetIndex (track, 3)] = ReadClass::Unreadable;
        }

        AssertKind (ErrorKind::Scattered, data);
    }


    TEST_METHOD (SectorsBesideEachOther_AreASpot)
    {
        ReadTestData  data = MakeData();



        SetAt (data, 12, 3);
        AssertKind (ErrorKind::Spot, data);

        SetAt (data, 12, 4);
        SetAt (data, 13, 4);
        AssertKind (ErrorKind::Spot, data);
    }


    TEST_METHOD (WholeTracks_AreARing)
    {
        ReadTestData  data = MakeData();



        for (int sector = 0; sector < 16; sector++)
        {
            SetAt (data, 9,  sector);
            SetAt (data, 10, sector);
        }

        AssertKind (ErrorKind::Ring, data);
    }


    TEST_METHOD (FarApartSectors_AreScattered)
    {
        ReadTestData  data = MakeData();



        SetAt (data, 2,  1);
        SetAt (data, 11, 9);
        SetAt (data, 20, 4);
        SetAt (data, 33, 14);

        AssertKind (ErrorKind::Scattered, data);
    }


    TEST_METHOD (WeakSectors_AreUsedOnlyWithNoUnreadableOne)
    {
        ReadTestData  data = MakeData();



        SetAt (data, 5, 2, ReadClass::Weak);
        Assert::IsTrue (ErrorPattern::Find (data).IsWeak());
        AssertKind (ErrorKind::Spot, data);

        SetAt (data, 30, 2);
        Assert::IsFalse (ErrorPattern::Find (data).IsWeak());
        Assert::IsTrue (ErrorPattern::Find (data).GetTracks() == std::vector<int> { 30 });
    }
};





