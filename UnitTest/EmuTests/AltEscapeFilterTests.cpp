#include "Pch.h"

#include "Shell/Input/AltEscapeFilter.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AltEscapeFilterTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AltEscapeFilterTests)
{
public:

    using Action = AltEscapeFilter::Action;


    TEST_METHOD (AltEscapeIsTakenFromPressToRelease)
    {
        AltEscapeFilter  filter;



        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  true, false) == Action::Press);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  true, false) == Action::Repeat);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, false, true, false) == Action::Release);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, false, true, false) == Action::Pass, L"a second release isn't a pair with anything");
    }


    //  Alt often goes up before Escape does.
    TEST_METHOD (TheReleaseIsTakenAfterAltIsUp)
    {
        AltEscapeFilter  filter;



        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  true,  false) == Action::Press);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, false, false, false) == Action::Release);
    }


    TEST_METHOD (EveryOtherKeyIsPassed)
    {
        AltEscapeFilter  filter;



        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  false, false) == Action::Pass, L"Escape alone");
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, false, false, false) == Action::Pass);
        Assert::IsTrue (filter.OnKey (VK_ESCAPE, true,  true,  true)  == Action::Pass, L"Ctrl+Alt+Escape");
        Assert::IsTrue (filter.OnKey (VK_TAB,    true,  true,  false) == Action::Pass, L"Alt+Tab");
        Assert::IsTrue (filter.OnKey (VK_SPACE,  true,  true,  false) == Action::Pass, L"Alt+Space");
    }
};
