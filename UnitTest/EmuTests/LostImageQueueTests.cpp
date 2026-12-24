#include "Pch.h"

#include "Shell/LostImageQueue.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  LostImageQueueTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (LostImageQueueTests)
{
public:

    TEST_METHOD (EachDiskIsFirstInTurn)
    {
        LostImageQueue  queue;



        queue.Add ({ true,  7, 0, "first.hdv" });
        queue.Add ({ true,  7, 1, "second.hdv" });
        queue.Add ({ false, 7, 0, "third.po" });

        Assert::AreEqual (std::string ("first.hdv"), queue.GetFirst().path);
        Assert::IsTrue   (queue.Remove (true, 7, 0));
        Assert::AreEqual (std::string ("second.hdv"), queue.GetFirst().path);
        Assert::IsTrue   (queue.Remove (true, 7, 1));
        Assert::AreEqual (std::string ("third.po"), queue.GetFirst().path);
        Assert::IsTrue   (queue.Remove (false, 7, 0));
        Assert::IsTrue   (queue.IsEmpty());
    }


    TEST_METHOD (ADrivesNewDiskReplacesItsEarlierOne)
    {
        LostImageQueue  queue;



        queue.Add ({ true, 7, 0, "first.hdv" });
        queue.Add ({ true, 7, 1, "second.hdv" });
        queue.Add ({ true, 7, 0, "other.hdv" });

        Assert::AreEqual (std::string ("other.hdv"), queue.GetFirst().path);
        Assert::IsTrue   (queue.Remove (true, 7, 0));
        Assert::AreEqual (std::string ("second.hdv"), queue.GetFirst().path);
        Assert::IsFalse  (queue.Remove (true, 7, 0));
    }


    TEST_METHOD (A525DiskIsApartFromA35DiskWithItsSlotAndDrive)
    {
        LostImageQueue  queue;



        queue.Add ({ false, 5, 0, "small.po" });
        queue.Add ({ false, 5, 0, "large.dsk", false, true });

        Assert::IsTrue   (queue.Remove (false, 5, 0));
        Assert::AreEqual (std::string ("large.dsk"), queue.GetFirst().path);
        Assert::IsFalse  (queue.Remove (false, 5, 0));
        Assert::IsTrue   (queue.Remove (false, 5, 0, true));
        Assert::IsTrue   (queue.IsEmpty());
    }


    TEST_METHOD (AnAnswerDoesNotRemoveALaterEntryForTheDrive)
    {
        LostImageQueue         queue;
        LostImageQueue::Image  first;



        queue.Add ({ false, 6, 0, "first.dsk", false, true });
        first = queue.GetFirst();
        queue.Add ({ false, 6, 0, "second.dsk", false, true });

        queue.RemoveExact (first);
        Assert::IsFalse   (queue.IsEmpty(), L"the later entry is in the queue");
        Assert::AreEqual  (std::string ("second.dsk"), queue.GetFirst().path);

        first = queue.GetFirst();
        queue.RemoveExact (first);
        Assert::IsTrue    (queue.IsEmpty());
    }


    TEST_METHOD (ClearEmptiesTheQueue)
    {
        LostImageQueue  queue;



        queue.Add ({ true, 7, 0, "first.hdv" });
        queue.Clear();

        Assert::IsTrue (queue.IsEmpty());
    }
};
