#include "Pch.h"

#include "Shell/EmulatorShell.h"
#include "Shell/Components/ShellWindow.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ShellWindowTests
//
//  The rect a window that starts minimized is given for its restore.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ShellWindowTests)
{
public:

    void  AssertRect (const RECT & expected, const RECT & actual)
    {
        Assert::AreEqual (expected.left,   actual.left);
        Assert::AreEqual (expected.top,    actual.top);
        Assert::AreEqual (expected.right,  actual.right);
        Assert::AreEqual (expected.bottom, actual.bottom);
    }


    //
    //  The rect a normal first launch opens at on a 2160x3840 monitor at
    //  150%, left of the primary.
    //
    TEST_METHOD (RestoredRectMatchesANormalLaunch)
    {
        RECT  monitor = { -2160, -827, 0, 3013 };


        AssertRect (RECT { -1944, 409, -217, 1776 },
                    ShellWindow::GetRestoredRect (SIZE { 1705, 1356 }, 11, monitor, monitor));
    }


    TEST_METHOD (RestoredRectIsNoLargerThanTheWorkArea)
    {
        RECT  monitor = { 0, 0, 1280, 720 };
        RECT  work    = { 0, 0, 1280, 680 };


        AssertRect (work, ShellWindow::GetRestoredRect (SIZE { 2000, 1500 }, 8, monitor, work));
    }


    TEST_METHOD (RestoredRectIsRelativeToAWorkAreaBelowATaskbar)
    {
        RECT  monitor = { 0, 0, 1000, 840 };
        RECT  work    = { 0, 40, 1000, 840 };


        AssertRect (RECT { 200, 200, 800, 600 },
                    ShellWindow::GetRestoredRect (SIZE { 584, 392 }, 8, monitor, work));
    }
};
