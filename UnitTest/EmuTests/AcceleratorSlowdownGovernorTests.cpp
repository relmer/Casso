#include "Pch.h"

#include "Shell/AcceleratorSlowdownGovernor.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AcceleratorSlowdownGovernorTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AcceleratorSlowdownGovernorTests)
{
public:

    static void Feed (AcceleratorSlowdownGovernor & governor, int frames, bool isSlow, SlowdownReason reason = SlowdownReason::Disk)
    {
        for (int i = 0; i < frames; i++)
        {
            governor.Observe (isSlow, reason);
        }
    }


    TEST_METHOD (ShortSlowdownIsNotShown)
    {
        AcceleratorSlowdownGovernor  governor;



        Feed (governor, AcceleratorSlowdownGovernor::kShowFrames - 1, true);
        Feed (governor, AcceleratorSlowdownGovernor::kWindowFrames, false);

        Assert::IsTrue (governor.GetShownReason() == SlowdownReason::None);
    }


    TEST_METHOD (SustainedSlowdownIsShownAndStaysForAWhile)
    {
        AcceleratorSlowdownGovernor  governor;



        Feed (governor, AcceleratorSlowdownGovernor::kShowFrames, true);
        Assert::IsTrue (governor.GetShownReason() == SlowdownReason::Disk);

        Feed (governor, AcceleratorSlowdownGovernor::kMinShownFrames - 1, false);
        Assert::IsTrue (governor.GetShownReason() == SlowdownReason::Disk);

        Feed (governor, 1, false);
        Assert::IsTrue (governor.GetShownReason() == SlowdownReason::None);
    }


    //  SOS drops to 1 MHz for a moment around a disk access, and a program
    //  can select it for good.
    TEST_METHOD (Apple3SlowClock_ShownOnlyWhenItLasts)
    {
        AcceleratorSlowdownGovernor  governor;



        Feed (governor, AcceleratorSlowdownGovernor::kShowFrames - 1, true, SlowdownReason::SlowClock);
        Feed (governor, AcceleratorSlowdownGovernor::kWindowFrames, false, SlowdownReason::SlowClock);
        Assert::IsTrue (governor.GetShownReason() == SlowdownReason::None, L"a short drop");

        Feed (governor, AcceleratorSlowdownGovernor::kShowFrames, true, SlowdownReason::SlowClock);
        Assert::IsTrue (governor.GetShownReason() == SlowdownReason::SlowClock, L"a lasting 1 MHz mode");
    }


    TEST_METHOD (ReasonFollowsTheLatestSlowFrame)
    {
        AcceleratorSlowdownGovernor  governor;



        Feed (governor, AcceleratorSlowdownGovernor::kWindowFrames, true);
        Feed (governor, 1, true, SlowdownReason::SerialPort1);
        Feed (governor, 1, false, SlowdownReason::None);

        Assert::IsTrue (governor.GetShownReason() == SlowdownReason::SerialPort1);

        governor.Reset();
        Assert::IsTrue (governor.GetShownReason() == SlowdownReason::None);
    }
};
