#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../FileTypes/WizardryScenarioBuilder.h"
#include "CassoExplorer/Model/RosterEditSession.h"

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
        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (1) + 200, 3);
        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (1) + 202, 4);
        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (1) + 204, 1);

        WizardryScenarioBuilder::PutString (bytes, GetRecordAt (2) + 0,  "ARTHUR");
        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (2) + 36, 6);
        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (2) + 42, 3);

        WizardryScenarioBuilder::PutWord   (bytes, GetRecordAt (3) + 40, 7);

        return bytes;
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
};
