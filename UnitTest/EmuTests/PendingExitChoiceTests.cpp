#include "Pch.h"

#include "Shell/PendingExitChoice.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PendingExitChoiceTests
//
//  The saved-state choice EXIT KEEP or REPLACE gives applies to the close
//  that EXIT starts and to no later one.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PendingExitChoiceTests)
{
public:

    TEST_METHOD (NothingPendingTakesNothing)
    {
        PendingExitChoice  pending;



        Assert::IsFalse (pending.Take().has_value());
    }


    TEST_METHOD (ACloseTakesTheChoiceOnce)
    {
        PendingExitChoice                pending;
        std::optional<SavedStateChoice>  first;
        std::optional<SavedStateChoice>  second;



        pending.Set (SavedStateChoice::Keep);

        first  = pending.Take();
        second = pending.Take();

        Assert::IsTrue  (first.has_value());
        Assert::IsTrue  (*first == SavedStateChoice::Keep);
        Assert::IsFalse (second.has_value(), L"a canceled close leaves nothing for a later one");
    }


    TEST_METHOD (AnExitWithNoChoiceClearsAnEarlierOne)
    {
        PendingExitChoice  pending;



        pending.Set (SavedStateChoice::Replace);
        pending.Set (std::nullopt);

        Assert::IsFalse (pending.Take().has_value());
    }
};





