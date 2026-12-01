#include "Pch.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbarLabelPlanTests
//
//  Which labels a toolbar draws at a width, from synthetic entry widths.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiToolbarLabelPlanTests)
{
public:

    TEST_METHOD (WideEnough_EveryLabelKept)
    {
        std::vector<DxuiToolbarPlanItem>  items  = Row();
        DxuiToolbarLabelPlan::Result      result = DxuiToolbarLabelPlan::Plan (items, kSpacing, kTightSpacing, 1000);

        for (bool labeled : result.labeled)
        {
            Assert::IsTrue (labeled);
        }

        Assert::IsFalse  (result.tight);
        Assert::AreEqual (kSpacing + 100 + 80 + 60, result.widthPx);
    }


    TEST_METHOD (Narrower_LowestPriorityLabelDroppedFirst)
    {
        std::vector<DxuiToolbarPlanItem>  items  = Row();
        DxuiToolbarLabelPlan::Result      result = DxuiToolbarLabelPlan::Plan (items, kSpacing, kTightSpacing, kSpacing + 100 + 80 + 20);

        Assert::IsTrue  (result.labeled[0], L"priority 3 is labeled");
        Assert::IsTrue  (result.labeled[1], L"priority 2 is labeled");
        Assert::IsFalse (result.labeled[2], L"priority 1 is dropped first");
        Assert::IsFalse (result.tight);
    }


    TEST_METHOD (EqualPriorities_RightmostDroppedFirst)
    {
        std::vector<DxuiToolbarPlanItem>  items  = Row();
        DxuiToolbarLabelPlan::Result      result;

        items[0].priority = 1;
        items[1].priority = 1;
        items[2].priority = 1;

        result = DxuiToolbarLabelPlan::Plan (items, kSpacing, kTightSpacing, kSpacing + 100 + 80 + 20);

        Assert::IsTrue  (result.labeled[0]);
        Assert::IsTrue  (result.labeled[1]);
        Assert::IsFalse (result.labeled[2]);
    }


    TEST_METHOD (NonCollapsible_LabeledAtEveryWidth)
    {
        std::vector<DxuiToolbarPlanItem>  items  = Row();
        DxuiToolbarLabelPlan::Result      result;

        items[1].collapsible = false;

        result = DxuiToolbarLabelPlan::Plan (items, kSpacing, kTightSpacing, 1);

        Assert::IsFalse (result.labeled[0]);
        Assert::IsTrue  (result.labeled[1], L"a controller's description is never cut");
        Assert::IsFalse (result.labeled[2]);
    }


    TEST_METHOD (TightSpacing_OnlyAfterTheLastLabelIsGone)
    {
        std::vector<DxuiToolbarPlanItem>  items     = Row();
        int                               allIcons  = kSpacing + 20 + 20 + 20;
        DxuiToolbarLabelPlan::Result      oneLabel  = DxuiToolbarLabelPlan::Plan (items, kSpacing, kTightSpacing, allIcons + 80);
        DxuiToolbarLabelPlan::Result      iconsOnly = DxuiToolbarLabelPlan::Plan (items, kSpacing, kTightSpacing, allIcons);
        DxuiToolbarLabelPlan::Result      tight     = DxuiToolbarLabelPlan::Plan (items, kSpacing, kTightSpacing, allIcons - 1);

        Assert::IsTrue   (oneLabel.labeled[0], L"the highest priority label fits");
        Assert::IsFalse  (oneLabel.tight);
        Assert::IsFalse  (iconsOnly.labeled[0]);
        Assert::IsFalse  (iconsOnly.tight,    L"the icons fit at the normal spacing");
        Assert::IsTrue   (tight.tight,        L"the gaps close once no label is left to drop");
        Assert::AreEqual (kTightSpacing + 60, tight.widthPx);
    }


private:

    static constexpr int  kSpacing      = 50;
    static constexpr int  kTightSpacing = 30;

    //  Three entries, 20 wide as an icon, priorities 3, 2 and 1 left to right.
    static std::vector<DxuiToolbarPlanItem> Row()
    {
        return { { 100, 20, 3, true },
                 {  80, 20, 2, true },
                 {  60, 20, 1, true } };
    }
};
