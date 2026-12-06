#include "Pch.h"
#include "Ui/DiskInspector/Blocks/BlockSelectionHistory.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelectionHistoryTests
//
//  Back and Forward over block mode's selections.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockSelectionHistoryTests)
{
public:

    TEST_METHOD (GoBackAndForward_ReturnEachSelection)
    {
        BlockSelectionHistory  history;



        history.Reset ({ 0, 1 });
        history.Go    ({ 2, 5 });
        history.Go    ({ 9, 7 });

        Assert::IsTrue   (history.GoBack());
        Assert::IsTrue   (history.GetCurrent() == BlockSelection { 2, 5 });
        Assert::IsTrue   (history.GoBack());
        Assert::IsTrue   (history.GetCurrent() == BlockSelection { 0, 1 });
        Assert::IsFalse  (history.GoBack());
        Assert::IsTrue   (history.GoForward());
        Assert::IsTrue   (history.GetCurrent() == BlockSelection { 2, 5 });
        Assert::IsTrue   (history.CanGoForward());
    }


    TEST_METHOD (Go_AfterBack_EndsTheForwardHistory)
    {
        BlockSelectionHistory  history;



        history.Reset ({ 0, 1 });
        history.Go    ({ 2, 5 });
        (void) history.GoBack();
        history.Go    ({ 3, 6 });

        Assert::IsFalse (history.CanGoForward());
    }


    TEST_METHOD (ReplaceAndTheSameSelection_AreNotInTheHistory)
    {
        BlockSelectionHistory  history;



        history.Reset   ({ 0, 1 });
        history.Replace ({ 1, 1 });
        history.Go      ({ 1, 1 });

        Assert::IsFalse (history.CanGoBack());
        Assert::AreEqual (1u, history.GetCurrent().block);
    }


    TEST_METHOD (ForgetItems_KeepsTheBlocks)
    {
        BlockSelectionHistory  history;



        history.Reset ({ 4, 1 });
        history.Go    ({ 8, 2 });
        history.ForgetItems();

        Assert::AreEqual (-1, history.GetCurrent().item);
        Assert::IsTrue   (history.GoBack());
        Assert::IsTrue   (history.GetCurrent() == BlockSelection { 4, -1 });
    }
};
