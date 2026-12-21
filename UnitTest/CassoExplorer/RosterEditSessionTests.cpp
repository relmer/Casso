#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../FileTypes/WizardryScenarioBuilder.h"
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

    TEST_METHOD (AnOutOfRangeLevelIsInvalid)
    {
        RosterEditSession  session;

        Open (session, MakeScenario());

        session.SetNumber (kGandalf, RosterField::Level, -1, L"0");
        Assert::IsTrue (HasProblem (session.GetEdit (kGandalf), RosterField::Level));

        session.SetNumber (kGandalf, RosterField::Level, -1, L"10000");
        Assert::IsTrue  (HasProblem (session.GetEdit (kGandalf), RosterField::Level));
        Assert::IsFalse (session.CanCommit());

        session.SetNumber (kGandalf, RosterField::Level, -1, L"9999");
        Assert::IsFalse (HasProblem (session.GetEdit (kGandalf), RosterField::Level));
        Assert::IsTrue  (session.CanCommit());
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


    TEST_METHOD (ALevelRaisesTheHighestLevel)
    {
        RosterEditSession  session;

        Open (session, MakeScenario());

        session.SetNumber (kGandalf, RosterField::Level, -1, L"20");
        Assert::AreEqual (20, session.GetEdit (kGandalf).edited.maxLevel);

        session.SetNumber (kGandalf, RosterField::Level, -1, L"5");
        Assert::AreEqual (13, session.GetEdit (kGandalf).edited.maxLevel);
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


    TEST_METHOD (AnAlignmentTheClassDoesNotAllowIsInvalid)
    {
        RosterEditSession  session;

        Open (session, MakeScenario());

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
        Assert::IsFalse  (edit.edited.IsOut());
        Assert::AreEqual (1, edit.edited.hpLeft);
        Assert::IsTrue   (edit.lost);
        Assert::IsTrue   (session.CanCommit());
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

        session.SetStatus (kGandalf, WizardryCharacter::kStatusLost);
        Assert::IsTrue (HasProblem (session.GetEdit (kGandalf), RosterField::Status));
    }


    TEST_METHOD (ReturnToTownClearsTheLocation)
    {
        RosterEditSession  session;
        std::vector<Byte>  bytes = MakeScenario();

        PutOut (bytes, 2, 2, 3, 1);
        Open (session, bytes);

        Assert::IsTrue   (session.CanReturnToTown (kArthur));
        Assert::IsFalse  (session.CanReturnToTown (kGandalf));
        Assert::AreEqual (std::wstring (L"Out: level 1"), session.DescribeLocation (kArthur));

        session.ReturnToTown (kArthur);

        Assert::IsFalse  (session.GetEdit (kArthur).edited.IsOut());
        Assert::AreEqual (std::wstring (L"In town"), session.DescribeLocation (kArthur));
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


    TEST_METHOD (TheJoinNoteMatchesTheGame)
    {
        RosterEditSession  first;
        RosterEditSession  second;

        Open (first,  MakeScenario());
        Open (second, MakeScenario ("THE KNIGHT OF DIAMONDS"));

        Assert::IsTrue (first.GetJoinNote().find (L"next party") != std::wstring::npos);
        Assert::IsTrue (second.GetJoinNote().find (L"restarts") != std::wstring::npos);
    }


    TEST_METHOD (TheEditIsBlockedOffAWritableImage)
    {
        Assert::AreEqual (std::wstring (L"Characters can be edited only on a disk image."), RosterEditSession::GetEditBlockReason (false, false, false, 3));
        Assert::AreEqual (std::wstring (L"Characters can be edited only on a disk image."), RosterEditSession::GetEditBlockReason (true,  false, true,  3));
        Assert::AreEqual (std::wstring (L"The disk is write-protected."),                    RosterEditSession::GetEditBlockReason (true,  true,  false, 3));
        Assert::AreEqual (std::wstring (L"The disk has no characters."),                     RosterEditSession::GetEditBlockReason (true,  false, false, 0));
        Assert::IsTrue   (RosterEditSession::GetEditBlockReason (true, false, false, 3).empty());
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


    TEST_METHOD (TheLevelDialogIsOfferedForWizardryIOnly)
    {
        RosterEditSession  scenario;
        RosterEditSession  player;
        std::wstring       reason;

        Open (scenario, MakeScenario());
        Open (player,   MakePlayer(), L"PLAYER.DATA");

        Assert::IsTrue  (scenario.CanChangeLevel (reason));
        Assert::IsTrue  (reason.empty());
        Assert::IsFalse (player.CanChangeLevel (reason));
        Assert::IsFalse (reason.empty());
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
        planner.Init (session.GetEdit (kGandalf).edited, table, random);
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


    TEST_METHOD (TheSpellPointsAreCurrentOverMost)
    {
        RosterEditSession  session;

        Open (session, MakeCaster());

        Assert::AreEqual (std::wstring (L"2/9   0/9   0/9   0/7   0/5   0/3   0/1"), session.GetSpellPointText (kGandalf, true));
        Assert::AreEqual (std::wstring (L"0/0   0/0   0/0   0/0   0/0   0/0   0/0"), session.GetSpellPointText (kGandalf, false));
        Assert::IsTrue   (session.GetKnownSpells (kGandalf) == std::vector<int> { 1, 2 });
        Assert::IsTrue   (session.GetKnownSpells (kArthur).empty());
    }


    TEST_METHOD (ASpellBookCheckSetsTheSpellPoints)
    {
        RosterEditSession  session;

        Open (session, MakeCaster());
        session.SetSpellKnown (kGandalf, 22, true);
        session.SetSpellKnown (kGandalf, 2,  false);

        Assert::IsTrue   (session.GetKnownSpells (kGandalf) == std::vector<int> { 1, 22 });
        Assert::AreEqual (std::wstring (L"9/9   9/9   9/9   7/7   5/5   3/3   1/1"), session.GetSpellPointText (kGandalf, true));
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
        Assert::IsTrue   (player.GetAbilities (0).empty());
        Assert::IsTrue   (player.GetSpellPointText (0, true).empty());
        Assert::IsTrue   (player.GetKnownSpells (0).empty());
    }
};
