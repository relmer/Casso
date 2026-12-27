#include "Pch.h"

#include "CassoExplorer/Model/FocusRing.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FocusRingTests
//
//  CassoExplorer's Tab order: the enabled toolbar buttons, the address bar, the tab
//  strip, the tree, the list, and the preview when visible; wrapping at either
//  end; and the
//  result when the current stop is no longer in the list.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FocusRingTests)
{
public:

    using Kind = FocusStop::Kind;

    static FocusStop  Button (int entry)  { return FocusStop { Kind::ToolbarEntry, entry }; }
    static FocusStop  Pane   (Kind kind)  { return FocusStop { kind }; }


    TEST_METHOD (Order_ButtonsThenAddressTabsTreeListPreview)
    {
        std::vector<FocusStop>  stops = FocusRing::BuildStops ({ true, true, true }, true);


        Assert::AreEqual ((size_t) 8, stops.size());
        Assert::IsTrue (stops[0] == Button (0), L"The walk starts at the leftmost toolbar button");
        Assert::IsTrue (stops[2] == Button (2), L"and crosses the toolbar left to right");
        Assert::IsTrue (stops[3] == Pane (Kind::Address), L"then the address bar");
        Assert::IsTrue (stops[4] == Pane (Kind::Tabs),    L"the tab strip");
        Assert::IsTrue (stops[5] == Pane (Kind::Tree),    L"the folder tree");
        Assert::IsTrue (stops[6] == Pane (Kind::List),    L"the file list");
        Assert::IsTrue (stops[7] == Pane (Kind::Preview), L"and the preview, as Explorer reads");
    }


    TEST_METHOD (ButtonsThatCannotBeUsedAreSkipped)
    {
        std::vector<FocusStop>  stops = FocusRing::BuildStops ({ false, false, true, true }, true);


        Assert::IsTrue (stops[0] == Button (2),
            L"With Back and Forward unavailable the walk starts at Up");
        Assert::AreEqual ((size_t) 7, stops.size());
    }


    TEST_METHOD (PreviewToolbarButtonsComeJustBeforeThePreview)
    {
        std::vector<FocusStop>  stops = FocusRing::BuildStops ({ true }, true, { true, false, true });


        Assert::AreEqual ((size_t) 8, stops.size());
        Assert::IsTrue (stops[5] == FocusStop { Kind::PreviewToolbarEntry, 0 });
        Assert::IsTrue (stops[6] == FocusStop { Kind::PreviewToolbarEntry, 2 });
        Assert::IsTrue (stops[7] == Pane (Kind::Preview));
    }


    TEST_METHOD (HiddenPreviewIsLeftOut)
    {
        std::vector<FocusStop>  stops = FocusRing::BuildStops ({ true }, false);


        Assert::IsTrue (stops.back() == Pane (Kind::List),
            L"A hidden preview is no stop at all, so the list is the last");
    }


    TEST_METHOD (HiddenTreeIsLeftOut)
    {
        std::vector<FocusStop>  stops = FocusRing::BuildStops ({ true }, false, {}, {}, false);



        Assert::IsTrue (std::ranges::find (stops, Pane (Kind::Tree)) == stops.end());
        Assert::IsTrue (FocusRing::GetNext (stops, Pane (Kind::Tabs), true)  == Pane (Kind::List));
        Assert::IsTrue (FocusRing::GetNext (stops, Pane (Kind::List), false) == Pane (Kind::Tabs));
    }


    TEST_METHOD (Tab_WrapsFromTheLastStopToTheFirst)
    {
        std::vector<FocusStop>  stops = FocusRing::BuildStops ({ true, true }, true);


        Assert::IsTrue (FocusRing::GetNext (stops, Pane (Kind::Preview), true) == Button (0),
            L"Tab past the preview comes back round to the first button");
        Assert::IsTrue (FocusRing::GetNext (stops, Pane (Kind::Tree), true) == Pane (Kind::List));
    }


    TEST_METHOD (ShiftTab_WrapsFromTheFirstStopToTheLast)
    {
        std::vector<FocusStop>  stops = FocusRing::BuildStops ({ true, true }, true);


        Assert::IsTrue (FocusRing::GetNext (stops, Button (0), false) == Pane (Kind::Preview),
            L"Shift+Tab before the first button goes round to the preview");
        Assert::IsTrue (FocusRing::GetNext (stops, Pane (Kind::Tabs), false) == Pane (Kind::Address),
            L"back from the tab strip reaches the address bar");
        Assert::IsTrue (FocusRing::GetNext (stops, Pane (Kind::Address), false) == Button (1),
            L"and back from there, the last button");
    }


    TEST_METHOD (AStopThatDroppedOut_StartsTheWalkFromAnEnd)
    {
        std::vector<FocusStop>  stops = FocusRing::BuildStops ({ false, true }, true);


        Assert::IsTrue (FocusRing::GetNext (stops, Button (0), true) == Button (1),
            L"Focus on a button that has just become unusable walks forward from the front");
        Assert::IsTrue (FocusRing::GetNext (stops, Button (0), false) == Pane (Kind::Preview),
            L"and backward from the back");
    }


    TEST_METHOD (NoStops_LeavesFocusWhereItIs)
    {
        std::vector<FocusStop>  none;


        Assert::IsTrue (FocusRing::GetNext (none, Pane (Kind::List), true) == Pane (Kind::List));
    }

    TEST_METHOD (TheCommandBar_FollowsTheAddressBar)
    {
        std::vector<FocusStop>  stops = FocusRing::BuildStops ({ true }, false, {}, { true, false, true });
        size_t                  at    = 0;

        while (at < stops.size() && stops[at].kind != FocusStop::Kind::Address)
        {
            at++;
        }

        Assert::IsTrue (at + 3 < stops.size());
        Assert::IsTrue (stops[at + 1] == FocusStop { FocusStop::Kind::CommandBarEntry, 0 });
        Assert::IsTrue (stops[at + 2] == FocusStop { FocusStop::Kind::CommandBarEntry, 2 }, L"A button that cannot be used is passed over");
        Assert::IsTrue (stops[at + 3].kind == FocusStop::Kind::Tabs);
    }

    //  An expanded preview's stops: the tab strip, the preview's usable
    //  buttons and the preview.
    TEST_METHOD (ExpandedPreview_HasTheTabsItsButtonsAndThePreview)
    {
        std::vector<FocusStop>  stops = FocusRing::BuildExpandedStops ({ true, false, true });



        Assert::AreEqual ((size_t) 4, stops.size());
        Assert::IsTrue (stops[0].kind == FocusStop::Kind::Tabs);
        Assert::IsTrue (stops[1] == FocusStop { FocusStop::Kind::PreviewToolbarEntry, 0 });
        Assert::IsTrue (stops[2] == FocusStop { FocusStop::Kind::PreviewToolbarEntry, 2 });
        Assert::IsTrue (stops[3].kind == FocusStop::Kind::Preview);
    }
};
