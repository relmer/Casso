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


    TEST_METHOD (ClearEmptiesTheQueue)
    {
        LostImageQueue  queue;



        queue.Add ({ true, 7, 0, "first.hdv" });
        queue.Clear();

        Assert::IsTrue (queue.IsEmpty());
    }
};
