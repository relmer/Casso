#include "Pch.h"

#include "Ui/DiskInspector/SelectionHistory.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SelectionHistoryTests
//
//  Back and Forward through the user's selections (FR-164).
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SelectionHistoryTests)
{
public:

    static InspectorSelection MakeSector (int quarterTrack, int sectorIndex)
    {
        InspectorSelection  selection;



        selection.quarterTrack = quarterTrack;
        selection.sectorIndex  = sectorIndex;
        return selection;
    }



    TEST_METHOD (BackAndForwardStepThroughTheRecordedSelections)
    {
        SelectionHistory    history;
        InspectorSelection  selection;



        history.Record (MakeSector (0, 0));
        history.Record (MakeSector (0, 5));
        history.Record (MakeSector (4, 2));

        Assert::IsTrue  (history.GoBack (selection));
        Assert::IsTrue  (selection == MakeSector (0, 5));
        Assert::IsTrue  (history.GoBack (selection));
        Assert::IsTrue  (selection == MakeSector (0, 0));
        Assert::IsFalse (history.GoBack (selection), L"nothing before the first");
        Assert::IsTrue  (history.GoForward (selection));
        Assert::IsTrue  (selection == MakeSector (0, 5));
        Assert::IsTrue  (history.GoForward (selection));
        Assert::IsTrue  (selection == MakeSector (4, 2));
        Assert::IsFalse (history.GoForward (selection), L"nothing after the last");
    }



    TEST_METHOD (ASelectionAfterAStepBackReplacesTheOnesAhead)
    {
        SelectionHistory    history;
        InspectorSelection  selection;



        history.Record (MakeSector (0, 0));
        history.Record (MakeSector (0, 1));
        history.Record (MakeSector (0, 2));
        Assert::IsTrue (history.GoBack (selection));
        history.Record (MakeSector (8, 3));

        Assert::IsFalse (history.CanGoForward());
        Assert::IsTrue  (history.GoBack (selection));
        Assert::IsTrue  (selection == MakeSector (0, 1));
    }



    TEST_METHOD (TheSameSelectionTwiceIsRecordedOnce)
    {
        SelectionHistory    history;
        InspectorSelection  selection;



        history.Record (MakeSector (0, 0));
        history.Record (MakeSector (0, 3));
        history.Record (MakeSector (0, 3));

        Assert::IsTrue  (history.GoBack (selection));
        Assert::IsTrue  (selection == MakeSector (0, 0));
        Assert::IsFalse (history.CanGoBack());
    }



    TEST_METHOD (SwitchingTheActiveDiskAddsAStep)
    {
        SelectionHistory    history;
        InspectorSelection  onB       = MakeSector (0, 3);
        InspectorSelection  selection;



        onB.activeDisk = 1;

        history.Record (MakeSector (0, 3));
        history.Record (onB);

        Assert::IsTrue   (history.GoBack (selection));
        Assert::AreEqual (0, selection.activeDisk);
        Assert::IsTrue   (history.GoForward (selection));
        Assert::AreEqual (1, selection.activeDisk);
    }



    TEST_METHOD (TheViewIsRecordedWithASelectionButDoesNotMakeItAnother)
    {
        SelectionHistory    history;
        InspectorSelection  zoomed    = MakeSector (0, 3);
        InspectorSelection  selection;



        zoomed.zoom = 8.0;

        history.Record (MakeSector (0, 3));
        history.Record (zoomed);
        Assert::IsFalse (history.CanGoBack(), L"the same selection at another zoom is one step");

        history.SetCurrentView (5.0, 0.25, -0.5);
        history.Record (MakeSector (4, 1));

        Assert::IsTrue   (history.GoBack (selection));
        Assert::AreEqual (5.0,   selection.zoom);
        Assert::AreEqual (0.25,  selection.panX);
        Assert::AreEqual (-0.5,  selection.panY);
    }



    TEST_METHOD (TheOldestSelectionIsDroppedPastTheLimit)
    {
        SelectionHistory    history;
        InspectorSelection  selection;
        size_t              steps = 0;



        for (int i = 0; i < static_cast<int> (SelectionHistory::kMaxEntries) + 5; i++)
        {
            history.Record (MakeSector (i, 0));
        }

        while (history.GoBack (selection))
        {
            steps++;
        }

        Assert::AreEqual (SelectionHistory::kMaxEntries - 1, steps);
        Assert::AreEqual (5, selection.quarterTrack, L"the five oldest are gone");
    }
};
