#include "Pch.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWindowFrameTests
//
//  The conversion between a window rect and the visible frame inside it, with
//  the frame sizes Windows 11 reports at three scales.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiWindowFrameTests)
{
public:

    //  A window rect at 1400x1200, as set before the window is maximized.
    const RECT  s_kWindow = { -1900, -500, -500, 700 };


    void  AssertRect (const RECT & expected, const RECT & actual, const wchar_t * what)
    {
        Assert::AreEqual (expected.left,   actual.left,   what);
        Assert::AreEqual (expected.top,    actual.top,    what);
        Assert::AreEqual (expected.right,  actual.right,  what);
        Assert::AreEqual (expected.bottom, actual.bottom, what);
    }


    TEST_METHOD (RestoredBorderHasNoTopMargin)
    {
        AssertRect (RECT {  8, 0,  8,  8 }, DxuiWindowFrame::GetRestoredBorder (9,  1), L"125%");
        AssertRect (RECT {  9, 0,  9,  9 }, DxuiWindowFrame::GetRestoredBorder (11, 2), L"150%");
        AssertRect (RECT { 11, 0, 11, 11 }, DxuiWindowFrame::GetRestoredBorder (13, 2), L"200%");
    }


    TEST_METHOD (RestoredBorderIsNeverNegative)
    {
        AssertRect (RECT {}, DxuiWindowFrame::GetRestoredBorder (1, 2), L"a frame thinner than its drawn part");
    }


    TEST_METHOD (RemoveBorderYieldsVisibleFrame)
    {
        RECT  visible = DxuiWindowFrame::RemoveBorder (s_kWindow, DxuiWindowFrame::GetRestoredBorder (11, 2));


        AssertRect (RECT { -1891, -500, -509, 691 }, visible, L"the frame DWM reports for this window");
    }


    //
    //  The window rect after any number of maximize, close, relaunch and
    //  restore cycles is the one it started with (GH #166).
    //
    TEST_METHOD (SaveAndRestoreCyclesKeepWindowRect)
    {
        RECT  border = DxuiWindowFrame::GetRestoredBorder (11, 2);
        RECT  window = s_kWindow;


        for (int cycle = 0; cycle < 3; cycle++)
        {
            window = DxuiWindowFrame::AddBorder (DxuiWindowFrame::RemoveBorder (window, border), border);
        }

        AssertRect (s_kWindow, window, L"after three cycles");
    }
};
