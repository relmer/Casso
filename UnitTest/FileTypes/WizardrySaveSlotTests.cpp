#include "Pch.h"
#include "WizardrySaveSlotBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySaveSlotTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WizardrySaveSlotTests)
{
public:

    using Slots = WizardrySaveSlotBuilder;


    static std::vector<Byte> MakeUsedBlock()
    {
        std::vector<Byte>  bytes = Slots::MakeFile();

        Slots::FillSlot (bytes, 0);
        bytes.resize (WizardrySaveSlot::kBlockBytes);

        return bytes;
    }


    //  The edit writes only bytes from `at` up to `at + count`, and changes
    //  at least one of them.
    static void AssertWrites (const std::function<void (WizardrySaveSlot &)> & edit, size_t at, size_t count)
    {
        std::vector<Byte>  before  = MakeUsedBlock();
        std::vector<Byte>  after   = before;
        WizardrySaveSlot   original;
        WizardrySaveSlot   edited;
        int                changed = 0;

        WizardrySaveSlot::Decode (before, 0, original);
        edited = original;
        edit (edited);
        WizardrySaveSlot::Encode (original, edited, after);

        for (size_t i = 0; i < before.size(); i++)
        {
            if (after[i] != before[i])
            {
                changed++;
                Assert::IsTrue (i >= at && i < at + count, std::format (L"byte {}", i).c_str());
            }
        }

        Assert::IsTrue (changed > 0);

        WizardrySaveSlot::Decode (after, 0, original);
        Assert::IsTrue (original == edited);
    }


    TEST_METHOD (Decode_UsedSlot_ReadsEveryField)
    {
        WizardrySaveSlot  slot;

        WizardrySaveSlot::Decode (MakeUsedBlock(), 0, slot);

        Assert::IsFalse  (slot.IsFree());
        Assert::AreEqual (std::wstring (L"WERDNA"), slot.werdna.name);
        Assert::AreEqual (1,    slot.werdna.level);
        Assert::AreEqual (2,    slot.werdna.status);
        Assert::AreEqual (7,    slot.werdna.hpLeft);
        Assert::AreEqual (10,   slot.werdna.hpMost);
        Assert::AreEqual (5200, slot.werdna.ageWeeks);
        Assert::IsTrue   (slot.werdna.gold       == 879);
        Assert::IsTrue   (slot.werdna.experience == 999845);
        Assert::AreEqual (8, slot.werdna.mageSp[0]);
        Assert::AreEqual (0, slot.werdna.priestSp[0]);

        for (int attribute : slot.werdna.attributes)
        {
            Assert::AreEqual (9, attribute);
        }

        Assert::AreEqual ((size_t) 2, slot.werdna.items.size());
        Assert::AreEqual (35, slot.werdna.items[0].item);
        Assert::IsFalse  (slot.werdna.items[0].equipped);
        Assert::AreEqual (36, slot.werdna.items[1].item);
        Assert::IsTrue   (slot.werdna.items[1].equipped);
        Assert::AreEqual (std::wstring (L"BATS (7), RAT (1)"), slot.GetGroupsText());
        Assert::AreEqual (std::wstring (L"9 East 5 North 10 Down, facing South"), slot.GetPositionText());
    }


    TEST_METHOD (Decode_StartBlock_IsFreeWithNoGroups)
    {
        std::vector<Byte>  block = WizardrySaveSlot::MakeStartBlock();
        WizardrySaveSlot   slot;

        WizardrySaveSlot::Decode (block, 0, slot);

        Assert::AreEqual (WizardrySaveSlot::kBlockBytes, block.size());
        Assert::IsTrue   (slot.IsFree());
        Assert::AreEqual (std::wstring (L"WERDNA"), slot.werdna.name);
        Assert::AreEqual (5200, slot.werdna.ageWeeks);
        Assert::AreEqual (1, slot.werdna.hpLeft);
        Assert::AreEqual (1, slot.werdna.hpMost);
        Assert::AreEqual (8, slot.werdna.attributes[0]);
        Assert::IsTrue   (slot.werdna.experience == 999996);
        Assert::AreEqual (std::wstring (L"None"), slot.GetGroupsText());
        Assert::AreEqual (std::wstring (L"10 East 9 North 10 Down, facing West"), slot.GetPositionText());
    }


    TEST_METHOD (Decode_AnotherFacing_HasNoFacingText)
    {
        std::vector<Byte>  block = MakeUsedBlock();
        WizardrySaveSlot   slot;

        Slots::PutWord (block, 0, 276, 4);
        WizardrySaveSlot::Decode (block, 0, slot);

        Assert::AreEqual (std::wstring (L"9 East 5 North 10 Down"), slot.GetPositionText());
    }


    TEST_METHOD (Encode_EachField_WritesOnlyItsBytes)
    {
        using Slot = WizardrySaveSlot;

        AssertWrites ([] (Slot & s) { s.werdna.ageWeeks      = 5252; },              38, 2);
        AssertWrites ([] (Slot & s) { s.werdna.status        = 0; },                 40, 2);
        AssertWrites ([] (Slot & s) { s.werdna.attributes[0] = 18; },                44, 1);
        AssertWrites ([] (Slot & s) { s.werdna.attributes[2] = 18; },                45, 1);
        AssertWrites ([] (Slot & s) { s.werdna.attributes[5] = 18; },                47, 1);
        AssertWrites ([] (Slot & s) { s.werdna.gold          = 123'456'789'012; },   52, 6);
        AssertWrites ([] (Slot & s) { s.werdna.experience    = 1; },                124, 6);
        AssertWrites ([] (Slot & s) { s.werdna.hpLeft        = 9; },                134, 2);
        AssertWrites ([] (Slot & s) { s.werdna.hpMost        = 99; },               136, 2);
        AssertWrites ([] (Slot & s) { s.werdna.mageSp[6]     = 9; },                158, 2);
        AssertWrites ([] (Slot & s) { s.werdna.priestSp[0]   = 9; },                160, 2);
        AssertWrites ([] (Slot & s) { s.groups[0].members    = 9; },                208, 2);
        AssertWrites ([] (Slot & s) { s.groups[1].members    = 9; },                210, 2);
    }


    TEST_METHOD (Encode_NoEdit_WritesNothing)
    {
        std::vector<Byte>  before = MakeUsedBlock();
        std::vector<Byte>  after  = before;
        WizardrySaveSlot   slot;

        WizardrySaveSlot::Decode (before, 0, slot);
        WizardrySaveSlot::Encode (slot, slot, after);

        Assert::IsTrue (after == before);
    }
};
