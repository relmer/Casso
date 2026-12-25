#pragma once

#include "Pch.h"

#include "FileTypes/DecodedFile.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save
//
//  A player disk of the 1981 Ultima, a 13-sector DOS 3.2 disk whose catalog
//  has a file NAME=<character>, as the saved game. The game saves its
//  Applesoft variables as the file BEVERY, in sectors 427 down to 416 of the
//  disk: array C has the hit points, the six stats, gold, race and class,
//  and the simple variables FO, EP, TX, TY and FA have food, experience,
//  position and continent. The arrays after C, PW, AR and SP, have the
//  counts of each weapon, armor and magic. Each continent's map is the file
//  BTERRA0 to BTERRA3 on the same disk.
//
////////////////////////////////////////////////////////////////////////////////

class Ultima1981Save
{
public:
    struct Character
    {
        std::wstring  name;
        int           hitPoints      = 0;
        int           strength       = 0;
        int           agility        = 0;
        int           stamina        = 0;
        int           charisma       = 0;
        int           wisdom         = 0;
        int           intelligence   = 0;
        int           gold           = 0;
        int           race           = 0;
        int           characterClass = 0;
        int           food           = 0;
        int           experience     = 0;
        int           x              = 0;
        int           y              = 0;
        int           continent      = 0;

        std::vector<std::pair<std::wstring, int>>  inventory;
    };

    //  The game's numbers in one record, five bytes each, for an editor. Array
    //  C's ten are first, from the hit points to the class. The arrays of
    //  weapons, armor and spells begin with element 0: hands, skin or prayer.
    static constexpr size_t  kNumberBytes  = 5;
    static constexpr size_t  kFoodAt       = 10 * kNumberBytes;
    static constexpr size_t  kExperienceAt = 11 * kNumberBytes;
    static constexpr size_t  kXAt          = 12 * kNumberBytes;
    static constexpr size_t  kYAt          = 13 * kNumberBytes;
    static constexpr size_t  kContinentAt  = 14 * kNumberBytes;
    static constexpr size_t  kWeaponsAt    = 15 * kNumberBytes;
    static constexpr size_t  kArmorAt      = 31 * kNumberBytes;
    static constexpr size_t  kSpellsAt     = 37 * kNumberBytes;
    static constexpr size_t  kRecordBytes  = 48 * kNumberBytes;

    static bool          IsFound      (const std::vector<Byte> & sectors);
    static HRESULT       Decode       (const std::vector<Byte> & sectors, std::span<const bool> unreadable, DecodedFile & outFile, std::wstring & outError);
    static bool          TryParse     (const std::vector<Byte> & sectors, Character & outCharacter);

    //  The place in the buffer of each byte of the record. A number the game
    //  hasn't saved has UltimaFields::kNoPlace.
    static bool          TryFindRecord (const std::vector<Byte> & sectors, std::vector<size_t> & outPlaces);

    static double        ReadFloat    (std::span<const Byte> bytes, size_t at);
    static HRESULT       WriteFloat   (std::span<Byte> bytes, size_t at, int64_t value);
    static std::wstring  GetRaceName  (int race);
    static std::wstring  GetClassName (int characterClass);

private:
    //  An Applesoft array in the save: its two name bytes, where its header
    //  begins, and the bytes of the header and the values.
    struct Array
    {
        Byte    first  = 0;
        Byte    second = 0;
        size_t  at     = 0;
        size_t  bytes  = 0;
    };

    static constexpr int     kSaveTrack    = 26;
    static constexpr int     kSaveSectors  = 12;
    static constexpr size_t  kSectorBytes  = 256;
    static constexpr size_t  kEntryBytes   = 7;
    static constexpr size_t  kStatsCount   = 10;
    static constexpr size_t  kSaveEndBytes = ((size_t) kSaveTrack * 16 + kSaveSectors) * kSectorBytes;

    static std::vector<Byte>  GetImage        (const std::vector<Byte> & sectors);
    static bool               TryFindStats    (std::span<const Byte> image, size_t & outAt);
    static bool               IsVariableName  (Byte first, Byte second);
    static size_t             FindVariables   (std::span<const Byte> image, size_t statsAt);
    static bool               TryFindVariable (std::span<const Byte> image, size_t tableAt, size_t tableEnd, char first, char second, size_t & outAt);
    static bool               TryReadVariable (std::span<const Byte> image, size_t tableAt, size_t tableEnd, char first, char second, double & outValue);
    static std::vector<Array> CollectArrays   (std::span<const Byte> image, size_t statsAt);
    static void               SetPlaces       (std::vector<size_t> & ioPlaces, size_t recordAt, size_t imageAt, size_t bytes);
    static void               AddInventory    (std::span<const Byte> image, size_t statsAt, Character & ioCharacter);
    static bool               TryReadName     (const std::vector<Byte> & sectors, std::wstring & outName);
    static bool               TryReadFile     (const std::vector<Byte> & sectors, const std::string & name, std::vector<Byte> & outBytes);
    static bool               TryReadTerrain  (const std::vector<Byte> & sectors, int continent, std::vector<Byte> & outTiles);
    static Run                MakeLabel       (const std::wstring & text);
    static Run                MakeValue       (const std::wstring & text);
    static Paragraph          MakeParagraph   (std::vector<Run> runs);
};
