#pragma once

#include "Pch.h"

#include "FileTypes/DecodedFile.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Save
//
//  An Ultima I: The Beginning player disk, a ProDOS disk with the file
//  U1.VARS, as the saved game: the character's race, class, sex, hit
//  points, stats, gold, food, position, readied weapon and armor, and
//  inventory. The world map is on the game disk, so it is drawn only when
//  the game disk is given.
//
////////////////////////////////////////////////////////////////////////////////

class Ultima1Save
{
public:
    struct Character
    {
        std::wstring  name;
        bool          isFemale       = false;
        int           race           = 0;
        int           characterClass = 0;
        int           hitPoints      = 0;
        int           strength       = 0;
        int           agility        = 0;
        int           stamina        = 0;
        int           charisma       = 0;
        int           wisdom         = 0;
        int           intelligence   = 0;
        int           gold           = 0;
        int           x              = 0;
        int           y              = 0;
        int           food           = 0;
        int           continent      = 0;
        int           experience     = 0;
        int           level          = 0;
        int           transport      = 0;

        std::wstring                               weapon;
        std::wstring                               armor;
        std::wstring                               spell;
        std::vector<std::pair<std::wstring, int>>  inventory;
    };

    static constexpr size_t  kVarsBytes = 0x80;

    //  The offsets in U1.VARS. The counts of weapons, armor, spells, and
    //  vehicles are a byte each, and their first is for hands, skin, prayer,
    //  and on foot. Each offset was found by changing the byte on the disk
    //  and reading the game's screens.
    static constexpr size_t  kLandAt       = 0x02;
    static constexpr size_t  kLandBitsAt   = 0x03;       // the same number in the two high bits
    static constexpr size_t  kXAt          = 0x06;
    static constexpr size_t  kYAt          = 0x07;
    static constexpr size_t  kGemsAt       = 0x08;
    static constexpr size_t  kSpellAt      = 0x0C;
    static constexpr size_t  kWeaponAt     = 0x0D;
    static constexpr size_t  kArmorAt      = 0x0E;
    static constexpr size_t  kTransportAt  = 0x0F;
    static constexpr size_t  kArmorsAt     = 0x10;
    static constexpr size_t  kWeaponsAt    = 0x16;
    static constexpr size_t  kSpellsAt     = 0x26;
    static constexpr size_t  kVehiclesAt   = 0x31;
    static constexpr size_t  kSexAt        = 0x4A;
    static constexpr size_t  kNameAt       = 0x4B;
    static constexpr size_t  kHitsAt       = 0x59;
    static constexpr size_t  kAttributesAt = 0x5B;
    static constexpr size_t  kGoldAt       = 0x67;
    static constexpr size_t  kRaceAt       = 0x69;
    static constexpr size_t  kClassAt      = 0x6B;
    static constexpr size_t  kFoodAt       = 0x78;
    static constexpr size_t  kExperienceAt = 0x7A;
    static constexpr size_t  kNameBytes    = 14;

    static bool          IsFound       (const std::vector<Byte> & sectors);
    static HRESULT       Decode        (const std::vector<Byte> & sectors, std::span<const bool> unreadable, DecodedFile & outFile, std::wstring & outError);
    static HRESULT       DecodeWithMap (const std::vector<Byte> & sectors, const std::vector<Byte> * gameSectors, DecodedFile & outFile, std::wstring & outError);

    //  The place in the buffer of each byte of U1.VARS.
    static bool          TryFindRecord (const std::vector<Byte> & sectors, std::vector<size_t> & outPlaces);

    static bool          TryParse      (std::span<const Byte> vars, Character & outCharacter);
    static std::wstring  GetRaceName   (int race);
    static std::wstring  GetClassName  (int characterClass);

    //  Of the readied item by its number, from 0 for none.
    static std::wstring  GetWeaponName    (int weapon);
    static std::wstring  GetArmorName     (int armor);
    static std::wstring  GetSpellName     (int spell);
    static std::wstring  GetTransportName (int transport);

    static std::span<const wchar_t * const>  GetWeaponNames    ();
    static std::span<const wchar_t * const>  GetArmorNames     ();
    static std::span<const wchar_t * const>  GetSpellNames     ();
    static std::span<const wchar_t * const>  GetTransportNames ();
    static std::span<const wchar_t * const>  GetGemNames       ();

private:
    static bool       TryReadVars   (const std::vector<Byte> & sectors, std::vector<Byte> & outVars);
    static void       AddCounts     (std::span<const Byte> vars, size_t at, std::span<const wchar_t * const> names, Character & ioCharacter);
    static int        ReadWord      (std::span<const Byte> bytes, size_t at);
    static Run        MakeLabel     (const std::wstring & text);
    static Run        MakeValue     (const std::wstring & text);
    static Paragraph  MakeParagraph (std::vector<Run> runs);
};
