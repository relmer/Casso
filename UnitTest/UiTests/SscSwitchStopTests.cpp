#include "Pch.h"

#include "Ui/Settings/SscSwitchesView.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SscSwitchStopTests
//
//  Each DIP switch is a tab stop that Space flips, as a checkbox.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SscSwitchStopTests)
{
public:

    TEST_METHOD (SpaceFlipsItsSwitch)
    {
        SscSwitchesView  view;
        SscSwitchStop    stop;
        DxuiKeyEvent     space;
        DxuiKeyEvent     enter;
        SscBank          flippedBank   = SscBank::Sw1;
        int              flippedNumber = 0;



        view.SetOnToggle ([&] (SscBank bank, int number) { flippedBank = bank; flippedNumber = number; });
        stop.SetSwitch   (&view, SscBank::Sw2, 5);
        space.vk = VK_SPACE;
        enter.vk = VK_RETURN;

        Assert::IsTrue  (stop.IsFocusable());
        Assert::IsFalse (stop.OnKey (enter), L"only Space flips a switch");
        Assert::AreEqual (0, flippedNumber);

        Assert::IsTrue   (stop.OnKey (space));
        Assert::IsTrue   (flippedBank == SscBank::Sw2);
        Assert::AreEqual (5, flippedNumber);
        Assert::IsTrue   (stop.GetAccessibleName().starts_with (L"SW2 switch 5"), stop.GetAccessibleName().c_str());
    }
};
