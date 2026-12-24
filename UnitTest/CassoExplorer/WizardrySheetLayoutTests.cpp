#include "Pch.h"
#include "CassoExplorer/Model/WizardrySheetLayout.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySheetLayoutTests
//
//  The limits of the character editor for Wizardry I, with lines 17 high.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WizardrySheetLayoutTests)
{
public:

    using Layout = WizardrySheetLayout;

    static constexpr Layout::Limits  kLimits = { .total = 158, .abilitiesRoom = 90, .line = 18, .equippedMin = 26, .itemsMax = 36, .noteMax = 36 };


    static int GetTotal (const Layout::Heights & rows)
    {
        return rows.abilities + rows.equipped + rows.carried + rows.note;
    }


    TEST_METHOD (Fit_FewLines_AbilitiesHaveTheirRoom)
    {
        Layout::Heights  rows = Layout::Fit ({ .abilities = 34, .equipped = 17, .carried = 17 }, kLimits);

        Assert::IsTrue (rows == Layout::Heights { 90, 26, 18, 24 });
    }


    //  The rows under the abilities take room that the abilities don't need.
    TEST_METHOD (Fit_LongItems_TakeUnusedRoom)
    {
        Layout::Heights  rows = Layout::Fit ({ .abilities = 34, .equipped = 34, .carried = 34, .note = 34 }, kLimits);

        Assert::IsTrue (rows == Layout::Heights { 56, 34, 34, 34 });
    }


    TEST_METHOD (Fit_ItemsPastTheMaximum_StopAtIt)
    {
        Layout::Heights  rows = Layout::Fit ({ .abilities = 17, .equipped = 51, .carried = 68 }, kLimits);

        Assert::AreEqual (36, rows.equipped);
        Assert::AreEqual (36, rows.carried);
    }


    //  Short of room, the carried items get one line, then the equipped ones,
    //  then the abilities get what is left.
    TEST_METHOD (Fit_ShortOfRoom_CutsTheCarriedItemsFirst)
    {
        Layout::Heights  rows = Layout::Fit ({ .abilities = 86, .equipped = 34, .carried = 34, .note = 17 }, kLimits);

        Assert::IsTrue (rows == Layout::Heights { 89, 34, 18, 17 });

        rows = Layout::Fit ({ .abilities = 86, .equipped = 34, .carried = 34, .note = 51 }, kLimits);

        Assert::IsTrue (rows == Layout::Heights { 78, 26, 18, 36 });
    }


    TEST_METHOD (Fit_LongNote_TakesTheBlankLinesOfTheAbilities)
    {
        Layout::Heights  rows = Layout::Fit ({ .abilities = 51, .equipped = 17, .carried = 17, .note = 51 }, kLimits);

        Assert::IsTrue (rows == Layout::Heights { 63, 26, 18, 51 });

        rows = Layout::Fit ({ .abilities = 68, .equipped = 17, .carried = 17, .note = 51 }, kLimits);

        Assert::IsTrue (rows == Layout::Heights { 68, 26, 18, 46 });
    }


    TEST_METHOD (Fit_EveryCombination_HasOneTotal)
    {
        for (int abilities : { 0, 17, 51, 86 })
        {
            for (int items : { 17, 34, 68 })
            {
                for (int note : { 0, 17, 51 })
                {
                    Assert::AreEqual (kLimits.total, GetTotal (Layout::Fit ({ abilities, items, items, note }, kLimits)));
                }
            }
        }
    }
};





