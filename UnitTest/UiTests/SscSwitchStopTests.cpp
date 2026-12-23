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
        Assert::IsTrue   (stop.GetAccessibleName().starts_with (L"SW2 switch 5, LF after CR"), stop.GetAccessibleName().c_str());
    }


    static DxuiMouseEvent MakeMove (const SscSwitchArtRect & slot)
    {
        DxuiMouseEvent  ev;



        ev.kind        = DxuiMouseEventKind::Move;
        ev.positionDip = { (LONG) (slot.x + slot.w / 2.0f), (LONG) (slot.y + slot.h / 2.0f) };

        return ev;
    }


    TEST_METHOD (RestingOnASwitchOpensItsTip_AndMovingOffClosesIt)
    {
        SscSwitchesView  view;
        DxuiMouseEvent   away;



        view.Layout  (RECT { 0, 0, 300, 80 }, DxuiDpiScaler());
        view.Tick    (1000);
        view.OnMouse (MakeMove (view.GetArt().switches[1].slot));

        Assert::IsFalse (view.GetTooltip().IsVisible(), L"only once the pointer has rested there");

        view.Tick (3000);
        Assert::IsTrue (view.GetTooltip().IsVisible());
        Assert::IsTrue (view.GetTooltip().GetText().starts_with (L"SW1-1 - SW1-4: Baud rate"), view.GetTooltip().GetText().c_str());

        away.kind        = DxuiMouseEventKind::Move;
        away.positionDip = { 299, 79 };

        view.OnMouse (away);
        view.Tick    (5000);
        Assert::IsFalse (view.GetTooltip().IsVisible());
    }


    //  The pointer crosses a group with its tip up and in place.
    TEST_METHOD (ATipStaysUpAcrossItsGroup)
    {
        SscSwitchesView  view;
        SscSwitchArt     art;
        DxuiMouseEvent   between;
        RECT             anchor = {};



        view.Layout  (RECT { 0, 0, 300, 80 }, DxuiDpiScaler());
        art = view.GetArt();
        view.OnMouse (MakeMove (art.switches[0].slot));
        view.Tick    (2000);
        anchor = view.GetTooltip().GetAnchor();

        between.kind        = DxuiMouseEventKind::Move;
        between.positionDip = { (LONG) (art.switches[0].slot.x + art.switches[0].slot.w + 3.0f), (LONG) art.switches[0].slot.y + 5 };

        view.OnMouse (between);
        view.Tick    (4000);
        view.OnMouse (MakeMove (art.switches[1].slot));
        view.Tick    (6000);

        Assert::IsTrue (view.GetTooltip().IsVisible());
        Assert::IsTrue (EqualRect (&anchor, &view.GetTooltip().GetAnchor()) != FALSE);
    }


    //  The tip that is up follows a flip of its switch.
    TEST_METHOD (AFlipUpdatesTheTipThatIsUp)
    {
        SscSwitchesView  view;
        SscSwitches      switches = SscSwitches::MakeDefault();



        view.Layout  (RECT { 0, 0, 300, 80 }, DxuiDpiScaler());
        view.OnMouse (MakeMove (view.GetArt().switches[3].slot));
        view.Tick    (2000);
        Assert::IsTrue (view.GetTooltip().GetText().find (L"\x2713\tOff\tOff\tOff\tOn\t9,600") != std::wstring::npos, view.GetTooltip().GetText().c_str());

        switches.SetOn   (SscBank::Sw1, 4, false);
        view.SetSwitches (switches);
        Assert::IsTrue (view.GetTooltip().IsVisible());
        Assert::IsTrue (view.GetTooltip().GetText().find (L"\x2713\tOff\tOff\tOff\tOff\t19,200") != std::wstring::npos, view.GetTooltip().GetText().c_str());
    }


    TEST_METHOD (TheKeyboardOpensTheTip_AndAClicksFocusDoesNot)
    {
        SscSwitchesView  view;
        SscSwitchStop    stop;



        view.Layout    (RECT { 0, 0, 300, 80 }, DxuiDpiScaler());
        stop.SetSwitch (&view, SscBank::Sw2, 6);

        stop.SetFocusCueVisible (false);
        stop.OnFocusChanged     (true);
        view.Tick (2000);
        Assert::IsFalse (view.GetTooltip().IsVisible(), L"focus from a click");
        stop.OnFocusChanged     (false);

        stop.SetFocusCueVisible (true);
        stop.OnFocusChanged     (true);
        view.Tick (4000);
        Assert::IsTrue (view.GetTooltip().IsVisible());
        Assert::IsTrue (view.GetTooltip().GetText().starts_with (L"SW2-6: Interrupts"), view.GetTooltip().GetText().c_str());

        stop.OnFocusChanged (false);
        view.Tick (6000);
        Assert::IsFalse (view.GetTooltip().IsVisible());
    }
};
