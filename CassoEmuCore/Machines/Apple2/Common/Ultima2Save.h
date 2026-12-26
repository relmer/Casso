#pragma once

#include "Pch.h"

#include "FileTypes/DecodedFile.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima2Save
//
//  An Ultima II player disk, whose character is one sector, track 4 sector
//  8, as the saved game: the map the player is on, from the disk's file
//  MAP <period><area>, with the player marked, then the character's race,
//  class, sex, stats, hit points, food, gold, experience and inventory.
//
////////////////////////////////////////////////////////////////////////////////

class Ultima2Save
{
public:
    struct Character
    {
        std::wstring  name;
        bool          isFemale       = false;
        int           race           = 0;
        int           characterClass = 0;
        int           strength       = 0;
        int           agility        = 0;
        int           stamina        = 0;
        int           charisma       = 0;
        int           wisdom         = 0;
        int           intelligence   = 0;
        int           hitPoints      = 0;
        int           food           = 0;
        int           gold           = 0;
        int           experience     = 0;
        int           x              = 0;
        int           y              = 0;
        int           period         = 0;
        int           area           = 0;
        int           torches        = 0;
        int           keys           = 0;
        int           tools          = 0;

        std::vector<std::pair<std::wstring, int>>  inventory;
    };

    static constexpr size_t  kImageBytes  = 143360;
    static constexpr size_t  kRecordAt    = (4 * 16 + 8) * 256;
    static constexpr size_t  kRecordBytes = 256;

    //  The places in the record. The counts of weapons, armor, and spells
    //  start with one for none.
    static constexpr size_t  kNameAt       = 0x04;
    static constexpr size_t  kSexAt        = 0x14;
    static constexpr size_t  kClassAt      = 0x15;
    static constexpr size_t  kRaceAt       = 0x16;
    static constexpr size_t  kPeriodAt     = 0x17;
    static constexpr size_t  kAreaAt       = 0x18;
    static constexpr size_t  kAttributesAt = 0x19;
    static constexpr size_t  kHitsAt       = 0x1F;
    static constexpr size_t  kFoodAt       = 0x21;
    static constexpr size_t  kExpAt        = 0x24;
    static constexpr size_t  kGoldAt       = 0x26;
    static constexpr size_t  kXAt          = 0x28;
    static constexpr size_t  kYAt          = 0x29;
    static constexpr size_t  kWeaponAt     = 0x2F;
    static constexpr size_t  kArmorAt      = 0x30;
    static constexpr size_t  kSpellAt      = 0x31;
    static constexpr size_t  kTorchesAt    = 0x32;
    static constexpr size_t  kKeysAt       = 0x33;
    static constexpr size_t  kToolsAt      = 0x34;
    static constexpr size_t  kWeaponsAt    = 0x44;
    static constexpr size_t  kArmorsAt     = 0x64;
    static constexpr size_t  kSpellsAt     = 0x84;
    static constexpr size_t  kItemsAt      = 0xA4;
    static constexpr size_t  kNameBytes    = 16;
    static constexpr size_t  kAttributes   = 6;

    static bool          IsFound      (const std::vector<Byte> & sectors);
    static HRESULT       Decode       (const std::vector<Byte> & sectors, std::span<const bool> unreadable, DecodedFile & outFile, std::wstring & outError);
    static bool          TryParse     (std::span<const Byte> record, Character & outCharacter);
    static std::wstring  GetRaceName  (int race);
    static std::wstring  GetClassName (int characterClass);

    //  A period of the Earth, by its number.
    static std::wstring  GetPeriodName (int period);

    //  Hands, skin, or none for 0.
    static std::wstring  GetWeaponName (int weapon);
    static std::wstring  GetArmorName  (int armor);
    static std::wstring  GetSpellName  (int spell);

    static std::span<const wchar_t * const>  GetWeaponNames ();
    static std::span<const wchar_t * const>  GetArmorNames  ();
    static std::span<const wchar_t * const>  GetSpellNames  ();
    static std::span<const wchar_t * const>  GetItemNames   ();

    static std::wstring  GetTileName  (Byte tile);
    static uint32_t      GetTileColor (Byte tile);
    static bool          TryReadMap   (const std::vector<Byte> & sectors, int period, int area, std::vector<Byte> & outMap);

private:
    static constexpr int     kMapSide     = 64;

    static void       AddInventory  (std::span<const Byte> record, size_t at, std::span<const wchar_t * const> names, Character & ioCharacter);
    static void       RenderMap     (const std::vector<Byte> & map, int partyX, int partyY, Paragraph & ioMap);
    static void       AddLegend     (std::vector<Paragraph> & ioParagraphs);
    static int        ReadBcd       (std::span<const Byte> bytes, size_t at, size_t count);
    static bool       IsBcd         (Byte value);
    static Run        MakeLabel     (const std::wstring & text);
    static Run        MakeValue     (const std::wstring & text);
    static Paragraph  MakeParagraph (std::vector<Run> runs);
};
