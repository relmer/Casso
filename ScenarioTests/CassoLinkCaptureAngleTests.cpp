#include "Pch.h"

#include "CaptureBootHelper.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCaptureAngleScenarioTests
//
//  Rocky's Boots and Apple Stellar Invaders captured with each read started
//  at another angle of the disk, and the captures booted.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkCaptureAngleScenarioTests)
{
public:

    //  The captures run in Release only. Unoptimized, they take most of an
    //  hour, and the capture code is the same in both builds.
#ifdef NDEBUG

    //  A read starts wherever the disk is when its request arrives. These
    //  seeds start the reads at angles where Rocky's Boots' timing bits came
    //  out a bit off, and where Apple Stellar Invaders' tracks, whose every
    //  address field is followed by a stretch with no flux, lost a sector or
    //  the whole track.
    TEST_METHOD (ProtectedDisks_ReadFromOtherAngles_AreCaptured_AndBoot)
    {
        static constexpr uint32_t  kRockysBootsSeeds[] = { 12, 31, 37 };
        static constexpr uint32_t  kInvadersSeeds[]    = { 14, 34, 41 };



        for (uint32_t seed : kRockysBootsSeeds)
        {
            CaptureBootHelper::AssertCapturedAndBoots (L"RockysBoots.woz", seed);
        }

        for (uint32_t seed : kInvadersSeeds)
        {
            CaptureBootHelper::AssertCapturedAndBoots (L"AppleStellarInvaders.woz", seed);
        }
    }

#endif
};
