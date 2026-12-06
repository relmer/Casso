#include "Pch.h"

#include "Devices/Floppy35/Disk35Zones.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Disk35ZonesTests
//
//  A block's track and side on 400K and 800K disks at each zone's edges,
//  and the runs a 3.5-inch disk is read in.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Disk35ZonesTests)
{
public:

    static constexpr uint32_t  k400K = 800;
    static constexpr uint32_t  k800K = 1600;

    static Disk35Place  Place (uint32_t block, uint32_t blocks)
    {
        Disk35Place  place;

        Assert::IsTrue (Disk35Zones::TryGetPlace (block, blocks, place));

        return place;
    }



    TEST_METHOD (TwoSides_FirstTrack_HasTwelveBlocksASide)
    {
        Assert::AreEqual (0,  Place (11, k800K).side);
        Assert::AreEqual (1,  Place (12, k800K).side);
        Assert::AreEqual (11u, Place (0, k800K).lastOfSide);
        Assert::AreEqual (23u, Place (0, k800K).lastOfTrack);
        Assert::AreEqual (1,  Place (24, k800K).track);
    }



    TEST_METHOD (TwoSides_EachZoneEdge)
    {
        //  Zones of 16 tracks start at blocks 0, 384, 736, 1056 and 1344.
        Assert::AreEqual (15, Place (383,  k800K).track);
        Assert::AreEqual (16, Place (384,  k800K).track);
        Assert::AreEqual (394u, Place (384, k800K).lastOfSide);
        Assert::AreEqual (32, Place (736,  k800K).track);
        Assert::AreEqual (48, Place (1056, k800K).track);
        Assert::AreEqual (64, Place (1344, k800K).track);
        Assert::AreEqual (79, Place (1599, k800K).track);
        Assert::AreEqual (1,  Place (1599, k800K).side);
        Assert::AreEqual (1599u, Place (1599, k800K).lastOfTrack);
    }



    TEST_METHOD (OneSide_EachZoneEdge)
    {
        Assert::AreEqual (16, Place (192, k400K).track);
        Assert::AreEqual (0,  Place (192, k400K).side);
        Assert::AreEqual (202u, Place (192, k400K).lastOfTrack);
        Assert::AreEqual (79, Place (799, k400K).track);
    }



    TEST_METHOD (BlockPastTheDisk_OrAnotherSize_HasNoPlace)
    {
        Disk35Place  place;

        Assert::IsFalse (Disk35Zones::TryGetPlace (1600, k800K, place));
        Assert::IsFalse (Disk35Zones::TryGetPlace (0, 280, place));
    }



    TEST_METHOD (Runs_EndOnASide_ThenOnATrackFromTrack32)
    {
        Assert::AreEqual (11u,   Disk35Zones::GetRunEnd (0,    k800K));
        Assert::AreEqual (23u,   Disk35Zones::GetRunEnd (12,   k800K));
        Assert::AreEqual (755u,  Disk35Zones::GetRunEnd (736,  k800K));
        Assert::AreEqual (1599u, Disk35Zones::GetRunEnd (1584, k800K));
        Assert::AreEqual (11u,   Disk35Zones::GetRunEnd (5,    k800K));
        Assert::AreEqual (5u,    Disk35Zones::GetRunEnd (5,    k800K, 1));
    }



    TEST_METHOD (Runs_OnAHardDisk_AreMaxRunBlocks)
    {
        Assert::AreEqual (19u,    Disk35Zones::GetRunEnd (0,     65535));
        Assert::AreEqual (65534u, Disk35Zones::GetRunEnd (65530, 65535));
    }
};
