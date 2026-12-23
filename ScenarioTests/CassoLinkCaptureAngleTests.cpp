#include "Pch.h"

#include "CaptureBootHelper.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCaptureAngleScenarioTests
//
//  A protected track of Rocky's Boots and of Apple Stellar Invaders captured
//  with each read started at another angle of the disk, and each disk booted
//  with its captured track.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkCaptureAngleScenarioTests)
{
public:

    //  A read starts wherever the disk is when its request arrives, and each
    //  seed starts the reads at other angles. Rocky's Boots' track 34 has a
    //  sector whose data field has E7 bytes followed by one or two zero bits,
    //  which the protection times. From some angles, those bits come out a bit
    //  off with too few reads.
    TEST_METHOD (RockysBootsTrack34_ReadFromOtherAngles_IsCaptured_AndBoots)
    {
        static constexpr uint32_t  kSeeds[] = { 12, 31, 37, 0 };



        CaptureBootHelper::AssertTracksBoot (L"RockysBoots.woz", 34, 34, kSeeds);
    }


    //  Every address field on Apple Stellar Invaders' tracks is followed by a
    //  stretch with no flux, so a read from some angles loses a sector.
    TEST_METHOD (InvadersTrack0_ReadFromOtherAngles_IsCaptured_AndBoots)
    {
        static constexpr uint32_t  kSeeds[] = { 14, 34, 41, 0 };



        CaptureBootHelper::AssertTracksBoot (L"AppleStellarInvaders.woz", 0, 0, kSeeds);
    }
};
