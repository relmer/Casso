#include "Pch.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiFramePacerTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiFramePacerTests)
{
public:

    static bool WaitUntil (const std::function<bool()> & isDone)
    {
        static constexpr int  s_kTries = 2000;


        for (int at = 0; at < s_kTries && !isDone(); at++)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
        }

        return isDone();
    }


    TEST_METHOD (NoSecondFrameUntilTheFirstEnds)
    {
        std::atomic<int>  waits  { 0 };
        std::atomic<int>  frames { 0 };
        DxuiFramePacer    pacer  ([&waits] () { ++waits; std::this_thread::sleep_for (std::chrono::milliseconds (1)); });


        pacer.Start ([&frames] () { ++frames; return true; });

        Assert::IsTrue (WaitUntil ([&waits] () { return waits.load() >= 10; }));
        Assert::AreEqual (1, frames.load());

        pacer.EndFrame();
        Assert::IsTrue (WaitUntil ([&frames] () { return frames.load() == 2; }));

        pacer.Stop();
        Assert::IsFalse (pacer.IsRunning());
    }


    TEST_METHOD (AFrameNotPostedIsTriedAtTheNextRefresh)
    {
        std::atomic<int>  frames { 0 };
        DxuiFramePacer    pacer  ([] () { std::this_thread::sleep_for (std::chrono::milliseconds (1)); });


        pacer.Start ([&frames] () { ++frames; return false; });

        Assert::IsTrue (WaitUntil ([&frames] () { return frames.load() >= 3; }));
    }
};
