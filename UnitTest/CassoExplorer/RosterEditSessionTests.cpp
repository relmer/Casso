#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../FileTypes/WizardryMazeBuilder.h"
#include "../FileTypes/WizardryScenarioBuilder.h"
#include "../FileTypes/WizardryVolumeBuilder.h"
#include "CassoExplorer/Model/IWizardryRandom.h"
#include "CassoExplorer/Model/RosterEditSession.h"
#include "CassoExplorer/Model/WizardryLevelPlanner.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSessionTests
//
//  WizardryScenarioBuilder's SCENARIO.DATA with four character slots:
//  GANDALF, a Mage; DELETED, Lost; a Lord, ARTHUR; and a slot with no name.
//  The write goes to a fake target.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RosterEditSessionTests)
{
public:

    using Game = WizardryCharacter::Game;

    static constexpr size_t  kRecordBytes = 208;
    static constexpr size_t  kCharacterAt = WizardryScenarioBuilder::kCharacterBlock * WizardryScenario::kBlockBytes;
    static constexpr size_t  kCountAt     = 58 + 2 * WizardryScenario::kZoneCharacter;
    static constexpr size_t  kGandalf     = 0;
    static constexpr size_t  kDeleted     = 1;
    static constexpr size_t  kArthur      = 2;
    static constexpr int     kPerPair     = 4;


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


    static size_t GetRecordAt (size_t slot)
    {
        return kCharacterAt + slot * kRecordBytes;
    }


    static std::vector<Byte> MakeScenario (const char * name = "TEST SCENARIO")
    {
        std::vector<Byte>  bytes = WizardryScenarioBuilder::MakeScenario();

        WizardryScenarioBuilder::PutString (bytes, 0, name);
        WizardryScenarioBuilder::PutWord   (bytes, kCountAt, 4);

        WizardryScenarioBuilder::PutString (bytes, GetRecordAt (0) + 16, "LUNCH");
        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (0) + 38, 20 * 52 + 5);
        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (0) + 44, 10 | (10 << 5) | (10 << 10));
        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (0) + 46, 10 | (10 << 5) | (10 << 10));
        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (0) + 130, 13);

        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (1) + 32, 1);
        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (1) + 38, 30 * 52);
        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (1) + 42, 2);
        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (1) + 44, 9 | (9 << 5) | (9 << 10));
        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (1) + 46, 9 | (9 << 5) | (9 << 10));
        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (1) + 132, 4);
        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (1) + 136, 20);
        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (1) + 200, 3);
        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (1) + 202, 4);
        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (1) + 204, 1);

        WizardryScenarioBuilder::PutString (bytes, GetRecordAt (2) + 0,  "ARTHUR");
        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (2) + 36, 6);
        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (2) + 42, 3);

        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (3) + 40, 7);

        return bytes;
    }


    static void PutOut (std::vector<Byte> & bytes, size_t slot, int x, int y, int level)
    {
        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (slot) + 32,  1);
        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (slot) + 200, x);
        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (slot) + 202, y);
        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (slot) + 204, level);
    }


    //  A square saved for a party that died or disbanded: no in-maze flag.
    static void PutLost (std::vector<Byte> & bytes, size_t slot, int x, int y, int level)
    {
        PutOut (bytes, slot, x, y, level);
        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (slot) + 32, 0);
    }


    static void Open (RosterEditSession & session, const std::vector<Byte> & bytes, const wchar_t * name = L"SCENARIO.DATA")
    {
        AssertSucceeded (session.Open (bytes, name));
    }


    static bool HasProblem (const CharacterEdit & edit, RosterField field)
    {
        std::vector<CharacterEdit::Problem>  problems = edit.Validate();

        return std::any_of (problems.begin(), problems.end(), [field] (const CharacterEdit::Problem & p) { return p.field == field; });
    }


    static bool HasWarning (const std::vector<std::wstring> & warnings, const wchar_t * text)
    {
        return std::any_of (warnings.begin(), warnings.end(), [text] (const std::wstring & w) { return w.find (text) != std::wstring::npos; });
    }


    TEST_METHOD (OpensTheListedCharacters)
    {
        RosterEditSession  session;

        Open (session, MakeScenario());

        Assert::AreEqual ((size_t) 3, session.GetEditCount());
        Assert::AreEqual (std::wstring (L"GANDALF"), session.GetEdit (kGandalf).original.name);
        Assert::AreEqual (std::wstring (L"LUNCH"),   session.GetEdit (kGandalf).original.password);
        Assert::IsTrue   (session.GetActive() == std::vector<size_t> { kGandalf, kArthur });
        Assert::IsTrue   (session.GetLost()   == std::vector<size_t> { kDeleted });
        Assert::AreEqual (std::wstring (L"Mage"), session.GetClassName (session.GetEdit (kGandalf).original.kind));
        Assert::IsFalse  (session.CanCommit());
    }


    TEST_METHOD (ARefusedFileDoesNotOpen)
    {
        RosterEditSession  session;
        std::vector<Byte>  bytes (512, 0);
        HRESULT            hr    = session.Open (bytes, L"SCENARIO.DATA");

        Assert::IsTrue (FAILED (hr));
    }


    TEST_METHOD (APasswordIsClearedAndSet)
    {
        RosterEditSession  session;

        Open (session, MakeScenario());

        session.SetPassword (kGandalf, L"");
        Assert::IsTrue (session.GetEdit (kGandalf).IsChanged());
        Assert::IsTrue (session.CanCommit());

        session.SetPassword (kGandalf, L"New one");
        Assert::AreEqual (std::wstring (L"New one"), session.GetEdit (kGandalf).edited.password);

        session.SetPassword (kGandalf, L"LUNCH");
        Assert::IsFalse (session.CanCommit());
    }


    static bool HasNameProblem (const RosterEditSession & session, size_t edit)
    {
        return std::ranges::contains (session.GetProblems (edit), RosterField::Name, &CharacterEdit::Problem::field);
    }


    TEST_METHOD (ANameIsWrittenInUpperCase)
    {
        RosterEditSession  session;
        std::vector<Byte>  before = MakeScenario();
        std::vector<Byte>  after;

        Open (session, before);
        session.SetName (kGandalf, L"Merlin");

        Assert::AreEqual (std::wstring (L"MERLIN"), session.GetEdit (kGandalf).edited.name);
        Assert::IsTrue   (session.CanCommit());

        after = session.BuildBytes();
        Assert::AreEqual (std::wstring (L"MERLIN"), WizardryScenario::ReadString (after, GetRecordAt (0), 15));

        for (size_t i = 0; i < before.size(); i++)
        {
            if (i < GetRecordAt (0) || i >= GetRecordAt (0) + 16)
            {
                Assert::AreEqual ((int) before[i], (int) after[i]);
            }
        }

        session.SetName (kGandalf, L"gandalf");
        Assert::IsFalse (session.GetEdit (kGandalf).IsChanged());
    }


    TEST_METHOD (ANameOfAnotherCharacterIsInvalid)
    {
        RosterEditSession  session;

        Open (session, MakeScenario());

        session.SetName (kGandalf, L"ARTHUR");
        Assert::IsTrue  (HasNameProblem (session, kGandalf));
        Assert::IsFalse (HasNameProblem (session, kArthur));
        Assert::IsFalse (session.CanCommit());

        session.SetName (kArthur, L"LANCELOT");
        Assert::IsFalse (HasNameProblem (session, kGandalf));
        Assert::IsTrue  (session.CanCommit());

        session.SetName (kGandalf, L"DELETED");
        Assert::IsFalse (HasNameProblem (session, kGandalf), L"a Lost character's name is free");
        session.Restore (kDeleted);
        Assert::IsTrue  (HasNameProblem (session, kGandalf));
        Assert::IsTrue  (HasNameProblem (session, kDeleted));

        session.SetName (kGandalf, L"");
        Assert::IsTrue  (HasNameProblem (session, kGandalf));
    }


    TEST_METHOD (ATooLongPasswordIsInvalid)
    {
        RosterEditSession  session;

        Open (session, MakeScenario());

        session.SetPassword (kGandalf, L"1234567890123456");

        Assert::IsTrue  (HasProblem (session.GetEdit (kGandalf), RosterField::Password));
        Assert::IsFalse (session.CanCommit());
    }


    TEST_METHOD (BuildBytesChangesOnlyThePassword)
    {
        RosterEditSession  session;
        std::vector<Byte>  before = MakeScenario();
        std::vector<Byte>  after;

        Open (session, before);
        session.SetPassword (kGandalf, L"");

        after = session.BuildBytes();

        Assert::AreEqual (before.size(), after.size());

        for (size_t i = 0; i < before.size(); i++)
        {
            bool  isPassword = i >= GetRecordAt (0) + 16 && i < GetRecordAt (0) + 32;

            if (!isPassword)
            {
                Assert::AreEqual ((int) before[i], (int) after[i]);
            }
        }

        Assert::AreEqual (0, (int) after[GetRecordAt (0) + 16]);
    }


    TEST_METHOD (CommitWritesTheBuiltBytes)
    {
        RosterEditSession            session;
        FakeTarget                   target;
        IRosterWriteTarget::Outcome  outcome;

        Open (session, MakeScenario());
        session.SetPassword (kGandalf, L"");

        outcome = session.Commit (target);

        Assert::IsTrue (outcome.succeeded);
        Assert::AreEqual (1, target.writes);
        Assert::IsTrue (target.written == session.BuildBytes());
    }


    TEST_METHOD (AChangedFileIsNotWritten)
    {
        RosterEditSession            session;
        FakeTarget                   target;
        IRosterWriteTarget::Outcome  outcome;

        Open (session, MakeScenario());
        session.SetPassword (kGandalf, L"");
        target.isSame = false;

        outcome = session.Commit (target);

        Assert::IsFalse (outcome.succeeded);
        Assert::AreEqual (0, target.writes);
        Assert::AreEqual (std::wstring (L"SCENARIO.DATA changed on the disk since the editor opened. Nothing was written."), outcome.message);
    }


    TEST_METHOD (AFailedWriteIsReported)
    {
        RosterEditSession            session;
        FakeTarget                   target;
        IRosterWriteTarget::Outcome  outcome;

        Open (session, MakeScenario());
        session.SetPassword (kGandalf, L"");
        target.fails = true;

        outcome = session.Commit (target);

        Assert::IsFalse (outcome.succeeded);
        Assert::AreEqual (std::wstring (L"The disk is full.\n\nThe disk wasn't changed."), outcome.message);
    }


    TEST_METHOD (CommitWithNoChangeWritesNothing)
    {
        RosterEditSession  session;
        FakeTarget         target;

        Open (session, MakeScenario());

        Assert::IsFalse  (session.Commit (target).succeeded);
        Assert::AreEqual (0, target.writes);
    }


    //  GANDALF with every edited field outside its range on the disk.
    static std::vector<Byte> MakeOutOfRange()
    {
        std::vector<Byte>  bytes = MakeScenario();

        bytes[GetRecordAt (kGandalf) + 17] = 0x07;
        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kGandalf) + 38,  200 * 52);
        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kGandalf) + 44,  25 | (1 << 5) | (10 << 10));
        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kGandalf) + 132, 0);
        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kGandalf) + 134, 60);
        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kGandalf) + 136, 0);

        return bytes;
    }


    TEST_METHOD (AValueOnTheDiskOutOfRangeDoesNotBlockAnEdit)
    {
        RosterEditSession  session;
        std::vector<Byte>  before = MakeOutOfRange();
        std::vector<Byte>  after;

        Open (session, before);
        session.SetNumber (kGandalf, RosterField::Gold, -1, L"5000");

        Assert::IsTrue (session.GetEdit (kGandalf).Validate().empty());
        Assert::IsTrue (session.CanCommit());

        after = session.BuildBytes();
        WizardryScenarioBuilder::PutWord (before, GetRecordAt (kGandalf) + 52, 5000);
        WizardryScenarioBuilder::PutWord (before, GetRecordAt (kGandalf) + 54, 0);

        Assert::IsTrue (after == before);
    }


    TEST_METHOD (AChangeToAnotherValueOutOfRangeIsInvalid)
    {
        RosterEditSession  session;

        Open (session, MakeOutOfRange());

        session.SetNumber (kGandalf, RosterField::Attribute, 0,  L"24");
        session.SetNumber (kGandalf, RosterField::Age,       -1, L"150");
        session.SetNumber (kGandalf, RosterField::HpMost,    -1, L"20");

        Assert::IsTrue  (HasProblem (session.GetEdit (kGandalf), RosterField::Attribute));
        Assert::IsTrue  (HasProblem (session.GetEdit (kGandalf), RosterField::Age));
        Assert::IsTrue  (HasProblem (session.GetEdit (kGandalf), RosterField::HpLeft), L"60 left of 20");
        Assert::IsFalse (session.CanCommit());

        session.SetNumber (kGandalf, RosterField::Attribute, 0,  L"25");
        session.SetNumber (kGandalf, RosterField::Age,       -1, L"200");
        session.SetNumber (kGandalf, RosterField::HpLeft,    -1, L"20");

        Assert::IsTrue (session.GetEdit (kGandalf).Validate().empty());
    }


    TEST_METHOD (Wizardry5sValuesOnTheDiskDoNotBlockAnEdit)
    {
        RosterEditSession  session;
        std::vector<Byte>  bytes = MakePlayer();

        WizardryScenarioBuilder::PutWord (bytes, 44, 25 | (1 << 5) | (10 << 10));
        Open (session, bytes, L"PLAYER.DATA");
        session.SetNumber (0, RosterField::Gold, -1, L"5000");

        Assert::IsTrue (session.CanCommit());
    }


    //  GANDALF's sword is equipped, and his other item isn't identified.
    TEST_METHOD (TheItemsAreListedWithTheirStates)
    {
        RosterEditSession  session;
        std::vector<Byte>  bytes = MakeScenario();
        WizardryItemLists  lists;

        Open (session, bytes);
        lists = session.GetItems (kGandalf);
        Assert::IsTrue (lists.equipped == std::vector<std::wstring> { L"Long Sword" });
        Assert::IsTrue (lists.carried  == std::vector<std::wstring> { L"Armor (unidentified)" });
        Assert::IsTrue (session.GetItems (kArthur).IsEmpty());

        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kGandalf) + 62, 1);
        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kGandalf) + 74, 95);
        Open (session, bytes);
        Assert::AreEqual (std::wstring (L"Equipped:\nLong Sword (cursed)\n\nCarried:\nItem 95 (unidentified)"), session.GetItems (kGandalf).GetText());
    }


    TEST_METHOD (Wizardry5sItemsAreListedByName)
    {
        RosterEditSession  session;
        std::vector<Byte>  bytes = MakePlayer();
        std::vector<Byte>  disk  = WizardryVolumeBuilder::MakeDisk();

        WizardryVolumeBuilder::PutItemNames (disk, { { "BROKEN ITEM", "BROKEN ITEM" }, { "SWORD", "LONG SWORD" } });

        AssertSucceeded  (session.Open (bytes, L"PLAYER.DATA", disk));
        Assert::IsTrue   (session.GetItems (0).IsEmpty());

        WizardryScenarioBuilder::PutWord (bytes, 58, 2);
        WizardryScenarioBuilder::PutWord (bytes, 60, 1);
        WizardryScenarioBuilder::PutWord (bytes, 62, 2);
        WizardryScenarioBuilder::PutWord (bytes, 64, 9);
        WizardryScenarioBuilder::PutWord (bytes, 66, 3);

        AssertSucceeded  (session.Open (bytes, L"PLAYER.DATA", disk));
        Assert::AreEqual (std::wstring (L"Equipped:\nItem 9\n\nCarried:\nLong Sword"), session.GetItems (0).GetText());

        AssertSucceeded  (session.Open (bytes, L"PLAYER.DATA"));
        Assert::AreEqual (std::wstring (L"Equipped:\nItem 9\n\nCarried:\nItem 1"), session.GetItems (0).GetText());

        WizardryScenarioBuilder::PutWord (bytes, 62, 5);
        WizardryScenarioBuilder::PutWord (bytes, 66, 0);

        AssertSucceeded  (session.Open (bytes, L"PLAYER.DATA", disk));
        Assert::AreEqual (std::wstring (L"Equipped:\nSword (cursed, unidentified)\n\nCarried:\nItem 9 (unidentified)"), session.GetItems (0).GetText());
    }


    //  A character of the Wizardry V game check, with a luck of 1 less than
    //  the game's and other values in the combat fields.
    static std::vector<Byte> MakeEquipped (int race, int kind, int alignment, int level, int strength, int luck, const std::vector<std::pair<int, int>> & items)
    {
        std::vector<Byte>  bytes = MakePlayer();
        size_t             at    = 60;

        WizardryScenarioBuilder::PutWord (bytes, 32,  race);
        WizardryScenarioBuilder::PutWord (bytes, 34,  kind);
        WizardryScenarioBuilder::PutWord (bytes, 36,  alignment);
        WizardryScenarioBuilder::PutWord (bytes, 44,  strength | (10 << 5) | (10 << 10));
        WizardryScenarioBuilder::PutWord (bytes, 46,  10 | (10 << 5) | ((luck - 1) << 10));
        WizardryScenarioBuilder::PutWord (bytes, 58,  (int) items.size());
        WizardryScenarioBuilder::PutWord (bytes, 100, level);

        for (const auto & [item, flags] : items)
        {
            WizardryScenarioBuilder::PutWord (bytes, at,     item);
            WizardryScenarioBuilder::PutWord (bytes, at + 2, flags);
            at += 4;
        }

        for (size_t field = 130; field <= 160; field += 2)
        {
            WizardryScenarioBuilder::PutWord (bytes, field, 77);
        }

        WizardryScenarioBuilder::PutWord (bytes, 204, 77);

        return bytes;
    }


    //  The characters of the game check. The fields are the ones the game
    //  wrote to the disk or had in memory, and the rest of the record isn't
    //  changed.
    TEST_METHOD (Wizardry5sItemsSetTheCombatFieldsTheGameWrote)
    {
        struct Case
        {
            const wchar_t                    * name;
            int                                race;
            int                                kind;
            int                                alignment;
            int                                level;
            int                                strength;
            int                                luck;
            std::vector<std::pair<int, int>>   items;
            std::array<int, 14>                fields;
        };

        using W = WizardryCharacter;

        static constexpr size_t  s_kFieldsAt[] = { 130, 132, 134, 136, 140, 142, 144, 146, 148, 150, 152, 156, 160, 204 };
        std::vector<Byte>        disk          = WizardryVolumeBuilder::MakeDisk();
        const Case               cases[]       =
        {
            { L"ALPHA, from the shop",   1, W::kClassFighter, W::kAlignGood,    1, 16, 10, { { 7, 2 }, { 16, 2 }, { 19, 11 }, { 21, 3 }, { 22, 3 }, { 23, 3 }, { 31, 3 } }, { 3,  1,  0,      0,  0, 1, 2, 4, 6,  1, 0,    0,   0,  5  } },
            { L"BRAVO, from the shop",   2, W::kClassMage,    W::kAlignNeutral, 4, 8,  8,  { { 4, 3 }, { 15, 11 }, { 5, 2 } },                                               { 2,  9,  0,      0,  0, 1, 1, 3, 1,  0, 0,    0,   0,  1  } },
            { L"CHARLIE, from the shop", 3, W::kClassFighter, W::kAlignNeutral, 1, 18, 17, { { 7, 2 }, { 16, 2 }, { 20, 3 }, { 22, 3 }, { 43, 3 }, { 34, 11 }, { 46, 3 } }, { 6,  3,  0,      0,  0, 1, 2, 8, 9,  0, 0,    2,   0,  4  } },
            { L"GOLF, from the shop",    5, W::kClassThief,   W::kAlignNeutral, 1, 5,  15, { { 6, 2 }, { 16, 11 }, { 14, 3 } },                                              { 1,  8,  0,      0,  0, 1, 1, 5, 1,  2, 0,    0,   0,  2  } },
            { L"ALPHA, cursed items",    1, W::kClassFighter, W::kAlignGood,    1, 16, 10, { { 26, 5 }, { 60, 13 }, { 79, 5 }, { 6, 2 } },                                   { -2, 12, 0,      -1, 0, 1, 2, 4, 5,  0, 1024, 34,  4,  4  } },
            { L"ALPHA, axe and ring",    1, W::kClassFighter, W::kAlignGood,    1, 16, 10, { { 50, 7 }, { 77, 11 }, { 79, 7 } },                                             { 5,  3,  0x1919, 0,  0, 1, 4, 4, 9,  0, 1024, 127, 0,  10 } },
            { L"ALPHA, axe",             1, W::kClassFighter, W::kAlignGood,    1, 16, 10, { { 50, 7 }, { 77, 11 }, { 79, 2 } },                                             { 6,  2,  0x1919, 0,  1, 1, 4, 4, 9,  0, 0,    127, 0,  10 } },
            { L"BRAVO, staff",           2, W::kClassMage,    W::kAlignNeutral, 4, 8,  8,  { { 90, 7 }, { 71, 3 }, { 78, 3 } },                                              { 1,  9,  0x0F0F, -1, 1, 1, 3, 4, 3,  0, 0,    66,  0,  0  } },
            { L"CHARLIE, soulstealer",   3, W::kClassFighter, W::kAlignNeutral, 1, 18, 17, { { 48, 7 }, { 77, 11 }, { 69, 3 }, { 120, 7 }, { 107, 2 }, { 122, 2 } },         { 6,  -1, 0x6464, 0,  0, 1, 4, 5, 7,  0, 3082, 127, 1,  10 } },
            { L"ECHO, katana",           4, W::kClassSamurai, W::kAlignGood,    6, 8,  8,  { { 75, 3 }, { 68, 11 }, { 83, 2 } },                                             { 11, 2,  0,      1,  1, 3, 5, 4, 10, 0, 0,    38,  16, 8  } },
            { L"FOXTROT, uncursed",      2, W::kClassBishop,  W::kAlignGood,    4, 9,  7,  { { 4, 2 }, { 15, 2 }, { 74, 0 }, { 19, 0 } },                                    { 1,  10, 0,      0,  0, 1, 2, 2, 0,  0, 0,    0,   0,  0  } },
            { L"GOLF, bare",             5, W::kClassNinja,   W::kAlignNeutral, 9, 5,  15, { { 16, 2 }, { 107, 2 }, { 83, 2 } },                                             { 5,  4,  0,      1,  1, 3, 2, 6, 0,  1, 8,    0,   0,  0  } },
            { L"GOLF, armor",            5, W::kClassNinja,   W::kAlignNeutral, 9, 5,  15, { { 16, 11 }, { 107, 2 }, { 83, 2 } },                                            { 5,  8,  0,      1,  1, 3, 2, 2, 0,  0, 8,    0,   0,  2  } },
        };

        WizardryVolumeBuilder::PutItemRecords (disk, WizardryVolumeBuilder::MakeGameItems());

        for (const Case & each : cases)
        {
            RosterEditSession  session;
            std::vector<Byte>  before = MakeEquipped (each.race, each.kind, each.alignment, each.level, each.strength, each.luck, each.items);
            std::vector<Byte>  after;

            AssertSucceeded (session.Open (before, L"PLAYER.DATA", disk));
            session.SetNumber (0, RosterField::Attribute, W::kLuck, std::to_wstring (each.luck));
            after = session.BuildBytes();

            for (size_t i = 0; i < std::size (s_kFieldsAt); i++)
            {
                Assert::AreEqual (each.fields[i], WizardryScenario::ReadWord (after, s_kFieldsAt[i]), std::format (L"{}: {}", each.name, s_kFieldsAt[i]).c_str());
                WizardryScenarioBuilder::PutWord (before, s_kFieldsAt[i], each.fields[i]);
            }

            //  Luck, and the saving throws, which have a test of their formula.
            std::copy_n (after.begin() + 46, 6, before.begin() + 46);
            Assert::IsTrue (after == before, each.name);
        }
    }


    //  The shop's Uncurse removed ALPHA's ring, but not its data from the slot
    //  past the count.
    TEST_METHOD (Wizardry5sRemovedItemIsNotUsed)
    {
        RosterEditSession  session;
        std::vector<Byte>  disk  = WizardryVolumeBuilder::MakeDisk();
        std::vector<Byte>  bytes = MakeEquipped (1, WizardryCharacter::kClassFighter, WizardryCharacter::kAlignEvil, 1, 16, 10, { { 50, 7 }, { 77, 11 }, { 79, 7 } });
        std::vector<Byte>  after;

        WizardryVolumeBuilder::PutItemRecords (disk, WizardryVolumeBuilder::MakeGameItems());
        WizardryScenarioBuilder::PutWord (bytes, 58, 2);
        AssertSucceeded (session.Open (bytes, L"PLAYER.DATA", disk));

        session.SetAlignment (0, WizardryCharacter::kAlignGood);
        session.SetNumber    (0, RosterField::Attribute, WizardryCharacter::kLuck, L"10");
        after = session.BuildBytes();

        Assert::IsTrue   (session.GetWarnings (0).empty());
        Assert::AreEqual (std::wstring (L"Equipped:\nItem 50 (cursed)\nItem 77\n\nCarried:\nNone"), session.GetItems (0).GetText());
        Assert::AreEqual (6, WizardryScenario::ReadWord (after, 130));
        Assert::AreEqual (2, WizardryScenario::ReadWord (after, 132));
        Assert::AreEqual (1, WizardryScenario::ReadWord (after, 140));
        Assert::AreEqual (0, WizardryScenario::ReadWord (after, 152));
        Assert::IsTrue   (std::equal (after.begin() + 58, after.begin() + 92, bytes.begin() + 58), L"the items");
    }


    //  After Uncurse, the combat fields are out of date until the party enters
    //  the maze.
    TEST_METHOD (Wizardry5sStaleCombatFieldsAreNotChangedOrWarned)
    {
        RosterEditSession  session;
        std::vector<Byte>  disk  = WizardryVolumeBuilder::MakeDisk();
        std::vector<Byte>  bytes = MakeEquipped (2, WizardryCharacter::kClassBishop, WizardryCharacter::kAlignGood, 4, 9, 7, { { 4, 2 }, { 15, 2 } });
        std::vector<Byte>  after;

        WizardryVolumeBuilder::PutItemRecords (disk, WizardryVolumeBuilder::MakeGameItems());
        AssertSucceeded (session.Open (bytes, L"PLAYER.DATA", disk));

        Assert::IsTrue  (session.GetWarnings (0).empty());
        Assert::IsTrue  (session.GetEdit (0).Validate().empty());
        Assert::IsFalse (session.CanCommit());
        Assert::IsTrue  (session.BuildBytes() == bytes);

        session.SetNumber (0, RosterField::Gold, -1, L"77");
        after = session.BuildBytes();

        Assert::IsTrue  (after != bytes);
        Assert::IsTrue  (std::equal (after.begin() + 58, after.end(), bytes.begin() + 58), L"only the gold");
    }


    TEST_METHOD (Wizardry5sFieldsAreLeftWithoutTheItemRecords)
    {
        RosterEditSession  session;
        std::vector<Byte>  before = MakeEquipped (1, WizardryCharacter::kClassFighter, WizardryCharacter::kAlignGood, 1, 16, 10, { { 31, 3 } });
        std::vector<Byte>  after;

        AssertSucceeded (session.Open (before, L"PLAYER.DATA", WizardryVolumeBuilder::MakeDisk()));
        session.SetNumber (0, RosterField::Attribute, WizardryCharacter::kLuck, L"10");
        after = session.BuildBytes();

        for (size_t at = 130; at <= 160; at += 2)
        {
            Assert::AreEqual (77, WizardryScenario::ReadWord (after, at));
        }
    }


    //  The Scarlet Robes are Evil, and the Halberd is for any alignment.
    TEST_METHOD (Wizardry5sEquippedItemOfAnotherAlignmentIsWarned)
    {
        RosterEditSession  session;
        std::vector<Byte>  disk  = WizardryVolumeBuilder::MakeDisk();
        std::vector<Byte>  bytes = MakeEquipped (1, WizardryCharacter::kClassFighter, WizardryCharacter::kAlignEvil, 1, 16, 10, { { 60, 11 }, { 31, 3 }, { 79, 2 } });

        WizardryVolumeBuilder::PutItemRecords (disk, WizardryVolumeBuilder::MakeGameItems());
        AssertSucceeded (session.Open (bytes, L"PLAYER.DATA", disk));
        Assert::IsTrue  (session.GetWarnings (0).empty());

        session.SetAlignment (0, WizardryCharacter::kAlignGood);
        Assert::IsTrue (session.GetWarnings (0) == std::vector<std::wstring> { L"Item 60 is equipped, and its alignment doesn't match. It will become cursed, and the shop's Uncurse destroys it." });

        session.SetAlignment (0, WizardryCharacter::kAlignEvil);
        Assert::IsTrue (session.GetWarnings (0).empty());

        AssertSucceeded (session.Open (bytes, L"PLAYER.DATA"));
        session.SetAlignment (0, WizardryCharacter::kAlignGood);
        Assert::IsTrue (session.GetWarnings (0).empty(), L"no item records");
    }


    TEST_METHOD (TheAwardsLineHasTheMarksOnTheSheet)
    {
        RosterEditSession  session;
        std::vector<Byte>  bytes  = MakeScenario();
        std::vector<Byte>  player = MakePlayer();

        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kGandalf) + 206, 0x4001);
        Open (session, bytes);
        Assert::AreEqual (std::wstring (L"Awards: > (completed Wizardry I), G (Keeper of the Staff)"), session.GetAwardsLine (kGandalf));
        Assert::AreEqual (std::wstring (L"Awards: None"), session.GetAwardsLine (kArthur));

        WizardryScenarioBuilder::PutWord (player, 162, 12);
        WizardryScenarioBuilder::PutWord (player, 168, 1);
        Open (session, player, L"PLAYER.DATA");
        Assert::AreEqual (std::wstring (L"Marks: 12 (monsters killed) \u00B7 RIP: 1 (deaths)"), session.GetAwardsLine (0));
    }


    TEST_METHOD (OnlyWizardryIIIWarnsOfAMissingDescendantMark)
    {
        constexpr const wchar_t  * kpszWarning = L"Without the descendant mark (D), this character can't join a party in the tavern.";

        for (const char * name : { "TEST SCENARIO", "THE KNIGHT OF DIAMONDS", "THE LEGACY OF LLYLGAMYN" })
        {
            RosterEditSession  session;
            std::vector<Byte>  bytes = MakeScenario (name);

            WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kArthur) + 206, 0x2000);
            Open (session, bytes);

            Assert::AreEqual (session.GetGame() == Game::Wizardry3, HasWarning (session.GetWarnings (kGandalf), kpszWarning));
            Assert::IsFalse  (HasWarning (session.GetWarnings (kArthur), kpszWarning));

            session.SetNumber (kGandalf, RosterField::Gold, -1, L"5000");
            Assert::IsTrue (session.CanCommit());
        }
    }


    TEST_METHOD (TextThatIsNotANumberIsInvalid)
    {
        RosterEditSession  session;

        Open (session, MakeScenario());

        session.SetNumber (kGandalf, RosterField::Gold, -1, L"lots");

        Assert::IsTrue  (HasProblem (session.GetEdit (kGandalf), RosterField::Gold));
        Assert::IsFalse (session.CanCommit());

        session.SetNumber (kGandalf, RosterField::Gold, -1, L"5000");

        Assert::IsFalse  (HasProblem (session.GetEdit (kGandalf), RosterField::Gold));
        Assert::AreEqual ((uint64_t) 5000, session.GetEdit (kGandalf).edited.gold);
    }


    TEST_METHOD (AnAgeInYearsIsStoredWithItsWeeks)
    {
        RosterEditSession  session;

        Open (session, MakeScenario());

        Assert::AreEqual (std::wstring (L"20"), session.GetNumberText (kGandalf, RosterField::Age, -1));

        session.SetNumber (kGandalf, RosterField::Age, -1, L"30");
        Assert::AreEqual (30 * 52 + 5, session.GetEdit (kGandalf).edited.ageWeeks);

        session.SetNumber (kGandalf, RosterField::Age, -1, L"13");
        Assert::IsTrue (HasProblem (session.GetEdit (kGandalf), RosterField::Age));
    }


    TEST_METHOD (MoreHitPointsLeftThanTheMostIsInvalid)
    {
        RosterEditSession  session;

        Open (session, MakeScenario());

        session.SetNumber (kGandalf, RosterField::HpLeft, -1, L"60");
        Assert::IsTrue (HasProblem (session.GetEdit (kGandalf), RosterField::HpLeft));

        session.SetNumber (kGandalf, RosterField::HpMost, -1, L"60");
        Assert::IsFalse (HasProblem (session.GetEdit (kGandalf), RosterField::HpLeft));
    }


    TEST_METHOD (AnAttributeOutOfRangeIsInvalid)
    {
        RosterEditSession  session;

        Open (session, MakeScenario());

        session.SetNumber (kGandalf, RosterField::Attribute, 4, L"19");
        Assert::IsTrue (HasProblem (session.GetEdit (kGandalf), RosterField::Attribute));

        session.SetNumber (kGandalf, RosterField::Attribute, 4, L"18");
        Assert::AreEqual (18, session.GetEdit (kGandalf).edited.attributes[4]);
        Assert::IsTrue   (session.CanCommit());
    }


    TEST_METHOD (Wizardry3sPasswordIsStoredAsTheGameReadsIt)
    {
        RosterEditSession  first;
        RosterEditSession  third;
        std::vector<Byte>  after;

        Open (first, MakeScenario());
        Open (third, MakeScenario ("THE LEGACY OF LLYLGAMYN"));

        first.SetPassword (kGandalf, L"Rune7");
        third.SetPassword (kGandalf, L"Rune7");

        Assert::AreEqual (std::wstring (L"Rune7"), first.GetEdit (kGandalf).edited.password);
        Assert::AreEqual (std::wstring (L"RUNE7"), third.GetEdit (kGandalf).edited.password);

        after = third.BuildBytes();

        Assert::AreEqual (5,         (int) after[GetRecordAt (kGandalf) + 16]);
        Assert::AreEqual ((int) 'U', (int) after[GetRecordAt (kGandalf) + 18]);
    }


    TEST_METHOD (TheDiscardQuestionHasTheCountOfChangedCharacters)
    {
        RosterEditSession  session;

        Open (session, MakeScenario());

        Assert::AreEqual (0, session.CountChanged());
        Assert::IsTrue   (session.GetDiscardQuestion().empty());

        session.SetPassword (kGandalf, L"A");
        Assert::AreEqual (std::wstring (L"Discard changes to 1 character?"), session.GetDiscardQuestion());

        session.SetPassword (kArthur, L"B");
        session.SetNumber   (kArthur, RosterField::Gold, -1, L"5");
        Assert::AreEqual (2, session.CountChanged());
        Assert::AreEqual (std::wstring (L"Discard changes to 2 characters?"), session.GetDiscardQuestion());

        session.UndoChanges (kGandalf);
        session.UndoChanges (kArthur);
        Assert::AreEqual (0, session.CountChanged());
    }


    //  GANDALF, an Elf Mage with the LONG SWORD equipped, given a to-hit
    //  bonus of 4, a damage bonus of 2 and 3 swings from it. The sword is
    //  Good, so after a change to Evil it takes 1 from the to-hit bonus.
    TEST_METHOD (AnAttributeEditSetsTheCombatFields)
    {
        RosterEditSession  session;
        std::vector<Byte>  bytes  = MakeScenario();
        std::vector<Byte>  after;
        std::string        sword  = "LONG SWORD";
        size_t             at     = GetRecordAt (kGandalf);
        size_t             itemAt = (size_t) (std::search (bytes.begin(), bytes.end(), sword.begin(), sword.end()) - bytes.begin()) - 1;

        WizardryScenarioBuilder::PutWord (bytes, itemAt + 64, 4);
        WizardryScenarioBuilder::PutWord (bytes, itemAt + 70, 2);
        WizardryScenarioBuilder::PutWord (bytes, itemAt + 72, 3);
        Open (session, bytes);

        session.SetNumber    (kGandalf, RosterField::Attribute, WizardryCharacter::kStrength, L"18");
        session.SetAlignment (kGandalf, WizardryCharacter::kAlignGood);
        after = session.BuildBytes();

        //  A level 13 Mage has 2, and Strength 18 adds 3.
        Assert::AreEqual (2 + 3 + 4, WizardryScenario::ReadWord (after, at + 174));
        Assert::AreEqual (3 + 2,     WizardryScenario::ReadWord (after, at + 188));
        Assert::AreEqual (3,         WizardryScenario::ReadWord (after, at + 182));

        session.SetAlignment (kGandalf, WizardryCharacter::kAlignEvil);
        after = session.BuildBytes();

        Assert::AreEqual (2 + 3 - 1, WizardryScenario::ReadWord (after, at + 174));
        Assert::AreEqual (3,         WizardryScenario::ReadWord (after, at + 188));
        Assert::AreEqual (1,         WizardryScenario::ReadWord (after, at + 182));
    }


    TEST_METHOD (AnAlignmentOnTheDiskIsValidForAnyClass)
    {
        RosterEditSession  session;
        std::vector<Byte>  bytes = MakeScenario();

        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kArthur) + 36, WizardryCharacter::kClassNinja);
        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kArthur) + 42, WizardryCharacter::kAlignGood);
        Open (session, bytes);

        Assert::IsTrue  (session.GetAlignmentChoices (kArthur) == std::vector<int> { WizardryCharacter::kAlignGood, WizardryCharacter::kAlignEvil });
        Assert::IsFalse (HasProblem (session.GetEdit (kArthur), RosterField::Alignment));

        session.SetPassword (kArthur, L"A");
        Assert::IsFalse (HasProblem (session.GetEdit (kArthur), RosterField::Alignment));

        session.SetAlignment (kArthur, WizardryCharacter::kAlignNeutral);
        Assert::IsTrue  (HasProblem (session.GetEdit (kArthur), RosterField::Alignment));

        session.SetAlignment (kArthur, WizardryCharacter::kAlignEvil);
        Assert::IsFalse (HasProblem (session.GetEdit (kArthur), RosterField::Alignment));
        Assert::IsTrue  (session.GetAlignmentChoices (kArthur) == std::vector<int> { WizardryCharacter::kAlignGood, WizardryCharacter::kAlignEvil });

        session.SetAlignment (kArthur, WizardryCharacter::kAlignGood);
        Assert::IsFalse (HasProblem (session.GetEdit (kArthur), RosterField::Alignment));
    }


    TEST_METHOD (AnAlignmentTheClassDoesNotAllowIsInvalid)
    {
        RosterEditSession  session;
        std::vector<Byte>  bytes = MakeScenario();

        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kArthur) + 42, WizardryCharacter::kAlignGood);
        Open (session, bytes);

        Assert::IsTrue (session.GetAlignmentChoices (kArthur) == std::vector<int> { WizardryCharacter::kAlignGood });

        session.SetAlignment (kArthur, WizardryCharacter::kAlignNeutral);
        Assert::IsTrue (HasProblem (session.GetEdit (kArthur), RosterField::Alignment));

        session.SetAlignment (kArthur, WizardryCharacter::kAlignGood);
        Assert::IsFalse (HasProblem (session.GetEdit (kArthur), RosterField::Alignment));
    }


    TEST_METHOD (ChangingTheAlignmentWarnsOfAnEquippedItem)
    {
        RosterEditSession  session;

        Open (session, MakeScenario());

        Assert::IsTrue (session.GetWarnings (kGandalf).empty());

        session.SetAlignment (kGandalf, WizardryCharacter::kAlignNeutral);
        Assert::IsTrue (HasWarning (session.GetWarnings (kGandalf), L"Long Sword"));

        session.SetAlignment (kGandalf, WizardryCharacter::kAlignGood);
        Assert::IsFalse (HasWarning (session.GetWarnings (kGandalf), L"Long Sword"));
    }


    TEST_METHOD (GoodAndEvilInOneOutPartyIsWarned)
    {
        RosterEditSession  session;
        std::vector<Byte>  bytes = MakeScenario();

        PutOut (bytes, 0, 2, 3, 1);
        PutOut (bytes, 2, 2, 3, 1);
        Open (session, bytes);

        session.SetAlignment (kGandalf, WizardryCharacter::kAlignGood);
        Assert::IsTrue (HasWarning (session.GetWarnings (kGandalf), L"Good and Evil"));

        session.SetAlignment (kGandalf, WizardryCharacter::kAlignNeutral);
        Assert::IsFalse (HasWarning (session.GetWarnings (kGandalf), L"Good and Evil"));
    }


    //  GANDALF joins ARTHUR, each with the alignment on the disk.
    TEST_METHOD (JoiningAPartyOfTheOppositeAlignmentIsWarned)
    {
        constexpr int  kGood    = WizardryCharacter::kAlignGood;
        constexpr int  kNeutral = WizardryCharacter::kAlignNeutral;
        constexpr int  kEvil    = WizardryCharacter::kAlignEvil;

        struct { int joins; int member; bool warns; }  cases[] =
        {
            { kGood,    kEvil,    true  }, { kEvil, kGood,    true  }, { kGood, kGood, false },
            { kNeutral, kEvil,    false }, { kEvil, kNeutral, false },
        };

        for (const auto & each : cases)
        {
            RosterEditSession          session;
            std::vector<Byte>          bytes = MakeScenario ("THE LEGACY OF LLYLGAMYN");
            std::vector<std::wstring>  warnings;

            WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kGandalf) + 206, 0x2000);
            WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kGandalf) + 42, each.joins);
            WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kArthur)  + 42, each.member);
            PutLost (bytes, kArthur, 2, 3, 1);
            Open (session, bytes);

            Assert::IsTrue (session.GetWarnings (kGandalf).empty());

            session.JoinParty (kGandalf, kArthur);
            warnings = session.GetWarnings (kGandalf);

            Assert::AreEqual ((size_t) (each.warns ? 1 : 0), warnings.size());
            Assert::AreEqual (each.warns, HasWarning (warnings, L"The party out in the maze would have Good and Evil characters, which the tavern doesn't allow in one party."));
            Assert::IsTrue   (session.CanCommit());
        }
    }


    TEST_METHOD (AMixedPartyOnTheDiskIsNotWarned)
    {
        RosterEditSession  session;
        std::vector<Byte>  bytes = MakeScenario();

        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kGandalf) + 42, WizardryCharacter::kAlignGood);
        PutLost (bytes, kGandalf, 2, 3, 1);
        PutLost (bytes, kArthur,  2, 3, 1);
        Open (session, bytes);

        session.SetNumber (kGandalf, RosterField::Gold, -1, L"5");
        Assert::IsTrue (session.GetWarnings (kGandalf).empty());
    }


    TEST_METHOD (TheMixedWarningForAnActivePartyDoesNotMentionTheMaze)
    {
        RosterEditSession  session;
        std::vector<Byte>  bytes = MakeScenario();

        PutOut (bytes, kGandalf, 0, 0, 0);
        PutOut (bytes, kArthur,  0, 0, 0);
        Open (session, bytes);

        session.SetAlignment (kGandalf, WizardryCharacter::kAlignGood);
        Assert::IsTrue (HasWarning (session.GetWarnings (kGandalf), L"The active party would have Good and Evil characters, which the tavern doesn't allow in one party."));
    }


    TEST_METHOD (WizardryIIIWarnsOfTheQuest)
    {
        RosterEditSession  session;

        Open (session, MakeScenario ("THE LEGACY OF LLYLGAMYN"));

        Assert::IsTrue (session.GetGame() == Game::Wizardry3);

        session.SetAlignment (kGandalf, WizardryCharacter::kAlignNeutral);
        Assert::IsTrue (HasWarning (session.GetWarnings (kGandalf), L"Wizardry III"));
    }


    TEST_METHOD (RestoreBringsBackALostCharacter)
    {
        RosterEditSession  session;
        CharacterEdit      edit;

        Open (session, MakeScenario());

        session.Restore (kDeleted);
        edit = session.GetEdit (kDeleted);

        Assert::AreEqual (WizardryCharacter::kStatusOk, edit.edited.status);
        Assert::IsFalse  (edit.edited.IsOut (session.GetGame()));
        Assert::AreEqual (1, edit.edited.hpLeft);
        Assert::IsTrue   (edit.lost);
        Assert::IsTrue   (session.GetLost().empty(), L"no longer in the Lost group");
        Assert::IsTrue   (session.GetActive() == std::vector<size_t> { kGandalf, kDeleted, kArthur });
        Assert::IsTrue   (session.CanCommit());
    }


    //  A Lost character with a square saved and no hit points left.
    static std::vector<Byte> MakeLostInMaze()
    {
        std::vector<Byte>  bytes = MakeScenario();



        PutOut (bytes, kDeleted, 7, 8, 2);
        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kDeleted) + 134, 0);

        return bytes;
    }


    //  Restore's bytes for that character, with a status.
    static std::vector<Byte> MakeRestored (int status)
    {
        std::vector<Byte>  bytes = MakeLostInMaze();



        PutOut (bytes, kDeleted, 0, 0, 0);
        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kDeleted) + 32,  0);
        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kDeleted) + 40,  status);
        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kDeleted) + 134, 1);

        return bytes;
    }


    TEST_METHOD (ALivingStatusForALostCharacterWritesTheRestoredBytes)
    {
        for (int status = WizardryCharacter::kStatusOk; status < WizardryCharacter::kStatusDead; status++)
        {
            RosterEditSession  session;

            Open (session, MakeLostInMaze());

            session.SetStatus (kDeleted, status);

            Assert::IsTrue (session.BuildBytes() == MakeRestored (status));
            Assert::IsTrue (session.GetLost().empty());
            Assert::IsTrue (session.CanCommit());
        }
    }


    TEST_METHOD (StatusOkForALostCharacterMatchesRestore)
    {
        RosterEditSession  byStatus;
        RosterEditSession  byRestore;

        Open (byStatus,  MakeLostInMaze());
        Open (byRestore, MakeLostInMaze());

        byStatus.SetStatus (kDeleted, WizardryCharacter::kStatusOk);
        byRestore.Restore  (kDeleted);

        Assert::IsTrue (byStatus.BuildBytes() == byRestore.BuildBytes());
        Assert::IsTrue (byStatus.GetLost()    == byRestore.GetLost());
        Assert::IsTrue (byStatus.GetActive()  == byRestore.GetActive());
    }


    //  With 0 hit points left on the disk, Dead and Ashes write only the
    //  status, and a living status after either is a restore.
    TEST_METHOD (DeadOrAshesForALostCharacterChangesOnlyTheStatus)
    {
        for (int status : { WizardryCharacter::kStatusDead, WizardryCharacter::kStatusAshes })
        {
            RosterEditSession  session;
            std::vector<Byte>  expected = MakeLostInMaze();

            Open (session, expected);
            WizardryScenarioBuilder::PutWord (expected, GetRecordAt (kDeleted) + 40, status);

            session.SetStatus (kDeleted, status);
            Assert::IsTrue (session.BuildBytes() == expected);

            session.SetStatus (kDeleted, WizardryCharacter::kStatusOk);
            Assert::IsTrue (session.BuildBytes() == MakeRestored (WizardryCharacter::kStatusOk));
        }
    }


    //  One character of each game with a status and hit points: slot 0 of
    //  the scenario, or of Wizardry V's PLAYER.DATA.
    static void OpenWithHp (RosterEditSession & session, Game game, int status, int left)
    {
        bool               isV   = game == Game::Wizardry5;
        std::vector<Byte>  bytes = isV ? MakePlayer()
                                       : MakeScenario (game == Game::Wizardry1 ? "TEST SCENARIO" : game == Game::Wizardry2 ? "THE KNIGHT OF DIAMONDS" : "THE LEGACY OF LLYLGAMYN");
        size_t             at    = isV ? 0 : GetRecordAt (0);

        WizardryScenarioBuilder::PutWord (bytes, at + 40,                status);
        WizardryScenarioBuilder::PutWord (bytes, at + (isV ? 102 : 134), left);
        WizardryScenarioBuilder::PutWord (bytes, at + (isV ? 104 : 136), 12);

        Open (session, bytes, isV ? L"PLAYER.DATA" : L"SCENARIO.DATA");
        Assert::IsTrue   (session.GetGame() == game);
        Assert::AreEqual (left, session.GetEdit (0).edited.hpLeft);
    }


    static constexpr Game  kGames[] = { Game::Wizardry1, Game::Wizardry2, Game::Wizardry3, Game::Wizardry5 };


    TEST_METHOD (DeadOrAshesSetsTheHitPointsLeftToZero)
    {
        for (Game game : kGames)
        {
            for (int status : { WizardryCharacter::kStatusDead, WizardryCharacter::kStatusAshes })
            {
                RosterEditSession  session;

                OpenWithHp (session, game, WizardryCharacter::kStatusOk, 7);
                session.SetStatus (0, status);

                Assert::AreEqual (0, session.GetEdit (0).edited.hpLeft);
                Assert::AreEqual (std::wstring (L"0"), session.GetNumberText (0, RosterField::HpLeft, -1));
                Assert::IsTrue   (session.CanCommit());

                session.SetNumber (0, RosterField::HpLeft, -1, L"5");
                session.SetNumber (0, RosterField::HpLeft, -1, L"x");
                Assert::AreEqual (0, session.GetEdit (0).edited.hpLeft, L"read-only while dead");
                Assert::IsTrue   (session.CanCommit());

                session.UndoChanges (0);
                Assert::AreEqual (7, session.GetEdit (0).edited.hpLeft);
                Assert::IsFalse  (session.GetEdit (0).IsChanged());
            }
        }
    }


    TEST_METHOD (ALivingStatusAfterDeadOrAshesSetsOneHitPoint)
    {
        for (Game game : kGames)
        {
            for (int dead : { WizardryCharacter::kStatusDead, WizardryCharacter::kStatusAshes })
            {
                for (int status = WizardryCharacter::kStatusOk; status < WizardryCharacter::kStatusDead; status++)
                {
                    RosterEditSession  session;

                    OpenWithHp (session, game, dead, 0);
                    session.SetStatus (0, status);
                    Assert::AreEqual (1, session.GetEdit (0).edited.hpLeft);
                    Assert::IsTrue   (session.CanCommit());

                    session.SetNumber (0, RosterField::HpLeft, -1, L"9");
                    Assert::AreEqual (9, session.GetEdit (0).edited.hpLeft, L"editable again");

                    session.UndoChanges (0);
                    Assert::AreEqual (0, session.GetEdit (0).edited.hpLeft);
                    Assert::AreEqual (dead, session.GetEdit (0).edited.status);
                }
            }
        }
    }


    TEST_METHOD (ADeadCharactersHitPointsOnTheDiskAreLeftUntilTheStatusChanges)
    {
        RosterEditSession  session;

        OpenWithHp (session, Game::Wizardry2, WizardryCharacter::kStatusDead, 3);

        session.SetStatus (0, WizardryCharacter::kStatusDead);
        Assert::IsFalse (session.GetEdit (0).IsChanged());

        session.SetNumber (0, RosterField::HpMost, -1, L"2");
        Assert::AreEqual (3, session.GetEdit (0).edited.hpLeft);
        Assert::IsTrue   (session.CanCommit(), L"no message for a field that can't be edited");

        session.UndoChanges (0);
        session.SetStatus   (0, WizardryCharacter::kStatusOk);
        Assert::AreEqual (3, session.GetEdit (0).edited.hpLeft);

        session.UndoChanges (0);
        session.SetStatus   (0, WizardryCharacter::kStatusAshes);
        Assert::AreEqual (0, session.GetEdit (0).edited.hpLeft);
    }


    TEST_METHOD (DeadAndThenALivingStatusForALostCharacterSetsTheHitPoints)
    {
        RosterEditSession  session;

        OpenWithHp (session, Game::Wizardry1, WizardryCharacter::kStatusLost, 5);

        session.SetStatus (0, WizardryCharacter::kStatusDead);
        Assert::AreEqual (0, session.GetEdit (0).edited.hpLeft);

        session.SetStatus (0, WizardryCharacter::kStatusOk);
        Assert::AreEqual (1, session.GetEdit (0).edited.hpLeft);

        session.UndoChanges (0);
        session.Restore     (0);
        Assert::AreEqual (5, session.GetEdit (0).edited.hpLeft);
    }


    TEST_METHOD (DeadClearsHitPointsTextThatIsNotANumber)
    {
        RosterEditSession  session;

        OpenWithHp (session, Game::Wizardry1, WizardryCharacter::kStatusOk, 7);

        session.SetNumber (0, RosterField::HpLeft, -1, L"x");
        Assert::IsFalse (session.CanCommit());

        session.SetStatus (0, WizardryCharacter::kStatusDead);
        Assert::IsTrue (session.CanCommit());
    }


    TEST_METHOD (ALivingCharacterCannotBeSetToZeroHitPoints)
    {
        RosterEditSession                    session;
        std::vector<CharacterEdit::Problem>  problems;

        OpenWithHp (session, Game::Wizardry1, WizardryCharacter::kStatusOk, 7);
        session.SetNumber (0, RosterField::HpLeft, -1, L"0");
        problems = session.GetEdit (0).Validate();
        Assert::AreEqual ((size_t) 1, problems.size());
        Assert::AreEqual (std::wstring (L"Enter the hit points left from 1 to 12."), problems[0].message);

        OpenWithHp (session, Game::Wizardry1, WizardryCharacter::kStatusDead, 0);
        session.SetStatus (0, WizardryCharacter::kStatusOk);
        session.SetNumber (0, RosterField::HpLeft, -1, L"0");
        Assert::IsTrue (HasProblem (session.GetEdit (0), RosterField::HpLeft), L"0 on the disk was for a dead character");

        OpenWithHp (session, Game::Wizardry1, WizardryCharacter::kStatusOk, 0);
        session.SetNumber (0, RosterField::HpMost, -1, L"10");
        Assert::IsTrue (session.CanCommit(), L"a living character with 0 on the disk");
    }


    TEST_METHOD (LostAgainAfterARestoreReturnsToTheLostGroup)
    {
        RosterEditSession  session;

        Open (session, MakeLostInMaze());

        session.SetStatus (kDeleted, WizardryCharacter::kStatusOk);
        session.SetStatus (kDeleted, WizardryCharacter::kStatusLost);
        Assert::IsTrue (session.GetLost() == std::vector<size_t> { kDeleted });

        session.UndoChanges (kDeleted);
        Assert::IsTrue (session.BuildBytes() == MakeLostInMaze());

        session.SetStatus (kDeleted, WizardryCharacter::kStatusAfraid);
        Assert::IsTrue (session.BuildBytes() == MakeRestored (WizardryCharacter::kStatusAfraid));
    }


    //  The square of a character that wasn't Lost isn't cleared.
    TEST_METHOD (AStatusForACharacterInTheMazeLeavesTheSquare)
    {
        RosterEditSession  session;
        std::vector<Byte>  expected = MakeScenario();

        PutOut (expected, kArthur, 2, 3, 1);
        WizardryScenarioBuilder::PutWord (expected, GetRecordAt (kArthur) + 40, WizardryCharacter::kStatusDead);
        Open (session, expected);

        session.SetStatus (kArthur, WizardryCharacter::kStatusOk);
        WizardryScenarioBuilder::PutWord (expected, GetRecordAt (kArthur) + 40,  WizardryCharacter::kStatusOk);
        WizardryScenarioBuilder::PutWord (expected, GetRecordAt (kArthur) + 134, 1);

        Assert::IsTrue (session.BuildBytes() == expected);
    }


    TEST_METHOD (LostIsAChoiceOnlyForALostCharacter)
    {
        RosterEditSession  session;
        std::vector<int>   lost;
        std::vector<int>   active;

        Open (session, MakeScenario());

        lost   = session.GetStatusChoices (kDeleted);
        active = session.GetStatusChoices (kGandalf);

        Assert::AreEqual (WizardryCharacter::kStatusLost, lost.back());
        Assert::IsTrue   (std::find (active.begin(), active.end(), WizardryCharacter::kStatusLost) == active.end());
    }


    TEST_METHOD (ReturnToTownClearsTheLocation)
    {
        RosterEditSession  session;
        std::vector<Byte>  bytes = MakeScenario();

        PutOut (bytes, 2, 2, 3, 1);
        Open (session, bytes);

        Assert::IsTrue   (session.CanReturnToTown (kArthur));
        Assert::IsFalse  (session.CanReturnToTown (kGandalf));
        Assert::AreEqual (std::wstring (L"Level 1, 2 east, 3 north"), session.DescribeLocation (kArthur));

        session.ReturnToTown (kArthur);

        Assert::IsFalse  (session.GetEdit (kArthur).edited.IsOut (session.GetGame()));
        Assert::AreEqual (std::wstring (L"In town"), session.DescribeLocation (kArthur));
    }


    //  The awards are the word at 206, after the location.
    TEST_METHOD (ReturnRestoreAndJoinDoNotChangeTheAwards)
    {
        RosterEditSession  session;
        std::vector<Byte>  bytes = MakeScenario ("THE LEGACY OF LLYLGAMYN");
        std::vector<Byte>  after;

        PutOut (bytes, kArthur, 2, 3, 1);
        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kGandalf) + 206, 0x0001);
        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kDeleted) + 206, 0x2000);
        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kArthur)  + 206, 0x2002);
        Open (session, bytes);

        Assert::AreEqual (std::wstring (L"In town"), session.DescribeLocation (kGandalf));

        session.JoinParty    (kGandalf, kArthur);
        session.ReturnToTown (kArthur);
        session.Restore      (kDeleted);

        after = session.BuildBytes();

        Assert::AreEqual (1,      WizardryScenario::ReadWord (after, GetRecordAt (kGandalf) + 204));
        Assert::AreEqual (0,      WizardryScenario::ReadWord (after, GetRecordAt (kArthur)  + 204));
        Assert::AreEqual (0x0001, WizardryScenario::ReadWord (after, GetRecordAt (kGandalf) + 206));
        Assert::AreEqual (0x2000, WizardryScenario::ReadWord (after, GetRecordAt (kDeleted) + 206));
        Assert::AreEqual (0x2002, WizardryScenario::ReadWord (after, GetRecordAt (kArthur)  + 206));
    }


    TEST_METHOD (UndoChangesRestoresTheDiskValues)
    {
        RosterEditSession  session;
        std::vector<Byte>  bytes = MakeScenario();

        Open (session, bytes);

        session.SetNumber   (kArthur, RosterField::Gold, -1, L"12345");
        session.SetNumber   (kArthur, RosterField::Age,  -1, L"x");
        session.SetPassword (kGandalf, L"NEW");

        Assert::IsTrue (session.GetEdit (kArthur).IsChanged());

        session.UndoChanges (kArthur);

        Assert::IsFalse (session.GetEdit (kArthur).IsChanged());
        Assert::IsTrue  (session.GetEdit (kGandalf).IsChanged());
    }


    TEST_METHOD (JoinPartyCopiesTheSquare)
    {
        RosterEditSession  session;
        std::vector<Byte>  bytes  = MakeScenario();
        std::wstring       reason;

        PutOut (bytes, 2, 2, 3, 1);
        Open (session, bytes);

        Assert::IsTrue (session.GetOutMembers() == std::vector<size_t> { kArthur });
        Assert::IsTrue (session.CanJoinParty (kGandalf, kArthur, reason));

        session.JoinParty (kGandalf, kArthur);

        Assert::IsTrue   (session.GetEdit (kGandalf).edited.inMaze);
        Assert::AreEqual (2, session.GetEdit (kGandalf).edited.location[0]);
        Assert::AreEqual (3, session.GetEdit (kGandalf).edited.location[1]);
        Assert::AreEqual (1, session.GetEdit (kGandalf).edited.location[2]);
        Assert::IsFalse  (session.CanJoinAnyParty (kGandalf));
    }


    TEST_METHOD (AnUnreachablePartyCanNotBeJoined)
    {
        RosterEditSession  session;
        std::vector<Byte>  bytes  = MakeScenario();
        std::wstring       reason;

        PutOut (bytes, 2, 0, 0, 0xFFFF);
        Open (session, bytes);

        Assert::IsFalse  (session.CanJoinParty (kGandalf, kArthur, reason));
        Assert::IsFalse  (reason.empty());
        Assert::AreEqual (std::wstring (L"Unreachable"), session.DescribeLocation (kArthur));
    }


    //  ARTHUR was in an active party when the disk was saved: the in-maze flag
    //  is set and there is no square. Poison sets the first word.
    TEST_METHOD (APartyWithNoSquareCanNotBeJoined)
    {
        for (int poison : { 0, 1 })
        {
            RosterEditSession  session;
            std::vector<Byte>  bytes  = MakeScenario();
            std::wstring       reason;

            PutOut (bytes, kArthur, poison, 0, 0);
            Open (session, bytes);

            Assert::IsFalse  (session.CanJoinParty (kGandalf, kArthur, reason));
            Assert::AreEqual (std::wstring (L"No square is saved for this party."), reason);
            Assert::IsFalse  (session.CanJoinAnyParty (kGandalf));

            session.JoinParty (kGandalf, kArthur);

            Assert::IsFalse  (session.GetEdit (kGandalf).IsChanged());
            Assert::AreEqual (std::wstring (L"In a party"), session.DescribeLocation (kArthur));
            Assert::AreEqual (std::wstring (L"In an active party when the disk was last saved."), session.GetLocationTip (kArthur));
            Assert::IsTrue   (session.CanReturnToTown (kArthur));

            session.ReturnToTown (kArthur);

            Assert::AreEqual (0, WizardryScenario::ReadWord (session.BuildBytes(), GetRecordAt (kArthur) + 32));
            Assert::AreEqual (std::wstring (L"In town"), session.DescribeLocation (kArthur));
            Assert::IsTrue   (session.GetLocationTip (kArthur).empty());
        }
    }


    TEST_METHOD (ASavedSquareIsNotAnActiveParty)
    {
        RosterEditSession  session;
        std::vector<Byte>  bytes = MakeScenario();

        PutLost (bytes, kArthur, 2, 3, 1);
        Open (session, bytes);

        Assert::IsFalse  (session.IsInActiveParty (kArthur));
        Assert::IsFalse  (session.IsInActiveParty (kGandalf));
        Assert::IsTrue   (session.GetLocationTip (kArthur).empty());
        Assert::AreEqual (std::wstring (L"Level 1, 2 east, 3 north"), session.DescribeLocation (kArthur));
    }


    //  GANDALF in town, and `waiting` characters at (2, 3), the last of them
    //  at (lastX, lastY).
    static std::vector<Byte> MakeWaiting (const char * name, int waiting, int lastX, int lastY)
    {
        std::vector<Byte>  bytes = MakeScenario (name);

        //  A pair of blocks has four records here, so the next pair follows.
        bytes.resize (bytes.size() + WizardryScenario::kPairBytes);
        WizardryScenarioBuilder::PutWord (bytes, kCountAt, waiting + 1);

        for (int i = 1; i <= waiting; i++)
        {
            size_t  at   = kCharacterAt + (size_t) (i / kPerPair) * WizardryScenario::kPairBytes + (size_t) (i % kPerPair) * kRecordBytes;
            bool    last = i == waiting;

            WizardryScenarioBuilder::PutString (bytes, at, "WAITING");
            WizardryScenarioBuilder::PutWord   (bytes, at + 32,  0);
            WizardryScenarioBuilder::PutWord   (bytes, at + 40,  5);
            WizardryScenarioBuilder::PutWord   (bytes, at + 200, last ? lastX : 2);
            WizardryScenarioBuilder::PutWord   (bytes, at + 202, last ? lastY : 3);
            WizardryScenarioBuilder::PutWord   (bytes, at + 204, 1);
        }

        return bytes;
    }


    TEST_METHOD (ARoomWithFiveCharactersCanNotBeJoined)
    {
        for (const char * name : { "TEST SCENARIO", "THE KNIGHT OF DIAMONDS", "THE LEGACY OF LLYLGAMYN" })
        {
            RosterEditSession  four;
            RosterEditSession  five;
            std::wstring       reason;

            Open (four, MakeWaiting (name, 4, 2, 3));
            Open (five, MakeWaiting (name, 5, 2, 3));

            Assert::AreEqual ((size_t) 6, five.GetEditCount());
            Assert::IsTrue   (four.CanJoinParty (kGandalf, 1, reason));
            Assert::IsFalse  (five.CanJoinParty (kGandalf, 1, reason));
            Assert::AreEqual (std::wstring (L"Five characters are already in this room."), reason);

            five.JoinParty (kGandalf, 1);
            Assert::IsFalse (five.GetEdit (kGandalf).IsChanged());

            five.ReturnToTown (5);
            Assert::IsTrue (five.CanJoinParty (kGandalf, 1, reason));
        }
    }


    //  Inspect looks through the whole room, but not past a wall.
    TEST_METHOD (TheRoomIsCountedAndNotOnlyTheSquare)
    {
        RosterEditSession  open;
        RosterEditSession  walled;
        std::vector<Byte>  bytes = MakeWaiting ("TEST SCENARIO", 5, 10, 10);
        size_t             maze  = WizardryScenarioBuilder::kMazeBlock * WizardryScenario::kBlockBytes;
        std::wstring       reason;

        Open (open, bytes);
        Assert::IsFalse  (open.CanJoinParty (kGandalf, 1, reason));
        Assert::AreEqual (std::wstring (L"Five characters are already in this room."), reason);

        //  Walls around (10, 10), on the sides of the squares next to it.
        WizardryScenarioBuilder::PutPacked (bytes, maze + 240, 6, 2, 9,  10, 1);
        WizardryScenarioBuilder::PutPacked (bytes, maze + 0,   6, 2, 11, 10, 1);
        WizardryScenarioBuilder::PutPacked (bytes, maze + 360, 6, 2, 10, 9,  1);
        WizardryScenarioBuilder::PutPacked (bytes, maze + 120, 6, 2, 10, 11, 1);

        Open (walled, bytes);
        Assert::IsTrue (walled.CanJoinParty (kGandalf, 1, reason));
    }


    TEST_METHOD (AnUnusedSlotIsNotListed)
    {
        RosterEditSession  session;
        std::vector<Byte>  bytes = MakeScenario();

        WizardryScenarioBuilder::PutString (bytes, GetRecordAt (3), "UNSET");
        Open (session, bytes);

        Assert::AreEqual ((size_t) 3, session.GetEditCount());
        Assert::IsTrue   (session.GetLost() == std::vector<size_t> { kDeleted });
    }


    //  DELETED, no longer Lost, and ARTHUR are out on two squares.
    TEST_METHOD (EachSquareIsAPartyToJoin)
    {
        RosterEditSession                         session;
        std::vector<Byte>                         bytes  = MakeScenario();
        std::vector<RosterEditSession::OutParty>  parties;
        Paragraph                                 map;
        std::wstring                              noMap;

        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kDeleted) + 40, 0);
        PutOut (bytes, kDeleted, 5, 6, 1);
        PutOut (bytes, kArthur,  2, 3, 1);
        Open (session, bytes);

        parties = session.GetOutParties (kGandalf);

        Assert::AreEqual ((size_t) 2, parties.size());
        Assert::IsTrue   (parties[0].members == std::vector<size_t> { kArthur });
        Assert::AreEqual (std::wstring (L"ARTHUR"),                   parties[0].names);
        Assert::AreEqual (std::wstring (L"Level 1, 2 east, 3 north"), parties[0].location);
        Assert::IsTrue   (parties[0].canJoin);
        Assert::AreEqual (std::wstring (L"Level 1, 5 east, 6 north"), parties[1].location);

        Assert::IsTrue   (session.MakePartyMap (kArthur, map, noMap));
        Assert::IsTrue   (noMap.empty());
        Assert::IsTrue   (map.pingX > 0 && map.pingX < map.width / 5, L"the third square from the west");
        Assert::IsTrue   (map.canZoom);
        Assert::AreEqual (std::wstring (L"The party: ARTHUR"), map.tips[(size_t) (19 - 3) * 20 + 2].lines[1].second);
        Assert::AreEqual (std::wstring (L"6 north"),           map.tips[(size_t) (19 - 6) * 20 + 5].lines[0].second.substr (8), L"the other party's square");
        Assert::AreEqual ((size_t) 7, session.MakeMapLegend().runs.size());
        Assert::AreEqual (std::wstring (L"The party   "),      session.MakeMapLegend().runs[0].text);

        session.JoinParty (kGandalf, kArthur);
        parties = session.GetOutParties (kDeleted);

        Assert::AreEqual ((size_t) 1, parties.size());
        Assert::AreEqual (std::wstring (L"GANDALF, ARTHUR"), parties[0].names);
        Assert::IsTrue   (session.MakePartyMap (kArthur, map, noMap));
        Assert::AreEqual (std::wstring (L"The party: GANDALF, ARTHUR"), map.tips[(size_t) (19 - 3) * 20 + 2].lines[1].second);
    }


    TEST_METHOD (APartyThatCanNotBeJoinedHasItsReason)
    {
        RosterEditSession                         session;
        std::vector<Byte>                         bytes  = MakeScenario();
        std::vector<RosterEditSession::OutParty>  parties;
        Paragraph                                 map;
        std::wstring                              noMap;

        PutOut (bytes, kArthur, 0, 0, 0xFFFF);
        Open (session, bytes);

        parties = session.GetOutParties (kGandalf);

        Assert::AreEqual ((size_t) 1, parties.size());
        Assert::IsFalse  (parties[0].canJoin);
        Assert::AreEqual (std::wstring (L"Unreachable"),                            parties[0].location);
        Assert::AreEqual (std::wstring (L"This party is unreachable in the game."), parties[0].reason);
        Assert::IsFalse  (session.MakePartyMap (kArthur, map, noMap));
        Assert::AreEqual (std::wstring (L"No map: no square is saved for this party."), noMap);
    }


    TEST_METHOD (TheJoinNoteMatchesTheGame)
    {
        RosterEditSession  first;
        RosterEditSession  second;
        RosterEditSession  third;
        RosterEditSession  fifth;

        Open (first,  MakeScenario());
        Open (second, MakeScenario ("THE KNIGHT OF DIAMONDS"));
        Open (third,  MakeScenario ("THE LEGACY OF LLYLGAMYN"));
        Open (fifth,  MakePlayer(), L"PLAYER.DATA");

        Assert::AreEqual (std::wstring (L"The next party to reach the square picks up the character."), first.GetJoinNote());
        Assert::AreEqual (first.GetJoinNote(), second.GetJoinNote());
        Assert::AreEqual (first.GetJoinNote(), third.GetJoinNote());
        Assert::AreEqual (std::wstring (L"The character is in the party."), fifth.GetJoinNote());
    }


    struct FixedRandom : IWizardryRandom
    {
        int  Next (int) override { return 0; }
    };


    static std::vector<Byte> MakePlayer()
    {
        std::vector<Byte>  bytes (246, 0);

        WizardryScenarioBuilder::PutString (bytes, 0,   "ALPHA");
        WizardryScenarioBuilder::PutWord   (bytes, 100, 3);
        WizardryScenarioBuilder::PutWord   (bytes, 104, 12);

        return bytes;
    }


    //  Wizardry V's needs the disk's DRAGON.DATA.
    TEST_METHOD (TheLevelDialogIsOfferedWithAnExperienceTable)
    {
        RosterEditSession  scenario;
        RosterEditSession  player;
        std::wstring       reason;

        Open (scenario, MakeScenario());
        Open (player,   MakePlayer(), L"PLAYER.DATA");

        Assert::IsTrue   (scenario.CanChangeLevel (reason));
        Assert::IsTrue   (reason.empty());
        Assert::IsFalse  (player.CanChangeLevel (reason));
        Assert::AreEqual (std::wstring (L"The scenario has no experience table."), reason);

        AssertSucceeded (player.Open (MakePlayer(), L"PLAYER.DATA", WizardryVolumeBuilder::MakeDisk()));

        Assert::IsTrue   (player.CanChangeLevel (reason));
        Assert::IsTrue   (reason.empty());
        Assert::AreEqual ((uint64_t) 800, player.GetExperienceTable().entries[0][1]);
    }


    //  GANDALF, a level 13 Mage, taken to level 14 by a table whose levels
    //  each need 1,000 more.
    TEST_METHOD (ALevelPlanIsWrittenIntoTheEdit)
    {
        RosterEditSession                    session;
        WizardryLevelPlanner                 planner;
        FixedRandom                          random;
        WizardryLevelRules::ExperienceTable  table;
        std::vector<Byte>                    before = MakeScenario();
        std::vector<Byte>                    after;

        for (int kind = 0; kind < WizardryLevelRules::kClassCount; kind++)
        {
            for (int entry = 0; entry <= WizardryLevelRules::kTableLevels; entry++)
            {
                table.entries[kind][entry] = (uint64_t) (entry == 0 ? 1 : entry) * 1'000;
            }
        }

        Open (session, before);
        planner.Init (session.GetGame(), session.GetEdit (kGandalf).edited, table, random);
        planner.SetLevel (14);
        session.ApplyLevelPlan (kGandalf, planner);

        Assert::AreEqual (14, session.GetEdit (kGandalf).edited.level);
        Assert::AreEqual (14, session.GetEdit (kGandalf).edited.maxLevel);
        Assert::AreEqual ((uint64_t) 13'000, session.GetEdit (kGandalf).edited.experience);
        Assert::AreEqual (53, session.GetEdit (kGandalf).edited.hpMost);
        Assert::IsTrue   (session.GetEdit (kGandalf).edited.IsSpellKnown (21));
        Assert::IsTrue   (session.CanCommit());

        after = session.BuildBytes();

        Assert::AreEqual (14, WizardryScenario::ReadWord (after, GetRecordAt (kGandalf) + 132));
        Assert::AreEqual (53, WizardryScenario::ReadWord (after, GetRecordAt (kGandalf) + 136));
        Assert::AreEqual (9,  WizardryScenario::ReadWord (after, GetRecordAt (kGandalf) + 146));
        Assert::AreEqual ((int) before.size(), (int) after.size());
    }


    //  GANDALF, a level 13 Mage, with HALITO and MOGREF known and 2 points
    //  left in spell level 1.
    static std::vector<Byte> MakeCaster()
    {
        std::vector<Byte>  bytes = MakeScenario();

        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kGandalf) + 138, (1 << 1) | (1 << 2));
        WizardryScenarioBuilder::PutWord (bytes, GetRecordAt (kGandalf) + 146, 2);

        return bytes;
    }


    TEST_METHOD (TheKnownSpellsAreTheRecords)
    {
        RosterEditSession  session;

        Open (session, MakeCaster());

        Assert::IsTrue   (session.GetKnownSpells (kGandalf) == std::vector<int> { 1, 2 });
        Assert::IsTrue   (session.GetKnownSpells (kArthur).empty());
    }


    TEST_METHOD (ASpellBookCheckSetsTheSpellPoints)
    {
        RosterEditSession  session;
        std::vector<int>   points;

        Open (session, MakeCaster());
        session.SetSpellKnown (kGandalf, 22, true);
        session.SetSpellKnown (kGandalf, 2,  false);

        Assert::IsTrue   (session.GetKnownSpells (kGandalf) == std::vector<int> { 1, 22 });
        points.assign (std::begin (session.GetEdit (kGandalf).edited.mageSp), std::end (session.GetEdit (kGandalf).edited.mageSp));
        Assert::IsTrue   (points == std::vector<int> { 9, 9, 9, 7, 5, 3, 1 });
        Assert::AreEqual (1, session.GetEdit (kGandalf).edited.priestSp[0]);
        Assert::IsTrue   (session.CanCommit());
    }


    TEST_METHOD (SwingsAndAbilitiesFollowTheClassAndLevel)
    {
        RosterEditSession  session;
        RosterEditSession  player;

        Open (session, MakeScenario());
        Open (player,  MakePlayer(), L"PLAYER.DATA");

        Assert::AreEqual (1, session.GetSwings (kGandalf));
        Assert::AreEqual (std::wstring (L"To-hit bonus: +2"), session.GetAbilities (kGandalf)[0]);
        Assert::AreEqual (1, player.GetSwings (0));
        Assert::AreEqual (std::wstring (L"Disarm a trap on maze level 1: 2%. Reduced by 1% for each level below."), player.GetAbilities (0)[1]);
        Assert::IsTrue   (player.GetKnownSpells (0).empty());

        player.SetSpellKnown (0, 32, true);

        Assert::IsTrue   (player.GetKnownSpells (0) == std::vector<int> { 32 });
    }


    static constexpr size_t  kPlayerBytes = 246;


    //  Three Wizardry V records with 0xEE in every byte the editor doesn't
    //  decode: OUT1 and OUT2 on level 2, in block 5 at 1 east and 2 north,
    //  OUT2 after a quick save, and TOWN, with every location byte 0.
    static std::vector<Byte> MakePlayerParty()
    {
        std::vector<Byte>  bytes (3 * kPlayerBytes, (Byte) 0xEE);
        const char       * names[] = { "OUT1", "OUT2", "TOWN" };

        for (size_t i = 0; i < 3; i++)
        {
            size_t  at = i * kPlayerBytes;

            std::fill (bytes.begin() + at, bytes.begin() + at + 130, (Byte) 0);
            WizardryScenarioBuilder::PutString (bytes, at,       names[i]);
            WizardryScenarioBuilder::PutWord   (bytes, at + 36,  WizardryCharacter::kAlignGood);
            WizardryScenarioBuilder::PutWord   (bytes, at + 38,  i == 1 ? 1 : 0);
            WizardryScenarioBuilder::PutWord   (bytes, at + 42,  20 * 52);
            WizardryScenarioBuilder::PutWord   (bytes, at + 44,  10 | (10 << 5) | (10 << 10));
            WizardryScenarioBuilder::PutWord   (bytes, at + 46,  10 | (10 << 5) | (10 << 10));
            WizardryScenarioBuilder::PutWord   (bytes, at + 100, 3);
            WizardryScenarioBuilder::PutWord   (bytes, at + 104, 12);
            WizardryScenarioBuilder::PutWord   (bytes, at + 170, i == 2 ? 0 : 1 | (2 << 3) | (5 << 6) | (2 << 10));

            for (size_t k = 206; k < 230; k++)
            {
                bytes[at + k] = (Byte) (i == 2 ? 0 : k);
            }
        }

        return bytes;
    }


    TEST_METHOD (Wizardry5sReturnToTownClearsTheLocation)
    {
        RosterEditSession  session;
        std::vector<Byte>  expected = MakePlayerParty();

        Open (session, expected, L"PLAYER.DATA");

        Assert::AreEqual (std::wstring (L"Level 2"), session.DescribeLocation (1), L"without the level's disk side");
        Assert::IsTrue   (session.CanReturnToTown (1));
        Assert::IsFalse  (session.CanReturnToTown (2));

        session.ReturnToTown (1);

        WizardryScenarioBuilder::PutWord (expected, kPlayerBytes + 38,  0);
        WizardryScenarioBuilder::PutWord (expected, kPlayerBytes + 170, 0);

        Assert::AreEqual (std::wstring (L"In town"), session.DescribeLocation (1));
        Assert::IsTrue   (session.CanCommit());
        Assert::IsTrue   (session.BuildBytes() == expected);
    }


    TEST_METHOD (Wizardry5sJoinPartyCopiesTheLocationAndCounters)
    {
        RosterEditSession  session;
        std::vector<Byte>  expected = MakePlayerParty();
        std::wstring       reason;

        Open (session, expected, L"PLAYER.DATA");

        Assert::IsTrue (session.GetOutMembers() == std::vector<size_t> { 0, 1 });
        Assert::IsTrue (session.CanJoinAnyParty (2));
        Assert::IsTrue (session.CanJoinParty (2, 1, reason));

        session.JoinParty (2, 1);

        std::copy_n (expected.begin() + kPlayerBytes + 170, 2,  expected.begin() + 2 * kPlayerBytes + 170);
        std::copy_n (expected.begin() + kPlayerBytes + 206, 24, expected.begin() + 2 * kPlayerBytes + 206);

        Assert::AreEqual (std::wstring (L"Level 2"), session.DescribeLocation (2));
        Assert::IsTrue   (session.BuildBytes() == expected);
        Assert::AreEqual (std::wstring (L"The character is in the party."), session.GetJoinNote());
    }


    //  The party's square is block 5's at (1, 2), which is (137, 138) with
    //  level 1's origins.
    TEST_METHOD (Wizardry5sPartyMapIsFromTheLevelsDiskSide)
    {
        RosterEditSession                         session;
        std::vector<std::vector<Byte>>            sides { WizardryMazeBuilder::MakeSide (1) };
        std::vector<RosterEditSession::OutParty>  parties;
        Paragraph                                 map;
        std::wstring                              noMap;

        Open (session, MakePlayerParty(), L"PLAYER.DATA");
        session.SetMazeSides (sides);

        Assert::IsFalse  (session.MakePartyMap (0, map, noMap));
        Assert::AreEqual (std::wstring (L"No map: the disk side for this level isn't in this folder."), noMap);
        Assert::IsTrue   (map.picture.empty());

        sides.push_back (WizardryMazeBuilder::MakeSide (2));
        WizardryMazeBuilder::PutSpecial (sides.back(), 88, 1, 13, 0, 1, 0);
        session.SetMazeSides (sides);
        parties = session.GetOutParties (2);

        Assert::AreEqual ((size_t) 1, parties.size());
        Assert::AreEqual (std::wstring (L"OUT1, OUT2"),               parties[0].names);
        Assert::AreEqual (std::wstring (L"Level 2, 8 east, 9 north"), parties[0].location);
        Assert::IsTrue   (session.MakePartyMap (0, map, noMap));
        Assert::IsTrue   (map.pingX > 0 && map.width < map.height);
        Assert::IsTrue   (std::any_of (map.tips.begin(), map.tips.end(), [] (const PictureTip & tip) { return tip.lines.size() > 1 && tip.lines[1].second == L"The party: OUT1, OUT2"; }));
        Assert::IsTrue   (std::any_of (map.tips.begin(), map.tips.end(), [] (const PictureTip & tip) { return tip.lines.size() > 1 && tip.lines[1].second == L"Stairs"; }));
        Assert::AreEqual ((size_t) 6, session.MakeMapLegend().runs.size());
    }


    //  The word at 38 set with no maze level.
    TEST_METHOD (AWizardry5PartyInTownIsNotOut)
    {
        RosterEditSession  session;
        std::vector<Byte>  bytes = MakePlayerParty();

        WizardryScenarioBuilder::PutWord (bytes, 2 * kPlayerBytes + 38, 1);
        Open (session, bytes, L"PLAYER.DATA");

        Assert::IsFalse  (session.CanReturnToTown (2));
        Assert::AreEqual (std::wstring (L"In town"), session.DescribeLocation (2));
    }
};
