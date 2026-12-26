#include "Pch.h"

#include "Machines/Apple2/Common/Ultima3Save.h"





//  Each terrain tile's color in ARGB, by its tile number divided by four,
//  and its name in the legend. A tile past the end of the table, a monster
//  or a ship drawn on the map, is drawn in s_kOtherTile.
static constexpr struct { uint32_t argb; const wchar_t * pszColor; const wchar_t * pszName; } s_kTerrain[] =
{
    { 0xFF2846A0, L"Blue",        L"water"             },
    { 0xFF5AA046, L"Green",       L"grass"             },
    { 0xFF96AA50, L"Olive",       L"brush"             },
    { 0xFF1E692D, L"Dark green",  L"forest"            },
    { 0xFF7D7369, L"Gray",        L"mountains"         },
    { 0xFF3C2819, L"Brown",       L"dungeon entrance"  },
    { 0xFFDCBE3C, L"Gold",        L"town"              },
    { 0xFFA8A8B4, L"Light gray",  L"castle"            },
};

static constexpr uint32_t        s_kOtherTile   = 0xFFC850C8;
static constexpr uint32_t        s_kPartyMark   = 0xFFFFFFFF;
static constexpr uint32_t        s_kPartyEdge   = 0xFF000000;
static constexpr uint32_t        s_kHatchDark   = 0xFF282828;
static constexpr uint32_t        s_kHatchLight  = 0xFFC8C8C8;
static constexpr int             s_kTilePixels  = 5;

static constexpr const wchar_t * s_kpszArmor[] =
{
    L"Skin", L"Cloth", L"Leather", L"Chain", L"Plate", L"+2 chain", L"+2 plate", L"Exotic",
};

static constexpr const wchar_t * s_kpszWeapons[] =
{
    L"Hands", L"Dagger", L"Mace", L"Sling", L"Axe", L"Bow", L"Sword", L"2-handed sword",
    L"+2 axe", L"+2 bow", L"+2 sword", L"Gloves", L"+4 axe", L"+4 bow", L"+4 sword", L"Exotic",
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::IsBcd
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima3Save::IsBcd (Byte value)
{
    constexpr Byte  kDigitMax = 9;
    constexpr int   kNibble   = 4;
    constexpr Byte  kLowMask  = 0x0F;



    return (value >> kNibble) <= kDigitMax && (value & kLowMask) <= kDigitMax;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::ReadBcd
//
//  `count` bytes of binary-coded decimal at `at`, the most significant
//  first: 01 23 as 123.
//
////////////////////////////////////////////////////////////////////////////////

int Ultima3Save::ReadBcd (std::span<const Byte> bytes, size_t at, size_t count)
{
    constexpr int   kNibble   = 4;
    constexpr int   kTen      = 10;
    constexpr int   kHundred  = 100;
    constexpr Byte  kLowMask  = 0x0F;
    int             value     = 0;



    for (size_t i = 0; i < count; i++)
    {
        Byte  b = bytes[at + i];

        value = value * kHundred + (b >> kNibble) * kTen + (b & kLowMask);
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::TryReadCharacter
//
//  One 64-byte character, or false when the slot is empty: its name isn't
//  high-bit ASCII letters, or a stat isn't decimal.
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima3Save::TryReadCharacter (std::span<const Byte> record, Character & outCharacter)
{
    constexpr size_t  kQuestsAt     = 0x0E;
    constexpr size_t  kTorchesAt    = 0x0F;
    constexpr size_t  kStatusAt     = 0x11;
    constexpr size_t  kStrengthAt   = 0x12;
    constexpr size_t  kDexterityAt  = 0x13;
    constexpr size_t  kIntellectAt  = 0x14;
    constexpr size_t  kWisdomAt     = 0x15;
    constexpr size_t  kRaceAt       = 0x16;
    constexpr size_t  kClassAt      = 0x17;
    constexpr size_t  kSexAt        = 0x18;
    constexpr size_t  kMagicAt      = 0x19;
    constexpr size_t  kHitPointsAt  = 0x1A;
    constexpr size_t  kMaxHitsAt    = 0x1C;
    constexpr size_t  kExperienceAt = 0x1E;
    constexpr size_t  kFoodAt       = 0x20;
    constexpr size_t  kGoldAt       = 0x23;
    constexpr size_t  kGemsAt       = 0x25;
    constexpr size_t  kKeysAt       = 0x26;
    constexpr size_t  kPowdersAt    = 0x27;
    constexpr size_t  kArmorAt      = 0x28;
    constexpr size_t  kWeaponAt     = 0x30;
    constexpr size_t  kWordBytes    = 2;
    constexpr Byte    kHighBit      = 0x80;
    constexpr Byte    kFirstChar    = 0xA0;
    bool              isValid       = record.size() >= kRecordBytes && record[0] >= kFirstChar;



    for (size_t i = 0; isValid && i < kNameBytes && record[i] != 0; i++)
    {
        isValid = record[i] >= kFirstChar;
    }

    for (size_t at = kStrengthAt; isValid && at <= kWisdomAt; at++)
    {
        isValid = IsBcd (record[at]);
    }

    if (!isValid)
    {
        return false;
    }

    outCharacter = Character();

    for (size_t i = 0; i < kNameBytes && record[i] != 0; i++)
    {
        outCharacter.name += (wchar_t) (record[i] & ~kHighBit);
    }

    outCharacter.status         = (wchar_t) (record[kStatusAt] & ~kHighBit);
    outCharacter.race           = (wchar_t) (record[kRaceAt]   & ~kHighBit);
    outCharacter.characterClass = (wchar_t) (record[kClassAt]  & ~kHighBit);
    outCharacter.sex            = (wchar_t) (record[kSexAt]    & ~kHighBit);
    outCharacter.strength       = ReadBcd (record, kStrengthAt,   1);
    outCharacter.dexterity      = ReadBcd (record, kDexterityAt,  1);
    outCharacter.intelligence   = ReadBcd (record, kIntellectAt,  1);
    outCharacter.wisdom         = ReadBcd (record, kWisdomAt,     1);
    outCharacter.magic          = ReadBcd (record, kMagicAt,      1);
    outCharacter.hitPoints      = ReadBcd (record, kHitPointsAt,  kWordBytes);
    outCharacter.maxHitPoints   = ReadBcd (record, kMaxHitsAt,    kWordBytes);
    outCharacter.experience     = ReadBcd (record, kExperienceAt, kWordBytes);
    outCharacter.food           = ReadBcd (record, kFoodAt,       kWordBytes);
    outCharacter.gold           = ReadBcd (record, kGoldAt,       kWordBytes);
    outCharacter.armor          = record[kArmorAt];
    outCharacter.weapon         = record[kWeaponAt];
    outCharacter.torches        = ReadBcd (record, kTorchesAt,    1);
    outCharacter.gems           = ReadBcd (record, kGemsAt,       1);
    outCharacter.keys           = ReadBcd (record, kKeysAt,       1);
    outCharacter.powders        = ReadBcd (record, kPowdersAt,    1);
    outCharacter.quests         = record[kQuestsAt];

    //  The counts follow the number of the equipped item, from item 1.
    for (size_t i = 1; i < outCharacter.armorCounts.size(); i++)
    {
        outCharacter.armorCounts[i] = ReadBcd (record, kArmorAt + i, 1);
    }

    for (size_t i = 1; i < outCharacter.weaponCounts.size(); i++)
    {
        outCharacter.weaponCounts[i] = ReadBcd (record, kWeaponAt + i, 1);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::HasQuest
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima3Save::HasQuest (const Character & character, Quest quest)
{
    return (character.quests & (1 << (int) quest)) != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::TryReadParty
//
//  The party, or false when none is formed: its size isn't 1 to 4, it's
//  off the map, or a member's roster slot isn't 1 to 20.
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima3Save::TryReadParty (std::span<const Byte> sectors, const Layout & layout, Party & outParty)
{
    constexpr size_t  kSizeAt  = 1;
    constexpr size_t  kXAt     = 3;
    constexpr size_t  kYAt     = 4;
    constexpr size_t  kSlotsAt = 6;
    bool              isValid  = sectors.size() == kImageBytes;



    if (!isValid)
    {
        return false;
    }

    outParty      = Party();
    outParty.size = sectors[layout.partyAt + kSizeAt];
    outParty.x    = sectors[layout.partyAt + kXAt];
    outParty.y    = sectors[layout.partyAt + kYAt];
    isValid       = outParty.size >= 1 && outParty.size <= kMaxParty && outParty.x < kMapSide && outParty.y < kMapSide;

    for (int i = 0; isValid && i < outParty.size; i++)
    {
        int  slot = sectors[layout.partyAt + kSlotsAt + (size_t) i];

        isValid = slot >= 1 && slot <= kRosterSlots;
        outParty.slots.push_back (slot - 1);
    }

    return isValid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::IsFound
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima3Save::IsFound (std::span<const Byte> sectors)
{
    Layout  layout;



    return TryFindLayout (sectors, layout);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::IsLayoutFound
//
//  A party is formed, each member's character can be read, and nearly all
//  of the map is terrain: the rest is monsters and ships drawn on it.
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima3Save::IsLayoutFound (std::span<const Byte> sectors, const Layout & layout)
{
    constexpr int   kTerrainPercent = 90;
    constexpr int   kPercent        = 100;
    constexpr Byte  kTileStep       = 4;
    Party           party;
    Character       character;
    int             terrain         = 0;
    bool            isFound         = TryReadParty (sectors, layout, party);



    for (int i = 0; isFound && i < party.size; i++)
    {
        isFound = TryReadCharacter (sectors.subspan (layout.membersAt + (size_t) i * kRecordBytes, kRecordBytes), character);
    }

    if (!isFound)
    {
        return false;
    }

    for (size_t i = 0; i < kMapBytes; i++)
    {
        Byte  tile = sectors[layout.mapAt + i];

        if (tile % kTileStep == 0 && tile / kTileStep < (Byte) std::size (s_kTerrain))
        {
            terrain++;
        }
    }

    return terrain * kPercent >= (int) kMapBytes * kTerrainPercent;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::TryFindLayout
//
//  Every part of the saved game is one sector later in the second layout
//  than in the first.
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima3Save::TryFindLayout (std::span<const Byte> sectors, Layout & outLayout)
{
    Layout  layout;
    bool    isFound = false;



    for (int i = 0; !isFound && i < kLayouts; i++)
    {
        size_t  laterBy = (size_t) i * kSectorBytes;

        layout.partyAt   = kPartyAt   + laterBy;
        layout.membersAt = kMembersAt + laterBy;
        layout.rosterAt  = kRosterAt  + laterBy;
        layout.mapAt     = kMapAt     + laterBy;
        isFound          = IsLayoutFound (sectors, layout);
    }

    if (isFound)
    {
        outLayout = layout;
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::RenderMap
//
//  Each tile s_kTilePixels square in its terrain's color, the party's tile
//  a white square with a black edge, and the rows a sector that couldn't
//  be read covers in dark and light diagonal stripes.
//
////////////////////////////////////////////////////////////////////////////////

void Ultima3Save::RenderMap (std::span<const Byte> sectors, std::span<const bool> unreadable, const Layout & layout, int partyX, int partyY, std::vector<uint32_t> & outBgra, int & outWidth, int & outHeight)
{
    constexpr Byte  kTileStep    = 4;
    constexpr int   kStripeWidth = 2;
    int             side         = kMapSide * s_kTilePixels;
    size_t          rowBytes     = (size_t) kMapSide;



    outWidth  = side;
    outHeight = side;
    outBgra.assign ((size_t) side * (size_t) side, s_kOtherTile);

    for (int y = 0; y < kMapSide; y++)
    {
        size_t  rowAt   = layout.mapAt + (size_t) y * rowBytes;
        size_t  sector  = rowAt / kSectorBytes;
        bool    isLost  = sector < unreadable.size() && unreadable[sector];

        for (int x = 0; x < kMapSide; x++)
        {
            Byte      tile    = sectors[rowAt + (size_t) x];
            size_t    terrain = tile / kTileStep;
            bool      isParty = x == partyX && y == partyY;
            uint32_t  argb    = (tile % kTileStep == 0 && terrain < std::size (s_kTerrain)) ? s_kTerrain[terrain].argb : s_kOtherTile;

            for (int py = 0; py < s_kTilePixels; py++)
            {
                for (int px = 0; px < s_kTilePixels; px++)
                {
                    int       column = x * s_kTilePixels + px;
                    int       row    = y * s_kTilePixels + py;
                    bool      isEdge = px == 0 || py == 0 || px == s_kTilePixels - 1 || py == s_kTilePixels - 1;
                    uint32_t  pixel  = argb;

                    if (isLost)
                    {
                        pixel = ((column + row) / kStripeWidth) % 2 == 0 ? s_kHatchDark : s_kHatchLight;
                    }

                    if (isParty)
                    {
                        pixel = isEdge ? s_kPartyEdge : s_kPartyMark;
                    }

                    outBgra[(size_t) row * (size_t) side + (size_t) column] = pixel;
                }
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::GetRaceName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima3Save::GetRaceName (wchar_t letter)
{
    switch (letter)
    {
        case L'H': return L"Human";
        case L'E': return L"Elf";
        case L'D': return L"Dwarf";
        case L'B': return L"Bobbit";
        case L'F': return L"Fuzzy";
        default:   return std::wstring (1, letter);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::GetClassName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima3Save::GetClassName (wchar_t letter)
{
    switch (letter)
    {
        case L'F': return L"fighter";
        case L'C': return L"cleric";
        case L'W': return L"wizard";
        case L'T': return L"thief";
        case L'P': return L"paladin";
        case L'B': return L"barbarian";
        case L'L': return L"lark";
        case L'I': return L"illusionist";
        case L'D': return L"druid";
        case L'A': return L"alchemist";
        case L'R': return L"ranger";
        default:   return std::wstring (1, letter);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::GetSexName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima3Save::GetSexName (wchar_t letter)
{
    switch (letter)
    {
        case L'M': return L"male";
        case L'F': return L"female";
        default:   return L"other";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::GetStatusName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima3Save::GetStatusName (wchar_t letter)
{
    switch (letter)
    {
        case L'G': return L"Good";
        case L'P': return L"Poisoned";
        case L'D': return L"Dead";
        case L'A': return L"Ashes";
        default:   return std::wstring (1, letter);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::GetArmorName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima3Save::GetArmorName (int armor)
{
    bool  isKnown = armor >= 0 && armor < (int) std::size (s_kpszArmor);



    return isKnown ? std::wstring (s_kpszArmor[armor]) : std::format (L"Armor {}", armor);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::GetWeaponName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima3Save::GetWeaponName (int weapon)
{
    bool  isKnown = weapon >= 0 && weapon < (int) std::size (s_kpszWeapons);



    return isKnown ? std::wstring (s_kpszWeapons[weapon]) : std::format (L"Weapon {}", weapon);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::GetArmorNames
//
////////////////////////////////////////////////////////////////////////////////

std::span<const wchar_t * const> Ultima3Save::GetArmorNames()
{
    return s_kpszArmor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::GetWeaponNames
//
////////////////////////////////////////////////////////////////////////////////

std::span<const wchar_t * const> Ultima3Save::GetWeaponNames()
{
    return s_kpszWeapons;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::MakeParagraph
//
////////////////////////////////////////////////////////////////////////////////

Paragraph Ultima3Save::MakeParagraph (std::vector<Run> runs)
{
    Paragraph  paragraph;



    paragraph.runs = std::move (runs);

    return paragraph;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::MakeTable
//
//  An empty table of characters with its column headings.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<RecordTable> Ultima3Save::MakeTable()
{
    auto  table = std::make_shared<RecordTable>();



    table->headings = { L"Name", L"Race", L"Class", L"Sex", L"Status", L"Str / Dex / Int / Wis",
                        L"HP", L"MP", L"Exp", L"Food", L"Gold", L"Armor", L"Weapon" };

    return table;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::MakeTableParagraph
//
////////////////////////////////////////////////////////////////////////////////

Paragraph Ultima3Save::MakeTableParagraph (std::shared_ptr<const RecordTable> table)
{
    Paragraph  paragraph;



    paragraph.table = std::move (table);

    return paragraph;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::MakeLabel
//
////////////////////////////////////////////////////////////////////////////////

Run Ultima3Save::MakeLabel (const std::wstring & text)
{
    return Run { text, false, false, false, RunColor::Muted };
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::MakeValue
//
////////////////////////////////////////////////////////////////////////////////

Run Ultima3Save::MakeValue (const std::wstring & text)
{
    return Run { text, true, false, false, RunColor::Keyword };
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::GetHealthColor
//
//  Green at full hit points, red at a quarter or less, and the text color
//  between.
//
////////////////////////////////////////////////////////////////////////////////

RunColor Ultima3Save::GetHealthColor (int hitPoints, int maxHitPoints)
{
    constexpr int  kLowQuarters = 4;



    return (maxHitPoints > 0 && hitPoints >= maxHitPoints)          ? RunColor::Good
         : (hitPoints * kLowQuarters <= maxHitPoints)               ? RunColor::Bad
                                                                    : RunColor::Text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::AddCharacter
//
//  One character as a short block, one fact to a line, which reads in a
//  narrow pane: the name in bold and the race, class and sex, then the
//  status, in red unless good, the stats, hit and magic points,
//  experience, food, gold, armor and weapon.
//
////////////////////////////////////////////////////////////////////////////////

void Ultima3Save::AddCharacter (const Character & character, RecordTable & ioTable)
{
    std::wstring         sex     = GetSexName (character.sex);
    bool                 isGood  = character.status == L'G';
    bool                 isDead  = character.status == L'D' || character.status == L'A';
    RunColor             status  = isGood ? RunColor::Good : RunColor::Bad;
    RunColor             health  = GetHealthColor (character.hitPoints, character.maxHitPoints);
    RecordTable::Record  record;



    record.cells = { Run { character.name, true, false, false, isDead ? RunColor::Bad : RunColor::Text },
                     Run { GetRaceName (character.race) },
                     Run { GetClassName (character.characterClass) },
                     Run { sex },
                     Run { GetStatusName (character.status), true, false, false, status },
                     Run { std::format (L"{} / {} / {} / {}", character.strength, character.dexterity, character.intelligence, character.wisdom) },
                     Run { std::format (L"{} / {}", character.hitPoints, character.maxHitPoints), true, false, false, health },
                     Run { std::format (L"{}", character.magic) },
                     Run { std::format (L"{}", character.experience) },
                     Run { std::format (L"{}", character.food) },
                     Run { std::format (L"{}", character.gold) },
                     Run { GetArmorName (character.armor) },
                     Run { GetWeaponName (character.weapon) } };

    record.card.push_back (MakeParagraph ({ Run { character.name, true, false, false, isDead ? RunColor::Bad : RunColor::Text },
                                            Run { std::format (L"   {} {}, {}", GetRaceName (character.race), GetClassName (character.characterClass), sex),
                                                  false, true, false, RunColor::Muted } }));
    record.card.push_back (MakeParagraph ({ Run { GetStatusName (character.status), true, false, false, status },
                                            MakeLabel (L"   HP "), Run { std::format (L"{} / {}", character.hitPoints, character.maxHitPoints), true, false, false, health },
                                            MakeLabel (L"   MP "), MakeValue (std::format (L"{}", character.magic)) }));
    record.card.push_back (MakeParagraph ({ MakeLabel (L"Str "),    MakeValue (std::format (L"{}", character.strength)),
                                            MakeLabel (L"   Dex "), MakeValue (std::format (L"{}", character.dexterity)),
                                            MakeLabel (L"   Int "), MakeValue (std::format (L"{}", character.intelligence)),
                                            MakeLabel (L"   Wis "), MakeValue (std::format (L"{}", character.wisdom)) }));
    record.card.push_back (MakeParagraph ({ MakeLabel (L"Exp "),     MakeValue (std::format (L"{}", character.experience)),
                                            MakeLabel (L"   Food "), MakeValue (std::format (L"{}", character.food)),
                                            MakeLabel (L"   Gold "), MakeValue (std::format (L"{}", character.gold)) }));
    record.card.push_back (MakeParagraph ({ MakeLabel (L"Armor "),     Run { GetArmorName (character.armor) },
                                            MakeLabel (L"   Weapon "), Run { GetWeaponName (character.weapon) } }));
    ioTable.records.push_back (std::move (record));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::AddLegend
//
//  What the map's colors indicate, as one paragraph that wraps to the
//  pane. Hovering over a tile shows its terrain, so the legend is short.
//
////////////////////////////////////////////////////////////////////////////////

void Ultima3Save::AddLegend (std::vector<Paragraph> & ioParagraphs)
{
    std::vector<Run>  runs;
    Paragraph         legend;



    runs.push_back (Run { L"Party", false, false, false, RunColor::Muted, s_kPartyMark });

    for (const auto & terrain : s_kTerrain)
    {
        std::wstring  name = terrain.pszName;

        name[0] = (wchar_t) towupper (name[0]);
        runs.push_back (Run { name, false, false, false, RunColor::Muted, terrain.argb });
    }

    runs.push_back (Run { L"Monster or ship", false, false, false, RunColor::Muted, s_kOtherTile });
    runs.push_back (Run { L"Couldn't be read",   false, false, false, RunColor::Muted, kHatchedSwatch });

    legend.runs     = std::move (runs);
    legend.isLegend = true;
    ioParagraphs.push_back (std::move (legend));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::LabelMap
//
//  A tip for each of the map's tiles: its column and row, then what is
//  there with the color the map draws it in. The party's tile has the
//  party and the terrain under it, and a row an unreadable sector covers
//  says so.
//
////////////////////////////////////////////////////////////////////////////////

void Ultima3Save::LabelMap (std::span<const Byte> sectors, std::span<const bool> unreadable, const Layout & layout, int partyX, int partyY, Paragraph & ioMap)
{
    constexpr Byte  kTileStep = 4;



    ioMap.tipCell    = s_kTilePixels;
    ioMap.tipLeft    = 0;
    ioMap.tipTop     = 0;
    ioMap.tipColumns = kMapSide;
    ioMap.tips.assign ((size_t) kMapSide * (size_t) kMapSide, PictureTip());

    for (int y = 0; y < kMapSide; y++)
    {
        size_t  rowAt   = layout.mapAt + (size_t) y * (size_t) kMapSide;
        size_t  sector  = rowAt / kSectorBytes;
        bool    isLost  = sector < unreadable.size() && unreadable[sector];

        for (int x = 0; x < kMapSide; x++)
        {
            Byte          tile      = sectors[rowAt + (size_t) x];
            size_t        terrain   = tile / kTileStep;
            bool          isTerrain = tile % kTileStep == 0 && terrain < std::size (s_kTerrain);
            PictureTip  & tip       = ioMap.tips[(size_t) y * (size_t) kMapSide + (size_t) x];
            std::wstring  name      = isTerrain ? std::wstring (s_kTerrain[terrain].pszName) : std::wstring (L"monster or ship");

            name[0] = (wchar_t) towupper (name[0]);

            tip.lines.push_back ({ 0, std::format (L"Column {}, row {}", x, y) });

            if (isLost)
            {
                tip.lines.push_back ({ kHatchedSwatch, L"Couldn't be read" });
                continue;
            }

            if (x == partyX && y == partyY)
            {
                tip.lines.push_back ({ s_kPartyMark, L"The party" });
            }

            tip.lines.push_back ({ isTerrain ? s_kTerrain[terrain].argb : s_kOtherTile, name });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::Decode
//
//  The title, the map with the party marked and its legend, the members
//  in party order, and the other characters on the roster. A member's
//  roster slot has the character as it was when the party formed, so it
//  isn't listed again.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ultima3Save::Decode (std::span<const Byte> sectors, std::span<const bool> unreadable, DecodedFile & outFile, std::wstring & outError)
{
    HRESULT    hr       = S_OK;
    Layout     layout;
    Party      party;
    Character  character;
    Paragraph  map;
    auto       members  = MakeTable();
    auto       roster   = MakeTable();
    bool       isFound  = TryFindLayout (sectors, layout);
    bool       isParty  = false;



    outFile        = DecodedFile();
    outFile.format = FileFormat::UltimaSave;
    outFile.kind   = DecodedFile::Kind::Document;

    CBRFEx (isFound, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), outError = L"The disk doesn't have an Ultima III saved game.");

    isParty = TryReadParty (sectors, layout, party);
    CBRAEx (isParty, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    RenderMap (sectors, unreadable, layout, party.x, party.y, map.picture, map.width, map.height);
    LabelMap  (sectors, unreadable, layout, party.x, party.y, map);

    map.pingX   = party.x * s_kTilePixels + s_kTilePixels / 2;
    map.pingY   = party.y * s_kTilePixels + s_kTilePixels / 2;
    map.canZoom = true;

    outFile.paragraphs.push_back (MakeParagraph ({ Run { L"Ultima III: Exodus", true } }));
    outFile.paragraphs.push_back (MakeParagraph ({ Run { std::format (L"Saved game, the party at column {}, row {}", party.x, party.y), false, false, false, RunColor::Muted } }));
    outFile.paragraphs.push_back (std::move (map));
    AddLegend (outFile.paragraphs);

    members->title = L"Party";
    roster->title  = L"Roster";

    for (int i = 0; i < party.size; i++)
    {
        if (TryReadCharacter (sectors.subspan (layout.membersAt + (size_t) i * kRecordBytes, kRecordBytes), character))
        {
            AddCharacter (character, *members);
        }
    }

    outFile.paragraphs.push_back (Paragraph());
    outFile.paragraphs.push_back (MakeTableParagraph (members));
    outFile.paragraphs.push_back (Paragraph());

    for (int slot = 0; slot < kRosterSlots; slot++)
    {
        bool  isMember = std::find (party.slots.begin(), party.slots.end(), slot) != party.slots.end();

        if (!isMember && TryReadCharacter (sectors.subspan (layout.rosterAt + (size_t) slot * kRecordBytes, kRecordBytes), character))
        {
            AddCharacter (character, *roster);
        }
    }

    outFile.paragraphs.push_back (MakeTableParagraph (roster));
Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save::GetTransportName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima3Save::GetTransportName (int transport)
{
    constexpr int  kHorse = 0x14;
    constexpr int  kShip  = 0x16;



    switch (transport)
    {
        case kOnFoot: return L"On foot";
        case kHorse:  return L"Horse";
        case kShip:   return L"Ship";
        default:      return std::format (L"Transport {}", transport);
    }
}
