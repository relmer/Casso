#include "Pch.h"

#include "Machines/Apple2/Common/Ultima1981Save.h"
#include "Machines/Apple2/Common/Ultima1Save.h"
#include "Machines/Apple2/Common/Ultima2Save.h"
#include "Machines/Apple2/Common/Ultima3Save.h"
#include "Machines/Apple2/Common/Ultima4Save.h"
#include "Machines/Apple2/Common/UltimaGameTables.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaGameTables::UltimaGameTables
//
////////////////////////////////////////////////////////////////////////////////

UltimaGameTables::UltimaGameTables()
{
    BuildUltima1981();
    BuildUltima1();
    BuildUltima2();
    BuildUltima3();
    BuildUltima4();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaGameTables::GetFields
//
////////////////////////////////////////////////////////////////////////////////

std::span<const UltimaField> UltimaGameTables::GetFields (UltimaSavedGame::Game game) const
{
    switch (game)
    {
        case UltimaSavedGame::Game::Ultima1981: return m_ultima1981;
        case UltimaSavedGame::Game::Ultima1:    return m_ultima1;
        case UltimaSavedGame::Game::Ultima2:    return m_ultima2;
        case UltimaSavedGame::Game::Ultima3:    return m_ultima3;
        case UltimaSavedGame::Game::Ultima4:    return m_ultima4;
        default:                                return {};
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaGameTables::MakeField
//
////////////////////////////////////////////////////////////////////////////////

UltimaField UltimaGameTables::MakeField (UltimaField::Id id, int index, const wchar_t * label, size_t offset, UltimaField::Encoding encoding, int64_t least, int64_t most)
{
    UltimaField  field;



    field.id          = id;
    field.index       = index;
    field.label       = label;
    field.offset      = offset;
    field.encoding    = encoding;
    field.least       = least;
    field.most        = most;
    field.isConfirmed = true;

    return field;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaGameTables::AddItems
//
//  The counts of weapons, armor, or spells, which start with one for the
//  first item, the one for none. That one can't be edited.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaGameTables::AddItems (UltimaField::Id id, std::span<const wchar_t * const> names, size_t equippedAt, std::vector<UltimaField> & ioFields, const Counts & counts)
{
    for (size_t i = 1; i < names.size(); i++)
    {
        ioFields.push_back (MakeField (id, (int) i, names[i], equippedAt + i * counts.bytes, counts.encoding, 0, counts.most));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaGameTables::AddCounts
//
//  A count for each name.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaGameTables::AddCounts (UltimaField::Id id, std::span<const wchar_t * const> names, size_t offset, std::vector<UltimaField> & ioFields, const Counts & counts)
{
    for (size_t i = 0; i < names.size(); i++)
    {
        ioFields.push_back (MakeField (id, (int) i, names[i], offset + i * counts.bytes, counts.encoding, 0, counts.most));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaGameTables::AddFlags
//
//  A bit for each name, from `firstBit` up.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaGameTables::AddFlags (UltimaField::Id id, std::span<const wchar_t * const> names, size_t offset, int firstBit, std::vector<UltimaField> & ioFields)
{
    for (size_t i = 0; i < names.size(); i++)
    {
        UltimaField  field = MakeField (id, (int) i, names[i], offset, UltimaField::Encoding::Bit, 0, 1);

        field.bit = firstBit + (int) i;
        ioFields.push_back (field);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaGameTables::BuildUltima1981
//
//  The game has no limit for a number, and its status area displays asterisks
//  for one above 99,999. The number of the time has no use but the level.
//
//
////////////////////////////////////////////////////////////////////////////////

void UltimaGameTables::BuildUltima1981()
{
    using Id   = UltimaField::Id;
    using Save = Ultima1981Save;



    static constexpr const wchar_t * s_kpszAttributes[] = { L"Strength", L"Agility", L"Stamina", L"Charisma", L"Wisdom", L"Intelligence" };
    constexpr UltimaField::Encoding  kFloat      = UltimaField::Encoding::Float;
    constexpr size_t                 kGoldAt     = 7 * Save::kNumberBytes;
    constexpr int64_t                kMostNumber = 99999;
    constexpr int64_t                kMostStat   = 99;
    constexpr int64_t                kMostMap    = 3;
    const Counts                     floats      = { kFloat, kMostNumber, Save::kNumberBytes };
    int64_t                          mostWeapon  = (int64_t) Save::GetWeaponNames().size() - 1;
    int64_t                          mostArmor   = (int64_t) Save::GetArmorNames().size() - 1;
    int64_t                          mostSpell   = (int64_t) Save::GetSpellNames().size() - 1;



    m_ultima1981 =
    {
        MakeField (Id::HitPointsLeft,  0, L"Hit points",    0,                   kFloat, 0, kMostNumber),
        MakeField (Id::Experience,     0, L"Experience",    Save::kExperienceAt, kFloat, 0, kMostNumber),
        MakeField (Id::Food,           0, L"Food",          Save::kFoodAt,       kFloat, 0, kMostNumber),
        MakeField (Id::Gold,           0, L"Gold",          kGoldAt,             kFloat, 0, kMostNumber),
        MakeField (Id::EquippedWeapon, 0, L"Weapon",        Save::kWeaponAt,     kFloat, 0, mostWeapon),
        MakeField (Id::EquippedArmor,  0, L"Armor",         Save::kArmorWornAt,  kFloat, 0, mostArmor),
        MakeField (Id::ReadiedSpell,   0, L"Readied spell", Save::kSpellAt,      kFloat, 0, mostSpell),
        MakeField (Id::Map,            0, L"Map",           Save::kContinentAt,  kFloat, 0, kMostMap),
        MakeField (Id::Column,         0, L"Column",        Save::kXAt,          kFloat, 0, kMostNumber),
        MakeField (Id::Row,            0, L"Row",           Save::kYAt,          kFloat, 0, kMostNumber),
        MakeField (Id::Transport,      0, L"Transport",     Save::kTransportAt,  kFloat, 0, kMostNumber),
        MakeField (Id::Time,           0, L"Time",          Save::kTimeAt,       kFloat, 0, kMostNumber),
    };



    for (size_t i = 0; i < std::size (s_kpszAttributes); i++)
    {
        m_ultima1981.push_back (MakeField (Id::Attribute, (int) i, s_kpszAttributes[i], (i + 1) * Save::kNumberBytes, kFloat, 0, kMostStat));
    }

    AddItems  (Id::Weapon, Save::GetWeaponNames(), Save::kWeaponsAt, m_ultima1981, floats);
    AddItems  (Id::Armor,  Save::GetArmorNames(),  Save::kArmorAt,   m_ultima1981, floats);
    AddItems  (Id::Spell,  Save::GetSpellNames(),  Save::kSpellsAt,  m_ultima1981, floats);
    AddCounts (Id::Gem,    Save::GetGemNames(),    Save::kGemsAt,    m_ultima1981, floats);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaGameTables::BuildUltima1
//
//  The game has no limit for a count, so the most is what its byte can store.
//  The low byte of the map's number is first, and the second has it in the
//  two high bits.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaGameTables::BuildUltima1()
{
    using Id       = UltimaField::Id;
    using Encoding = UltimaField::Encoding;
    using Save     = Ultima1Save;



    static constexpr const wchar_t * s_kpszAttributes[] = { L"Strength", L"Agility", L"Stamina", L"Charisma", L"Wisdom", L"Intelligence" };
    constexpr size_t   kWordBytes = 2;
    constexpr int64_t  kMostByte  = 255;
    constexpr int64_t  kMostWord  = 9999;
    constexpr int64_t  kMostStat  = 99;
    constexpr int64_t  kMostMap   = 3;
    const Counts       bytes      = { Encoding::Byte, kMostByte };
    int64_t            mostWeapon = (int64_t) Save::GetWeaponNames().size() - 1;
    int64_t            mostArmor  = (int64_t) Save::GetArmorNames().size() - 1;
    int64_t            mostSpell  = (int64_t) Save::GetSpellNames().size() - 1;



    m_ultima1 =
    {
        MakeField (Id::Name,           0, L"Name",          Save::kNameAt,       Encoding::Text,  1, Save::kNameBytes - 1),
        MakeField (Id::HitPointsLeft,  0, L"Hit points",    Save::kHitsAt,       Encoding::Word,  0, kMostWord),
        MakeField (Id::Experience,     0, L"Experience",    Save::kExperienceAt, Encoding::Word,  0, kMostWord),
        MakeField (Id::Food,           0, L"Food",          Save::kFoodAt,       Encoding::Word,  0, kMostWord),
        MakeField (Id::Gold,           0, L"Coin",          Save::kGoldAt,       Encoding::Word,  0, kMostWord),
        MakeField (Id::EquippedWeapon, 0, L"Weapon",        Save::kWeaponAt,     Encoding::Index, 0, mostWeapon),
        MakeField (Id::EquippedArmor,  0, L"Armor",         Save::kArmorAt,      Encoding::Index, 0, mostArmor),
        MakeField (Id::ReadiedSpell,   0, L"Readied spell", Save::kSpellAt,      Encoding::Index, 0, mostSpell),
        MakeField (Id::Map,            0, L"Map",           Save::kLandAt,       Encoding::Byte,  0, kMostMap),
        MakeField (Id::Map,            1, L"Map",           Save::kLandBitsAt,   Encoding::Byte,  0, kMostByte),
        MakeField (Id::Column,         0, L"Column",        Save::kXAt,          Encoding::Byte,  0, kMostByte),
        MakeField (Id::Row,            0, L"Row",           Save::kYAt,          Encoding::Byte,  0, kMostByte),
        MakeField (Id::Transport,      0, L"Transport",     Save::kTransportAt,  Encoding::Byte,  0, kMostByte),
    };



    m_ultima1.front().textBytes = Save::kNameBytes;

    for (size_t i = 0; i < std::size (s_kpszAttributes); i++)
    {
        m_ultima1.push_back (MakeField (Id::Attribute, (int) i, s_kpszAttributes[i], Save::kAttributesAt + i * kWordBytes, Encoding::Word, 0, kMostStat));
    }

    AddItems  (Id::Weapon,  Save::GetWeaponNames(),    Save::kWeaponsAt,  m_ultima1, bytes);
    AddItems  (Id::Armor,   Save::GetArmorNames(),     Save::kArmorsAt,   m_ultima1, bytes);
    AddItems  (Id::Spell,   Save::GetSpellNames(),     Save::kSpellsAt,   m_ultima1, bytes);
    AddItems  (Id::Vehicle, Save::GetTransportNames(), Save::kVehiclesAt, m_ultima1, bytes);
    AddCounts (Id::Gem,     Save::GetGemNames(),       Save::kGemsAt,     m_ultima1, bytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaGameTables::BuildUltima2
//
//  The most of a number is what its digits can store. The game goes from it
//  to 0. The map is the period.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaGameTables::BuildUltima2()
{
    using Id       = UltimaField::Id;
    using Encoding = UltimaField::Encoding;
    using Save     = Ultima2Save;

    static constexpr const wchar_t * s_kpszAttributes[] = { L"Strength", L"Agility", L"Stamina", L"Charisma", L"Wisdom", L"Intelligence" };

    constexpr int64_t  kMostByte  = 99;
    constexpr int64_t  kMostWord  = 9999;
    constexpr int64_t  kMostPlace = 255;
    int64_t            mostWeapon = (int64_t) Save::GetWeaponNames().size() - 1;
    int64_t            mostArmor  = (int64_t) Save::GetArmorNames().size() - 1;
    int64_t            mostSpell  = (int64_t) Save::GetSpellNames().size() - 1;



    m_ultima2 =
    {
        MakeField (Id::Name,           0, L"Name",          Save::kNameAt,    Encoding::HighText, 1, Save::kNameBytes - 1),
        MakeField (Id::HitPointsLeft,  0, L"Hit points",    Save::kHitsAt,    Encoding::Bcd2,     0, kMostWord),
        MakeField (Id::Experience,     0, L"Experience",    Save::kExpAt,     Encoding::Bcd2,     0, kMostWord),
        MakeField (Id::Food,           0, L"Food",          Save::kFoodAt,    Encoding::Bcd2,     0, kMostWord),
        MakeField (Id::Gold,           0, L"Gold",          Save::kGoldAt,    Encoding::Bcd2,     0, kMostWord),
        MakeField (Id::EquippedWeapon, 0, L"Weapon",        Save::kWeaponAt,  Encoding::Index,    0, mostWeapon),
        MakeField (Id::EquippedArmor,  0, L"Armor",         Save::kArmorAt,   Encoding::Index,    0, mostArmor),
        MakeField (Id::ReadiedSpell,   0, L"Readied spell", Save::kSpellAt,   Encoding::Index,    0, mostSpell),
        MakeField (Id::Map,            0, L"Period",        Save::kPeriodAt,  Encoding::Byte,     0, kMostPlace),
        MakeField (Id::Column,         0, L"Column",        Save::kXAt,       Encoding::Byte,     0, kMostPlace),
        MakeField (Id::Row,            0, L"Row",           Save::kYAt,       Encoding::Byte,     0, kMostPlace),
        MakeField (Id::Torch,          0, L"Torches",       Save::kTorchesAt, Encoding::Bcd1,     0, kMostByte),
        MakeField (Id::Key,            0, L"Keys",          Save::kKeysAt,    Encoding::Bcd1,     0, kMostByte),
        MakeField (Id::Tool,           0, L"Tools",         Save::kToolsAt,   Encoding::Bcd1,     0, kMostByte),
    };

    m_ultima2.front().textBytes = Save::kNameBytes;

    for (size_t i = 0; i < std::size (s_kpszAttributes); i++)
    {
        m_ultima2.push_back (MakeField (Id::Attribute, (int) i, s_kpszAttributes[i], Save::kAttributesAt + i, Encoding::Bcd1, 0, kMostByte));
    }

    AddItems  (Id::Weapon, Save::GetWeaponNames(), Save::kWeaponsAt, m_ultima2);
    AddItems  (Id::Armor,  Save::GetArmorNames(),  Save::kArmorsAt,  m_ultima2);
    AddItems  (Id::Spell,  Save::GetSpellNames(),  Save::kSpellsAt,  m_ultima2);
    AddCounts (Id::Item,   Save::GetItemNames(),   Save::kItemsAt,   m_ultima2);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaGameTables::BuildUltima3
//
//  The attributes and the magic points have a lower limit for each race and
//  class, from UltimaRules.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaGameTables::BuildUltima3()
{
    using Id       = UltimaField::Id;
    using Encoding = UltimaField::Encoding;

    static constexpr const wchar_t * s_kpszCards[] = { L"Love",  L"Sol",  L"Moons", L"Death" };
    static constexpr const wchar_t * s_kpszMarks[] = { L"Force", L"Fire", L"Snake", L"Kings" };

    constexpr size_t   kQuestsAt    = 0x0E;
    constexpr size_t   kWeaponAt    = 0x30;
    constexpr size_t   kArmorAt     = 0x28;
    constexpr size_t   kNameBytes   = 14;
    constexpr int      kFirstMark   = 4;
    constexpr int64_t  kMostByte    = 99;
    constexpr int64_t  kMostWord    = 9999;
    constexpr int64_t  kMostHits    = 2550;
    int64_t            mostWeapon   = (int64_t) Ultima3Save::GetWeaponNames().size() - 1;
    int64_t            mostArmor    = (int64_t) Ultima3Save::GetArmorNames().size() - 1;



    m_ultima3 =
    {
        MakeField (Id::Name,           0, L"Name",         0x00,      Encoding::HighText, 1, kNameBytes - 1),
        MakeField (Id::Attribute,      0, L"Strength",     0x12,      Encoding::Bcd1,     0, kMostByte),
        MakeField (Id::Attribute,      1, L"Dexterity",    0x13,      Encoding::Bcd1,     0, kMostByte),
        MakeField (Id::Attribute,      2, L"Intelligence", 0x14,      Encoding::Bcd1,     0, kMostByte),
        MakeField (Id::Attribute,      3, L"Wisdom",       0x15,      Encoding::Bcd1,     0, kMostByte),
        MakeField (Id::Status,         0, L"Status",       0x11,      Encoding::Letter,   0, 0),
        MakeField (Id::HitPointsLeft,  0, L"Hit points",   0x1A,      Encoding::Bcd2,     0, kMostWord),
        MakeField (Id::HitPointsMost,  0, L"Hit points",   0x1C,      Encoding::Bcd2,     1, kMostHits),
        MakeField (Id::MagicPoints,    0, L"Magic points", 0x19,      Encoding::Bcd1,     0, kMostByte),
        MakeField (Id::Experience,     0, L"Experience",   0x1E,      Encoding::Bcd2,     0, kMostWord),
        MakeField (Id::Food,           0, L"Food",         0x20,      Encoding::Bcd2,     0, kMostWord),
        MakeField (Id::Gold,           0, L"Gold",         0x23,      Encoding::Bcd2,     0, kMostWord),
        MakeField (Id::EquippedWeapon, 0, L"Weapon",       kWeaponAt, Encoding::Index,    0, mostWeapon),
        MakeField (Id::EquippedArmor,  0, L"Armor",        kArmorAt,  Encoding::Index,    0, mostArmor),
        MakeField (Id::Torch,          0, L"Torches",      0x0F,      Encoding::Bcd1,     0, kMostByte),
        MakeField (Id::Gem,            0, L"Gems",         0x25,      Encoding::Bcd1,     0, kMostByte),
        MakeField (Id::Key,            0, L"Keys",         0x26,      Encoding::Bcd1,     0, kMostByte),
        MakeField (Id::Powder,         0, L"Powders",      0x27,      Encoding::Bcd1,     0, kMostByte),
    };

    m_ultima3.front().textBytes = kNameBytes;

    AddItems (Id::Weapon, Ultima3Save::GetWeaponNames(), kWeaponAt, m_ultima3);
    AddItems (Id::Armor,  Ultima3Save::GetArmorNames(),  kArmorAt,  m_ultima3);
    AddFlags (Id::Mark,   s_kpszMarks, kQuestsAt, kFirstMark, m_ultima3);
    AddFlags (Id::Card,   s_kpszCards, kQuestsAt, 0,          m_ultima3);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaGameTables::BuildUltima4
//
//  A member's fields, then the party's, whose offsets are from the start of
//  ROST. A virtue's range is of one that isn't complete.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaGameTables::BuildUltima4()
{
    using Id       = UltimaField::Id;
    using Encoding = UltimaField::Encoding;



    constexpr size_t   kNameBytes   = 16;
    constexpr int64_t  kMostByte    = 99;
    constexpr int64_t  kMostWord    = 9999;
    constexpr int64_t  kMostHits    = 899;
    constexpr int64_t  kLeastHits   = 100;
    int64_t            mostWeapon   = (int64_t) Ultima4Save::GetWeaponNames().size() - 1;
    int64_t            mostArmor    = (int64_t) Ultima4Save::GetArmorNames().size() - 1;
    size_t             partyFields  = 0;



    m_ultima4 =
    {
        MakeField (Id::Name,           0, L"Name",         0x00, Encoding::HighText, 1,          kNameBytes - 1),
        MakeField (Id::Attribute,      0, L"Strength",     0x13, Encoding::Bcd1,     0,          kMostByte),
        MakeField (Id::Attribute,      1, L"Dexterity",    0x14, Encoding::Bcd1,     0,          kMostByte),
        MakeField (Id::Attribute,      2, L"Intelligence", 0x15, Encoding::Bcd1,     0,          kMostByte),
        MakeField (Id::Status,         0, L"Status",       0x12, Encoding::Letter,   0,          0),
        MakeField (Id::HitPointsLeft,  0, L"Hit points",   0x18, Encoding::Bcd2,     0,          kMostWord),
        MakeField (Id::HitPointsMost,  0, L"Hit points",   0x1A, Encoding::Bcd2,     kLeastHits, kMostHits),
        MakeField (Id::MagicPoints,    0, L"Magic points", 0x16, Encoding::Bcd1,     0,          kMostByte),
        MakeField (Id::Experience,     0, L"Experience",   0x1C, Encoding::Bcd2,     0,          kMostWord),
        MakeField (Id::EquippedWeapon, 0, L"Weapon",       0x1E, Encoding::Index,    0,          mostWeapon),
        MakeField (Id::EquippedArmor,  0, L"Armor",        0x1F, Encoding::Index,    0,          mostArmor),
    };

    m_ultima4.front().textBytes = kNameBytes;
    partyFields                 = m_ultima4.size();

    m_ultima4.push_back (MakeField (Id::Food,    0, L"Food",     Ultima4Save::kFoodAt,     Encoding::Bcd2, 0, kMostWord));
    m_ultima4.push_back (MakeField (Id::Gold,    0, L"Gold",     Ultima4Save::kGoldAt,     Encoding::Bcd2, 0, kMostWord));
    m_ultima4.push_back (MakeField (Id::Torch,   0, L"Torches",  Ultima4Save::kTorchesAt,  Encoding::Bcd1, 0, kMostByte));
    m_ultima4.push_back (MakeField (Id::Gem,     0, L"Gems",     Ultima4Save::kGemsAt,     Encoding::Bcd1, 0, kMostByte));
    m_ultima4.push_back (MakeField (Id::Key,     0, L"Keys",     Ultima4Save::kKeysAt,     Encoding::Bcd1, 0, kMostByte));
    m_ultima4.push_back (MakeField (Id::Sextant, 0, L"Sextants", Ultima4Save::kSextantsAt, Encoding::Bcd1, 0, kMostByte));

    AddItems  (Id::Weapon,  Ultima4Save::GetWeaponNames(),  Ultima4Save::kWeaponsAt,  m_ultima4);
    AddItems  (Id::Armor,   Ultima4Save::GetArmorNames(),   Ultima4Save::kArmorAt,    m_ultima4);
    AddCounts (Id::Reagent, Ultima4Save::GetReagentNames(), Ultima4Save::kReagentsAt, m_ultima4);
    AddCounts (Id::Mixture, Ultima4Save::GetMixtureNames(), Ultima4Save::kMixturesAt, m_ultima4);
    AddCounts (Id::Virtue,  Ultima4Save::GetVirtueNames(),  Ultima4Save::kVirtuesAt,  m_ultima4);

    AddUltima4Quest();

    for (UltimaField & field : std::span (m_ultima4).subspan (partyFields))
    {
        field.scope = UltimaField::Scope::Party;
        field.least = field.id == Id::Virtue ? 1 : 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaGameTables::AddUltima4Quest
//
//  The first stone and the first rune are in the high bit.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaGameTables::AddUltima4Quest()
{
    using Id       = UltimaField::Id;
    using Encoding = UltimaField::Encoding;
    using Save     = Ultima4Save;



    constexpr int     kHighBit  = 7;
    constexpr int     kKeyParts = 3;
    constexpr size_t  kFirstKey = 2;
    auto              stones    = Save::GetStoneNames();
    auto              runes     = Save::GetVirtueNames();
    auto              items     = Save::GetQuestItemNames();
    auto              flags     = Save::GetQuestFlagNames();



    for (int i = 0; i <= kHighBit; i++)
    {
        UltimaField  stone = MakeField (Id::Stone, i, stones[(size_t) i], Save::kStonesAt, Encoding::Bit, 0, 1);
        UltimaField  rune  = MakeField (Id::Rune,  i, runes[(size_t) i],  Save::kRunesAt,  Encoding::Bit, 0, 1);



        stone.bit = kHighBit - i;
        rune.bit  = kHighBit - i;
        m_ultima4.push_back (stone);
        m_ultima4.push_back (rune);
    }

    for (int item = Save::kBell; item <= Save::kCandle; item++)
    {
        UltimaField  field = MakeField (Id::QuestItem, item, items[(size_t) item], Save::kAbyssAt, Encoding::Mask, 0, 0);



        field.mask = (Byte) Save::GetQuestItemValue (item, Save::State::Used);
        field.most = field.mask;
        m_ultima4.push_back (field);
    }

    m_ultima4.push_back (MakeField (Id::QuestItem, Save::kSkull, items[Save::kSkull], Save::kSkullAt, Encoding::Byte, 0, Save::kSkullUsed));
    m_ultima4.push_back (MakeField (Id::QuestFlag, 0,            flags[0],            Save::kHornAt,  Encoding::Byte, 0, 1));
    m_ultima4.push_back (MakeField (Id::QuestFlag, 1,            flags[1],            Save::kWheelAt, Encoding::Byte, 0, 1));

    for (int part = 0; part < kKeyParts; part++)
    {
        size_t       index = kFirstKey + (size_t) part;
        UltimaField  field = MakeField (Id::QuestFlag, (int) index, flags[index], Save::kKeyPartsAt, Encoding::Bit, 0, 1);



        field.bit = part;
        m_ultima4.push_back (field);
    }
}
