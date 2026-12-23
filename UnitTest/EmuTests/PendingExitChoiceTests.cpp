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



        Assert::IsFalse (pending.Take().savedState.has_value());
    }


    TEST_METHOD (ACloseTakesTheChoiceOnce)
    {
        PendingExitChoice  pending;
        ExitRequest        first;
        ExitRequest        second;



        pending.Set ({ SavedStateChoice::Keep, UnsavedDisksChoice::Discard });

        first  = pending.Take();
        second = pending.Take();

        Assert::IsTrue  (first.savedState   == SavedStateChoice::Keep);
        Assert::IsTrue  (first.unsavedDisks == UnsavedDisksChoice::Discard);
        Assert::IsFalse (second.savedState.has_value(),   L"a canceled close leaves nothing for a later one");
        Assert::IsFalse (second.unsavedDisks.has_value(), L"and the same for the disks");
    }


    TEST_METHOD (AnExitWithNoChoiceClearsAnEarlierOne)
    {
        PendingExitChoice  pending;



        pending.Set ({ SavedStateChoice::Replace, std::nullopt });
        pending.Set (ExitRequest());

        Assert::IsFalse (pending.Take().savedState.has_value());
    }
};





