#include "Pch.h"
#include "WizardryMessagesBuilder.h"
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
        Assert::AreEqual (std::wstring (L"Level 10, 9 east, 5 north, facing South"), slot.GetPositionText());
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
        Assert::AreEqual (std::wstring (L"Level 10, 10 east, 9 north, facing West"), slot.GetPositionText());
    }


    //  Slot 3 of the game's disk was never saved to and has 999,994 keys.
    TEST_METHOD (Decode_LevelZeroSlotThreesKeys_IsFree)
    {
        std::vector<Byte>  block = WizardrySaveSlot::MakeStartBlock();
        WizardrySaveSlot   slot;

        Slots::PutWord (block, 0, 124, 9994);
        WizardrySaveSlot::Decode (block, 0, slot);

        Assert::IsTrue (slot.IsFree());
    }


    TEST_METHOD (Decode_LevelZeroSavedGame_IsNotFree)
    {
        std::vector<Byte>  block = WizardrySaveSlot::MakeStartBlock();
        WizardrySaveSlot   slot;

        Slots::FillLevelZero (block, 0);
        WizardrySaveSlot::Decode (block, 0, slot);

        Assert::AreEqual (0, slot.werdna.level);
        Assert::IsFalse  (slot.IsFree());
    }


    //  One field with another value than the start's is enough: a combat
    //  field, the keys, the place, or the facing.
    TEST_METHOD (Decode_LevelZeroAnyFieldChanged_IsNotFree)
    {
        for (size_t at : { 48, 50, 174, 184, 186, 124, 126, 128, 270, 272, 274, 276 })
        {
            std::vector<Byte>  block = WizardrySaveSlot::MakeStartBlock();
            WizardrySaveSlot   slot;

            Slots::PutWord (block, 0, at, Slots::GetWord (block, 0, at) + 1);
            WizardrySaveSlot::Decode (block, 0, slot);

            Assert::IsFalse (slot.IsFree(), std::format (L"word {}", at).c_str());
        }
    }


    //  A game saved after a few moves and before the first camp, which has
    //  the start's combat fields.
    TEST_METHOD (Decode_LevelZeroSavedBeforeCamp_IsNotFree)
    {
        std::vector<Byte>  block = WizardrySaveSlot::MakeStartBlock();
        WizardrySaveSlot   slot;

        Slots::PutWord (block, 0, 124, 9991);
        Slots::PutWord (block, 0, 276, 1);
        WizardrySaveSlot::Decode (block, 0, slot);

        Assert::IsFalse (slot.IsFree());
    }


    TEST_METHOD (GetItems_EquippedApartFromCarried)
    {
        std::vector<Byte>  block = MakeUsedBlock();
        WizardryMessages   none;
        WizardryItemLists  lists;
        WizardrySaveSlot   slot;

        WizardrySaveSlot::Decode (block, 0, slot);

        lists = slot.GetItems (WizardryMessagesBuilder::MakeMessages());
        Assert::IsTrue (lists.equipped == std::vector<std::wstring> { L"POTION OF MILK" });
        Assert::IsTrue (lists.carried  == std::vector<std::wstring> { L"ACORN" });

        lists = slot.GetItems (none);
        Assert::IsTrue (lists.equipped == std::vector<std::wstring> { L"Item 36" });
        Assert::IsTrue (lists.carried  == std::vector<std::wstring> { L"Item 35" });

        slot.werdna.items[0].item = 95;
        Assert::IsTrue (slot.GetItems (WizardryMessagesBuilder::MakeMessages()).carried == std::vector<std::wstring> { L"Item 95" });

        slot.werdna.items.clear();
        Assert::IsTrue (slot.GetItems (none).IsEmpty());
    }


    TEST_METHOD (ItemLists_TextHasBothListsOrNone)
    {
        WizardryItemLists  lists { true, { L"SWORD", L"SHIELD (cursed)" }, {} };

        Assert::AreEqual (std::wstring (L"Equipped:\nSWORD\nSHIELD (cursed)\n\nCarried:\nNone"), lists.GetText());
        Assert::AreEqual (std::wstring (L"SWORD, SHIELD (cursed)"), WizardryItemLists::Join (lists.equipped));
        Assert::AreEqual (std::wstring (L"None"), WizardryItemLists::Join (lists.carried));

        lists = { false, {}, { L"SWORD", L"SHIELD" } };
        Assert::AreEqual (std::wstring (L"SWORD\nSHIELD"), lists.GetText());
    }


    TEST_METHOD (GetDisplayName_BlankName_IsTheSlot)
    {
        std::vector<Byte>  block = MakeUsedBlock();
        WizardrySaveSlot   slot;

        WizardrySaveSlot::Decode (block, 2, slot);
        Assert::AreEqual (std::wstring (L"WERDNA"), slot.GetDisplayName());

        slot.werdna.name = L"  ";
        Assert::AreEqual (std::wstring (L"Save slot 3"), slot.GetDisplayName());

        slot.werdna.name.clear();
        Assert::AreEqual (std::wstring (L"Save slot 3"), slot.GetDisplayName());
    }


    TEST_METHOD (SetName_WritesTheLengthAndCharactersOnly)
    {
        WizardrySaveSlot::Group  group;

        group.nameBytes.fill (0x55);
        WizardrySaveSlot::SetName (group, "Bat");

        Assert::AreEqual (std::wstring (L"Bat"), group.name);
        Assert::AreEqual (3, (int) group.nameBytes[0]);
        Assert::IsTrue   (memcmp (&group.nameBytes[1], "Bat", 3) == 0);
        Assert::IsTrue   (std::all_of (group.nameBytes.begin() + 4, group.nameBytes.end(), [] (Byte b) { return b == 0x55; }));

        WizardrySaveSlot::SetName (group, "Sixteen letters.");
        Assert::AreEqual (15, (int) group.nameBytes[0]);
        Assert::AreEqual (std::wstring (L"Sixteen letters"), group.name);
    }


    TEST_METHOD (GetPositionText_HasTheNumberTheGameDisplays)
    {
        std::vector<Byte>  block = MakeUsedBlock();
        WizardrySaveSlot   slot;



        Slots::PutWord (block, 0, 274, 14);
        WizardrySaveSlot::Decode (block, 0, slot);

        Assert::AreEqual (std::wstring (L"Level -2, 9 east, 5 north, facing South"), slot.GetPositionText());
    }


    TEST_METHOD (Decode_AnotherFacing_HasNoFacingText)
    {
        std::vector<Byte>  block = MakeUsedBlock();
        WizardrySaveSlot   slot;

        Slots::PutWord (block, 0, 276, 4);
        WizardrySaveSlot::Decode (block, 0, slot);

        Assert::AreEqual (std::wstring (L"Level 10, 9 east, 5 north"), slot.GetPositionText());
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
        AssertWrites ([] (Slot & s) { s.groups[2].name       = L"OLD TEXU";
                                      s.groups[2].nameBytes[8]++; },            260, 1);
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
