#include "Pch.h"

#include "Shell/TurboDisplayHold.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TurboDisplayHoldTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (TurboDisplayHoldTests)
{
public:

    static void Feed (TurboDisplayHold & display, int frames, TurboReason reason)
    {
        for (int i = 0; i < frames; i++)
        {
            display.Observe (reason);
        }
    }


    TEST_METHOD (Turbo_IsShownAtOnce)
    {
        TurboDisplayHold  display;



        display.Observe (TurboReason::Floppy);

        Assert::IsTrue (display.GetShownReason() == TurboReason::Floppy);
    }


    TEST_METHOD (PauseBetweenReads_KeepsTurboShown)
    {
        TurboDisplayHold  display;



        display.Observe (TurboReason::Floppy);
        Feed (display, TurboDisplayHold::kHoldFrames - 1, TurboReason::None);
        display.Observe (TurboReason::Floppy);
        Feed (display, TurboDisplayHold::kHoldFrames - 1, TurboReason::None);

        Assert::IsTrue (display.GetShownReason() == TurboReason::Floppy);
    }


    TEST_METHOD (EndOfLoad_ClearsTurboAfterTheHold)
    {
        TurboDisplayHold  display;



        display.Observe (TurboReason::Tape);
        Feed (display, TurboDisplayHold::kHoldFrames, TurboReason::None);

        Assert::IsTrue (display.GetShownReason() == TurboReason::None);
    }
};
