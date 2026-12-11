#include "Pch.h"

#include "Devices/BlockDevice/DriveTiming.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTimingTests
//
//  The time of a command on a drive of 612 cylinders, 4 heads and 32 sectors
//  a track at 3,600 RPM, with a 1 MHz clock, so a cycle is a microsecond.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveTimingTests)
{
public:

    static constexpr uint32_t  kClock        = 1'000'000;
    static constexpr uint32_t  kPerTrack     = 32;
    static constexpr uint32_t  kPerCylinder  = 4 * kPerTrack;
    static constexpr uint64_t  kRevolution   = kClock * 60 / 3600;
    static constexpr uint64_t  kSectorCycles = kRevolution / kPerTrack;


    static DriveTiming  MakeTiming()
    {
        DriveMechanics  mechanics;
        DriveTiming     timing;



        mechanics.cylinders       = 612;
        mechanics.heads           = 4;
        mechanics.sectorsPerTrack = kPerTrack;
        mechanics.rpm             = 3600;
        mechanics.trackToTrackMs  = 20;
        mechanics.averageSeekMs   = 65;

        timing.SetMechanics (mechanics, kClock);
        return timing;
    }


    //  ON THE HEAD'S CYLINDER, A SECTOR WAITS ONLY FOR THE PLATTER: sector 0
    //  at angle 0 is a sector's time, and sector 0 just missed is nearly a
    //  revolution.
    TEST_METHOD (SameCylinder_WaitsOnlyForRotation)
    {
        DriveTiming  timing = MakeTiming();



        Assert::AreEqual (kSectorCycles,                timing.GetAccessCycles (0, 0, 1));
        Assert::AreEqual (kRevolution,                  timing.GetAccessCycles (kSectorCycles, 0, 1));
        Assert::AreEqual (kSectorCycles * kPerTrack,    timing.GetAccessCycles (0, 0, kPerTrack), L"a whole track in one turn");
    }


    //  A SEEK OF ONE CYLINDER IS THE TRACK-TO-TRACK TIME, and a third of the
    //  drive is the average.
    TEST_METHOD (Seek_GrowsFromTrackToTrackToTheAverage)
    {
        DriveTiming  next    = MakeTiming();
        DriveTiming  third   = MakeTiming();



        Assert::AreEqual ((uint64_t) 20'000, next.GetSeekCycles (kPerCylinder));
        Assert::AreEqual ((uint64_t) 65'000, third.GetSeekCycles (204 * kPerCylinder));
        Assert::AreEqual ((uint32_t) 204,    third.GetCylinder());
        Assert::AreEqual ((uint64_t) 0,      third.GetSeekCycles (204 * kPerCylinder), L"no seek to the head's cylinder");
    }


    //  A READ ON ANOTHER CYLINDER IS THE SEEK, then the wait from the angle
    //  the head arrives at.
    TEST_METHOD (Access_AddsTheSeekBeforeTheRotation)
    {
        DriveTiming  timing  = MakeTiming();
        uint64_t     arrive  = 20'000;
        uint64_t     wait    = (kRevolution - arrive % kRevolution) % kRevolution;



        Assert::AreEqual (arrive + wait + kSectorCycles, timing.GetAccessCycles (0, kPerCylinder, 1));
    }
};
