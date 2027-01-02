#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../FileTypes/Ultima3DiskBuilder.h"
#include "../FileTypes/Ultima4DiskBuilder.h"
#include "CassoExplorer/Model/UltimaEditSession.h"
#include "Machines/Apple2/Common/IUltimaGameTables.h"
#include "Machines/Apple2/Common/Ultima1981Save.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSessionFixture
//
//  Small tables of fields for each game, a fake write target, and the calls the
//  Ultima edit session tests share. The Ultima III disk has ROB and MANDI in
//  the party, and LOKIL on the roster.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaEditSessionFixture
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


    //  JAMES in the party, and MARIAH not in it.
    static void OpenUltima4 (UltimaEditSession & session, Byte partySize = 1)
    {
        Open (session, Ultima4DiskBuilder::MakeDisk (Ultima4DiskBuilder::MakeRoster(), partySize));
    }
};
