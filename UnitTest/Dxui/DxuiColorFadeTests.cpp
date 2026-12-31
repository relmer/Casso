#include "Pch.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiColorFadeTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiColorFadeTests)
{
public:
    static constexpr uint32_t  kBlack = 0xFF000000u;
    static constexpr uint32_t  kGray  = 0xFF808080u;
    static constexpr uint32_t  kWhite = 0xFFFFFFFFu;


    TEST_METHOD (GetColor_AFirstColor_IsShownAtOnce)
    {
        DxuiColorFade  fade;



        fade.SetAnimated (true);

        Assert::AreEqual (kWhite, fade.GetColor (3, kWhite));
        Assert::IsFalse  (fade.IsActive());
    }


    TEST_METHOD (GetColor_AChange_FadesOverTheDuration)
    {
        DxuiColorFade  fade;
        int64_t        now = 1000;



        fade.SetAnimated (true);
        fade.SetNowFn    ([&now] () { return now; });

        fade.GetColor (0, kBlack);

        Assert::AreEqual (kBlack, fade.GetColor (0, kWhite), L"the change starts at the color on screen");
        Assert::IsTrue   (fade.IsActive());

        now += DxuiColorFade::kFadeMs / 2;
        Assert::AreEqual (kGray, fade.GetColor (0, kWhite));

        now += DxuiColorFade::kFadeMs / 2;
        Assert::AreEqual (kWhite, fade.GetColor (0, kWhite));

        fade.IsActive();
        fade.GetColor (0, kWhite);
        Assert::IsFalse (fade.IsActive(), L"the fade is over");
    }


    TEST_METHOD (GetColor_AChangeDuringAFade_StartsFromTheColorOnScreen)
    {
        DxuiColorFade  fade;
        int64_t        now = 1000;



        fade.SetAnimated (true);
        fade.SetNowFn    ([&now] () { return now; });

        fade.GetColor (0, kBlack);
        fade.GetColor (0, kWhite);
        now += DxuiColorFade::kFadeMs / 2;

        Assert::AreEqual (kGray, fade.GetColor (0, kBlack));
    }


    TEST_METHOD (GetColor_WithAnimationsOff_ChangesAtOnce)
    {
        DxuiColorFade  fade;



        fade.SetAnimated (false);
        fade.GetColor (0, kBlack);

        Assert::AreEqual (kWhite, fade.GetColor (0, kWhite));
        Assert::IsFalse  (fade.IsActive());
    }
};
