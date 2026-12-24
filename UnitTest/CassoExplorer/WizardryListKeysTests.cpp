#include "Pch.h"
#include "CassoExplorer/Model/WizardryListKeys.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryListKeysTests
//
//  The rows are a heading, two items, a heading and two more items.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WizardryListKeysTests)
{
public:

    inline static const std::vector<bool>  s_kRows = { false, true, true, false, true, true };

    TEST_METHOD (ArrowsPassOverHeadings)
    {
        Assert::AreEqual (4, WizardryListKeys::GetTargetRow (s_kRows, 2, VK_DOWN, 1));
        Assert::AreEqual (2, WizardryListKeys::GetTargetRow (s_kRows, 4, VK_UP,   1));
    }

    TEST_METHOD (ArrowsStayAtTheEnds)
    {
        Assert::AreEqual (1, WizardryListKeys::GetTargetRow (s_kRows, 1, VK_UP,   1));
        Assert::AreEqual (5, WizardryListKeys::GetTargetRow (s_kRows, 5, VK_DOWN, 1));
    }

    TEST_METHOD (HomeAndEndGoToTheFirstAndLastItems)
    {
        Assert::AreEqual (1, WizardryListKeys::GetTargetRow (s_kRows, 4, VK_HOME, 1));
        Assert::AreEqual (5, WizardryListKeys::GetTargetRow (s_kRows, 1, VK_END,  1));
    }

    TEST_METHOD (PageKeysLandOnAnItem)
    {
        Assert::AreEqual (4, WizardryListKeys::GetTargetRow (s_kRows, 1, VK_NEXT,  2));
        Assert::AreEqual (2, WizardryListKeys::GetTargetRow (s_kRows, 5, VK_PRIOR, 2));
        Assert::AreEqual (1, WizardryListKeys::GetTargetRow (s_kRows, 2, VK_PRIOR, 9));
        Assert::AreEqual (5, WizardryListKeys::GetTargetRow (s_kRows, 1, VK_NEXT,  9));
    }

    TEST_METHOD (OtherKeysAndEmptyListsDoNotMove)
    {
        Assert::AreEqual (-1, WizardryListKeys::GetTargetRow (s_kRows, 1, VK_LEFT, 1));
        Assert::AreEqual (-1, WizardryListKeys::GetTargetRow ({ false, false }, 0, VK_DOWN, 1));
    }
};





