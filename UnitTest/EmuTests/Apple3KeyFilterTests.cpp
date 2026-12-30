#include "Pch.h"

#include "Shell/Input/Apple3KeyFilter.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3KeyFilterTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3KeyFilterTests)
{
public:

    using Action    = Apple3KeyFilter::Action;
    using AltKeys   = Apple3KeyFilter::AltKeys;
    using TakenKeys = Apple3KeyFilter::TakenKeys;

    static constexpr TakenKeys  kAltEscape = { .hasLeftAltEscape = true, .hasRightAltEscape = true };

    static constexpr AltKeys    kNoAlt     = {};
    static constexpr AltKeys    kLeftAlt   = { .isLeftDown = true };
    static constexpr AltKeys    kRightAlt  = { .isRightDown = true };
    static constexpr AltKeys    kBothAlts  = { .isLeftDown = true, .isRightDown = true };


    TEST_METHOD (AltEscapeIsTakenFromPressToRelease)
    {
        Apple3KeyFilter  filter (kAltEscape);



        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  kLeftAlt, false) == Action::Press);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  kLeftAlt, false) == Action::Repeat);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, false, kLeftAlt, false) == Action::Release);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, false, kLeftAlt, false) == Action::Pass, L"a second release isn't a pair with anything");
    }


    //  Alt often goes up before Escape does.
    TEST_METHOD (TheReleaseIsTakenAfterAltIsUp)
    {
        Apple3KeyFilter  filter (kAltEscape);



        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  kLeftAlt, false) == Action::Press);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, false, kNoAlt,   false) == Action::Release);
    }


    TEST_METHOD (AltEscapeIsTakenOnlyWithAnAltKeyThatIsAnAppleKey)
    {
        AppleKeyPair  atLeft  = { AppleKeyChoice::LeftWindows, AppleKeyChoice::LeftAlt };
        AppleKeyPair  atRight = { AppleKeyChoice::RightAlt,    AppleKeyChoice::Menu };



        AssertAltEscape (atLeft,         kLeftAlt,  true);
        AssertAltEscape (atLeft,         kRightAlt, false);
        AssertAltEscape (atLeft,         kBothAlts, true);
        AssertAltEscape (atRight,        kLeftAlt,  false);
        AssertAltEscape (atRight,        kRightAlt, true);
        AssertAltEscape (AppleKeyPair(), kLeftAlt,  true);
        AssertAltEscape (AppleKeyPair(), kRightAlt, true);
    }


    static void AssertAltEscape (const AppleKeyPair & appleKeys, const AltKeys & alts, bool isTaken)
    {
        Apple3KeyFilter  filter (Apple3KeyFilter::GetTakenKeys (appleKeys, AppleKeyFamily::Apple3));



        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  alts, false) == (isTaken ? Action::Press   : Action::Pass));
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, false, alts, false) == (isTaken ? Action::Release : Action::Pass));
    }


    TEST_METHOD (EveryOtherKeyIsPassed)
    {
        Apple3KeyFilter  filter (kAltEscape);



        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  kNoAlt,   false) == Action::Pass, L"Escape alone");
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, false, kNoAlt,   false) == Action::Pass);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  kLeftAlt, true)  == Action::Pass, L"Ctrl+Alt+Escape");
        Assert::IsTrue (filter.OnKey (VK_TAB,    true,  kLeftAlt, false) == Action::Pass, L"Alt+Tab");
        Assert::IsTrue (filter.OnKey (VK_SPACE,  true,  kLeftAlt, false) == Action::Pass, L"Alt+Space");
    }


    TEST_METHOD (AWindowsKeyIsTakenOnlyWhileItIsAnAppleKey)
    {
        for (const TakenKeys & taken : { TakenKeys(), TakenKeys { .hasLeftWindows = true }, TakenKeys { .hasRightWindows = true }, TakenKeys { .hasLeftWindows = true, .hasRightWindows = true } })
        {
            Apple3KeyFilter  filter (taken);



            AssertWindowsKey (filter, VK_LWIN, taken.hasLeftWindows);
            AssertWindowsKey (filter, VK_RWIN, taken.hasRightWindows);
        }
    }


    static void AssertWindowsKey (Apple3KeyFilter & filter, WPARAM vk, bool isTaken)
    {
        Assert::IsTrue (filter.OnKey (vk,  true,  kNoAlt, false) == (isTaken ? Action::Press   : Action::Pass));
        Assert::IsTrue (filter.OnKey (vk,  true,  kNoAlt, false) == (isTaken ? Action::Repeat  : Action::Pass));
        Assert::IsTrue (filter.OnKey ('S', true,  kNoAlt, false) == Action::Pass, L"the key pressed with it is an ordinary key");
        Assert::IsTrue (filter.OnKey (vk,  false, kNoAlt, false) == (isTaken ? Action::Release : Action::Pass));
    }


    TEST_METHOD (BothWindowsKeysAreFollowedAtTheSameTime)
    {
        Apple3KeyFilter  filter (TakenKeys { .hasLeftWindows = true, .hasRightWindows = true });



        Assert::IsTrue (filter.OnKey (VK_LWIN, true,  kNoAlt, false) == Action::Press);
        Assert::IsTrue (filter.OnKey (VK_RWIN, true,  kNoAlt, false) == Action::Press);
        Assert::IsTrue (filter.OnKey (VK_LWIN, false, kNoAlt, false) == Action::Release);
        Assert::IsTrue (filter.OnKey (VK_RWIN, true,  kNoAlt, false) == Action::Repeat);
        Assert::IsTrue (filter.OnKey (VK_RWIN, false, kNoAlt, false) == Action::Release);
    }


    //  Alt+Escape is an Apple ///'s only with an Alt key that is an Apple key.
    //  The Apple II line's goes to Windows.
    TEST_METHOD (TheTakenKeysAreFromTheAppleKeys)
    {
        AppleKeyPair  alts    = {};
        AppleKeyPair  atLeft  = { AppleKeyChoice::LeftWindows,  AppleKeyChoice::LeftAlt };
        AppleKeyPair  windows = { AppleKeyChoice::RightWindows, AppleKeyChoice::LeftWindows };



        Assert::IsTrue (Apple3KeyFilter::GetTakenKeys (alts,    AppleKeyFamily::AppleII).IsEmpty());
        Assert::IsTrue (Apple3KeyFilter::GetTakenKeys (alts,    AppleKeyFamily::Apple3)  == kAltEscape);
        Assert::IsTrue (Apple3KeyFilter::GetTakenKeys (atLeft,  AppleKeyFamily::AppleII) == TakenKeys { .hasLeftWindows = true });
        Assert::IsTrue (Apple3KeyFilter::GetTakenKeys (atLeft,  AppleKeyFamily::Apple3)  == TakenKeys { .hasLeftAltEscape = true, .hasLeftWindows = true });
        Assert::IsTrue (Apple3KeyFilter::GetTakenKeys (windows, AppleKeyFamily::Apple3)  == TakenKeys { .hasLeftWindows = true, .hasRightWindows = true });
    }


    TEST_METHOD (AltEscapeIsPassedWhenItIsNotTaken)
    {
        Apple3KeyFilter  filter;



        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  kLeftAlt, false) == Action::Pass);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, false, kLeftAlt, false) == Action::Pass);
    }


    //  A key pressed with another window in front goes to Windows, press and
    //  release, and one pressed here is released here.
    TEST_METHOD (OnlyAPressWithTheWindowInFrontCounts)
    {
        Apple3KeyFilter  filter (TakenKeys { .hasLeftAltEscape = true, .hasLeftWindows = true, .hasRightWindows = true });



        Assert::IsTrue (filter.OnKey (VK_LWIN,   true,  kNoAlt,   false, false) == Action::Pass);
        Assert::IsTrue (filter.OnKey (VK_LWIN,   false, kNoAlt,   false, true)  == Action::Pass);
        Assert::IsTrue (filter.OnKey (VK_RWIN,   true,  kNoAlt,   false, false) == Action::Pass);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  kLeftAlt, false, false) == Action::Pass);
        Assert::IsTrue (filter.OnKey (VK_LWIN,   true,  kNoAlt,   false, true)  == Action::Press);
        Assert::IsTrue (filter.OnKey (VK_LWIN,   false, kNoAlt,   false, false) == Action::Release);
    }
};
