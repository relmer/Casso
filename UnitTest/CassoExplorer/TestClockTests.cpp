#include "Pch.h"

#include "CassoExplorer/Model/TestClock.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TestClockTests
//
//  The time of a drive test: its text while the test runs and after it, and the
//  time a prompt is open, which isn't counted.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (TestClockTests)
{
public:

    static TestClock  MakeClock (const std::shared_ptr<int64_t> & now)
    {
        TestClock  clock;



        clock.SetNow ([now] () { return *now; });

        return clock;
    }



    TEST_METHOD (GetText_IsEmpty_ThenElapsed_ThenTook)
    {
        std::shared_ptr<int64_t>  now   = std::make_shared<int64_t> (5000);
        TestClock                 clock = MakeClock (now);



        Assert::IsTrue (clock.GetText().empty());

        clock.Start();
        Assert::AreEqual (std::wstring (L"Elapsed 0:00"), clock.GetText());

        *now = 9000;
        Assert::AreEqual (std::wstring (L"Elapsed 0:04"), clock.GetText());

        *now = 195000;
        clock.End();
        *now = 999000;
        Assert::AreEqual (std::wstring (L"Took 3:10"), clock.GetText());

        clock.Clear();
        Assert::IsTrue (clock.GetText().empty());
    }



    TEST_METHOD (Pause_LeavesOutTheTimeUntilResume)
    {
        std::shared_ptr<int64_t>  now   = std::make_shared<int64_t> (0);
        TestClock                 clock = MakeClock (now);



        clock.Start();
        *now = 2000;
        clock.Pause();
        *now = 60000;
        Assert::AreEqual<int64_t> (2000, clock.GetElapsedMs());

        clock.Pause();
        clock.Resume();
        *now = 61000;
        Assert::AreEqual<int64_t> (3000, clock.GetElapsedMs());
    }



    //  A prompt that a user cancels ends the test while the clock is paused.
    TEST_METHOD (End_WhilePaused_LeavesOutThePause)
    {
        std::shared_ptr<int64_t>  now   = std::make_shared<int64_t> (0);
        TestClock                 clock = MakeClock (now);



        clock.Start();
        *now = 2000;
        clock.Pause();
        *now = 60000;
        clock.End();
        clock.Resume();
        *now = 90000;

        Assert::AreEqual<int64_t> (2000, clock.GetElapsedMs());
        Assert::AreEqual (std::wstring (L"Took 0:02"), clock.GetText());
    }



    TEST_METHOD (Start_AfterARun_CountsFromZero)
    {
        std::shared_ptr<int64_t>  now   = std::make_shared<int64_t> (0);
        TestClock                 clock = MakeClock (now);



        clock.Start();
        *now = 8000;
        clock.End();
        clock.Start();
        *now = 9000;

        Assert::AreEqual<int64_t> (1000, clock.GetElapsedMs());
    }
};
