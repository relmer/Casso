#include "Pch.h"

#include "Machines/Apple2/Common/Ultima1Save.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/Ultima1Map.h"
#include "Machines/Apple2/Common/UltimaFields.h"
#include "Machines/Apple2/Common/UltimaRules.h"





//  The items by their numbers. The first of each list is for none.
static constexpr const wchar_t * s_kArmor[]     = { L"Skin", L"Leather armor", L"Chain mail", L"Plate mail", L"Vacuum suit", L"Reflect suit" };
static constexpr const wchar_t * s_kWeapons[]   = { L"Hands", L"Dagger", L"Mace", L"Axe", L"Rope and spikes", L"Sword", L"Great sword",
                                                    L"Bow and arrows", L"Amulet", L"Wand", L"Staff", L"Triangle", L"Pistol",
                                                    L"Light sword", L"Phazor", L"Blaster" };
static constexpr const wchar_t * s_kSpells[]    = { L"Prayer", L"Open", L"Unlock", L"Magic missile", L"Steal", L"Ladder down", L"Ladder up",
                                                    L"Blink", L"Create", L"Destroy", L"Kill" };
static constexpr const wchar_t * s_kTransport[] = { L"On foot", L"Horse", L"Cart", L"Raft", L"Frigate", L"Aircar", L"Shuttle", L"Phantom",
                                                    L"Star cruiser", L"Battle base", L"Time machine" };
static constexpr const wchar_t * s_kGems[]      = { L"Red gem", L"Green gem", L"Blue gem", L"White gem" };





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::ReadWord
//
////////////////////////////////////////////////////////////////////////////////

int Ultima1Save::ReadWord (std::span<const Byte> bytes, size_t at)
{
    constexpr int  kByteBits = 8;



    return bytes[at] | (bytes[at + 1] << kByteBits);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::AddCounts
//
//  Each name whose count, a byte from `at` on, isn't zero.
//
////////////////////////////////////////////////////////////////////////////////

void Ultima1Save::AddCounts (std::span<const Byte> vars, size_t at, std::span<const wchar_t * const> names, Character & ioCharacter)
{
    for (size_t i = 0; i < names.size(); i++)
    {
        if (vars[at + i] != 0)
        {
            ioCharacter.inventory.emplace_back (names[i], vars[at + i]);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::TryReadVars
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima1Save::TryReadVars (const std::vector<Byte> & sectors, std::vector<Byte> & outVars)
{
    HRESULT       hr      = S_OK;
    ProDosVolume  volume (sectors);
    FilePayload   vars;
    bool          isSized = false;



    hr = volume.Read (FilePath::Parse ("U1.VARS"), vars);
    CHR (hr);

    isSized = vars.bytes.size() >= kVarsBytes;
    CBR (isSized);

    outVars = std::move (vars.bytes);

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::TryParse
//
//  The sex is 1 for female, and the name ends at a zero. The hit points, the
//  attributes, the gold, the race and the class from 1, the food, and the
//  experience are words. False for a race or class out of range.
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima1Save::TryParse (std::span<const Byte> vars, Character & outCharacter)
{
    constexpr Byte    kLandMask   = 0x03;
    constexpr size_t  kWordBytes  = 2;
    constexpr int     kKinds      = 4;
    constexpr Byte    kFirstGlyph = 0x20;
    int               race        = 0;
    int               kind        = 0;



    if (vars.size() < kVarsBytes)
    {
        return false;
    }

    race = ReadWord (vars, kRaceAt);
    kind = ReadWord (vars, kClassAt);

    if (race < 1 || race > kKinds || kind < 1 || kind > kKinds || vars[kNameAt] < kFirstGlyph)
    {
        return false;
    }

    outCharacter = Character();

    for (size_t i = 0; i < kNameBytes && vars[kNameAt + i] >= kFirstGlyph; i++)
    {
        outCharacter.name += (wchar_t) vars[kNameAt + i];
    }

    outCharacter.x              = vars[kXAt];
    outCharacter.y              = vars[kYAt];
    outCharacter.isFemale       = vars[kSexAt] == 1;
    outCharacter.race           = race;
    outCharacter.characterClass = kind;
    outCharacter.hitPoints      = ReadWord (vars, kHitsAt);
    outCharacter.strength       = ReadWord (vars, kHitsAt + kWordBytes);
    outCharacter.agility        = ReadWord (vars, kHitsAt + kWordBytes * 2);
    outCharacter.stamina        = ReadWord (vars, kHitsAt + kWordBytes * 3);
    outCharacter.charisma       = ReadWord (vars, kHitsAt + kWordBytes * 4);
    outCharacter.wisdom         = ReadWord (vars, kHitsAt + kWordBytes * 5);
    outCharacter.intelligence   = ReadWord (vars, kHitsAt + kWordBytes * 6);
    outCharacter.gold           = ReadWord (vars, kGoldAt);
    outCharacter.food           = ReadWord (vars, kFoodAt);
    outCharacter.continent      = vars[kLandAt] & kLandMask;
    outCharacter.transport      = vars[kTransportAt];
    outCharacter.experience     = ReadWord (vars, kExperienceAt);
    outCharacter.level          = UltimaRules::GetLevel (UltimaSavedGame::Game::Ultima1, outCharacter.experience).value_or (0);

    if (vars[kWeaponAt] >= 1 && vars[kWeaponAt] < std::size (s_kWeapons))
    {
        outCharacter.weapon = s_kWeapons[vars[kWeaponAt]];
    }

    if (vars[kArmorAt] >= 1 && vars[kArmorAt] < std::size (s_kArmor))
    {
        outCharacter.armor = s_kArmor[vars[kArmorAt]];
    }

    if (vars[kSpellAt] >= 1 && vars[kSpellAt] < std::size (s_kSpells))
    {
        outCharacter.spell = s_kSpells[vars[kSpellAt]];
    }

    AddCounts (vars, kArmorsAt   + 1, std::span (s_kArmor).subspan (1),     outCharacter);
    AddCounts (vars, kWeaponsAt  + 1, std::span (s_kWeapons).subspan (1),   outCharacter);
    AddCounts (vars, kSpellsAt   + 1, std::span (s_kSpells).subspan (1),    outCharacter);
    AddCounts (vars, kVehiclesAt + 1, std::span (s_kTransport).subspan (1), outCharacter);
    AddCounts (vars, kGemsAt,         s_kGems,                              outCharacter);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::IsFound
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima1Save::IsFound (const std::vector<Byte> & sectors)
{
    std::vector<Byte>  vars;
    Character          character;



    return TryReadVars (sectors, vars) && TryParse (vars, character);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::TryFindRecord
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima1Save::TryFindRecord (const std::vector<Byte> & sectors, std::vector<size_t> & outPlaces)
{
    HRESULT  hr      = S_OK;
    bool     isFound = IsFound (sectors);



    static_assert (ProDosVolume::kNoOffset == UltimaFields::kNoPlace);

    outPlaces.clear();

    CBR (isFound);

    hr = ProDosVolume (sectors).GetFileByteOffsets (FilePath::Parse ("U1.VARS"), outPlaces);
    CHR (hr);

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::GetRaceName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima1Save::GetRaceName (int race)
{
    switch (race)
    {
        case 1:  return L"Human";
        case 2:  return L"Elf";
        case 3:  return L"Dwarf";
        case 4:  return L"Bobbit";
        default: return std::format (L"Race {}", race);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::GetClassName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima1Save::GetClassName (int characterClass)
{
    switch (characterClass)
    {
        case 1:  return L"Fighter";
        case 2:  return L"Cleric";
        case 3:  return L"Wizard";
        case 4:  return L"Thief";
        default: return std::format (L"Class {}", characterClass);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::GetWeaponName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima1Save::GetWeaponName (int weapon)
{
    bool  isKnown = weapon >= 0 && weapon < (int) std::size (s_kWeapons);



    return isKnown ? std::wstring (s_kWeapons[weapon]) : std::format (L"Weapon {}", weapon);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::GetWeaponNames
//
////////////////////////////////////////////////////////////////////////////////

std::span<const wchar_t * const> Ultima1Save::GetWeaponNames()
{
    return s_kWeapons;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::GetArmorName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima1Save::GetArmorName (int armor)
{
    bool  isKnown = armor >= 0 && armor < (int) std::size (s_kArmor);



    return isKnown ? std::wstring (s_kArmor[armor]) : std::format (L"Armor {}", armor);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::GetArmorNames
//
////////////////////////////////////////////////////////////////////////////////

std::span<const wchar_t * const> Ultima1Save::GetArmorNames()
{
    return s_kArmor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::GetSpellName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima1Save::GetSpellName (int spell)
{
    bool  isKnown = spell >= 0 && spell < (int) std::size (s_kSpells);



    return isKnown ? std::wstring (s_kSpells[spell]) : std::format (L"Spell {}", spell);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::GetSpellNames
//
////////////////////////////////////////////////////////////////////////////////

std::span<const wchar_t * const> Ultima1Save::GetSpellNames()
{
    return s_kSpells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::GetTransportName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima1Save::GetTransportName (int transport)
{
    bool  isKnown = transport >= 0 && transport < (int) std::size (s_kTransport);



    return isKnown ? std::wstring (s_kTransport[transport]) : std::format (L"Transport {}", transport);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::GetTransportNames
//
////////////////////////////////////////////////////////////////////////////////

std::span<const wchar_t * const> Ultima1Save::GetTransportNames()
{
    return s_kTransport;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::GetGemNames
//
////////////////////////////////////////////////////////////////////////////////

std::span<const wchar_t * const> Ultima1Save::GetGemNames()
{
    return s_kGems;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::MakeParagraph
//
////////////////////////////////////////////////////////////////////////////////

Paragraph Ultima1Save::MakeParagraph (std::vector<Run> runs)
{
    Paragraph  paragraph;



    paragraph.runs = std::move (runs);

    return paragraph;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::MakeLabel
//
////////////////////////////////////////////////////////////////////////////////

Run Ultima1Save::MakeLabel (const std::wstring & text)
{
    return Run { text, false, false, false, RunColor::Muted };
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::MakeValue
//
////////////////////////////////////////////////////////////////////////////////

Run Ultima1Save::MakeValue (const std::wstring & text)
{
    return Run { text, true, false, false, RunColor::Keyword };
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::Decode
//
//  The saved game without its map, which is on the game disk.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ultima1Save::Decode (const std::vector<Byte> & sectors, std::span<const bool> unreadable, DecodedFile & outFile, std::wstring & outError)
{
    UNREFERENCED_PARAMETER (unreadable);

    return DecodeWithMap (sectors, nullptr, outFile, outError);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save::DecodeWithMap
//
//  The title and position, the player's continent with the player marked
//  when the game disk is given, then the character: name, race, class and
//  sex, hit points, food and gold, the six stats, the readied weapon and
//  armor, and the inventory.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ultima1Save::DecodeWithMap (const std::vector<Byte> & sectors, const std::vector<Byte> * gameSectors, DecodedFile & outFile, std::wstring & outError)
{
    HRESULT                                                     hr       = S_OK;
    std::vector<Byte>                                           vars;
    Character                                                   c;
    std::wstring                                                items;
    bool                                                        isParsed = false;
    std::array<Ultima1Map::Continent, Ultima1Map::kContinents>  continents;



    outFile        = DecodedFile();
    outFile.format = FileFormat::UltimaSave;
    outFile.kind   = DecodedFile::Kind::Document;

    isParsed = TryReadVars (sectors, vars) && TryParse (vars, c);
    CBRFEx (isParsed, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), outError = L"The disk doesn't have an Ultima I saved game.");

    outFile.paragraphs.push_back (MakeParagraph ({ Run { L"Ultima I: The Beginning", true } }));
    outFile.paragraphs.push_back (MakeParagraph ({ Run { std::format (L"Saved game, the player in {} at column {}, row {}", Ultima1Map::GetContinentName (c.continent), c.x, c.y), false, false, false, RunColor::Muted } }));

    if (gameSectors != nullptr && Ultima1Map::TryReadGameDisk (*gameSectors, continents))
    {
        Paragraph  map;

        Ultima1Map::RenderMap (continents[(size_t) c.continent], c.x, c.y, map);
        outFile.paragraphs.push_back (std::move (map));
        Ultima1Map::AddLegend (outFile.paragraphs, true);
    }

    outFile.paragraphs.push_back (Paragraph());
    outFile.paragraphs.push_back (MakeParagraph ({ Run { c.name, true },
                                                   Run { std::format (L"   {} {}, {}", GetRaceName (c.race), GetClassName (c.characterClass), c.isFemale ? L"female" : L"male"), false, true, false, RunColor::Muted } }));
    outFile.paragraphs.push_back (MakeParagraph ({ MakeLabel (L"HP "),      MakeValue (std::format (L"{}", c.hitPoints)),
                                                   MakeLabel (L"   Food "), MakeValue (std::format (L"{}", c.food)),
                                                   MakeLabel (L"   Coin "), MakeValue (std::format (L"{}", c.gold)) }));
    outFile.paragraphs.push_back (MakeParagraph ({ MakeLabel (L"Str "),     MakeValue (std::format (L"{}", c.strength)),
                                                   MakeLabel (L"   Agi "),  MakeValue (std::format (L"{}", c.agility)),
                                                   MakeLabel (L"   Sta "),  MakeValue (std::format (L"{}", c.stamina)) }));
    outFile.paragraphs.push_back (MakeParagraph ({ MakeLabel (L"Cha "),     MakeValue (std::format (L"{}", c.charisma)),
                                                   MakeLabel (L"   Wis "),  MakeValue (std::format (L"{}", c.wisdom)),
                                                   MakeLabel (L"   Int "),  MakeValue (std::format (L"{}", c.intelligence)) }));
    outFile.paragraphs.push_back (MakeParagraph ({ MakeLabel (L"Weapon "),   MakeValue (c.weapon.empty() ? L"hands" : c.weapon),
                                                   MakeLabel (L"   Armor "), MakeValue (c.armor.empty()  ? L"skin"  : c.armor) }));

    for (const auto & [name, count] : c.inventory)
    {
        items += std::format (L"{}{} {}", items.empty() ? L"" : L", ", count, name);
    }

    outFile.paragraphs.push_back (MakeParagraph ({ MakeLabel (L"Inventory "), MakeValue (items.empty() ? L"none" : items) }));

Error:
    return hr;
}
