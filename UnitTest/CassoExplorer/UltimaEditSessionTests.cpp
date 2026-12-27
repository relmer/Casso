#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../FileTypes/Ultima1981DiskBuilder.h"
#include "../FileTypes/Ultima1DiskBuilder.h"
#include "../FileTypes/Ultima2DiskBuilder.h"
#include "../FileTypes/Ultima3DiskBuilder.h"
#include "../FileTypes/Ultima4DiskBuilder.h"
#include "../FileTypes/Ultima5DiskBuilder.h"
#include "CassoExplorer/Model/UltimaEditSession.h"
#include "Machines/Apple2/Common/IUltimaGameTables.h"
#include "Machines/Apple2/Common/Ultima1981Save.h"
#include "Machines/Apple2/Common/Ultima2Save.h"
#include "Machines/Apple2/Common/Ultima3Save.h"
#include "Machines/Apple2/Common/Ultima4Save.h"
#include "Machines/Apple2/Common/Ultima5Items.h"
#include "Machines/Apple2/Common/Ultima5Save.h"
#include "Machines/Apple2/Common/UltimaGameTables.h"
#include "Machines/Apple2/Common/UltimaRules.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSessionTests
//
//  The disks built for each game's decoder, with small tables of fields made
//  here. The Ultima III disk has ROB and MANDI in the party, and LOKIL on the
//  roster. The write goes to a fake target.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UltimaEditSessionTests)
{
public:

    using Game     = UltimaSavedGame::Game;
    using Id       = UltimaField::Id;
    using Scope    = UltimaField::Scope;
    using Encoding = UltimaField::Encoding;
    using Kind     = UltimaEditSession::Entry::Kind;
    using Problem  = UltimaEntryEdit::Problem;

    static constexpr size_t  kParty        = 0;
    static constexpr size_t  kRob          = 1;
    static constexpr size_t  kMandi        = 2;
    static constexpr size_t  kLokil        = 3;

    static constexpr size_t  kRobAt        = Ultima3DiskBuilder::kMembersAt;
    static constexpr size_t  kLokilAt      = Ultima3DiskBuilder::kRosterAt + Ultima3DiskBuilder::kRecord;

    static constexpr size_t  kCardsAt      = 0x0E;
    static constexpr size_t  kStatusAt     = 0x11;
    static constexpr size_t  kStrengthAt   = 0x12;
    static constexpr size_t  kClassAt      = 0x17;
    static constexpr size_t  kHitPointsAt  = 0x1A;
    static constexpr size_t  kGoldAt       = 0x23;
    static constexpr size_t  kArmorAt      = 0x28;
    static constexpr size_t  kWeaponAt     = 0x30;


    struct FakeTables : IUltimaGameTables
    {
        std::map<Game, std::vector<UltimaField>>  tables;

        std::span<const UltimaField>  GetFields (Game game) const override
        {
            auto  found = tables.find (game);

            return found == tables.end() ? std::span<const UltimaField>() : std::span<const UltimaField> (found->second);
        }

        UltimaField & Get (Game game, Id id)
        {
            return *std::ranges::find (tables[game], id, &UltimaField::id);
        }
    };


    struct FakeTarget : IRosterWriteTarget
    {
        bool               isSame  = true;
        bool               fails   = false;
        int                writes  = 0;
        std::vector<Byte>  compared;
        std::vector<Byte>  written;

        bool  IsSameFile (std::span<const Byte> fileBytes) override
        {
            compared.assign (fileBytes.begin(), fileBytes.end());
            return isSame;
        }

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


    static UltimaField MakeField (Id id, size_t offset, Encoding encoding, int64_t least, int64_t most, int index = 0, Scope scope = Scope::Character)
    {
        UltimaField  field;

        field.id          = id;
        field.index       = index;
        field.scope       = scope;
        field.offset      = offset;
        field.encoding    = encoding;
        field.least       = least;
        field.most        = most;
        field.isConfirmed = true;

        return field;
    }


    static UltimaField MakeName (size_t offset, Encoding encoding, size_t textBytes, int64_t most)
    {
        UltimaField  field = MakeField (Id::Name, offset, encoding, 1, most);

        field.textBytes = textBytes;

        return field;
    }


    static UltimaField MakeFlag (Id id, size_t offset, int bit)
    {
        UltimaField  field = MakeField (id, offset, Encoding::Bit, 0, 1);

        field.bit = bit;

        return field;
    }


    static FakeTables MakeTables()
    {
        FakeTables  tables;

        tables.tables[Game::Ultima1981] = { MakeField (Id::HitPointsLeft, 0,                                                      Encoding::Float, 0, 9999),
                                            MakeField (Id::Food,          Ultima1981Save::kFoodAt,                                Encoding::Float, 0, 9999),
                                            MakeField (Id::Armor,         Ultima1981Save::kArmorAt + Ultima1981Save::kNumberBytes, Encoding::Float, 0, 99, 1) };

        tables.tables[Game::Ultima1]    = { MakeName  (0x4B, Encoding::Text, 14, 14),
                                            MakeField (Id::HitPointsLeft, 0x59, Encoding::Word, 0, 9999),
                                            MakeField (Id::Gold,          0x67, Encoding::Word, 0, 9999) };

        tables.tables[Game::Ultima2]    = { MakeField (Id::HitPointsLeft, 0x1F, Encoding::Bcd2, 0, 9999),
                                            MakeField (Id::Gold,          0x26, Encoding::Bcd2, 0, 9999) };

        tables.tables[Game::Ultima3]    = { MakeName  (0x00, Encoding::HighText, 14, 13),
                                            MakeField (Id::Status,         kStatusAt,       Encoding::Letter, 0, 0),
                                            MakeField (Id::Attribute,      kStrengthAt,     Encoding::Bcd1,   0, 75, 0),
                                            MakeField (Id::Attribute,      kStrengthAt + 1, Encoding::Bcd1,   0, 75, 1),
                                            MakeField (Id::HitPointsLeft,  kHitPointsAt,    Encoding::Bcd2,   0, 9999),
                                            MakeField (Id::HitPointsMost,  0x1C,            Encoding::Bcd2,   1, 2550),
                                            MakeField (Id::Experience,     0x1E,            Encoding::Bcd2,   0, 9999),
                                            MakeField (Id::MagicPoints,    0x19,            Encoding::Bcd1,   0, 99),
                                            MakeField (Id::Food,           0x20,            Encoding::Bcd2,   0, 9999),
                                            MakeField (Id::Gold,           kGoldAt,         Encoding::Bcd2,   0, 9999),
                                            MakeField (Id::Weapon,         kWeaponAt + 1,   Encoding::Bcd1,   0, 99, 1),
                                            MakeField (Id::EquippedWeapon, kWeaponAt,       Encoding::Index,  0, 15),
                                            MakeFlag  (Id::Card,           kCardsAt,        0),
                                            MakeFlag  (Id::Mark,           kCardsAt,        4) };

        tables.tables[Game::Ultima4]    = { MakeField (Id::Status,        0x12,  Encoding::Letter, 0, 0),
                                            MakeField (Id::HitPointsLeft, 0x18,  Encoding::Bcd2,   0, 9999),
                                            MakeField (Id::Food,          0x110, Encoding::Bcd2,   0, 9999, 0, Scope::Party),
                                            MakeField (Id::Gold,          0x113, Encoding::Bcd2,   0, 9999, 0, Scope::Party),
                                            MakeField (Id::Virtue,        0x100, Encoding::Bcd1,   1, 99,   0, Scope::Party) };

        tables.tables[Game::Ultima5]    = { MakeName  (0, Encoding::HighTextEnd, 8, 8),
                                            MakeField (Id::Status, 11, Encoding::Letter, 0, 0) };

        tables.Get (Game::Ultima3, Id::MagicPoints).isConfirmed = false;
        tables.Get (Game::Ultima3, Id::Weapon).label            = L"Dagger";

        for (UltimaField & field : tables.tables[Game::Ultima3])
        {
            if (field.id == Id::Attribute)
            {
                field.label = field.index == 0 ? L"Strength" : L"Dexterity";
            }
        }

        return tables;
    }


    static void Open (UltimaEditSession & session, const std::vector<Byte> & disk)
    {
        AssertSucceeded (session.Open (disk, L"player.dsk"));
    }


    static UltimaField GetField (const UltimaEditSession & session, size_t entry, Id id, int index = 0)
    {
        const UltimaFieldEdit  * edit = session.GetEdit (entry).Find (id, index);

        Assert::IsNotNull (edit);

        return edit->field;
    }


    static int64_t GetValue (const UltimaEditSession & session, size_t entry, Id id, int index = 0)
    {
        const UltimaFieldEdit  * edit = session.GetEdit (entry).Find (id, index);

        Assert::IsNotNull (edit);

        return edit->edited;
    }


    static void SetNumber (UltimaEditSession & session, size_t entry, Id id, const wchar_t * text, int index = 0)
    {
        session.SetNumber (entry, GetField (session, entry, id, index), text);
    }


    static void AssertValid (const UltimaEditSession & session, size_t entry)
    {
        Assert::IsTrue (session.Validate (entry).empty());
    }


    static void AssertProblem (const UltimaEditSession & session, size_t entry, Id id, const wchar_t * message, int index = 0)
    {
        std::vector<Problem>  problems = session.Validate (entry);

        Assert::AreEqual ((size_t) 1, problems.size());
        Assert::IsTrue   (problems[0].id == id);
        Assert::AreEqual (index, problems[0].index);
        Assert::AreEqual (std::wstring (message), problems[0].message);
        Assert::IsFalse  (session.CanCommit());
    }


    static std::vector<Byte> Build (const UltimaEditSession & session)
    {
        std::vector<Byte>  sectors;

        AssertSucceeded (session.BuildSectors (sectors));

        return sectors;
    }


    static void AssertEntry (const UltimaEditSession & session, size_t entry, Kind kind, const wchar_t * name)
    {
        Assert::IsTrue   (session.GetEntries()[entry].kind == kind);
        Assert::AreEqual (std::wstring (name), session.GetEntries()[entry].name);
    }


    TEST_METHOD (Ultima3ListsThePartyThenTheMembersThenTheOthers)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);

        Open (session, Ultima3DiskBuilder::MakeDisk());

        Assert::AreEqual ((size_t) 4, session.GetEntries().size());
        AssertEntry (session, kParty, Kind::Party,  L"");
        AssertEntry (session, kRob,   Kind::Member, L"ROB");
        AssertEntry (session, kMandi, Kind::Member, L"MANDI");
        AssertEntry (session, kLokil, Kind::Other,  L"LOKIL");
        Assert::IsFalse (session.CanCommit());
    }


    TEST_METHOD (Ultima4ListsTheCompanionsAfterTheMembers)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);

        Open (session, Ultima4DiskBuilder::MakeDisk (Ultima4DiskBuilder::MakeRoster(), 1));

        Assert::AreEqual ((size_t) 3, session.GetEntries().size());
        AssertEntry (session, 0, Kind::Party,  L"");
        AssertEntry (session, 1, Kind::Member, L"JAMES");
        AssertEntry (session, 2, Kind::Other,  L"MARIAH");
    }


    TEST_METHOD (Ultima5ListsAMemberInALaterSlotFirst)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);
        std::vector<Byte>  roster  = Ultima5DiskBuilder::MakeRoster();

        Ultima5DiskBuilder::PutCharacter (roster, 2, "JAANA", true, true, 'M');
        Open (session, Ultima5DiskBuilder::MakeDisk (roster));

        Assert::AreEqual ((size_t) 4, session.GetEntries().size());
        AssertEntry (session, 0, Kind::Party,  L"");
        AssertEntry (session, 1, Kind::Member, L"CASSO");
        AssertEntry (session, 2, Kind::Member, L"JAANA");
        AssertEntry (session, 3, Kind::Other,  L"IOLO");
        Assert::AreEqual (2, session.GetEntries()[2].slot);
    }


    TEST_METHOD (UltimaIAndIIHaveOneEntry)
    {
        FakeTables               tables   = MakeTables();
        const std::vector<Byte>  kDisks[] = { Ultima1981DiskBuilder::MakeDisk(), Ultima1DiskBuilder::MakeDisk (Ultima1DiskBuilder::MakeVars()), Ultima2DiskBuilder::MakeDisk() };

        for (const std::vector<Byte> & disk : kDisks)
        {
            UltimaEditSession  session (tables);

            Open (session, disk);

            Assert::AreEqual ((size_t) 1, session.GetEntries().size());
            Assert::IsTrue   (session.GetEntries()[0].kind == Kind::Other);
            Assert::IsFalse  (session.GetEntries()[0].name.empty());
            Assert::IsFalse  (session.GetFields (0).empty());
        }
    }


    TEST_METHOD (ADiskWithNoSavedGameDoesNotOpen)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);
        HRESULT            hr      = S_OK;

        Open (session, Ultima3DiskBuilder::MakeDisk());
        hr = session.Open (std::vector<Byte> (Ultima3Save::kImageBytes, 0), L"blank.dsk");

        Assert::IsTrue  (FAILED (hr));
        Assert::IsTrue  (session.GetEntries().empty());
        Assert::IsFalse (session.CanCommit());
    }


    TEST_METHOD (OnlyConfirmedFieldsAreListed)
    {
        FakeTables                tables  = MakeTables();
        UltimaEditSession         session (tables);
        std::vector<UltimaField>  fields;

        Open (session, Ultima3DiskBuilder::MakeDisk());
        fields = session.GetFields (kRob);

        Assert::AreEqual (tables.tables[Game::Ultima3].size() - 1, fields.size());
        Assert::IsTrue   (fields[0].id == Id::Name);
        Assert::IsTrue   (fields[1].id == Id::Status);
        Assert::IsTrue   (std::ranges::find (fields, Id::MagicPoints, &UltimaField::id) == fields.end());
        Assert::IsTrue   (session.GetFields (kParty).empty(), L"no field is the party's");
    }


    TEST_METHOD (AnUnconfirmedFieldIsNotSet)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);

        Open (session, Ultima3DiskBuilder::MakeDisk());
        session.SetNumber (kRob, tables.Get (Game::Ultima3, Id::MagicPoints), L"50");

        Assert::IsFalse (session.GetEdit (kRob).IsChanged());
        Assert::IsFalse (session.CanCommit());
    }


    TEST_METHOD (AFieldWithNoPlaceOnTheDiskIsNotListed)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);

        Open (session, Ultima1981DiskBuilder::MakeDisk());

        Assert::AreEqual ((size_t) 2, session.GetFields (0).size(), L"the disk has no array of armor");
        Assert::IsNull   (session.GetEdit (0).Find (Id::Armor, 1));
    }


    TEST_METHOD (AFieldPastTheEndOfTheRecordIsNotListed)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);

        tables.Get (Game::Ultima3, Id::Gold).offset = Ultima3DiskBuilder::kRecord - 1;
        Open (session, Ultima3DiskBuilder::MakeDisk());

        Assert::IsNull (session.GetEdit (kRob).Find (Id::Gold));
    }


    TEST_METHOD (ANameIsLettersDigitsAndSpaces)
    {
        constexpr const wchar_t  * kMessage = L"Use 1 to 13 letters, digits, or spaces.";
        FakeTables                 tables   = MakeTables();
        UltimaEditSession          session (tables);
        std::vector<Byte>          disk     = Ultima3DiskBuilder::MakeDisk();

        Open (session, disk);

        for (const wchar_t * name : { L"", L"ROB!", L"R\u00D6B", L"ABCDEFGHIJKLMN" })
        {
            session.SetName (kRob, name);
            AssertProblem (session, kRob, Id::Name, kMessage);
        }

        session.SetName (kRob, L"Rob the 2nd X");
        AssertValid (session, kRob);
        Assert::IsTrue (session.CanCommit());

        session.SetName (kRob, L"AL");
        std::fill_n (disk.begin() + kRobAt, 14, (Byte) 0);
        Ultima3DiskBuilder::PutName (disk, kRobAt, "AL");
        Assert::IsTrue (Build (session) == disk);
    }


    TEST_METHOD (ANameOnTheDiskIsValidAsItIs)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();

        Ultima3DiskBuilder::PutName (disk, kRobAt, "R*B");
        Open (session, disk);

        session.SetName (kRob, L"ROB");
        session.SetName (kRob, L"R*B");

        AssertValid (session, kRob);
        Assert::IsFalse (session.CanCommit());
    }


    TEST_METHOD (TheStatusChoicesAreTheGames)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  three  (tables);
        UltimaEditSession  four   (tables);
        UltimaEditSession  five   (tables);
        UltimaEditSession  two    (tables);

        Open (three, Ultima3DiskBuilder::MakeDisk());
        Open (four,  Ultima4DiskBuilder::MakeDisk());
        Open (five,  Ultima5DiskBuilder::MakeDisk());
        Open (two,   Ultima2DiskBuilder::MakeDisk());

        Assert::IsTrue (three.GetEdit (kRob).GetStatusChoices() == std::vector<wchar_t> { L'G', L'P', L'D', L'A' });
        Assert::IsTrue (four.GetEdit  (1).GetStatusChoices()    == std::vector<wchar_t> { L'G', L'P', L'S', L'D' });
        Assert::IsTrue (five.GetEdit  (1).GetStatusChoices()    == std::vector<wchar_t> { L'G', L'P', L'S', L'D', L'C' });
        Assert::IsTrue (two.GetEdit   (0).GetStatusChoices().empty());

        Assert::AreEqual (std::wstring (L"Good"),     three.GetStatusName (L'G'));
        Assert::AreEqual (std::wstring (L"Poisoned"), three.GetStatusName (L'P'));
        Assert::AreEqual (std::wstring (L"Dead"),     three.GetStatusName (L'D'));
        Assert::AreEqual (std::wstring (L"Ashes"),    three.GetStatusName (L'A'));
        Assert::AreEqual (std::wstring (L"Asleep"),   four.GetStatusName  (L'S'));
        Assert::AreEqual (std::wstring (L"Asleep"),   five.GetStatusName  (L'S'));
    }


    TEST_METHOD (AnUnrecognizedStatusIsAChoiceForThatCharacterOnly)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();

        disk[kRobAt + kStatusAt] = 'X' | 0x80;
        Open (session, disk);

        Assert::IsTrue (session.GetEdit (kRob).GetStatusChoices()   == std::vector<wchar_t> { L'G', L'P', L'D', L'A', L'X' });
        Assert::IsTrue (session.GetEdit (kMandi).GetStatusChoices() == std::vector<wchar_t> { L'G', L'P', L'D', L'A' });

        session.SetStatus (kRob, L'G');
        session.SetStatus (kRob, L'X');
        AssertValid (session, kRob);
        Assert::IsFalse (session.CanCommit());

        session.SetStatus (kMandi, L'X');
        AssertProblem (session, kMandi, Id::Status, L"");
    }


    TEST_METHOD (AStatusIsWrittenWithItsHighBit)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();

        Open (session, disk);
        session.SetStatus (kRob, L'P');

        disk[kRobAt + kStatusAt] = 'P' | 0x80;
        Assert::IsTrue (Build (session) == disk);
    }


    TEST_METHOD (AValueOutOfRangeIsInvalid)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);

        Open (session, Ultima3DiskBuilder::MakeDisk());

        SetNumber     (session, kRob, Id::Attribute, L"76", 1);
        AssertProblem (session, kRob, Id::Attribute, L"Enter the dexterity from 0 to 75.", 1);
        AssertValid   (session, kMandi);

        SetNumber     (session, kRob, Id::Attribute, L"75", 1);
        AssertValid   (session, kRob);
        Assert::IsTrue (session.CanCommit());
    }


    TEST_METHOD (EachFieldHasItsMessage)
    {
        struct Case
        {
            Id               id;
            int              index;
            const wchar_t  * text;
            const wchar_t  * message;
        };

        static constexpr Case  s_kCases[] =
        {
            { Id::HitPointsMost, 0, L"2551",  L"Enter the maximum hit points from 1 to 2,550." },
            { Id::Experience,    0, L"10000", L"Enter the experience from 0 to 9,999."         },
            { Id::MagicPoints,   0, L"100",   L"Enter the magic points from 0 to 99."          },
            { Id::Food,          0, L"10000", L"Enter food from 0 to 9,999."                   },
            { Id::Gold,          0, L"10000", L"Enter gold from 0 to 9,999."                   },
            { Id::Weapon,        1, L"100",   L"Dagger: enter a count from 0 to 99."           },
        };

        FakeTables         tables  = MakeTables();
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();

        tables.Get (Game::Ultima3, Id::MagicPoints).isConfirmed = true;

        for (const Case & test : s_kCases)
        {
            UltimaEditSession  session (tables);

            Open          (session, disk);
            SetNumber     (session, kRob, test.id, test.text, test.index);
            AssertProblem (session, kRob, test.id, test.message, test.index);
        }
    }


    TEST_METHOD (OtherGamesHaveTheirMessages)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  one    (tables);
        UltimaEditSession  two    (tables);
        UltimaEditSession  four   (tables);

        Open (one,  Ultima1DiskBuilder::MakeDisk (Ultima1DiskBuilder::MakeVars()));
        Open (two,  Ultima2DiskBuilder::MakeDisk());
        Open (four, Ultima4DiskBuilder::MakeDisk());

        SetNumber     (one, 0, Id::Gold, L"10000");
        AssertProblem (one, 0, Id::Gold, L"Enter coin from 0 to 9,999.");

        SetNumber     (two, 0, Id::HitPointsLeft, L"10000");
        AssertProblem (two, 0, Id::HitPointsLeft, L"Enter hit points from 0 to 9,999.");

        SetNumber     (two, 0, Id::HitPointsLeft, L"0");
        AssertValid   (two, 0);

        SetNumber     (four, kParty, Id::Virtue, L"0");
        AssertProblem (four, kParty, Id::Virtue, L"Enter each virtue from 1 to 99, or check Avatar.");
    }


    TEST_METHOD (TextThatIsNotANumberDoesNotChangeTheValue)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);

        Open (session, Ultima3DiskBuilder::MakeDisk());

        for (const wchar_t * text : { L"", L"12x", L"-5", L"1.5" })
        {
            SetNumber        (session, kRob, Id::Gold, text);
            AssertProblem    (session, kRob, Id::Gold, L"Enter a whole number.");
            Assert::AreEqual ((int64_t) 55, GetValue (session, kRob, Id::Gold));
            Assert::IsTrue   (session.GetEdit (kRob).IsChanged());
        }

        SetNumber   (session, kRob, Id::Gold, L"1,234");
        AssertValid (session, kRob);
        Assert::AreEqual ((int64_t) 1234, GetValue (session, kRob, Id::Gold));

        SetNumber     (session, kRob, Id::Gold, L"9999999999999999999");
        AssertProblem (session, kRob, Id::Gold, L"Enter gold from 0 to 9,999.");
    }


    TEST_METHOD (AValueOutOfRangeOnTheDiskIsValidUntilItIsAnother)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();

        disk[kRobAt + kStrengthAt] = 0x99;
        Open (session, disk);
        AssertValid (session, kRob);

        SetNumber     (session, kRob, Id::Attribute, L"98");
        AssertProblem (session, kRob, Id::Attribute, L"Enter the strength from 0 to 75.");

        SetNumber     (session, kRob, Id::Attribute, L"99");
        AssertValid   (session, kRob);

        SetNumber     (session, kRob, Id::Gold, L"56");
        Assert::IsTrue (session.CanCommit(), L"another field's edit isn't prevented");
    }


    TEST_METHOD (ALimitIsTheHighestValueSeenUntilTheCapIsConfirmed)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  seen   (tables);
        UltimaEditSession  capped (tables);
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();

        tables.Get (Game::Ultima3, Id::Gold).most = 812;
        Open (seen, disk);
        SetNumber     (seen, kRob, Id::Gold, L"812");
        AssertValid   (seen, kRob);
        SetNumber     (seen, kRob, Id::Gold, L"813");
        AssertProblem (seen, kRob, Id::Gold, L"Enter gold from 0 to 812.");

        tables.Get (Game::Ultima3, Id::Gold).most = 9999;
        Open (capped, disk);
        SetNumber     (capped, kRob, Id::Gold, L"813");
        AssertValid   (capped, kRob);
    }


    TEST_METHOD (ALimitIsNeverMoreThanTheFieldCanStore)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);

        tables.Get (Game::Ultima3, Id::Gold).most = 50000;
        Open (session, Ultima3DiskBuilder::MakeDisk());

        SetNumber     (session, kRob, Id::Gold, L"10000");
        AssertProblem (session, kRob, Id::Gold, L"Enter gold from 0 to 9,999.");
    }


    TEST_METHOD (DeadAndAshesSetTheHitPointsLeftTo0)
    {
        FakeTables         tables  = MakeTables();
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();

        for (wchar_t status : { L'D', L'A' })
        {
            UltimaEditSession  session (tables);

            Open (session, disk);
            session.SetStatus (kRob, status);

            Assert::IsTrue   (session.GetEdit (kRob).IsDead());
            Assert::AreEqual ((int64_t) 0, GetValue (session, kRob, Id::HitPointsLeft));
            AssertValid      (session, kRob);

            SetNumber        (session, kRob, Id::HitPointsLeft, L"50");
            Assert::AreEqual ((int64_t) 0, GetValue (session, kRob, Id::HitPointsLeft), L"a dead character's can't be edited");

            session.SetStatus (kRob, L'P');
            Assert::AreEqual ((int64_t) 1, GetValue (session, kRob, Id::HitPointsLeft));
            AssertValid      (session, kRob);
        }
    }


    TEST_METHOD (ADeadStatusReplacesTextThatIsNotANumber)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);

        Open (session, Ultima3DiskBuilder::MakeDisk());
        SetNumber (session, kRob, Id::HitPointsLeft, L"x");
        session.SetStatus (kRob, L'D');

        AssertValid    (session, kRob);
        Assert::IsTrue (session.CanCommit());
    }


    TEST_METHOD (ALivingStatusDoesNotChangeHitPointsAbove0)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();

        disk[kRobAt + kStatusAt] = 'D' | 0x80;
        Open (session, disk);
        AssertValid (session, kRob);

        session.SetStatus (kRob, L'G');

        Assert::AreEqual ((int64_t) 123, GetValue (session, kRob, Id::HitPointsLeft));
        AssertValid (session, kRob);
    }


    TEST_METHOD (AshesIsAStatusOfUltima3Only)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);
        std::vector<Byte>  roster  = Ultima4DiskBuilder::MakeRoster();

        roster[0x12] = 'A' | 0x80;
        Open (session, Ultima4DiskBuilder::MakeDisk (roster, 1));

        Assert::IsFalse (session.GetEdit (1).IsDead());

        session.SetStatus (1, L'D');
        Assert::IsTrue (session.GetEdit (1).IsDead());
        Assert::AreEqual ((int64_t) 0, GetValue (session, 1, Id::HitPointsLeft));
    }


    TEST_METHOD (HitPointsLeftAreFrom1ToTheMost)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);

        Open (session, Ultima3DiskBuilder::MakeDisk());

        SetNumber     (session, kRob, Id::HitPointsLeft, L"151");
        AssertProblem (session, kRob, Id::HitPointsLeft, L"Enter the hit points left from 1 to 150.");

        SetNumber     (session, kRob, Id::HitPointsLeft, L"0");
        AssertProblem (session, kRob, Id::HitPointsLeft, L"Enter the hit points left from 1 to 150.");

        SetNumber     (session, kRob, Id::HitPointsLeft, L"150");
        AssertValid   (session, kRob);
    }


    TEST_METHOD (ALowerMostMarksTheHitPointsLeft)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);

        Open (session, Ultima3DiskBuilder::MakeDisk());

        SetNumber     (session, kRob, Id::HitPointsMost, L"122");
        AssertProblem (session, kRob, Id::HitPointsLeft, L"Enter the hit points left from 1 to 122.");

        SetNumber     (session, kRob, Id::HitPointsMost, L"123");
        AssertValid   (session, kRob);
    }


    TEST_METHOD (ALivingCharacterWith0HitPointsOnTheDiskIsValid)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();

        disk[kRobAt + kHitPointsAt]     = 0;
        disk[kRobAt + kHitPointsAt + 1] = 0;
        Open (session, disk);
        AssertValid (session, kRob);

        session.SetStatus (kRob, L'P');
        AssertValid (session, kRob);
        Assert::AreEqual ((int64_t) 0, GetValue (session, kRob, Id::HitPointsLeft), L"the character wasn't dead");
    }


    TEST_METHOD (AWeaponPastTheListIsValidUntilItIsAnother)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();
        UltimaField        weapon;

        disk[kRobAt + kWeaponAt] = 200;
        Open (session, disk);
        weapon = GetField (session, kRob, Id::EquippedWeapon);
        AssertValid (session, kRob);

        session.SetEquipped (kRob, weapon, 201);
        AssertProblem (session, kRob, Id::EquippedWeapon, L"");

        session.SetEquipped (kRob, weapon, 200);
        AssertValid (session, kRob);
        Assert::IsFalse (session.CanCommit());

        session.SetEquipped (kRob, weapon, 3);
        disk[kRobAt + kWeaponAt] = 3;
        AssertValid (session, kRob);
        Assert::IsTrue (Build (session) == disk);
    }


    TEST_METHOD (FlagsInOneByteAreSetTogether)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();

        disk[kRobAt + kCardsAt] = 0x82;
        Open (session, disk);
        session.SetFlag (kRob, GetField (session, kRob, Id::Card), true);
        session.SetFlag (kRob, GetField (session, kRob, Id::Mark), true);

        disk[kRobAt + kCardsAt] = 0x93;
        Assert::IsTrue (session.CanCommit());
        Assert::IsTrue (Build (session) == disk);

        session.SetFlag (kRob, GetField (session, kRob, Id::Card), false);
        session.SetFlag (kRob, GetField (session, kRob, Id::Mark), false);
        Assert::IsFalse (session.CanCommit());
    }


    //  A flag that is a whole byte, as Ultima IV's horn is.
    TEST_METHOD (ASetFlagReturnsToTheValueOnTheDisk)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();
        UltimaField        horn;

        tables.tables[Game::Ultima3].push_back (MakeField (Id::Item, 0x3F, Encoding::Byte, 0, 1));
        disk[kRobAt + 0x3F] = 0x40;
        Open (session, disk);
        horn = GetField (session, kRob, Id::Item);

        session.SetFlag (kRob, horn, false);
        Assert::AreEqual ((int64_t) 0, GetValue (session, kRob, Id::Item));

        session.SetFlag (kRob, horn, true);
        Assert::AreEqual ((int64_t) 0x40, GetValue (session, kRob, Id::Item));
        Assert::IsFalse  (session.CanCommit());
    }


    TEST_METHOD (OnlyTheEditedFieldsAreWritten)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();

        Open (session, disk);
        Assert::IsTrue (Build (session) == disk, L"no edits");

        SetNumber (session, kRob,   Id::Gold,      L"1234");
        SetNumber (session, kLokil, Id::Attribute, L"7");

        disk[kRobAt   + kGoldAt]     = 0x12;
        disk[kRobAt   + kGoldAt + 1] = 0x34;
        disk[kLokilAt + kStrengthAt] = 0x07;

        Assert::IsTrue (Build (session) == disk);
    }


    TEST_METHOD (ThePartysFieldsAreWritten)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);
        std::vector<Byte>  roster  = Ultima4DiskBuilder::MakeRoster();
        std::vector<Byte>  disk    = Ultima4DiskBuilder::MakeDisk (roster, 2);

        Open (session, disk);
        SetNumber (session, kParty, Id::Food,          L"4321");
        SetNumber (session, 2,      Id::HitPointsLeft, L"299");

        roster[0x110] = 0x43;
        roster[0x111] = 0x21;
        roster[0x38]  = 0x02;
        roster[0x39]  = 0x99;

        Assert::IsTrue (Build (session) == Ultima4DiskBuilder::MakeDisk (roster, 2));
    }


    TEST_METHOD (AFractionIsWrittenOverOnlyWhenItsFieldIsEdited)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);
        std::vector<Byte>  disk    = Ultima1981DiskBuilder::MakeDisk();

        Open (session, disk);
        Assert::AreEqual ((int64_t) 96, GetValue (session, 0, Id::Food), L"96.5 on the disk");

        SetNumber (session, 0, Id::Food, L"96");
        Assert::IsFalse (session.CanCommit());

        SetNumber (session, 0, Id::Food, L"97");
        Assert::IsTrue  (session.CanCommit());
        Assert::IsFalse (Build (session) == disk);
    }


    TEST_METHOD (CommitWritesOnce)
    {
        FakeTables                   tables  = MakeTables();
        UltimaEditSession            session (tables);
        FakeTarget                   target;
        std::vector<Byte>            disk    = Ultima3DiskBuilder::MakeDisk();
        IRosterWriteTarget::Outcome  outcome;

        Open (session, disk);
        SetNumber (session, kRob,   Id::Gold, L"1");
        SetNumber (session, kMandi, Id::Gold, L"2");

        outcome = session.Commit (target);

        Assert::IsTrue   (outcome.succeeded);
        Assert::AreEqual (1, target.writes);
        Assert::IsTrue   (target.compared == disk);
        Assert::IsTrue   (target.written  == Build (session));
    }


    TEST_METHOD (AChangedDiskIsNotWritten)
    {
        FakeTables                   tables  = MakeTables();
        UltimaEditSession            session (tables);
        FakeTarget                   target;
        IRosterWriteTarget::Outcome  outcome;

        Open (session, Ultima3DiskBuilder::MakeDisk());
        SetNumber (session, kRob, Id::Gold, L"1");
        target.isSame = false;

        outcome = session.Commit (target);

        Assert::IsFalse  (outcome.succeeded);
        Assert::AreEqual (0, target.writes);
        Assert::AreEqual (std::wstring (L"player.dsk changed on the disk since the editor opened. Nothing was written."), outcome.message);
    }


    TEST_METHOD (AFailedWriteIsReported)
    {
        FakeTables                   tables  = MakeTables();
        UltimaEditSession            session (tables);
        FakeTarget                   target;
        IRosterWriteTarget::Outcome  outcome;

        Open (session, Ultima3DiskBuilder::MakeDisk());
        SetNumber (session, kRob, Id::Gold, L"1");
        target.fails = true;

        outcome = session.Commit (target);

        Assert::IsFalse  (outcome.succeeded);
        Assert::AreEqual (std::wstring (L"The disk is full.\n\nThe disk wasn't changed."), outcome.message);
    }


    TEST_METHOD (CommitWithNoValidChangeWritesNothing)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);
        FakeTarget         target;

        Open (session, Ultima3DiskBuilder::MakeDisk());
        Assert::IsFalse (session.Commit (target).succeeded);

        SetNumber (session, kRob,   Id::Gold, L"1");
        SetNumber (session, kMandi, Id::Gold, L"x");
        Assert::IsFalse  (session.CanCommit(), L"another character has an invalid field");
        Assert::IsFalse  (session.Commit (target).succeeded);
        Assert::AreEqual (0, target.writes);
    }


    TEST_METHOD (ACharacterHasItsNamesAndLevel)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);

        Open (session, Ultima3DiskBuilder::MakeDisk());

        Assert::AreEqual (std::wstring (L"Elf"),     session.GetEntries()[kRob].race);
        Assert::AreEqual (std::wstring (L"paladin"), session.GetEntries()[kRob].className);
        Assert::AreEqual (std::wstring (L"male"),    session.GetEntries()[kRob].sex);
        Assert::AreEqual (std::wstring (L"female"),  session.GetEntries()[kLokil].sex);
        Assert::AreEqual (1, *session.GetLevel (kRob));

        SetNumber        (session, kRob, Id::Experience, L"250");
        Assert::AreEqual (3, *session.GetLevel (kRob));

        session.SetName  (kRob, L"ROBIN");
        Assert::AreEqual (std::wstring (L"Robin"), session.GetName (kRob));
    }


    TEST_METHOD (TheEquipmentOnTheDiskIsAlwaysAChoice)
    {
        constexpr Byte     kStrange = 0x40;
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();

        disk[Ultima3DiskBuilder::kMembersAt + 0x30] = kStrange;
        Open (session, disk);

        auto  weapons = session.GetChoices (kRob, session.GetEdit (kRob).Find (Id::EquippedWeapon)->field);
        auto  armor   = session.GetChoices (kRob, session.GetEdit (kRob).Find (Id::EquippedArmor)->field);

        Assert::AreEqual (std::wstring (L"Hands"), weapons.front().second);
        Assert::AreEqual ((int) kStrange,          weapons.back().first);
        Assert::AreEqual ((size_t) 17,             weapons.size());
        Assert::AreEqual (std::wstring (L"Skin"),  armor.front().second);
        Assert::AreEqual ((size_t) 8,              armor.size());
    }


    TEST_METHOD (TextThatIsNotANumberIsStillTheFieldsText)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);

        Open (session, Ultima3DiskBuilder::MakeDisk());

        Assert::AreEqual (std::wstring (L"55"), session.GetNumberText (kRob, Id::Gold));

        SetNumber        (session, kRob, Id::Gold, L"5x");
        Assert::AreEqual (std::wstring (L"5x"), session.GetNumberText (kRob, Id::Gold));

        SetNumber        (session, kRob, Id::Gold, L"55");
        Assert::AreEqual (std::wstring (L"55"), session.GetNumberText (kRob, Id::Gold));
        Assert::IsFalse  (session.GetEdit (kRob).IsChanged());
    }


    TEST_METHOD (UndoReturnsOneCharacterToTheDisksValues)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);

        Open (session, Ultima3DiskBuilder::MakeDisk());

        session.SetName   (kRob, L"ROBIN");
        session.SetStatus (kRob, L'D');
        SetNumber         (session, kRob,   Id::Gold, L"x");
        SetNumber         (session, kMandi, Id::Gold, L"100");
        Assert::AreEqual  (2, session.CountChanged());

        session.UndoChanges (kRob);

        Assert::IsFalse  (session.GetEdit (kRob).IsChanged());
        Assert::AreEqual (std::wstring (L"ROB"), session.GetEdit (kRob).Find (Id::Name)->editedText);
        Assert::AreEqual ((int64_t) 123, GetValue (session, kRob, Id::HitPointsLeft));
        AssertValid      (session, kRob);
        Assert::AreEqual ((int64_t) 100, GetValue (session, kMandi, Id::Gold));
        Assert::AreEqual (1, session.CountChanged());
        Assert::IsTrue   (session.CanCommit());
    }


    TEST_METHOD (UndoReturnsThePartyToTheDisksValues)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);

        Open (session, Ultima4DiskBuilder::MakeDisk (Ultima4DiskBuilder::MakeRoster(), 1));

        SetNumber (session, kParty, Id::Food, L"77");
        SetNumber (session, kRob,   Id::HitPointsLeft, L"88");

        session.UndoChanges (kParty);

        Assert::IsFalse  (session.GetEdit (kParty).IsChanged());
        Assert::AreEqual ((int64_t) 88, GetValue (session, kRob, Id::HitPointsLeft));
        Assert::AreEqual (std::wstring (L"Discard changes to 1 character?"), session.GetDiscardQuestion());
    }


    TEST_METHOD (TheDiscardQuestionIsForThePartyAndTheCharacters)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);

        Assert::IsTrue   (session.GetDiscardQuestion().empty(), L"before a disk is open");

        Open (session, Ultima4DiskBuilder::MakeDisk (Ultima4DiskBuilder::MakeRoster(), 2));
        Assert::AreEqual (0, session.CountChanged());
        Assert::IsTrue   (session.GetDiscardQuestion().empty());

        SetNumber        (session, kParty, Id::Food, L"77");
        Assert::AreEqual (0, session.CountChanged(), L"the party isn't a character");
        Assert::AreEqual (std::wstring (L"Discard changes to the party?"), session.GetDiscardQuestion());

        SetNumber        (session, 1, Id::HitPointsLeft, L"88");
        Assert::AreEqual (std::wstring (L"Discard changes to the party and 1 character?"), session.GetDiscardQuestion());

        SetNumber        (session, 2, Id::HitPointsLeft, L"88");
        Assert::AreEqual (std::wstring (L"Discard changes to the party and 2 characters?"), session.GetDiscardQuestion());

        session.UndoChanges (kParty);
        Assert::AreEqual (std::wstring (L"Discard changes to 2 characters?"), session.GetDiscardQuestion());
    }


    TEST_METHOD (Ultima3sDeadPartyIsRevivedInOneWrite)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        FakeTarget         target;
        std::vector<Byte>  disk     = Ultima3DiskBuilder::MakeDisk();
        std::vector<Byte>  expected;

        for (size_t member = 0; member < 2; member++)
        {
            disk[kRobAt + member * Ultima3DiskBuilder::kRecord + kStatusAt]        = 'D' | 0x80;
            disk[kRobAt + member * Ultima3DiskBuilder::kRecord + kHitPointsAt]     = 0x00;
            disk[kRobAt + member * Ultima3DiskBuilder::kRecord + kHitPointsAt + 1] = 0x00;
        }

        expected = disk;

        for (size_t member = 0; member < 2; member++)
        {
            expected[kRobAt + member * Ultima3DiskBuilder::kRecord + kStatusAt]        = 'G' | 0x80;
            expected[kRobAt + member * Ultima3DiskBuilder::kRecord + kHitPointsAt]     = 0x01;
            expected[kRobAt + member * Ultima3DiskBuilder::kRecord + kHitPointsAt + 1] = 0x50;
        }

        Open (session, disk);

        for (size_t entry : { kRob, kMandi })
        {
            session.SetStatus (entry, L'G');
            SetNumber         (session, entry, Id::HitPointsLeft, L"150");
            AssertValid       (session, entry);
        }

        Assert::IsTrue   (session.Commit (target).succeeded);
        Assert::AreEqual (1, target.writes);
        Assert::IsTrue   (target.written == expected, L"only the party's records are written, and not the roster's");
    }


    TEST_METHOD (Ultima3sAttributesHaveTheLimitOfTheRace)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);

        Open (session, Ultima3DiskBuilder::MakeDisk());

        //  ROB is an elf, and MANDI is a dwarf.
        SetNumber     (session, kRob, Id::Attribute, L"99", 1);
        AssertValid   (session, kRob);
        SetNumber     (session, kRob, Id::Attribute, L"51", 3);
        AssertProblem (session, kRob, Id::Attribute, L"Enter the wisdom from 0 to 50.", 3);

        SetNumber     (session, kMandi, Id::Attribute, L"99", 0);
        AssertValid   (session, kMandi);
        SetNumber     (session, kMandi, Id::Attribute, L"76", 1);
        AssertProblem (session, kMandi, Id::Attribute, L"Enter the dexterity from 0 to 75.", 1);
    }


    TEST_METHOD (Ultima3sMagicPointsHaveTheLimitOfTheEditedAttributes)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);

        Open (session, Ultima3DiskBuilder::MakeDisk());

        //  MANDI is a cleric with a wisdom of 10 and 2 magic points.
        SetNumber     (session, kMandi, Id::MagicPoints, L"11");
        AssertProblem (session, kMandi, Id::MagicPoints, L"Enter the magic points from 0 to 10.");

        SetNumber     (session, kMandi, Id::Attribute, L"20", 3);
        AssertValid   (session, kMandi);
        Assert::AreEqual ((int64_t) 11, GetValue (session, kMandi, Id::MagicPoints));

        SetNumber     (session, kMandi, Id::MagicPoints, L"2");
        SetNumber     (session, kMandi, Id::Attribute, L"1", 3);
        AssertValid   (session, kMandi);
        Assert::AreEqual ((int64_t) 2, GetValue (session, kMandi, Id::MagicPoints), L"an edit of an attribute doesn't change the magic points");
    }


    TEST_METHOD (AClassWithNoMagicHasReadOnlyMagicPoints)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();

        disk[kRobAt + kClassAt] = 'F' | 0x80;
        Open (session, disk);

        Assert::IsTrue   (session.GetEdit (kRob).IsReadOnly (GetField (session, kRob, Id::MagicPoints)));
        Assert::IsFalse  (session.GetEdit (kMandi).IsReadOnly (GetField (session, kMandi, Id::MagicPoints)));

        SetNumber       (session, kMandi, Id::Attribute, L"0", 3);
        Assert::IsFalse (session.GetEdit (kMandi).IsReadOnly (GetField (session, kMandi, Id::MagicPoints)), L"a cleric has magic with any wisdom");

        SetNumber        (session, kRob, Id::MagicPoints, L"0");
        Assert::AreEqual ((int64_t) 2, GetValue (session, kRob, Id::MagicPoints), L"as on the disk");
        AssertValid      (session, kRob);
    }


    TEST_METHOD (AnEquippedItemNeedsACountOf1)
    {
        constexpr int      kBow      = 5;
        constexpr int      kLeather  = 2;
        constexpr int      kSword    = 6;
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        std::vector<Byte>  disk      = Ultima3DiskBuilder::MakeDisk();

        disk[kRobAt + kWeaponAt + kBow]    = 0x01;
        disk[kRobAt + kArmorAt + kLeather] = 0x01;
        Open (session, disk);

        SetNumber     (session, kRob, Id::Weapon, L"0", kBow);
        AssertProblem (session, kRob, Id::Weapon, L"Bow is equipped, so its count must be at least 1.", kBow);
        SetNumber     (session, kRob, Id::Weapon, L"1", kBow);
        AssertValid   (session, kRob);

        SetNumber     (session, kRob, Id::Armor, L"0", kLeather);
        AssertProblem (session, kRob, Id::Armor, L"Leather is equipped, so its count must be at least 1.", kLeather);
        session.SetEquipped (kRob, GetField (session, kRob, Id::EquippedArmor), 0);
        AssertValid   (session, kRob);

        session.SetEquipped (kRob, GetField (session, kRob, Id::EquippedWeapon), kSword);
        AssertValid   (session, kRob);
        SetNumber     (session, kRob, Id::Weapon, L"0", kSword);
        AssertProblem (session, kRob, Id::Weapon, L"Sword is equipped, so its count must be at least 1.", kSword);
        SetNumber     (session, kRob, Id::Weapon, L"2", kSword);
        AssertValid   (session, kRob);
    }


    TEST_METHOD (AnEquippedItemWithNoCountOnTheDiskIsValidAsItIs)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);

        Open (session, Ultima3DiskBuilder::MakeDisk());

        SetNumber   (session, kRob, Id::Gold, L"100");
        AssertValid (session, kRob);
        Assert::IsTrue (session.CanCommit());
    }


    TEST_METHOD (EquipmentTheClassCannotUseHasAWarning)
    {
        constexpr int              kMace  = 2;
        constexpr int              kAxe   = 4;
        constexpr int              kPlate = 4;
        UltimaGameTables           tables;
        UltimaEditSession          session (tables);
        std::vector<Byte>          disk    = Ultima3DiskBuilder::MakeDisk();
        std::vector<std::wstring>  warnings;

        disk[kRobAt + Ultima3DiskBuilder::kRecord + kWeaponAt] = (Byte) kMace;
        Open (session, disk);

        Assert::IsTrue (session.GetWarnings (kRob).empty());
        Assert::IsTrue (session.GetWarnings (kMandi).empty());

        SetNumber           (session, kMandi, Id::Weapon, L"1", kAxe);
        SetNumber           (session, kMandi, Id::Armor,  L"1", kPlate);
        session.SetEquipped (kMandi, GetField (session, kMandi, Id::EquippedWeapon), kAxe);
        session.SetEquipped (kMandi, GetField (session, kMandi, Id::EquippedArmor),  kPlate);
        warnings = session.GetWarnings (kMandi);

        Assert::AreEqual ((size_t) 2, warnings.size());
        Assert::AreEqual (std::wstring (L"The character's class can't use Axe in the game."),   warnings[0]);
        Assert::AreEqual (std::wstring (L"The character's class can't use Plate in the game."), warnings[1]);
        AssertValid      (session, kMandi);
        Assert::IsTrue   (session.CanCommit(), L"a warning doesn't prevent a write");
        Assert::IsTrue   (session.GetWarnings (kParty).empty());
    }


    //  JAMES in the party, and MARIAH not in it.
    static void OpenUltima4 (UltimaEditSession & session, Byte partySize = 1)
    {
        Open (session, Ultima4DiskBuilder::MakeDisk (Ultima4DiskBuilder::MakeRoster(), partySize));
    }


    TEST_METHOD (AnUltima4CompanionWhoHasntJoinedIsReadOnly)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        OpenUltima4 (session);

        AssertEntry     (session, 1, Kind::Member, L"JAMES");
        AssertEntry     (session, 2, Kind::Other,  L"MARIAH");
        Assert::IsFalse (session.GetEdit (1).IsLocked());
        Assert::IsTrue  (session.GetEdit (2).IsLocked());

        for (const UltimaField & field : session.GetEdit (2).GetFields())
        {
            Assert::IsTrue (session.GetEdit (2).IsReadOnly (field), field.label);
        }

        session.SetName   (2, L"KATRINA");
        session.SetStatus (2, L'D');
        session.SetChoice (2, GetField (session, 2, Id::EquippedWeapon), 5);
        SetNumber (session, 2, Id::Attribute, L"40");

        Assert::IsFalse (session.GetEdit (2).IsChanged());
    }


    TEST_METHOD (AnUltima4MembersLevelIsTheHundredsOfTheMostHitPoints)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        OpenUltima4 (session);

        Assert::AreEqual (3, *session.GetLevel (1));
        Assert::AreEqual (std::wstring (L"Bard"),   session.GetEntries()[1].className);
        Assert::AreEqual (std::wstring (L"male"),   session.GetEntries()[1].sex);
        Assert::AreEqual (std::wstring (L"female"), session.GetEntries()[2].sex);
        Assert::AreEqual ((int64_t) 16, session.GetEdit (1).GetMost (GetField (session, 1, Id::MagicPoints)), L"a bard's intelligence");
    }


    TEST_METHOD (AnUltima4VirtueIsANumberOrAvatar)
    {
        UltimaGameTables    tables;
        UltimaEditSession   session (tables);
        UltimaField         honesty;
        const wchar_t     * message = L"Enter each virtue from 1 to 99, or check Avatar.";



        OpenUltima4 (session);
        honesty = GetField (session, kParty, Id::Virtue);

        session.SetAvatar (kParty, honesty, true);
        Assert::AreEqual  ((int64_t) 0, GetValue (session, kParty, Id::Virtue));
        AssertValid       (session, kParty);

        session.SetAvatar (kParty, honesty, false);
        Assert::AreEqual  ((int64_t) 50, GetValue (session, kParty, Id::Virtue), L"the number on the disk");

        SetNumber     (session, kParty, Id::Virtue, L"0");
        AssertProblem (session, kParty, Id::Virtue, message);
        SetNumber     (session, kParty, Id::Virtue, L"");
        AssertProblem (session, kParty, Id::Virtue, message);
        SetNumber     (session, kParty, Id::Virtue, L"100");
        AssertProblem (session, kParty, Id::Virtue, message);
        SetNumber     (session, kParty, Id::Virtue, L"99");
        AssertValid   (session, kParty);
        Assert::IsTrue (session.CanCommit());
    }


    TEST_METHOD (AnUltima4VirtueCompleteOnTheDiskIs99WhenItsAvatarIsCleared)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        std::vector<Byte>  roster = Ultima4DiskBuilder::MakeRoster();



        roster[0x100] = 0;
        Open (session, Ultima4DiskBuilder::MakeDisk (roster, 1));

        AssertValid       (session, kParty);
        session.SetAvatar (kParty, GetField (session, kParty, Id::Virtue), false);
        Assert::AreEqual  ((int64_t) 99, GetValue (session, kParty, Id::Virtue));
    }


    TEST_METHOD (Ultima4HasAWarningForEachCombinationTheGameCantProduce)
    {
        UltimaGameTables     tables;
        UltimaEditSession    session (tables);
        const std::wstring   order   = L"The bell, book, and candle are used in that order in the game.";
        const std::wstring   rune    = L"The party is an Avatar in Honesty without its rune. The game can't produce this.";
        const std::wstring   members = L"In the game, a party can't have more members than the first character's level.";



        OpenUltima4 (session);
        Assert::IsTrue (session.GetWarnings (kParty).empty());

        session.SetAvatar (kParty, GetField (session, kParty, Id::Virtue), true);
        Assert::IsTrue    (session.GetWarnings (kParty) == std::vector<std::wstring> { rune });
        session.SetFlag   (kParty, GetField (session, kParty, Id::Rune), true);
        Assert::IsTrue    (session.GetWarnings (kParty).empty());

        session.SetChoice (kParty, GetField (session, kParty, Id::QuestItem, Ultima4Save::kCandle), 0x11);
        Assert::IsTrue    (session.GetWarnings (kParty) == std::vector<std::wstring> { order });
        session.SetChoice (kParty, GetField (session, kParty, Id::QuestItem, Ultima4Save::kBook), 0x22);
        Assert::IsTrue    (session.GetWarnings (kParty) == std::vector<std::wstring> { order });
        session.SetChoice (kParty, GetField (session, kParty, Id::QuestItem, Ultima4Save::kBell), 0x44);
        Assert::IsTrue    (session.GetWarnings (kParty).empty());
        Assert::IsTrue    (session.CanCommit());

        std::vector<Byte>  roster = Ultima4DiskBuilder::MakeRoster();
        roster[0x1A] = 0x01;
        Open (session, Ultima4DiskBuilder::MakeDisk (roster, 2));
        Assert::IsTrue (session.GetWarnings (kParty) == std::vector<std::wstring> { members });
    }


    TEST_METHOD (AnUltima4QuestItemHasThreeStates)
    {
        UltimaGameTables                           tables;
        UltimaEditSession                          session (tables);
        std::vector<std::pair<int, std::wstring>>  bell  = { { 0, L"None" }, { 0x04, L"In the party" }, { 0x44, L"Used" } };
        std::vector<std::pair<int, std::wstring>>  skull = { { 0, L"None" }, { 0x01, L"In the party" }, { 0xFF, L"Used" } };



        OpenUltima4 (session);

        Assert::IsTrue (session.GetChoices (kParty, GetField (session, kParty, Id::QuestItem, Ultima4Save::kBell))  == bell);
        Assert::IsTrue (session.GetChoices (kParty, GetField (session, kParty, Id::QuestItem, Ultima4Save::kSkull)) == skull);
    }


    TEST_METHOD (AnUltima4EquippedItemCanHaveACountOf0)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        OpenUltima4 (session);

        session.SetChoice (1, GetField (session, 1, Id::EquippedWeapon), 15);
        Assert::AreEqual  ((int64_t) 0, GetValue (session, kParty, Id::Weapon, 15));
        AssertValid       (session, 1);
        AssertValid       (session, kParty);
        Assert::IsTrue    (session.CanCommit());
    }


    TEST_METHOD (Ultima1sLevelFollowsTheEditedExperience)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        Open (session, Ultima1DiskBuilder::MakeDisk (Ultima1DiskBuilder::MakeVars()));

        Assert::IsFalse  (session.HasParty());
        Assert::AreEqual ((size_t) 1, session.GetEntries().size());
        Assert::AreEqual (std::wstring (L"Dwarf"), session.GetEntries()[0].race);
        Assert::AreEqual (std::wstring (L"Thief"), session.GetEntries()[0].className);
        Assert::AreEqual (1, *session.GetLevel (0));
        session.SetNumber (0, GetField (session, 0, Id::Experience), L"4000");
        Assert::AreEqual (5, *session.GetLevel (0));
        session.SetNumber (0, GetField (session, 0, Id::Experience), L"10000");
        Assert::AreEqual ((size_t) 1, session.Validate (0).size());
        Assert::AreEqual (std::wstring (L"Enter the experience from 0 to 9,999."), session.Validate (0)[0].message);
    }


    TEST_METHOD (AnUltima1EquippedItemNeedsACountOf1)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        Open (session, Ultima1DiskBuilder::MakeDisk (Ultima1DiskBuilder::MakeVars()));
        session.SetNumber (0, GetField (session, 0, Id::Weapon, 1), L"0");

        Assert::AreEqual ((size_t) 1, session.Validate (0).size());
        Assert::AreEqual (std::wstring (L"Dagger is equipped, so its count must be at least 1."), session.Validate (0)[0].message);
        session.RemoveEmptyEquipment (0, GetField (session, 0, Id::Weapon, 1));
        Assert::AreEqual ((int64_t) 0, GetValue (session, 0, Id::EquippedWeapon));
        Assert::IsTrue   (session.CanCommit());
    }


    TEST_METHOD (AnUltima1ReadiedSpellDoesNotChangeItsCount)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        UltimaField        spell;



        Open (session, Ultima1DiskBuilder::MakeDisk (Ultima1DiskBuilder::MakeVars()));
        spell = GetField (session, 0, Id::ReadiedSpell);

        Assert::AreEqual ((size_t) 11, session.GetChoices (0, spell).size());
        Assert::AreEqual (std::wstring (L"Prayer"), session.GetChoices (0, spell)[0].second);
        session.SetChoice (0, spell, 1);
        Assert::AreEqual ((int64_t) 1, GetValue (session, 0, Id::ReadiedSpell));
        Assert::AreEqual ((int64_t) 0, GetValue (session, 0, Id::Spell, 1));
        Assert::IsTrue   (session.CanCommit());
    }


    TEST_METHOD (Ultima1sPlaceAndVehiclesAreReadOnly)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        Open (session, Ultima1DiskBuilder::MakeDisk (Ultima1DiskBuilder::MakeVars()));

        Assert::IsTrue   (session.GetLocationText (0).ends_with (L", column 39, row 33, on foot"));
        Assert::AreEqual (std::wstring (L"Horse (1)"), session.GetVehiclesText (0));
        session.SetNumber (0, GetField (session, 0, Id::Vehicle, 1), L"5");
        session.SetNumber (0, GetField (session, 0, Id::Column),     L"5");
        Assert::IsFalse  (session.CanCommit());
    }


    TEST_METHOD (Ultima1981sLevelFollowsTheTimeAndNotTheExperience)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        Open (session, Ultima1981DiskBuilder::MakeFullDisk());

        Assert::AreEqual (std::wstring (L"Dwarf"), session.GetEntries()[0].race);
        Assert::AreEqual (std::wstring (L"Thief"), session.GetEntries()[0].className);
        Assert::AreEqual (3, *session.GetLevel (0));
        session.SetNumber (0, GetField (session, 0, Id::Experience), L"99999");
        session.SetNumber (0, GetField (session, 0, Id::Time),       L"9000");
        Assert::AreEqual (3, *session.GetLevel (0));
        Assert::IsTrue   (session.CanCommit());
        session.SetNumber (0, GetField (session, 0, Id::Experience), L"100000");
        Assert::AreEqual (std::wstring (L"Enter the experience from 0 to 99,999."), session.Validate (0)[0].message);
        Assert::AreEqual (std::wstring (L"The Lands of the Feudal Lords, column 40, row 34, frigate"), session.GetLocationText (0));
        Assert::IsTrue   (session.GetVehiclesText (0).empty());
    }


    TEST_METHOD (AnUltima1981GoldEditHasNoEffectOnTheFoodsFraction)
    {
        UltimaGameTables     tables;
        UltimaEditSession    session (tables);
        std::vector<Byte>    disk    = Ultima1981DiskBuilder::MakeFullDisk();
        std::vector<Byte>    sectors;
        std::vector<size_t>  places;
        std::vector<size_t>  changed;



        Open (session, disk);
        session.SetNumber (0, GetField (session, 0, Id::Gold), L"99999");
        AssertSucceeded   (session.BuildSectors (sectors));
        Assert::IsTrue    (Ultima1981Save::TryFindRecord (disk, places));

        for (size_t i = 0; i < disk.size(); i++)
        {
            if (disk[i] != sectors[i])
            {
                changed.push_back (i);
            }
        }

        Assert::IsFalse  (changed.empty());
        Assert::IsTrue   (std::ranges::all_of (changed, [&places] (size_t at) { return at >= places[35] && at <= places[39]; }));
        Assert::AreEqual (96.5, Ultima1981Save::ReadFloat (UltimaSavedGame::ReadBytes (sectors, places), Ultima1981Save::kFoodAt));
    }


    TEST_METHOD (AnUltima1981GemIsAddedToASaveWithNone)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        UltimaEditSession  again   (tables);
        std::vector<Byte>  sectors;



        Open (session, Ultima1981DiskBuilder::MakeFullDisk());

        Assert::AreEqual  ((int64_t) 0, GetValue (session, 0, Id::Gem, 2));
        session.SetNumber (0, GetField (session, 0, Id::Gem, 2), L"4");
        AssertSucceeded   (session.BuildSectors (sectors));

        Open (again, sectors);
        Assert::AreEqual ((int64_t) 4,    GetValue (again, 0, Id::Gem, 2));
        Assert::AreEqual ((int64_t) 0,    GetValue (again, 0, Id::Gem, 3));
        Assert::AreEqual ((int64_t) 3,    GetValue (again, 0, Id::Spell, 3));
        Assert::AreEqual ((int64_t) 1,    GetValue (again, 0, Id::EquippedArmor));
        Assert::AreEqual ((int64_t) 2500, GetValue (again, 0, Id::Time));
    }


    TEST_METHOD (AnUltima2CharacterIsEdited)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        Open (session, Ultima2DiskBuilder::MakeDisk());

        Assert::IsFalse  (session.HasParty());
        Assert::AreEqual ((size_t) 1, session.GetEntries().size());
        Assert::AreEqual (std::wstring (L"Dwarf"),  session.GetEntries()[0].race);
        Assert::AreEqual (std::wstring (L"Thief"),  session.GetEntries()[0].className);
        Assert::AreEqual (0, *session.GetLevel (0));
        Assert::AreEqual (std::wstring (L"1423 B.C., column 18, row 20"), session.GetLocationText (0));
        session.SetNumber (0, GetField (session, 0, Id::Experience), L"4567");
        Assert::AreEqual (45, *session.GetLevel (0));
        session.SetNumber (0, GetField (session, 0, Id::Item, 7), L"1");
        Assert::IsTrue   (session.CanCommit());
        session.SetNumber (0, GetField (session, 0, Id::Item, 7), L"100");
        Assert::AreEqual (std::wstring (L"Ankh: enter a count from 0 to 99."), session.Validate (0)[0].message);
    }


    TEST_METHOD (AnUltima2ItemHasAWarningForALowAttribute)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        Open (session, Ultima2DiskBuilder::MakeDisk());
        session.SetChoice (0, GetField (session, 0, Id::EquippedWeapon), 4);
        session.SetChoice (0, GetField (session, 0, Id::EquippedArmor),  4);
        Assert::IsTrue   (session.GetWarnings (0).empty());
        session.SetChoice (0, GetField (session, 0, Id::EquippedWeapon), 5);
        session.SetChoice (0, GetField (session, 0, Id::EquippedArmor),  5);

        Assert::AreEqual ((size_t) 2, session.GetWarnings (0).size());
        Assert::AreEqual (std::wstring (L"The character needs a higher agility to use Sword in the game."),     session.GetWarnings (0)[0]);
        Assert::AreEqual (std::wstring (L"The character needs a higher strength to use Reflect in the game."), session.GetWarnings (0)[1]);
        Assert::IsTrue   (session.CanCommit());
        session.SetNumber (0, GetField (session, 0, Id::Attribute, 0), L"30");
        session.SetNumber (0, GetField (session, 0, Id::Attribute, 1), L"30");
        Assert::IsTrue   (session.GetWarnings (0).empty());
    }


    //  IOLO isn't in the party, and is edited as a member is.


    TEST_METHOD (AnUltima5CharacterIsEdited)
    {
        constexpr size_t   kIolo   = 2;
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        UltimaEditSession  again   (tables);



        Open (session, Ultima5DiskBuilder::MakeDisk());

        Assert::AreEqual ((size_t) 3, session.GetEntries().size());
        Assert::AreEqual (std::wstring (L"Avatar"), session.GetEntries()[1].className);
        Assert::AreEqual (std::wstring (L"Bard"),   session.GetEntries()[kIolo].className);
        Assert::IsFalse  (session.GetEdit (kIolo).IsLocked());
        Assert::AreEqual (3, *session.GetLevel (kIolo));

        session.SetName   (kIolo, L"Bob");
        session.SetStatus (kIolo, L'C');
        SetNumber (session, kIolo, Id::Attribute,   L"30", UltimaRules::kIntelligence);
        SetNumber (session, kIolo, Id::MagicPoints, L"15");
        SetNumber (session, 0, Id::Food,        L"9999");
        SetNumber (session, 0, Id::SpecialItem, L"1", 3);
        SetNumber (session, 0, Id::Jewelry,     L"2", 47);
        Assert::IsTrue (session.CanCommit());

        Open (again, Build (session));
        Assert::AreEqual (std::wstring (L"Bob"),     again.GetName (kIolo));
        Assert::AreEqual (std::wstring (L"Charmed"), again.GetStatusName ((wchar_t) GetValue (again, kIolo, Id::Status)));
        Assert::AreEqual ((int64_t) 15,   GetValue (again, kIolo, Id::MagicPoints));
        Assert::AreEqual ((int64_t) 9999, GetValue (again, 0, Id::Food));
        Assert::AreEqual ((int64_t) 1,    GetValue (again, 0, Id::SpecialItem, 3));
        Assert::AreEqual ((int64_t) 2,    GetValue (again, 0, Id::Jewelry, 47));

        SetNumber (again, kIolo, Id::MagicPoints, L"16");
        AssertProblem (again, kIolo, Id::MagicPoints, L"Enter the magic points from 0 to 15.");
    }

    //  The chain coif is in the last slot, and an item for an empty place goes
    //  in an empty slot.


    TEST_METHOD (Ultima5sEquipmentIsInAnySlot)
    {
        constexpr int      kHalberd   = 35;
        constexpr int      kMagicAxe  = 39;
        constexpr int      kChainCoif = 2;
        constexpr int      kIronHelm  = 3;
        std::vector<Byte>  roster     = Ultima5DiskBuilder::MakeRoster();
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        std::vector<Byte>  after;
        std::vector<Byte>  bytes;
        UltimaSavedGame    save;



        roster[Ultima5Save::kEquipmentAt]     = kMagicAxe;
        roster[Ultima5Save::kEquipmentAt + 5] = kChainCoif;
        Open (session, Ultima5DiskBuilder::MakeDisk (roster));

        Assert::AreEqual ((int64_t) kChainCoif, GetValue (session, 1, Id::Equipment, Ultima5Items::kHelmet));
        Assert::AreEqual ((int64_t) kMagicAxe,  GetValue (session, 1, Id::Equipment, Ultima5Items::kLeftHand));
        Assert::AreEqual (std::wstring (L"None"), session.GetChoices (1, GetField (session, 1, Id::Equipment, Ultima5Items::kRing))[0].second);
        Assert::IsTrue   (session.GetWarnings (1).empty());

        session.SetChoice (1, GetField (session, 1, Id::Equipment, Ultima5Items::kHelmet),    kIronHelm);
        session.SetChoice (1, GetField (session, 1, Id::Equipment, Ultima5Items::kRightHand), kHalberd);
        Assert::AreEqual ((size_t) 1, session.GetWarnings (1).size());
        Assert::AreEqual (std::wstring (L"The character needs both hands to use Halberd in the game."), session.GetWarnings (1)[0]);
        SetNumber (session, 1, Id::Attribute, L"19");
        Assert::AreEqual (std::wstring (L"The character needs a strength of 20 to use all of this equipment in the game."), session.GetWarnings (1)[1]);
        Assert::IsTrue   (session.CanCommit());

        after = Build (session);
        AssertSucceeded (save.Open (after));
        bytes = UltimaSavedGame::ReadBytes (after, save.GetPartyPlaces());

        Assert::AreEqual ((Byte) kMagicAxe, bytes[Ultima5Save::kEquipmentAt]);
        Assert::AreEqual ((Byte) kIronHelm, bytes[Ultima5Save::kEquipmentAt + 5]);
        Assert::AreEqual ((ptrdiff_t) 1, std::ranges::count (std::span (bytes).subspan (Ultima5Save::kEquipmentAt, Ultima5Save::kSlots), (Byte) kHalberd));
    }


    TEST_METHOD (ADiskWithNoPartyHasNoPlaceAndNoOneToAdd)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        Open (session, Ultima3DiskBuilder::MakeDiskWithNoParty());
        Assert::AreEqual (0, session.CountMembers());
        Assert::AreEqual (std::wstring (L"No party is formed on this disk."), session.GetLocationText (kParty));
        Assert::AreEqual (std::wstring (L"No party is formed on this disk."), session.GetAddMemberProblem (1));
        Assert::IsFalse  (session.CanMoveToSafePlace (kParty));
    }


    TEST_METHOD (ThePartyHasItsMembersAndPlace)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        Open (session, Ultima3DiskBuilder::MakeDisk());
        Assert::AreEqual (2, session.CountMembers());
        Assert::AreEqual (std::wstring (L"Rob, Mandi"),                  session.GetMembersText());
        Assert::AreEqual (std::wstring (L"Sosaria, column 6, row 13"),   session.GetLocationText (kParty));
        Assert::AreEqual (std::wstring (L"Transport 0"),                 session.GetTransportText (kParty));

        OpenUltima4 (session);
        Assert::AreEqual (std::wstring (L"James"),                         session.GetMembersText());
        Assert::AreEqual (std::wstring (L"Britannia, column 86, row 107"), session.GetLocationText (0));

        Open (session, Ultima5DiskBuilder::MakeDisk());
        Assert::AreEqual (std::wstring (L"Britannia, column 74, row 9"),   session.GetLocationText (0));
    }


    TEST_METHOD (ALevelInUltima4HealsTheCharacter)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        UltimaLevelPlan    plan;



        OpenUltima4 (session);
        session.SetStatus (1, L'P');
        Assert::AreEqual (3, session.GetLevelStart (1).level);
        Assert::AreEqual ((size_t) 3, session.GetLevelStart (1).attributes.size());

        plan.experience    = 800;
        plan.level         = 5;
        plan.hitPointsMost = 500;
        plan.attributes    = { 24, 26, 16 };
        plan.changes       = { 3, 0, 0 };
        plan.isRaised      = true;
        session.ApplyLevelPlan (1, plan);

        Assert::AreEqual ((int64_t) 800, GetValue (session, 1, Id::Experience));
        Assert::AreEqual ((int64_t) 500, GetValue (session, 1, Id::HitPointsMost));
        Assert::AreEqual ((int64_t) 500, GetValue (session, 1, Id::HitPointsLeft));
        Assert::AreEqual ((int64_t) L'G', GetValue (session, 1, Id::Status));
        Assert::AreEqual ((int64_t) 24,  GetValue (session, 1, Id::Attribute, 0));
        Assert::AreEqual (5, *session.GetLevel (1));
        AssertValid (session, 1);
    }


    TEST_METHOD (ALevelInUltima5IsWrittenWithTheMagicPoints)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        UltimaLevelPlan    plan;



        Open (session, Ultima5DiskBuilder::MakeDisk());

        plan.experience    = 400;
        plan.level         = 4;
        plan.hitPointsMost = 120;
        plan.attributes    = { 21, 19, 16 };
        plan.changes       = { 0, 0, 1 };
        plan.isRaised      = true;
        session.ApplyLevelPlan (1, plan);

        Assert::AreEqual (4, *session.GetLevel (1));
        Assert::AreEqual ((int64_t) 120, GetValue (session, 1, Id::HitPointsLeft));
        Assert::AreEqual ((int64_t) 16,  GetValue (session, 1, Id::MagicPoints), L"the Avatar's intelligence");
        AssertValid (session, 1);
    }


    TEST_METHOD (ALowerLevelLimitsTheHitPointsLeft)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        UltimaLevelPlan    plan;



        OpenUltima4 (session);

        plan.experience    = 100;
        plan.level         = 2;
        plan.hitPointsMost = 200;
        plan.attributes    = { 21, 26, 16 };
        plan.changes       = { 0, 0, 0 };
        session.ApplyLevelPlan (1, plan);

        Assert::AreEqual ((int64_t) 200, GetValue (session, 1, Id::HitPointsLeft));
        Assert::AreEqual (2, *session.GetLevel (1));
        AssertValid (session, 1);

        session.ApplyLevelPlan (2, plan);
        Assert::IsFalse (session.GetEdit (2).IsChanged(), L"a companion who hasn't joined");
    }


    TEST_METHOD (ThePartysFieldsAreInTheDialogsOrder)
    {
        const std::vector<Id>  s_kPlace   = { Id::Map, Id::Column, Id::Row, Id::Transport };
        const std::vector<Id>  s_kUltima4 = { Id::Food, Id::Gold, Id::Torch, Id::Gem, Id::Key, Id::Sextant, Id::Weapon, Id::Armor, Id::Reagent, Id::Mixture, Id::Virtue };
        UltimaGameTables       tables;
        UltimaEditSession      session (tables);
        std::vector<Id>        order;



        Open (session, Ultima3DiskBuilder::MakeDisk());

        for (const UltimaField & field : session.GetFields (kParty))
        {
            order.push_back (field.id);
        }

        Assert::IsTrue (order == s_kPlace);
        order.clear();
        OpenUltima4 (session);

        for (const UltimaField & field : session.GetFields (0))
        {
            if (order.empty() || order.back() != field.id)
            {
                order.push_back (field.id);
            }
        }

        Assert::IsTrue (std::ranges::equal (s_kUltima4, std::span (order).first (s_kUltima4.size())));
        Assert::IsTrue (std::ranges::equal (s_kPlace,   std::span (order).last  (s_kPlace.size())));
    }


    TEST_METHOD (TheMoveToASafePlaceSetsThePlaceAndTheTransport)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();
        std::vector<Byte>  expected;

        disk[Ultima3DiskBuilder::kPartyAt] = 0x16;
        expected                           = disk;
        Open (session, disk);

        Assert::IsTrue   (session.CanMoveToSafePlace (kParty));
        Assert::AreEqual (std::wstring(), session.GetSafePlaceNote (kParty));

        session.MoveToSafePlace (kParty);
        expected[Ultima3DiskBuilder::kPartyAt]     = Ultima3Save::kOnFoot;
        expected[Ultima3DiskBuilder::kPartyAt + 3] = 44;
        expected[Ultima3DiskBuilder::kPartyAt + 4] = 20;

        Assert::AreEqual (std::wstring (L"The party will be outside Lord British's castle, on foot. The ship is lost."), session.GetSafePlaceNote (kParty));
        Assert::IsTrue   (session.CanCommit());
        Assert::IsTrue   (expected == Build (session));

        session.UndoChanges (kParty);
        Assert::IsFalse (session.CanCommit());
    }


    TEST_METHOD (APartyAtTheSafePlaceCannotMoveThere)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();

        disk[Ultima3DiskBuilder::kPartyAt]     = Ultima3Save::kOnFoot;
        disk[Ultima3DiskBuilder::kPartyAt + 3] = 44;
        disk[Ultima3DiskBuilder::kPartyAt + 4] = 20;
        Open (session, disk);

        Assert::IsFalse (session.CanMoveToSafePlace (kParty));
    }


    TEST_METHOD (TheOnlyCharacterMovesToTheStartOfTheGame)
    {
        UltimaGameTables   tables;
        std::vector<Byte>  vars    = Ultima1DiskBuilder::MakeVars();
        std::vector<Byte>  ultima2 = Ultima2DiskBuilder::MakeDisk();

        vars[0x06]                                             = 5;
        ultima2[Ultima2Save::kRecordAt + Ultima2Save::kXAt]    = 5;

        for (const std::vector<Byte> & disk : { Ultima1981DiskBuilder::MakeDisk(), Ultima1DiskBuilder::MakeDisk (vars), ultima2 })
        {
            UltimaEditSession  session (tables);

            Open (session, disk);
            Assert::IsTrue (session.CanMoveToSafePlace (0));

            session.MoveToSafePlace (0);
            Assert::IsTrue (session.GetSafePlaceNote (0).starts_with (L"The character will be at the starting place of a new game, on foot."));
            Assert::IsTrue (session.CanCommit());
            Build (session);
        }
    }


    TEST_METHOD (ANewMemberIsLastWithTheEdits)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);
        std::vector<Byte>  sectors;

        Open (session, Ultima3DiskBuilder::MakeDisk());
        SetNumber (session, kLokil, Id::Gold, L"321");
        session.AddMember (kLokil);
        sectors = Build (session);

        AssertEntry (session, kLokil, Kind::Member, L"LOKIL");
        Assert::AreEqual (std::wstring (L"Rob, Mandi, Lokil"), session.GetMembersText());
        Assert::IsTrue   (session.IsChanged (kParty));
        Assert::AreEqual ((Byte) 0x21, sectors[kRobAt + 2 * Ultima3DiskBuilder::kRecord + kGoldAt + 1]);
        Assert::AreEqual (std::wstring (L"Discard changes to the party and 1 character?"), session.GetDiscardQuestion());
    }


    TEST_METHOD (TheLastMemberCannotBeRemoved)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);

        Open (session, Ultima3DiskBuilder::MakeDisk());
        session.RemoveMember (kRob);

        Assert::AreEqual (1, session.CountMembers());
        Assert::AreEqual (std::wstring (L"The party needs at least one member."), session.GetRemoveMemberProblem (kMandi));

        session.RemoveMember (kMandi);
        Assert::AreEqual (1, session.CountMembers());

        session.UndoChanges (kParty);
        Assert::AreEqual (std::wstring (L"Rob, Mandi"), session.GetMembersText());
        Assert::IsFalse  (session.CanCommit());
    }


    TEST_METHOD (AFullPartyHasNoNewMember)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();

        Ultima3DiskBuilder::PutCharacter (disk, Ultima3DiskBuilder::kRosterAt + 3 * Ultima3DiskBuilder::kRecord, "ANN", true);
        Ultima3DiskBuilder::PutCharacter (disk, Ultima3DiskBuilder::kRosterAt + 4 * Ultima3DiskBuilder::kRecord, "BO",  true);
        Open (session, disk);

        for (size_t entry = kLokil; entry < session.GetEntries().size(); entry++)
        {
            session.AddMember (entry);
        }

        Assert::AreEqual (4, session.CountMembers());
        Assert::AreEqual (std::wstring (L"The party is full."), session.GetAddMemberProblem (session.GetEntries().size() - 1));
    }


    TEST_METHOD (AnUltima4CompanionIsEditedOnlyInTheParty)
    {
        FakeTables         tables     = MakeTables();
        UltimaEditSession  session    (tables);
        constexpr size_t   kFirst     = 1;
        constexpr size_t   kCompanion = 2;

        Open (session, Ultima4DiskBuilder::MakeDisk (Ultima4DiskBuilder::MakeRoster(), 1));

        Assert::AreEqual (std::wstring (L"The first character can't leave the party."), session.GetRemoveMemberProblem (kFirst));
        Assert::IsTrue   (session.GetEdit (kCompanion).IsLocked());

        session.AddMember (kCompanion);
        Assert::IsFalse (session.GetEdit (kCompanion).IsLocked());
        SetNumber (session, kCompanion, Id::HitPointsLeft, L"77");
        Assert::IsTrue (session.IsChanged (kCompanion));

        session.RemoveMember (kCompanion);
        Assert::IsTrue  (session.GetEdit (kCompanion).IsLocked());
        Assert::IsFalse (session.IsChanged (kCompanion));
        Assert::IsFalse (session.CanCommit());
    }
};
