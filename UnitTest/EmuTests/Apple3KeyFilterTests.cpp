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

    using Action = Apple3KeyFilter::Action;


    TEST_METHOD (AltEscapeIsTakenFromPressToRelease)
    {
        Apple3KeyFilter  filter;



        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  true, false) == Action::Press);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  true, false) == Action::Repeat);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, false, true, false) == Action::Release);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, false, true, false) == Action::Pass, L"a second release isn't a pair with anything");
    }


    //  Alt often goes up before Escape does.
    TEST_METHOD (TheReleaseIsTakenAfterAltIsUp)
    {
        Apple3KeyFilter  filter;



        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  true,  false) == Action::Press);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, false, false, false) == Action::Release);
    }


    TEST_METHOD (EveryOtherKeyIsPassed)
    {
        Apple3KeyFilter  filter;



        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  false, false) == Action::Pass, L"Escape alone");
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, false, false, false) == Action::Pass);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  true,  true)  == Action::Pass, L"Ctrl+Alt+Escape");
        Assert::IsTrue (filter.OnKey (VK_TAB,    true,  true,  false) == Action::Pass, L"Alt+Tab");
        Assert::IsTrue (filter.OnKey (VK_SPACE,  true,  true,  false) == Action::Pass, L"Alt+Space");
    }


    TEST_METHOD (LeftWindowsIsTakenOnlyWhenItIsAnAppleKey)
    {
        Apple3KeyFilter  filter;
        Apple3KeyFilter  taken (true);



        Assert::IsTrue (filter.OnKey (VK_LWIN, true,  false, false) == Action::Pass, L"Windows opens Start with it by default");
        Assert::IsTrue (filter.OnKey (VK_LWIN, false, false, false) == Action::Pass);
        Assert::IsTrue (taken.OnKey  (VK_LWIN, true,  false, false) == Action::Press);
        Assert::IsTrue (taken.OnKey  (VK_LWIN, true,  false, false) == Action::Repeat);
        Assert::IsTrue (taken.OnKey  ('S',     true,  false, false) == Action::Pass, L"the key pressed with it is an ordinary key");
        Assert::IsTrue (taken.OnKey  (VK_LWIN, false, false, false) == Action::Release);
        Assert::IsTrue (taken.OnKey  (VK_RWIN, true,  false, false) == Action::Pass, L"the right Windows key is Windows'");
    }


    //  A key pressed with another window in front goes to Windows, press and
    //  release, and one pressed here is released here.
    TEST_METHOD (OnlyAPressWithTheWindowInFrontCounts)
    {
        Apple3KeyFilter  filter (true);



        Assert::IsTrue (filter.OnKey (VK_LWIN,   true,  false, false, false) == Action::Pass);
        Assert::IsTrue (filter.OnKey (VK_LWIN,   false, false, false, true)  == Action::Pass);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  true,  false, false) == Action::Pass);
        Assert::IsTrue (filter.OnKey (VK_LWIN,   true,  false, false, true)  == Action::Press);
        Assert::IsTrue (filter.OnKey (VK_LWIN,   false, false, false, false) == Action::Release);
    }
};
