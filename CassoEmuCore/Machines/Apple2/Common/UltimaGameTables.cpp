#include "Pch.h"

#include "Machines/Apple2/Common/Ultima3Save.h"
#include "Machines/Apple2/Common/UltimaGameTables.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaGameTables::UltimaGameTables
//
////////////////////////////////////////////////////////////////////////////////

UltimaGameTables::UltimaGameTables()
{
    BuildUltima3();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaGameTables::GetFields
//
////////////////////////////////////////////////////////////////////////////////

std::span<const UltimaField> UltimaGameTables::GetFields (UltimaSavedGame::Game game) const
{
    std::span<const UltimaField>  fields;



    if (game == UltimaSavedGame::Game::Ultima3)
    {
        fields = m_ultima3;
    }

    return fields;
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
//  The counts of weapons or armor, which follow the number of the equipped
//  one. Hands and skin, number 0, have no count.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaGameTables::AddItems (UltimaField::Id id, std::span<const wchar_t * const> names, size_t equippedAt, std::vector<UltimaField> & ioFields)
{
    constexpr int64_t  kMostCount = 99;



    for (size_t i = 1; i < names.size(); i++)
    {
        ioFields.push_back (MakeField (id, (int) i, names[i], equippedAt + i, UltimaField::Encoding::Bcd1, 0, kMostCount));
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
