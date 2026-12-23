#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../FileTypes/WizardryMessagesBuilder.h"
#include "../FileTypes/WizardrySaveSlotBuilder.h"
#include "CassoExplorer/Model/WizardrySlotSession.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSessionTests
//
//  WizardrySaveSlotBuilder's file with saved games in slots 1 and 3, and
//  WizardryMessagesBuilder's names. The write goes to a fake target.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WizardrySlotSessionTests)
{
public:

    using Slots = WizardrySaveSlotBuilder;

    static constexpr int  kFirst  = 0;
    static constexpr int  kUnused = 1;
    static constexpr int  kSecond = 2;


    struct FakeTarget : IRosterWriteTarget
    {
        bool               isSame  = true;
        bool               fails   = false;
        int                writes  = 0;
        std::vector<Byte>  written;

        bool  IsSameFile (std::span<const Byte>) override { return isSame; }

        Outcome  Write (std::span<const Byte> bytes) override
        {
            Outcome  outcome;

            writes++;
            written.assign (bytes.begin(), bytes.end());

            outcome.succeeded = !fails;
            outcome.message   = fails ? L"The disk is full." : L"";

            return outcome;
        }
    };


    static std::vector<Byte> MakeFile()
    {
        std::vector<Byte>  bytes = Slots::MakeFile();

        Slots::FillSlot (bytes, kFirst);
        Slots::FillSlot (bytes, kSecond, 5);

        return bytes;
    }


    static WizardrySlotSession MakeSession (const std::vector<Byte> & bytes)
    {
        WizardrySlotSession  session;

        AssertSucceeded (session.Open (bytes, L"WERDNA.DATA", WizardryMessagesBuilder::MakeMessages()));

        return session;
    }


    static std::vector<Byte> GetBlock (const std::vector<Byte> & bytes, int slot)
    {
        auto  at = bytes.begin() + (size_t) slot * Slots::kBlockBytes;

        return std::vector<Byte> (at, at + Slots::kBlockBytes);
    }


    //  A slot's group as the game writes it: the length and the characters
    //  of the name, over the bytes before it.
    static void PutGroup (std::vector<Byte> & bytes, int slot, int group, int members, const char * name)
    {
        WizardrySaveSlot::Group  written;
        size_t                   at = (size_t) slot * Slots::kBlockBytes + 220 + (size_t) group * WizardrySaveSlot::kNameBytes;

        std::copy_n (bytes.begin() + at, WizardrySaveSlot::kNameBytes, written.nameBytes.begin());
        memcpy      (&written.nameBytes[1], name, strlen (name));
        written.nameBytes[0] = (Byte) strlen (name);
        std::copy_n (written.nameBytes.begin(), WizardrySaveSlot::kNameBytes, bytes.begin() + at);

        Slots::PutWord (bytes, slot, 208 + 2 * (size_t) group, members);
    }


    static std::wstring GetMessage (const WizardrySlotSession & session, int slot)
    {
        std::vector<SlotEdit::Problem>  problems = session.GetEdit (slot).Validate();

        return problems.empty() ? std::wstring() : problems[0].message;
    }


    static void AssertNumber (SlotField field, int index, const wchar_t * good, const wchar_t * bad, const wchar_t * message)
    {
        WizardrySlotSession  session = MakeSession (MakeFile());

        session.SetNumber (kFirst, field, index, good);
        Assert::AreEqual (std::wstring(), GetMessage (session, kFirst), good);
        Assert::AreEqual (std::wstring (good), session.GetNumberText (kFirst, field, index));
        Assert::IsTrue   (session.CanCommit());

        session.SetNumber (kFirst, field, index, bad);
        Assert::AreEqual (std::wstring (message), GetMessage (session, kFirst), bad);
        Assert::IsTrue   (session.GetEdit (kFirst).Validate()[0].field == field);
        Assert::AreEqual (index, session.GetEdit (kFirst).Validate()[0].index);
        Assert::IsFalse  (session.CanCommit());
        Assert::IsFalse  (session.CanCopy (kFirst));
    }


    TEST_METHOD (Open_GroupsUsedAndFreeSlots)
    {
        WizardrySlotSession  session = MakeSession (MakeFile());

        Assert::IsTrue   (session.GetUsed() == std::vector<int> { 0, 2 });
        Assert::IsTrue   (session.GetFree() == std::vector<int> { 1, 3, 4, 5, 6, 7 });
        Assert::AreEqual (0, session.CountChanged());
        Assert::IsFalse  (session.CanCommit());
        Assert::AreEqual (std::wstring(), session.GetDiscardQuestion());
        Assert::AreEqual (std::wstring (L"Equipped:\nPotion of Milk\n\nCarried:\nAcorn"), session.GetItems (kFirst).GetText());
        Assert::IsTrue   (session.GetItems (kUnused).IsEmpty());
        Assert::AreEqual (std::wstring (L"Level 5, on level 10, 9 east, 5 north, facing South"), session.DescribeSlot (kSecond));
        Assert::AreEqual (std::wstring (L"Free"), session.DescribeSlot (kUnused));
    }


    TEST_METHOD (Open_ShortFile_Fails)
    {
        WizardrySlotSession  session;
        std::vector<Byte>    bytes (WizardrySaveSlot::kSlots * Slots::kBlockBytes - 1);
        HRESULT              hr = session.Open (bytes, L"WERDNA.DATA");

        Assert::IsTrue (FAILED (hr));
    }


    TEST_METHOD (SetNumber_EachField_HasItsRange)
    {
        AssertNumber (SlotField::HpMost,       -1, L"9999",         L"10000",         L"Enter the maximum hit points from 1 to 9,999.");
        AssertNumber (SlotField::HpLeft,       -1, L"0",            L"11",            L"Enter the hit points left from 0 to 10.");
        AssertNumber (SlotField::Age,          -1, L"629",          L"630",           L"Enter an age from 14 to 629 years.");
        AssertNumber (SlotField::Age,          -1, L"14",           L"13",            L"Enter an age from 14 to 629 years.");
        AssertNumber (SlotField::Gold,         -1, L"999999999999", L"1000000000000", L"Enter gold from 0 to 999,999,999,999.");
        AssertNumber (SlotField::Keys,         -1, L"999999",       L"1000000",       L"Enter keys from 0 to 999,999.");
        AssertNumber (SlotField::Attribute,     3, L"18",           L"19",            L"Enter each attribute from 3 to 18.");
        AssertNumber (SlotField::Attribute,     3, L"3",            L"2",             L"Enter each attribute from 3 to 18.");
        AssertNumber (SlotField::MagePoints,    6, L"9",            L"10",            L"Enter spell points from 0 to 9.");
        AssertNumber (SlotField::GroupMembers,  0, L"9",            L"10",            L"Enter 1 to 9 monsters in a group.");
        AssertNumber (SlotField::GroupMembers,  0, L"2",            L"0",             L"Enter 1 to 9 monsters in a group.");
        AssertNumber (SlotField::Gold,         -1, L"0",            L"x",             L"Enter a whole number.");
    }


    TEST_METHOD (SetNumber_GroupToOne_HasTheGamesSingular)
    {
        std::vector<Byte>    bytes    = MakeFile();
        std::vector<Byte>    expected = bytes;
        WizardrySlotSession  session  = MakeSession (bytes);

        PutGroup (expected, kFirst, 0, 1, "Bat");

        session.SetNumber (kFirst, SlotField::GroupMembers, 0, L"1");
        Assert::AreEqual  (std::wstring(), GetMessage (session, kFirst));
        Assert::AreEqual  (std::wstring (L"Bat"), session.GetEdit (kFirst).edited.groups[0].name);
        Assert::IsTrue    (session.CanCommit());
        Assert::IsTrue    (session.BuildBytes() == expected);

        //  A copy has the singular, and an edit of the copy the plural.
        session.CopyTo    (kFirst, kUnused);
        session.SetNumber (kUnused, SlotField::GroupMembers, 0, L"4");
        Assert::AreEqual  (std::wstring (L"Bats"), session.GetEdit (kUnused).edited.groups[0].name);
        session.UndoChanges (kUnused);

        //  The slot's count has the slot's bytes.
        session.SetNumber (kFirst, SlotField::GroupMembers, 0, L"7");
        Assert::IsTrue    (session.BuildBytes() == bytes);
    }


    TEST_METHOD (SetNumber_GroupToMore_HasTheGamesPlural)
    {
        std::vector<Byte>    bytes    = MakeFile();
        std::vector<Byte>    expected = bytes;
        WizardrySlotSession  session  = MakeSession (bytes);

        PutGroup (expected, kFirst, 1, 9, "Rats");

        session.SetNumber (kFirst, SlotField::GroupMembers, 1, L"9");
        Assert::AreEqual  (std::wstring(), GetMessage (session, kFirst));
        Assert::IsTrue    (session.BuildBytes() == expected);

        session.UndoChanges (kFirst);
        Assert::IsTrue (session.BuildBytes() == bytes);
    }


    //  Nine monsters with the singular, as an earlier version of the editor
    //  wrote them. Only an edit of that group's count corrects the name.
    TEST_METHOD (SetNumber_NameNotMatchingTheCount_IsCorrected)
    {
        std::vector<Byte>    bytes    = MakeFile();
        std::vector<Byte>    expected;
        WizardrySlotSession  session;

        PutGroup (bytes, kFirst,  0, 9, "Bat");
        PutGroup (bytes, kSecond, 0, 9, "Bat");
        session  = MakeSession (bytes);
        expected = bytes;
        Slots::PutWord (expected, kFirst, 52, 5);

        session.SetNumber (kFirst, SlotField::Gold, -1, L"5");
        Assert::IsTrue    (session.BuildBytes() == expected);

        PutGroup (expected, kFirst, 0, 8, "Bats");

        session.SetNumber (kFirst, SlotField::GroupMembers, 0, L"8");
        Assert::IsTrue    (session.BuildBytes() == expected);
    }


    static void AssertCountsNotEdited (const WizardryMessages & messages)
    {
        std::vector<Byte>    bytes = MakeFile();
        WizardrySlotSession  session;

        AssertSucceeded (session.Open (bytes, L"WERDNA.DATA", messages));
        Assert::IsFalse (session.CanEditGroups (kFirst));

        for (const wchar_t * text : { L"1", L"2", L"9", L"10", L"x" })
        {
            session.SetNumber (kFirst, SlotField::GroupMembers, 0, text);
            session.SetNumber (kFirst, SlotField::GroupMembers, 1, text);

            Assert::AreEqual (std::wstring(), GetMessage (session, kFirst), text);
            Assert::IsTrue   (session.BuildBytes() == bytes, text);
            Assert::AreEqual (0, session.CountChanged(), text);
        }

        //  The other fields are edited, and the slot is copied.
        session.SetNumber (kFirst, SlotField::Gold, -1, L"5");
        Assert::IsTrue    (session.CanCommit());
        Assert::IsTrue    (session.CanCopy (kFirst));
    }


    TEST_METHOD (SetNumber_NamesCantBeRead_CountIsNotEdited)
    {
        AssertCountsNotEdited (WizardryMessages());
    }


    TEST_METHOD (SetNumber_OneNameCantBeRead_NoCountIsEdited)
    {
        std::vector<WizardryMessagesBuilder::Messages>  text = WizardryMessagesBuilder::MakeText();
        WizardryMessages                                messages;

        text[0].erase (13047);
        AssertSucceeded (messages.Open (WizardryMessagesBuilder::MakeStrings (text), WizardryMessagesBuilder::MakeTree()));

        AssertCountsNotEdited (messages);
    }


    TEST_METHOD (CanEditGroups_NamesReadOrNoGroup_IsTrue)
    {
        WizardrySlotSession  session = MakeSession (MakeFile());
        WizardrySlotSession  noNames;
        std::vector<Byte>    bytes   = MakeFile();

        for (size_t group = 0; group < WizardrySaveSlot::kGroups; group++)
        {
            Slots::PutWord (bytes, kFirst, 214 + 2 * group, 0xFFFF);
        }

        AssertSucceeded (noNames.Open (bytes, L"WERDNA.DATA"));

        Assert::IsTrue  (session.CanEditGroups (kFirst));
        Assert::IsTrue  (noNames.CanEditGroups (kFirst));
        Assert::IsFalse (noNames.CanEditGroups (kSecond));
    }


    //  629 years and the most weeks past a year fit the record's word.
    TEST_METHOD (SetNumber_MostYears_ReadBackTheSame)
    {
        std::vector<Byte>    bytes   = MakeFile();
        FakeTarget           target;
        WizardrySlotSession  session;

        Slots::PutWord (bytes, kFirst, 38, 5200 + 51);
        session = MakeSession (bytes);
        session.SetNumber (kFirst, SlotField::Age, -1, L"629");

        Assert::IsTrue   (session.Commit (target).succeeded);
        Assert::AreEqual (629 * 52 + 51, Slots::GetWord (target.written, kFirst, 38));
    }


    TEST_METHOD (Validate_ValueFromTheDisk_IsValid)
    {
        std::vector<Byte>    bytes   = MakeFile();
        WizardrySlotSession  session;

        Slots::PutWord (bytes, kFirst, 134, 50);
        Slots::PutWord (bytes, kFirst, 146, 12);
        Slots::PutWord (bytes, kFirst, 208, 0);
        session = MakeSession (bytes);
        session.SetNumber (kFirst, SlotField::Gold, -1, L"5");

        Assert::AreEqual (std::wstring(), GetMessage (session, kFirst));
        Assert::IsTrue   (session.CanCommit());
    }


    TEST_METHOD (SetNumber_FreeSlotOrNoGroup_IsNotEdited)
    {
        WizardrySlotSession  session = MakeSession (MakeFile());

        session.SetNumber (kUnused, SlotField::Gold,         -1, L"5");
        session.SetNumber (kFirst,  SlotField::GroupMembers,  2, L"5");

        Assert::AreEqual (0, session.CountChanged());
    }


    TEST_METHOD (HasPriestPoints_OnlyWithACountAboveZero)
    {
        std::vector<Byte>    bytes   = MakeFile();
        WizardrySlotSession  session;

        Slots::PutWord (bytes, kSecond, 172, 5);
        session = MakeSession (bytes);

        Assert::IsFalse (session.HasPriestPoints (kFirst));
        Assert::IsFalse (session.HasPriestPoints (kUnused));
        Assert::IsTrue  (session.HasPriestPoints (kSecond));
    }


    //  A game saved before the first pentagram is a saved game like another:
    //  listed, edited, and replaced or freed only after a question.
    //  Spells 1, 2 and 5, with bit n of the words at 138 for spell n. Spell 3
    //  has no message, so its name is Wizardry I's.
    TEST_METHOD (GetSpells_NamesFromTheGamesMessages)
    {
        WizardrySlotSession  session;
        WizardrySlotSession  plain;
        std::vector<Byte>    bytes = MakeFile();

        for (size_t at = 138; at < 146; at += 2)
        {
            Slots::PutWord (bytes, kFirst,  at, 0);
            Slots::PutWord (bytes, kSecond, at, 0);
        }

        Slots::PutWord (bytes, kFirst, 138, (1 << 1) | (1 << 2) | (1 << 3) | (1 << 5));

        AssertSucceeded (session.Open (bytes, L"WERDNA.DATA", WizardryMessagesBuilder::MakeMessages()));
        AssertSucceeded (plain.Open   (bytes, L"WERDNA.DATA"));

        Assert::AreEqual (std::wstring (L"Knows 4 spells: ZAP, FIZZ, KATINO, BOOM"),             session.GetSpellsLine (kFirst));
        Assert::IsTrue   (plain.GetSpellsLine (kFirst).starts_with (L"Knows 4 spells: HALITO, "));
        Assert::AreEqual (std::wstring (L"Knows no spells"),                                     session.GetSpellsLine (kSecond));
    }


    //  The starting Werdna has every mage spell.
    TEST_METHOD (GetSpells_AFreeSlot_HasTheMageSpells)
    {
        WizardrySlotSession  session;

        AssertSucceeded (session.Open (MakeFile(), L"WERDNA.DATA"));

        Assert::IsTrue (session.GetSpellsLine (kUnused).starts_with (L"Knows 21 spells: "));
    }


    //  Spell n is bit n of the words at 138. Undo has the disk's spells.
    TEST_METHOD (SetSpellKnown_WritesTheSpellsBitOnly)
    {
        std::vector<Byte>    bytes   = MakeFile();
        std::vector<Byte>    expected;
        WizardrySlotSession  session;

        Slots::PutWord (bytes, kFirst, 138, 1 << 1);
        session  = MakeSession (bytes);
        expected = bytes;

        session.SetSpellKnown (kFirst, 1, false);
        session.SetSpellKnown (kFirst, 5, true);

        Slots::PutWord (expected, kFirst, 138, 1 << 5);
        Assert::IsTrue   (session.IsChanged (kFirst));
        Assert::IsTrue   (session.CanCommit());
        Assert::IsTrue   (session.BuildBytes() == expected);

        session.UndoChanges (kFirst);
        Assert::IsFalse  (session.IsChanged (kFirst));
        Assert::IsTrue   (session.GetEdit (kFirst).edited.werdna.IsSpellKnown (1));
    }


    //  Spell 22 is the first priest spell, and 0 and 51 aren't spells.
    TEST_METHOD (SetSpellKnown_FreeSlotOrNotAMageSpell_DoesNothing)
    {
        WizardrySlotSession  session = MakeSession (MakeFile());

        session.SetSpellKnown (kUnused, 1, false);

        for (int spell : { 0, 22, 51 })
        {
            session.SetSpellKnown (kFirst, spell, true);
        }

        Assert::AreEqual (0, session.CountChanged());
    }


    TEST_METHOD (GetTitle_TheRecordsNameOrTheSlot)
    {
        std::vector<Byte>    bytes   = MakeFile();
        WizardrySlotSession  session;
        size_t               mutedAt = 0;

        bytes[(size_t) kSecond * Slots::kBlockBytes] = 0;
        session = MakeSession (bytes);

        Assert::AreEqual (std::wstring (L"WERDNA"),      session.GetTitle (kFirst));
        Assert::AreEqual (std::wstring (L"Save slot 3"), session.GetTitle (kSecond));
        Assert::AreEqual (std::wstring (L"Save slot 2"), session.GetTitle (kUnused));

        Assert::AreEqual (std::wstring (L"Save slot 1 \u00B7 Evil human mage"), session.GetIdentity (kFirst));
        Assert::AreEqual (std::wstring (L"Evil human mage"),                    session.GetIdentity (kSecond));

        Assert::AreEqual (std::wstring (L"Slot 1  WERDNA  Level 1"), session.GetListRow (kFirst, mutedAt));
        Assert::AreEqual (std::wstring (L"Slot 1  WERDNA").size(),   mutedAt);
        Assert::AreEqual (std::wstring (L"Slot 3  Level 5"),         session.GetListRow (kSecond, mutedAt));
        Assert::AreEqual (std::wstring (L"Slot 2"),                  session.GetListRow (kUnused, mutedAt));
        Assert::AreEqual ((size_t) 6,                                mutedAt);
    }


    TEST_METHOD (LevelZeroSave_IsASavedGame)
    {
        std::vector<Byte>    bytes   = MakeFile();
        WizardrySlotSession  session;

        Slots::FillLevelZero (bytes, kUnused);
        session = MakeSession (bytes);

        Assert::IsTrue   (session.GetUsed() == std::vector<int> { 0, 1, 2 });
        Assert::IsTrue   (session.GetFree() == std::vector<int> { 3, 4, 5, 6, 7 });
        Assert::IsTrue   (session.CanCopy (kUnused));
        Assert::IsTrue   (session.CanFree (kUnused));
        Assert::AreEqual (std::wstring (L"Level 0, on level 10, 10 east, 9 north, facing West"), session.DescribeSlot (kUnused));
        Assert::AreEqual (std::wstring (L"Slot 2 has a saved game. The copy replaces it."), session.GetCopyNote (kUnused));
        Assert::AreEqual (std::wstring (L"Replace slot 2?\n\nIts saved game is replaced by a copy of slot 1."), session.GetCopyQuestion (kFirst, kUnused));

        session.SetNumber (kUnused, SlotField::Gold, -1, L"5");
        Assert::IsTrue    (session.CanCommit());
        Assert::AreEqual  (5, Slots::GetWord (session.BuildBytes(), kUnused, 52));

        session.FreeSlot (kUnused);
        Assert::IsTrue   (session.IsFree (kUnused));
        Assert::IsTrue   (GetBlock (session.BuildBytes(), kUnused) == GetBlock (bytes, 3));
    }


    TEST_METHOD (Heal_SetsStatusAndHitPointsOnly)
    {
        std::vector<Byte>    bytes   = MakeFile();
        std::vector<Byte>    healed  = bytes;
        WizardrySlotSession  session = MakeSession (bytes);

        Slots::PutWord (healed, kFirst, 40,  0);
        Slots::PutWord (healed, kFirst, 134, 10);

        Assert::IsTrue  (session.CanHeal (kFirst));
        Assert::IsFalse (session.CanHeal (kUnused));

        session.SetNumber (kFirst, SlotField::HpLeft, -1, L"x");
        session.Heal (kFirst);

        Assert::IsFalse (session.CanHeal (kFirst));
        Assert::IsTrue  (session.CanCommit());
        Assert::IsTrue  (session.BuildBytes() == healed);
    }


    TEST_METHOD (CopyTo_WritesTheEditedBlockAndNoOther)
    {
        std::vector<Byte>    bytes   = MakeFile();
        std::vector<Byte>    copied  = bytes;
        std::vector<Byte>    block;
        WizardrySlotSession  session = MakeSession (bytes);

        Slots::PutWord (copied, kFirst, 52, 5);
        block = GetBlock (copied, kFirst);
        std::copy (block.begin(), block.end(), copied.begin() + Slots::kBlockBytes);

        session.SetNumber (kFirst, SlotField::Gold, -1, L"5");
        session.CopyTo    (kFirst, kUnused);

        Assert::IsTrue   (session.BuildBytes() == copied);
        Assert::IsTrue   (session.GetUsed() == std::vector<int> { 0, 1, 2 });
        Assert::AreEqual (2, session.CountChanged());

        //  The copy is edited apart from the slot it came from.
        session.SetNumber (kUnused, SlotField::Gold, -1, L"6");
        Assert::AreEqual (std::wstring (L"5"), session.GetNumberText (kFirst, SlotField::Gold, -1));

        session.UndoChanges (kUnused);
        Assert::IsTrue (session.IsFree (kUnused));
    }


    TEST_METHOD (CopyTo_FreeSource_DoesNothing)
    {
        WizardrySlotSession  session = MakeSession (MakeFile());

        Assert::IsFalse (session.CanCopy (kUnused));
        session.CopyTo  (kUnused, kFirst);
        Assert::AreEqual (0, session.CountChanged());
    }


    TEST_METHOD (GetCopyNote_UsedTarget_IsReplaced)
    {
        WizardrySlotSession  session = MakeSession (MakeFile());

        Assert::AreEqual (std::wstring (L"Slot 2 is free."), session.GetCopyNote (kUnused));
        Assert::AreEqual (std::wstring (L"Slot 3 has a saved game. The copy replaces it."), session.GetCopyNote (kSecond));
        Assert::AreEqual (std::wstring(), session.GetCopyQuestion (kFirst, kUnused));
        Assert::AreEqual (std::wstring (L"Replace slot 3?\n\nIts saved game is replaced by a copy of slot 1."), session.GetCopyQuestion (kFirst, kSecond));
    }


    //  The free slot's bytes include text the game left there, which the
    //  embedded start doesn't have.
    TEST_METHOD (FreeSlot_CopiesAFreeSlotOfTheDisk)
    {
        std::vector<Byte>    bytes   = MakeFile();
        WizardrySlotSession  session;

        Slots::PutWord (bytes, kUnused, 400, 1234);
        session = MakeSession (bytes);
        session.FreeSlot (kFirst);

        Assert::IsTrue   (session.IsFree (kFirst));
        Assert::IsFalse  (session.CanFree (kFirst));
        Assert::IsTrue   (session.CanCommit());
        Assert::IsTrue   (GetBlock (session.BuildBytes(), kFirst) == GetBlock (bytes, kUnused));
        Assert::AreEqual (1, session.CountChanged());
    }


    //  The game saved at level 0 has the start's keys here, so only its
    //  combat fields differ. The free slot after it has fewer keys.
    TEST_METHOD (FreeSlot_PassesOverAGameSavedAtLevelZero)
    {
        std::vector<Byte>    bytes   = MakeFile();
        WizardrySlotSession  session;

        Slots::FillLevelZero (bytes, kUnused);
        Slots::PutWord (bytes, kUnused, 124, 9996);
        Slots::PutWord (bytes, 3,       124, 9994);
        Slots::PutWord (bytes, 4,       400, 1234);
        session = MakeSession (bytes);
        session.FreeSlot (kFirst);

        Assert::IsTrue (GetBlock (session.BuildBytes(), kFirst) == GetBlock (bytes, 4));
    }


    TEST_METHOD (FreeSlot_NoFreeSlot_WritesTheEmbeddedStart)
    {
        std::vector<Byte>    bytes   = MakeFile();
        WizardrySlotSession  session;

        for (int slot = 0; slot < WizardrySaveSlot::kSlots; slot++)
        {
            Slots::FillSlot (bytes, slot);
        }

        session = MakeSession (bytes);
        session.FreeSlot (kSecond);

        Assert::IsTrue (GetBlock (session.BuildBytes(), kSecond) == WizardrySaveSlot::MakeStartBlock());
    }


    TEST_METHOD (GetDiscardQuestion_CountsTheChangedSlots)
    {
        WizardrySlotSession  session = MakeSession (MakeFile());

        session.SetNumber (kFirst, SlotField::Gold, -1, L"5");
        Assert::AreEqual  (std::wstring (L"Discard changes to 1 saved game?"), session.GetDiscardQuestion());

        session.SetNumber (kSecond, SlotField::Keys, -1, L"5");
        Assert::AreEqual  (std::wstring (L"Discard changes to 2 saved games?"), session.GetDiscardQuestion());

        session.SetNumber (kFirst, SlotField::Gold, -1, L"879");
        Assert::AreEqual  (1, session.CountChanged());

        session.UndoChanges (kSecond);
        Assert::AreEqual    (std::wstring(), session.GetDiscardQuestion());
    }


    TEST_METHOD (Commit_WritesTheEditedFieldsOnly)
    {
        std::vector<Byte>    bytes    = MakeFile();
        std::vector<Byte>    expected = bytes;
        WizardrySlotSession  session  = MakeSession (bytes);
        FakeTarget           target;

        Slots::PutWord (expected, kFirst,  146, 4);
        Slots::PutWord (expected, kSecond, 136, 99);
        PutGroup       (expected, kFirst,  0, 3, "Bats");

        session.SetNumber (kFirst,  SlotField::MagePoints,    0, L"4");
        session.SetNumber (kFirst,  SlotField::GroupMembers,  0, L"3");
        session.SetNumber (kSecond, SlotField::HpMost,       -1, L"99");

        Assert::IsTrue   (session.Commit (target).succeeded);
        Assert::AreEqual (1, target.writes);
        Assert::IsTrue   (target.written == expected);
    }


    TEST_METHOD (Commit_ReportsWhyNothingWasWritten)
    {
        WizardrySlotSession  session = MakeSession (MakeFile());
        FakeTarget           target;

        Assert::IsFalse (session.Commit (target).succeeded);

        session.SetNumber (kFirst, SlotField::Gold, -1, L"5");
        target.isSame = false;
        Assert::AreEqual (std::wstring (L"WERDNA.DATA changed on the disk since the editor opened. Nothing was written."), session.Commit (target).message);
        Assert::AreEqual (0, target.writes);

        target.isSame = true;
        target.fails  = true;
        Assert::AreEqual (std::wstring (L"The disk is full.\n\nThe disk wasn't changed."), session.Commit (target).message);
    }
};
