#include "Pch.h"

#include "CaptureBootHelper.h"
#include "DiskCheck/BootCheck.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCaptureAlignScenarioTests
//
//  Karateka and Lode Runner captured from the angles whose first reads were
//  timed wrong or did not align, and the captures booted.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkCaptureAlignScenarioTests)
{
public:

    //  The captures run in Release only. Unoptimized, they take most of an
    //  hour, and the capture code is the same in both builds.
#ifdef NDEBUG

    //  Karateka's track 0 is 4-and-4 data whose timing bytes are followed by
    //  zero bits; with 12 reads, these seeds timed a few of them wrong. Lode
    //  Runner's track 27 has stretches with no flux, and from these angles
    //  its first reads didn't align.
    TEST_METHOD (KaratekaAndLodeRunner_ReadFromOtherAngles_AreCaptured_AndBoot)
    {
        static constexpr uint32_t  kKaratekaSeeds[]   = { 108, 116 };
        static constexpr uint32_t  kLodeRunnerSeeds[] = { 101, 124 };



        for (uint32_t seed : kKaratekaSeeds)
        {
            CaptureBootHelper::AssertCapturedAndBoots (L"Karateka.woz", seed);
        }

        for (uint32_t seed : kLodeRunnerSeeds)
        {
            CaptureBootHelper::AssertCapturedAndBoots (L"LodeRunner.woz", seed);
        }
    }


    //  The WOZ in CASSO_CAPTURE_WOZ, such as a raw write's copy of Lode
    //  Runner, captured from the angles of Lode Runner's seeds and from the
    //  first, and booted. A raw write's copy has erased whole tracks, which
    //  aren't in the capture, so they aren't counted: run only when
    //  CASSO_CAPTURE_WOZ is set.
    TEST_METHOD (OnDemand_AnImage_ReadFromOtherAngles_IsCaptured_AndBoots)
    {
        static constexpr uint32_t  kSeeds[] = { 0, 101, 124 };

        wchar_t      path[MAX_PATH] = {};
        int          found          = 0;
        int          tracks         = 0;
        BootVerdict  verdict        = BootVerdict::Unclear;



        if (GetEnvironmentVariableW (L"CASSO_CAPTURE_WOZ", path, MAX_PATH) == 0)
        {
            Logger::WriteMessage ("CASSO_CAPTURE_WOZ isn't set; nothing to capture.\n");
            return;
        }

        for (uint32_t seed : kSeeds)
        {
            CaptureBootHelper::CaptureGame (path, seed, found, tracks, verdict);

            Assert::IsTrue (verdict == BootVerdict::Booted, std::format (L"{} (seed {}): the capture boots", path, seed).c_str());
        }
    }

#endif
};
