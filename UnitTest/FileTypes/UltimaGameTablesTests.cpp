#include "Pch.h"
#include "../EhmTestHelper.h"
#include "Machines/Apple2/Common/Ultima1981Save.h"
#include "Machines/Apple2/Common/Ultima1Save.h"
#include "Machines/Apple2/Common/Ultima2Save.h"
#include "Machines/Apple2/Common/Ultima3Save.h"
#include "Machines/Apple2/Common/Ultima4Save.h"
#include "Machines/Apple2/Common/Ultima5Save.h"
#include "Machines/Apple2/Common/UltimaGameTables.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaGameTablesTests
//
//  Each field is written in a record whose other bytes are $A5, so a write
//  outside of the field changes one of them.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UltimaGameTablesTests)
{
public:

    using Game     = UltimaSavedGame::Game;
    using Id       = UltimaField::Id;
    using Encoding = UltimaField::Encoding;

    static constexpr Byte  kFill = 0xA5;


    static const UltimaField & Get (const UltimaGameTables & tables, Game game, Id id, int index = 0)
    {
        std::span<const UltimaField>  fields = tables.GetFields (game);
        auto                          found  = std::ranges::find_if (fields, [id, index] (const UltimaField & field) { return field.id == id && field.index == index; });

        Assert::IsTrue (found != fields.end());

        return *found;
    }


    static void AssertField (const UltimaField & field, const wchar_t * label, size_t offset, int64_t least, int64_t most)
    {
        Assert::AreEqual (label,  field.label);
        Assert::AreEqual (offset, field.offset, label);
        Assert::AreEqual (least,  field.least,  label);
        Assert::AreEqual (most,   field.most,   label);
    }


    static bool IsPart (const UltimaField & field)
    {
        return field.encoding == Encoding::Bit || field.encoding == Encoding::Mask;
    }


    //  Writes the value and reads it, and confirms that no byte outside of the
    //  field, and no other bit of its byte, is different.
    static void AssertOnlyTheFieldIsWritten (const UltimaField & field, int64_t value)
    {
        std::vector<Byte>  record (Ultima5Save::kRosterBytes + Ultima5Save::kPartyBytes, kFill);
        int64_t            read   = -1;
        size_t             end    = field.offset + UltimaFields::GetByteCount (field);

        AssertSucceeded  (UltimaFields::Write (record, field, value));
        AssertSucceeded  (UltimaFields::Read  (record, field, read));
        Assert::AreEqual (value, read, field.label);

        for (size_t i = 0; i < record.size(); i++)
        {
            Byte  bits = field.encoding == Encoding::Mask ? field.mask : (Byte) (1 << field.bit);
            bool  isIn = i >= field.offset && i < end;
            Byte  mask = IsPart (field) && isIn ? bits : (Byte) 0;

            Assert::IsTrue ((isIn && !IsPart (field)) || ((record[i] ^ kFill) & ~mask) == 0, field.label);
        }
    }


    TEST_METHOD (EachUltima3FieldIsWrittenAlone)
    {
        UltimaGameTables                                 tables;
        std::set<std::pair<UltimaField::Scope, size_t>>  bytes;

        Assert::IsFalse (tables.GetFields (Game::Ultima3).empty());

        for (const UltimaField & field : tables.GetFields (Game::Ultima3))
        {
            Assert::IsTrue (field.isConfirmed, field.label);
            Assert::IsTrue (field.offset + UltimaFields::GetByteCount (field) <= (field.scope == UltimaField::Scope::Party ? Ultima3Save::kPartyBytes : Ultima3Save::kRecordBytes), field.label);

            for (size_t i = 0; field.encoding != Encoding::Bit && i < UltimaFields::GetByteCount (field); i++)
            {
                Assert::IsTrue (bytes.insert ({ field.scope, field.offset + i }).second, L"no two fields have the same byte");
            }

            if (UltimaFields::IsText (field.encoding))
            {
                continue;
            }

            AssertOnlyTheFieldIsWritten (field, field.least);
            AssertOnlyTheFieldIsWritten (field, field.encoding == Encoding::Letter ? L'P' : field.most);
        }
    }


    TEST_METHOD (Ultima3sFieldsHaveTheirPlacesAndLimits)
    {
        UltimaGameTables  tables;

        AssertField (Get (tables, Game::Ultima3, Id::Name),           L"Name",         0x00, 1, 13);
        AssertField (Get (tables, Game::Ultima3, Id::Attribute, 0),   L"Strength",     0x12, 0, 99);
        AssertField (Get (tables, Game::Ultima3, Id::Attribute, 1),   L"Dexterity",    0x13, 0, 99);
        AssertField (Get (tables, Game::Ultima3, Id::Attribute, 2),   L"Intelligence", 0x14, 0, 99);
        AssertField (Get (tables, Game::Ultima3, Id::Attribute, 3),   L"Wisdom",       0x15, 0, 99);
        AssertField (Get (tables, Game::Ultima3, Id::HitPointsLeft),  L"Hit points",   0x1A, 0, 9999);
        AssertField (Get (tables, Game::Ultima3, Id::HitPointsMost),  L"Hit points",   0x1C, 1, 2550);
        AssertField (Get (tables, Game::Ultima3, Id::MagicPoints),    L"Magic points", 0x19, 0, 99);
        AssertField (Get (tables, Game::Ultima3, Id::Experience),     L"Experience",   0x1E, 0, 9999);
        AssertField (Get (tables, Game::Ultima3, Id::Food),           L"Food",         0x20, 0, 9999);
        AssertField (Get (tables, Game::Ultima3, Id::Gold),           L"Gold",         0x23, 0, 9999);
        AssertField (Get (tables, Game::Ultima3, Id::EquippedWeapon), L"Weapon",       0x30, 0, 15);
        AssertField (Get (tables, Game::Ultima3, Id::EquippedArmor),  L"Armor",        0x28, 0, 7);
        AssertField (Get (tables, Game::Ultima3, Id::Torch),          L"Torches",      0x0F, 0, 99);
        AssertField (Get (tables, Game::Ultima3, Id::Gem),            L"Gems",         0x25, 0, 99);
        AssertField (Get (tables, Game::Ultima3, Id::Key),            L"Keys",         0x26, 0, 99);
        AssertField (Get (tables, Game::Ultima3, Id::Powder),         L"Powders",      0x27, 0, 99);
        Assert::AreEqual ((size_t) 0x11, Get (tables, Game::Ultima3, Id::Status).offset);
        Assert::AreEqual ((size_t) 14,   Get (tables, Game::Ultima3, Id::Name).textBytes);
    }


    TEST_METHOD (Ultima3sItemsAreFieldsByTheirNumbers)
    {
        UltimaGameTables  tables;

        AssertField (Get (tables, Game::Ultima3, Id::Weapon, 1),  L"Dagger",   0x31, 0, 99);
        AssertField (Get (tables, Game::Ultima3, Id::Weapon, 14), L"+4 sword", 0x3E, 0, 99);
        AssertField (Get (tables, Game::Ultima3, Id::Weapon, 15), L"Exotic",   0x3F, 0, 99);
        AssertField (Get (tables, Game::Ultima3, Id::Armor,  1),  L"Cloth",    0x29, 0, 99);
        AssertField (Get (tables, Game::Ultima3, Id::Armor,  7),  L"Exotic",   0x2F, 0, 99);

        for (const UltimaField & field : tables.GetFields (Game::Ultima3))
        {
            Assert::IsFalse ((field.id == Id::Weapon || field.id == Id::Armor) && field.index == 0, L"hands and skin have no count");
        }
    }


    TEST_METHOD (Ultima3sMarksAndCardsAreBits)
    {
        UltimaGameTables                                       tables;
        const std::vector<std::pair<const wchar_t *, int>>     cards = { { L"Love",  0 }, { L"Sol",  1 }, { L"Moons", 2 }, { L"Death", 3 } };
        const std::vector<std::pair<const wchar_t *, int>>     marks = { { L"Force", 4 }, { L"Fire", 5 }, { L"Snake", 6 }, { L"Kings", 7 } };

        for (int i = 0; i < 4; i++)
        {
            const UltimaField &  card = Get (tables, Game::Ultima3, Id::Card, i);
            const UltimaField &  mark = Get (tables, Game::Ultima3, Id::Mark, i);

            AssertField      (card, cards[(size_t) i].first, 0x0E, 0, 1);
            AssertField      (mark, marks[(size_t) i].first, 0x0E, 0, 1);
            Assert::AreEqual (cards[(size_t) i].second, card.bit);
            Assert::AreEqual (marks[(size_t) i].second, mark.bit);
        }
    }


    TEST_METHOD (EachUltima4FieldIsWrittenAlone)
    {
        UltimaGameTables                                 tables;
        std::set<std::pair<UltimaField::Scope, size_t>>  bytes;



        for (const UltimaField & field : tables.GetFields (Game::Ultima4))
        {
            size_t  end = field.offset + UltimaFields::GetByteCount (field);



            Assert::IsTrue (field.isConfirmed, field.label);
            Assert::IsTrue (end <= (field.scope == UltimaField::Scope::Party ? Ultima4Save::kRosterBytes + Ultima4Save::kPartyBytes : Ultima4Save::kRecordBytes), field.label);

            for (size_t i = field.offset; !IsPart (field) && i < end; i++)
            {
                Assert::IsTrue (bytes.insert ({ field.scope, i }).second, L"no two fields have the same byte");
            }

            if (!UltimaFields::IsText (field.encoding))
            {
                AssertOnlyTheFieldIsWritten (field, field.least);
                AssertOnlyTheFieldIsWritten (field, field.encoding == Encoding::Letter ? L'P' : field.most);
            }
        }
    }


    TEST_METHOD (Ultima4sFieldsHaveTheirPlacesAndLimits)
    {
        UltimaGameTables  tables;



        AssertField (Get (tables, Game::Ultima4, Id::Name),           L"Name",           0x00,  1,   15);
        AssertField (Get (tables, Game::Ultima4, Id::Attribute, 0),   L"Strength",       0x13,  0,   99);
        AssertField (Get (tables, Game::Ultima4, Id::Attribute, 2),   L"Intelligence",   0x15,  0,   99);
        AssertField (Get (tables, Game::Ultima4, Id::HitPointsLeft),  L"Hit points",     0x18,  0,   9999);
        AssertField (Get (tables, Game::Ultima4, Id::HitPointsMost),  L"Hit points",     0x1A,  100, 899);
        AssertField (Get (tables, Game::Ultima4, Id::Experience),     L"Experience",     0x1C,  0,   9999);
        AssertField (Get (tables, Game::Ultima4, Id::EquippedWeapon), L"Weapon",         0x1E,  0,   15);
        AssertField (Get (tables, Game::Ultima4, Id::EquippedArmor),  L"Armor",          0x1F,  0,   7);
        AssertField (Get (tables, Game::Ultima4, Id::Food),           L"Food",           0x110, 0,   9999);
        AssertField (Get (tables, Game::Ultima4, Id::Gold),           L"Gold",           0x113, 0,   9999);
        AssertField (Get (tables, Game::Ultima4, Id::Sextant),        L"Sextants",       0x10B, 0,   99);
        AssertField (Get (tables, Game::Ultima4, Id::Armor, 7),       L"Mystic robe",    0x11F, 0,   99);
        AssertField (Get (tables, Game::Ultima4, Id::Weapon, 1),      L"Staff",          0x121, 0,   99);
        AssertField (Get (tables, Game::Ultima4, Id::Reagent, 0),     L"Sulfurous ash",  0x138, 0,   99);
        AssertField (Get (tables, Game::Ultima4, Id::Reagent, 7),     L"Mandrake root",  0x13F, 0,   99);
        AssertField (Get (tables, Game::Ultima4, Id::Mixture, 0),     L"Awaken",         0x140, 0,   99);
        AssertField (Get (tables, Game::Ultima4, Id::Mixture, 25),    L"Z-down",         0x159, 0,   99);
        AssertField (Get (tables, Game::Ultima4, Id::Virtue, 0),      L"Honesty",        0x100, 1,   99);
        AssertField (Get (tables, Game::Ultima4, Id::Virtue, 7),      L"Humility",       0x107, 1,   99);
        AssertField (Get (tables, Game::Ultima4, Id::QuestItem, 3),   L"Skull",          0x117, 0,   0xFF);
        AssertField (Get (tables, Game::Ultima4, Id::QuestFlag, 0),   L"Horn",           0x115, 0,   1);
        AssertField (Get (tables, Game::Ultima4, Id::QuestFlag, 1),   L"Wheel",          0x116, 0,   1);
    }


    TEST_METHOD (Ultima4sStonesRunesAndQuestItemsAreBits)
    {
        UltimaGameTables  tables;



        AssertField (Get (tables, Game::Ultima4, Id::Stone, 0),     L"Blue",           0x10C, 0, 1);
        AssertField (Get (tables, Game::Ultima4, Id::Stone, 7),     L"Black",          0x10C, 0, 1);
        AssertField (Get (tables, Game::Ultima4, Id::Rune, 0),      L"Honesty",        0x10D, 0, 1);
        AssertField (Get (tables, Game::Ultima4, Id::QuestFlag, 2), L"Key of Courage", 0x10F, 0, 1);
        AssertField (Get (tables, Game::Ultima4, Id::QuestFlag, 4), L"Key of Truth",   0x10F, 0, 1);

        Assert::AreEqual (7, Get (tables, Game::Ultima4, Id::Stone, 0).bit);
        Assert::AreEqual (0, Get (tables, Game::Ultima4, Id::Stone, 7).bit);
        Assert::AreEqual (7, Get (tables, Game::Ultima4, Id::Rune, 0).bit);
        Assert::AreEqual (0, Get (tables, Game::Ultima4, Id::QuestFlag, 2).bit);
        Assert::AreEqual (2, Get (tables, Game::Ultima4, Id::QuestFlag, 4).bit);

        //  The bell, the book, and the candle.
        Assert::AreEqual (0x44, (int) Get (tables, Game::Ultima4, Id::QuestItem, 0).mask);
        Assert::AreEqual (0x22, (int) Get (tables, Game::Ultima4, Id::QuestItem, 1).mask);
        Assert::AreEqual (0x11, (int) Get (tables, Game::Ultima4, Id::QuestItem, 2).mask);
    }


    TEST_METHOD (EachUltima1FieldIsWrittenAlone)
    {
        UltimaGameTables  tables;
        std::set<size_t>  bytes;



        Assert::IsFalse (tables.GetFields (Game::Ultima1).empty());

        for (const UltimaField & field : tables.GetFields (Game::Ultima1))
        {
            Assert::IsTrue (field.isConfirmed, field.label);
            Assert::IsTrue (field.offset + UltimaFields::GetByteCount (field) <= Ultima1Save::kVarsBytes, field.label);

            for (size_t i = 0; i < UltimaFields::GetByteCount (field); i++)
            {
                Assert::IsTrue (bytes.insert (field.offset + i).second, L"no two fields have the same byte");
            }

            if (!UltimaFields::IsText (field.encoding))
            {
                AssertOnlyTheFieldIsWritten (field, field.least);
                AssertOnlyTheFieldIsWritten (field, field.most);
            }
        }
    }


    TEST_METHOD (Ultima1sFieldsHaveTheirPlacesAndLimits)
    {
        UltimaGameTables  tables;
        auto              get = [&tables] (Id id, int index = 0) -> const UltimaField & { return Get (tables, Game::Ultima1, id, index); };



        AssertField (get (Id::Name),           L"Name",          0x4B, 1, 13);
        AssertField (get (Id::HitPointsLeft),  L"Hit points",    0x59, 0, 9999);
        AssertField (get (Id::Attribute, 0),   L"Strength",      0x5B, 0, 99);
        AssertField (get (Id::Attribute, 5),   L"Intelligence",  0x65, 0, 99);
        AssertField (get (Id::Gold),           L"Coin",          0x67, 0, 9999);
        AssertField (get (Id::Food),           L"Food",          0x78, 0, 9999);
        AssertField (get (Id::Experience),     L"Experience",    0x7A, 0, 9999);
        AssertField (get (Id::ReadiedSpell),   L"Readied spell", 0x0C, 0, 10);
        AssertField (get (Id::EquippedWeapon), L"Weapon",        0x0D, 0, 15);
        AssertField (get (Id::EquippedArmor),  L"Armor",         0x0E, 0, 5);
        AssertField (get (Id::Gem, 3),         L"White gem",     0x0B, 0, 255);
        AssertField (get (Id::Armor, 1),       L"Leather armor", 0x11, 0, 255);
        AssertField (get (Id::Weapon, 1),      L"Dagger",        0x17, 0, 255);
        AssertField (get (Id::Spell, 1),       L"Open",          0x27, 0, 255);
        AssertField (get (Id::Vehicle, 1),     L"Horse",         0x32, 0, 255);
        AssertField (get (Id::Transport),      L"Transport",     0x0F, 0, 255);
    }


    TEST_METHOD (EachUltima1981FieldIsWrittenAlone)
    {
        UltimaGameTables  tables;
        std::set<size_t>  bytes;



        Assert::IsFalse (tables.GetFields (Game::Ultima1981).empty());

        for (const UltimaField & field : tables.GetFields (Game::Ultima1981))
        {
            Assert::IsTrue (field.isConfirmed, field.label);
            Assert::IsTrue (field.offset + UltimaFields::GetByteCount (field) <= Ultima1981Save::kRecordBytes, field.label);

            for (size_t i = 0; i < UltimaFields::GetByteCount (field); i++)
            {
                Assert::IsTrue (bytes.insert (field.offset + i).second, L"no two fields have the same byte");
            }

            AssertOnlyTheFieldIsWritten (field, field.least);
            AssertOnlyTheFieldIsWritten (field, field.most);
        }
    }


    TEST_METHOD (Ultima1981sFieldsHaveTheirPlacesAndLimits)
    {
        constexpr size_t  kNumber = Ultima1981Save::kNumberBytes;
        UltimaGameTables  tables;
        auto              get     = [&tables] (Id id, int index = 0) -> const UltimaField & { return Get (tables, Game::Ultima1981, id, index); };



        AssertField (get (Id::HitPointsLeft),  L"Hit points",    0,                                      0, 99999);
        AssertField (get (Id::Attribute, 0),   L"Strength",      1 * kNumber,                            0, 99);
        AssertField (get (Id::Attribute, 5),   L"Intelligence",  6 * kNumber,                            0, 99);
        AssertField (get (Id::Gold),           L"Gold",          7 * kNumber,                            0, 99999);
        AssertField (get (Id::Food),           L"Food",          Ultima1981Save::kFoodAt,                0, 99999);
        AssertField (get (Id::Experience),     L"Experience",    Ultima1981Save::kExperienceAt,          0, 99999);
        AssertField (get (Id::EquippedWeapon), L"Weapon",        Ultima1981Save::kWeaponAt,              0, 15);
        AssertField (get (Id::EquippedArmor),  L"Armor",         Ultima1981Save::kArmorWornAt,           0, 5);
        AssertField (get (Id::ReadiedSpell),   L"Readied spell", Ultima1981Save::kSpellAt,               0, 10);
        AssertField (get (Id::Weapon, 15),     L"Blaster",       Ultima1981Save::kArmorAt  - kNumber,    0, 99999);
        AssertField (get (Id::Armor, 1),       L"Leather armor", Ultima1981Save::kArmorAt  + kNumber,    0, 99999);
        AssertField (get (Id::Spell, 10),      L"Kill",          Ultima1981Save::kSpellAt  - kNumber,    0, 99999);
        AssertField (get (Id::Gem, 3),         L"White gem",     Ultima1981Save::kTimeAt   - kNumber,    0, 99999);
    }


    TEST_METHOD (EachUltima2FieldIsWrittenAlone)
    {
        UltimaGameTables  tables;
        std::set<size_t>  bytes;



        Assert::IsFalse (tables.GetFields (Game::Ultima2).empty());

        for (const UltimaField & field : tables.GetFields (Game::Ultima2))
        {
            Assert::IsTrue (field.isConfirmed, field.label);
            Assert::IsTrue (field.offset + UltimaFields::GetByteCount (field) <= Ultima2Save::kRecordBytes, field.label);

            for (size_t i = 0; i < UltimaFields::GetByteCount (field); i++)
            {
                Assert::IsTrue (bytes.insert (field.offset + i).second, L"no two fields have the same byte");
            }

            if (!UltimaFields::IsText (field.encoding))
            {
                AssertOnlyTheFieldIsWritten (field, field.least);
                AssertOnlyTheFieldIsWritten (field, field.most);
            }
        }
    }


    TEST_METHOD (Ultima2sFieldsHaveTheirPlacesAndLimits)
    {
        UltimaGameTables  tables;
        auto              get = [&tables] (Id id, int index = 0) -> const UltimaField & { return Get (tables, Game::Ultima2, id, index); };



        AssertField (get (Id::Name),           L"Name",          0x04, 1, 15);
        AssertField (get (Id::Map),            L"Period",        0x17, 0, 255);
        AssertField (get (Id::Attribute, 0),   L"Strength",      0x19, 0, 99);
        AssertField (get (Id::Attribute, 5),   L"Intelligence",  0x1E, 0, 99);
        AssertField (get (Id::HitPointsLeft),  L"Hit points",    0x1F, 0, 9999);
        AssertField (get (Id::Food),           L"Food",          0x21, 0, 9999);
        AssertField (get (Id::Experience),     L"Experience",    0x24, 0, 9999);
        AssertField (get (Id::Gold),           L"Gold",          0x26, 0, 9999);
        AssertField (get (Id::EquippedWeapon), L"Weapon",        0x2F, 0, 9);
        AssertField (get (Id::EquippedArmor),  L"Armor",         0x30, 0, 6);
        AssertField (get (Id::ReadiedSpell),   L"Readied spell", 0x31, 0, 9);
        AssertField (get (Id::Torch),          L"Torches",       0x32, 0, 99);
        AssertField (get (Id::Key),            L"Keys",          0x33, 0, 99);
        AssertField (get (Id::Tool),           L"Tools",         0x34, 0, 99);
        AssertField (get (Id::Weapon, 1),      L"Dagger",        0x45, 0, 99);
        AssertField (get (Id::Weapon, 9),      L"Quick sword",   0x4D, 0, 99);
        AssertField (get (Id::Armor, 6),       L"Power",         0x6A, 0, 99);
        AssertField (get (Id::Spell, 1),       L"Light",         0x85, 0, 99);
        AssertField (get (Id::Spell, 9),       L"Kill",          0x8D, 0, 99);
        AssertField (get (Id::Item, 0),        L"Ring",          0xA4, 0, 99);
        AssertField (get (Id::Item, 15),       L"Tri-lithium",   0xB3, 0, 99);
    }


    TEST_METHOD (EachUltima5FieldIsWrittenAlone)
    {
        constexpr size_t                                 kCharacter = Ultima5Save::kNameBytes + Ultima5Save::kRecordBytes + Ultima5Save::kSlots;
        UltimaGameTables                                 tables;
        std::set<std::pair<UltimaField::Scope, size_t>>  bytes;



        Assert::IsFalse (tables.GetFields (Game::Ultima5).empty());

        for (const UltimaField & field : tables.GetFields (Game::Ultima5))
        {
            size_t  end = field.offset + UltimaFields::GetByteCount (field);



            Assert::IsTrue (field.isConfirmed, field.label);
            Assert::IsTrue (end <= (field.scope == UltimaField::Scope::Party ? Ultima5Save::kRosterBytes + Ultima5Save::kPartyBytes : kCharacter), field.label);

            for (size_t i = field.offset; i < end; i++)
            {
                Assert::IsTrue (bytes.insert ({ field.scope, i }).second, L"no two fields have the same byte");
            }

            if (!UltimaFields::IsText (field.encoding))
            {
                AssertOnlyTheFieldIsWritten (field, field.least);
                AssertOnlyTheFieldIsWritten (field, field.encoding == Encoding::Letter ? L'P' : field.most);
            }
        }
    }


    TEST_METHOD (Ultima5sFieldsHaveTheirPlacesAndLimits)
    {
        UltimaGameTables  tables;
        auto              get = [&tables] (Id id, int index = 0) -> const UltimaField & { return Get (tables, Game::Ultima5, id, index); };



        AssertField (get (Id::Name),            L"Name",                     0x00,  1,  8);
        AssertField (get (Id::Status),          L"Status",                   0x0B,  0,  0);
        AssertField (get (Id::Attribute, 0),    L"Strength",                 0x0C,  0,  99);
        AssertField (get (Id::Attribute, 2),    L"Intelligence",             0x0E,  0,  99);
        AssertField (get (Id::MagicPoints),     L"Magic points",             0x0F,  0,  99);
        AssertField (get (Id::HitPointsLeft),   L"Hit points",               0x10,  0,  9999);
        AssertField (get (Id::HitPointsMost),   L"Hit points",               0x12,  30, 240);
        AssertField (get (Id::Experience),      L"Experience",               0x14,  0,  9999);
        AssertField (get (Id::Level),           L"Level",                    0x16,  1,  8);
        AssertField (get (Id::Equipment, 0),    L"Helmet",                   0x18,  0,  48);
        AssertField (get (Id::Equipment, 5),    L"Amulet",                   0x1D,  0,  48);
        AssertField (get (Id::Food),            L"Food",                     0x180, 0,  9999);
        AssertField (get (Id::Gold),            L"Gold",                     0x182, 0,  9999);
        AssertField (get (Id::Key, 0),          L"Keys",                     0x184, 0,  99);
        AssertField (get (Id::Gem),             L"Gems",                     0x185, 0,  99);
        AssertField (get (Id::Torch),           L"Torches",                  0x186, 0,  99);
        AssertField (get (Id::Item, 1),         L"Grapple",                  0x187, 0,  1);
        AssertField (get (Id::Item, 0),         L"Magic carpets",            0x188, 0,  99);
        AssertField (get (Id::Item, 2),         L"Skull keys",               0x1F7, 0,  99);
        AssertField (get (Id::Armor, 0),        L"Leather helm",             0x200, 0,  99);
        AssertField (get (Id::Weapon, 16),      L"Dagger",                   0x210, 0,  99);
        AssertField (get (Id::Weapon, 41),      L"Mystic sword",             0x229, 0,  99);
        AssertField (get (Id::Jewelry, 47),     L"Ankh",                     0x22F, 0,  99);
        AssertField (get (Id::Mixture, 0),      L"In Lor",                   0x240, 0,  99);
        AssertField (get (Id::Mixture, 47),     L"An Tym",                   0x26F, 0,  99);
        AssertField (get (Id::Scroll, 7),       L"An Tym",                   0x277, 0,  99);
        AssertField (get (Id::Potion, 0),       L"Blue potion",              0x278, 0,  99);
        AssertField (get (Id::Reagent, 7),      L"Mandrake",                 0x2A7, 0,  99);
        AssertField (get (Id::SpecialItem, 0),  L"Shard of Falsehood",       0x1F0, 0,  1);
        AssertField (get (Id::SpecialItem, 3),  L"Spyglass",                 0x1F3, 0,  1);
        AssertField (get (Id::SpecialItem, 7),  L"Amulet",                   0x1F8, 0,  1);
        AssertField (get (Id::SpecialItem, 11), L"Wooden box",               0x1FC, 0,  1);
        AssertField (get (Id::SpecialItem, 12), L"New moonstone",            0x290, 0,  1);
        AssertField (get (Id::SpecialItem, 19), L"Waning crescent moonstone", 0x297, 0, 1);
    }
};
