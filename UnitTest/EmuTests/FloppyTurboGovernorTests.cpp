#include "Pch.h"

#include "Shell/FloppyTurboGovernor.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FloppyTurboGovernorTests
//
//  When a floppy load may run at Maximum speed. A 1 MHz clock makes the access
//  window exactly 100,000 cycles.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FloppyTurboGovernorTests)
{
public:

    static constexpr double    kClock  = 1000000.0;
    static constexpr uint64_t  kWindow = 100000;
    static constexpr uint64_t  kStart  = 5000;


    TEST_METHOD (OffBeforeAnyActivity)
    {
        FloppyTurboGovernor  governor;



        Assert::IsFalse (governor.ShouldRunAtMaximum (true, kStart, kClock));
    }


    TEST_METHOD (OnWithinTheWindowAfterActivity)
    {
        FloppyTurboGovernor  governor;



        governor.Observe (true, kStart);

        Assert::IsTrue (governor.ShouldRunAtMaximum (true, kStart,           kClock));
        Assert::IsTrue (governor.ShouldRunAtMaximum (true, kStart + kWindow, kClock));
    }


    TEST_METHOD (OffAfterATenthOfASecondWithoutActivity)
    {
        FloppyTurboGovernor  governor;



        governor.Observe (true,  kStart);
        governor.Observe (false, kStart + kWindow);

        Assert::IsFalse (governor.ShouldRunAtMaximum (true, kStart + kWindow + 1, kClock));
    }


    TEST_METHOD (LaterActivityExtendsTheWindow)
    {
        FloppyTurboGovernor  governor;



        governor.Observe (true, kStart);
        governor.Observe (true, kStart + kWindow);

        Assert::IsTrue (governor.ShouldRunAtMaximum (true, kStart + kWindow * 2, kClock));
    }


    TEST_METHOD (OffWhenDisabled)
    {
        FloppyTurboGovernor  governor;



        governor.Observe (true, kStart);

        Assert::IsFalse (governor.ShouldRunAtMaximum (false, kStart, kClock), L"the preference or the machine's flag is off");
    }


    TEST_METHOD (OffWhenTheCycleCountStartsOver)
    {
        FloppyTurboGovernor  governor;



        governor.Observe (true, kStart);

        Assert::IsFalse (governor.ShouldRunAtMaximum (true, kStart - 1, kClock), L"a new machine's count is behind the last access");
    }
};
