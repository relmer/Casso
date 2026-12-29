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
    using TakenKeys = Apple3KeyFilter::TakenKeys;

    static constexpr TakenKeys  kAltEscape = { .hasAltEscape = true };


    TEST_METHOD (AltEscapeIsTakenFromPressToRelease)
    {
        Apple3KeyFilter  filter (kAltEscape);



        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  true, false) == Action::Press);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  true, false) == Action::Repeat);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, false, true, false) == Action::Release);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, false, true, false) == Action::Pass, L"a second release isn't a pair with anything");
    }


    //  Alt often goes up before Escape does.
    TEST_METHOD (TheReleaseIsTakenAfterAltIsUp)
    {
        Apple3KeyFilter  filter (kAltEscape);



        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  true,  false) == Action::Press);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, false, false, false) == Action::Release);
    }


    TEST_METHOD (EveryOtherKeyIsPassed)
    {
        Apple3KeyFilter  filter (kAltEscape);



        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  false, false) == Action::Pass, L"Escape alone");
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, false, false, false) == Action::Pass);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  true,  true)  == Action::Pass, L"Ctrl+Alt+Escape");
        Assert::IsTrue (filter.OnKey (VK_TAB,    true,  true,  false) == Action::Pass, L"Alt+Tab");
        Assert::IsTrue (filter.OnKey (VK_SPACE,  true,  true,  false) == Action::Pass, L"Alt+Space");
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
        Assert::IsTrue (filter.OnKey (vk,  true,  false, false) == (isTaken ? Action::Press   : Action::Pass));
        Assert::IsTrue (filter.OnKey (vk,  true,  false, false) == (isTaken ? Action::Repeat  : Action::Pass));
        Assert::IsTrue (filter.OnKey ('S', true,  false, false) == Action::Pass, L"the key pressed with it is an ordinary key");
        Assert::IsTrue (filter.OnKey (vk,  false, false, false) == (isTaken ? Action::Release : Action::Pass));
    }


    TEST_METHOD (BothWindowsKeysAreFollowedAtTheSameTime)
    {
        Apple3KeyFilter  filter (TakenKeys { .hasLeftWindows = true, .hasRightWindows = true });



        Assert::IsTrue (filter.OnKey (VK_LWIN, true,  false, false) == Action::Press);
        Assert::IsTrue (filter.OnKey (VK_RWIN, true,  false, false) == Action::Press);
        Assert::IsTrue (filter.OnKey (VK_LWIN, false, false, false) == Action::Release);
        Assert::IsTrue (filter.OnKey (VK_RWIN, true,  false, false) == Action::Repeat);
        Assert::IsTrue (filter.OnKey (VK_RWIN, false, false, false) == Action::Release);
    }


    //  Alt+Escape is an Apple ///'s only while an Alt key is an Apple key. The
    //  Apple II line's goes to Windows.
    TEST_METHOD (TheTakenKeysAreFromTheAppleKeys)
    {
        AppleKeyPair  alts    = {};
        AppleKeyPair  atLeft  = { AppleKeyChoice::LeftWindows,  AppleKeyChoice::LeftAlt };
        AppleKeyPair  windows = { AppleKeyChoice::RightWindows, AppleKeyChoice::LeftWindows };



        Assert::IsTrue (Apple3KeyFilter::GetTakenKeys (alts,    AppleKeyFamily::AppleII).IsEmpty());
        Assert::IsTrue (Apple3KeyFilter::GetTakenKeys (alts,    AppleKeyFamily::Apple3)  == kAltEscape);
        Assert::IsTrue (Apple3KeyFilter::GetTakenKeys (atLeft,  AppleKeyFamily::AppleII) == TakenKeys { .hasLeftWindows = true });
        Assert::IsTrue (Apple3KeyFilter::GetTakenKeys (atLeft,  AppleKeyFamily::Apple3)  == TakenKeys { .hasAltEscape = true, .hasLeftWindows = true });
        Assert::IsTrue (Apple3KeyFilter::GetTakenKeys (windows, AppleKeyFamily::Apple3)  == TakenKeys { .hasLeftWindows = true, .hasRightWindows = true });
    }


    TEST_METHOD (AltEscapeIsPassedWhenItIsNotTaken)
    {
        Apple3KeyFilter  filter;



        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  true, false) == Action::Pass);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, false, true, false) == Action::Pass);
    }


    //  A key pressed with another window in front goes to Windows, press and
    //  release, and one pressed here is released here.
    TEST_METHOD (OnlyAPressWithTheWindowInFrontCounts)
    {
        Apple3KeyFilter  filter (TakenKeys { .hasAltEscape = true, .hasLeftWindows = true, .hasRightWindows = true });



        Assert::IsTrue (filter.OnKey (VK_LWIN,   true,  false, false, false) == Action::Pass);
        Assert::IsTrue (filter.OnKey (VK_LWIN,   false, false, false, true)  == Action::Pass);
        Assert::IsTrue (filter.OnKey (VK_RWIN,   true,  false, false, false) == Action::Pass);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  true,  false, false) == Action::Pass);
        Assert::IsTrue (filter.OnKey (VK_LWIN,   true,  false, false, true)  == Action::Press);
        Assert::IsTrue (filter.OnKey (VK_LWIN,   false, false, false, false) == Action::Release);
    }
};
