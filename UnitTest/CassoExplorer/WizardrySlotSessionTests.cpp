#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../FileTypes/WizardrySaveSlotBuilder.h"
#include "CassoExplorer/Model/WizardrySlotSession.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSessionTests
//
//  WizardrySaveSlotBuilder's file with saved games in slots 1 and 3. The
//  write goes to a fake target.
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

        AssertSucceeded (session.Open (bytes, L"WERDNA.DATA"));

        return session;
    }


    static std::vector<Byte> GetBlock (const std::vector<Byte> & bytes, int slot)
    {
        auto  at = bytes.begin() + (size_t) slot * Slots::kBlockBytes;

        return std::vector<Byte> (at, at + Slots::kBlockBytes);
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
        Assert::AreEqual (std::wstring (L"Item numbers 35, 36 (equipped)"), session.GetItemsText (kFirst));
        Assert::AreEqual (std::wstring (L"None"), session.GetItemsText (kUnused));
        Assert::AreEqual (std::wstring (L"Level 5, 9 East 5 North 10 Down, facing South"), session.DescribeSlot (kSecond));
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
        AssertNumber (SlotField::HpMost,       -1, L"9999",         L"10000",         L"Enter the most hit points from 1 to 9,999.");
        AssertNumber (SlotField::HpLeft,       -1, L"0",            L"11",            L"Enter the hit points left from 0 to 10.");
        AssertNumber (SlotField::Age,          -1, L"629",          L"630",           L"Enter an age from 14 to 629 years.");
        AssertNumber (SlotField::Age,          -1, L"14",           L"13",            L"Enter an age from 14 to 629 years.");
        AssertNumber (SlotField::Gold,         -1, L"999999999999", L"1000000000000", L"Enter gold from 0 to 999,999,999,999.");
        AssertNumber (SlotField::Keys,         -1, L"999999",       L"1000000",       L"Enter keys from 0 to 999,999.");
        AssertNumber (SlotField::Attribute,     3, L"18",           L"19",            L"Enter each attribute from 3 to 18.");
        AssertNumber (SlotField::Attribute,     3, L"3",            L"2",             L"Enter each attribute from 3 to 18.");
        AssertNumber (SlotField::MagePoints,    6, L"9",            L"10",            L"Enter spell points from 0 to 9.");
        AssertNumber (SlotField::PriestPoints,  1, L"9",            L"10",            L"Enter spell points from 0 to 9.");
        AssertNumber (SlotField::GroupMembers,  1, L"9",            L"10",            L"Enter 1 to 9 monsters in a group.");
        AssertNumber (SlotField::GroupMembers,  1, L"2",            L"0",             L"Enter 1 to 9 monsters in a group.");
        AssertNumber (SlotField::Gold,         -1, L"0",            L"x",             L"Enter a whole number.");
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
        session.SetStatus (kUnused, 3);
        session.SetNumber (kFirst,  SlotField::GroupMembers,  2, L"5");

        Assert::AreEqual (0, session.CountChanged());
    }


    TEST_METHOD (GetStatusChoices_EveryStatusButLost)
    {
        std::vector<Byte>    bytes   = MakeFile();
        WizardrySlotSession  session = MakeSession (bytes);

        Assert::IsTrue (session.GetStatusChoices (kFirst) == std::vector<int> { 0, 1, 2, 3, 4, 5, 6 });

        Slots::PutWord (bytes, kFirst, 40, 7);
        session = MakeSession (bytes);
        Assert::IsTrue (session.GetStatusChoices (kFirst) == std::vector<int> { 0, 1, 2, 3, 4, 5, 6, 7 });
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


    //  A slot at level 0 with fewer keys than the start is a game saved
    //  before Werdna has a level.
    TEST_METHOD (FreeSlot_PassesOverAGameSavedAtLevelZero)
    {
        std::vector<Byte>    bytes   = MakeFile();
        WizardrySlotSession  session;

        Slots::PutWord (bytes, kUnused, 124, 9000);
        Slots::PutWord (bytes, 3,       400, 1234);
        session = MakeSession (bytes);
        session.FreeSlot (kFirst);

        Assert::IsTrue (GetBlock (session.BuildBytes(), kFirst) == GetBlock (bytes, 3));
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

        Slots::PutWord (expected, kFirst,  40,  0);
        Slots::PutWord (expected, kFirst,  160, 4);
        Slots::PutWord (expected, kFirst,  208, 3);
        Slots::PutWord (expected, kSecond, 136, 99);

        session.SetStatus (kFirst, 0);
        session.SetNumber (kFirst,  SlotField::PriestPoints,  0, L"4");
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

        Assert::AreEqual (std::wstring (L"Nothing was changed."), session.Commit (target).message);

        session.SetNumber (kFirst, SlotField::Gold, -1, L"5");
        target.isSame = false;
        Assert::AreEqual (std::wstring (L"WERDNA.DATA changed on the disk since the editor opened. Nothing was written."), session.Commit (target).message);
        Assert::AreEqual (0, target.writes);

        target.isSame = true;
        target.fails  = true;
        Assert::AreEqual (std::wstring (L"The disk is full.\n\nThe disk wasn't changed."), session.Commit (target).message);
    }
};
