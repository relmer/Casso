#include "Pch.h"

#include "CaptureBootHelper.h"
#include "DiskCheck/BootCheck.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCaptureAlignScenarioTests
//
//  The protected tracks of Karateka and Lode Runner captured with the reads
//  started at other angles of the disk, and each disk booted with its
//  captured track.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkCaptureAlignScenarioTests)
{
public:

    //  Karateka's track 0 is 4-and-4 data whose timing bytes are followed by
    //  zero bits, which some angles time wrong with too few reads.
    TEST_METHOD (KaratekasTrack0_ReadFromOtherAngles_IsCaptured_AndBoots)
    {
        static constexpr uint32_t  kSeeds[] = { 108, 116 };



        CaptureBootHelper::AssertTracksBoot (L"Karateka.woz", 0, 0, kSeeds);
    }


    //  Lode Runner's track 27 has stretches with no flux, so its first reads
    //  don't align from some angles.
    TEST_METHOD (LodeRunnersTrack27_ReadFromOtherAngles_IsCaptured_AndBoots)
    {
        static constexpr uint32_t  kSeeds[] = { 101, 124 };



        CaptureBootHelper::AssertTracksBoot (L"LodeRunner.woz", 27, 27, kSeeds);
    }


    //  The WOZ in CASSO_CAPTURE_WOZ, such as a raw write's copy of Lode
    //  Runner, captured from the angles of Lode Runner's seeds and from the
    //  first, and booted. A raw write's copy has erased whole tracks, which
    //  aren't in the capture, so they aren't counted. Fails when
    //  CASSO_CAPTURE_WOZ isn't set.
    TEST_METHOD (OnDemand_AnImage_ReadFromOtherAngles_IsCaptured_AndBoots)
    {
        static constexpr uint32_t  kSeeds[] = { 0, 101, 124 };

        wchar_t      path[MAX_PATH] = {};
        int          found          = 0;
        int          tracks         = 0;
        BootVerdict  verdict        = BootVerdict::Unclear;



        Assert::IsTrue (GetEnvironmentVariableW (L"CASSO_CAPTURE_WOZ", path, MAX_PATH) != 0, L"Set CASSO_CAPTURE_WOZ to the image to capture");

        for (uint32_t seed : kSeeds)
        {
            CaptureBootHelper::CaptureGame (path, seed, found, tracks, verdict);

            Assert::IsTrue (verdict == BootVerdict::Booted, std::format (L"{} (seed {}): the capture boots", path, seed).c_str());
        }
    }
};
