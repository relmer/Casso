#pragma once

#include "Pch.h"

#include "FileTypes/DecodedFile.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5Save
//
//  An Ultima V Britannia disk, a ProDOS disk the game saves to, as the saved
//  game: the world map with the party marked, the characters, food, gold
//  and the date.
//
////////////////////////////////////////////////////////////////////////////////

class Ultima5Save
{
public:
    struct Character
    {
        std::wstring  name;
        bool          inParty        = false;
        bool          isFemale       = false;
        wchar_t       characterClass = L' ';
        wchar_t       status         = L' ';
        int           strength       = 0;
        int           dexterity      = 0;
        int           intelligence   = 0;
        int           magic          = 0;
        int           hitPoints      = 0;
        int           maxHitPoints   = 0;
        int           experience     = 0;
        int           level          = 0;
    };

    static constexpr size_t  kImageBytes  = 143360;
    static constexpr int     kWorldSide   = 256;
    static constexpr int     kCharacters  = 16;
    static constexpr size_t  kRosterBytes = 1024;
    static constexpr size_t  kPartyBytes  = 48;
    static constexpr size_t  kNameBytes   = 8;
    static constexpr size_t  kRecordBytes = 16;
    static constexpr size_t  kSlots       = 6;          // of a character's equipment

    //  Offsets in ROSTER.
    static constexpr size_t  kFoodAt       = 0x180;
    static constexpr size_t  kGoldAt       = 0x182;
    static constexpr size_t  kKeysAt       = 0x184;
    static constexpr size_t  kGemsAt       = 0x185;
    static constexpr size_t  kTorchesAt    = 0x186;
    static constexpr size_t  kGrappleAt    = 0x187;
    static constexpr size_t  kCarpetsAt    = 0x188;
    static constexpr size_t  kEquipmentAt  = 0x190;
    static constexpr size_t  kShardsAt     = 0x1F0;
    static constexpr size_t  kToolsAt      = 0x1F3;
    static constexpr size_t  kSkullKeysAt  = 0x1F7;
    static constexpr size_t  kRegaliaAt    = 0x1F8;
    static constexpr size_t  kArmamentsAt  = 0x200;
    static constexpr size_t  kMixturesAt   = 0x240;
    static constexpr size_t  kScrollsAt    = 0x270;
    static constexpr size_t  kPotionsAt    = 0x278;
    static constexpr size_t  kMoonstonesAt = 0x290;
    static constexpr size_t  kReagentsAt   = 0x2A0;
    static constexpr size_t  kLeftPlaceAt  = 0x340;      // a bit for each person of a place who joined, 4 bytes a place

    //  Offsets in PRTY.DATA.
    static constexpr size_t  kColumnAt     = 0x00;
    static constexpr size_t  kRowAt        = 0x01;
    static constexpr size_t  kMapLevelAt   = 0x09;       // 0 for Britannia
    static constexpr size_t  kLocationAt   = 0x0A;       // 0 outside of every place
    static constexpr size_t  kTransportAt  = 0x0C;
    static constexpr int     kOnFoot       = 0x1C;

    //  Where a character is, the first byte of a record: 0 in the party.
    static constexpr Byte    kNotMet       = 0xFF;
    static constexpr Byte    kInnOfBritain = 2;
    static constexpr int     kMaxParty     = 6;

    static bool          IsFound          (const std::vector<Byte> & sectors);
    static HRESULT       Decode           (const std::vector<Byte> & sectors, std::span<const bool> unreadable, DecodedFile & outFile, std::wstring & outError);

    //  The place in the buffer of each byte of ROSTER and of PRTY.DATA.
    static bool          TryFindFiles     (const std::vector<Byte> & sectors, std::vector<size_t> & outRoster, std::vector<size_t> & outParty);

    //  The offsets in ROSTER of a character's name, of its record, and of its
    //  equipment.
    static std::vector<size_t>  GetCharacterOffsets (int index);

    static bool          TryReadCharacter (std::span<const Byte> roster, int index, Character & outCharacter);
    static Byte          GetTile          (const std::vector<Byte> & sectors, int x, int y);
    static std::wstring  GetClassName     (wchar_t letter);
    static std::wstring  GetStatusName    (wchar_t letter);
    static std::wstring  GetTransportName (int transport);
    static std::wstring  GetTileName      (Byte tile);
    static uint32_t      GetTileColor     (Byte tile);

private:
    static constexpr int     kMapFirstBlock = 152;
    static constexpr int     kRegionSide    = 16;
    static constexpr size_t  kChunkBytes    = 256;
    static constexpr size_t  kRecordsAt     = 0x80;

    static bool       TryReadFiles   (const std::vector<Byte> & sectors, std::vector<Byte> & outRoster, std::vector<Byte> & outParty);
    static int        ReadBcd        (std::span<const Byte> bytes, size_t at, size_t count);
    static bool       IsBcd          (Byte value);
    static void       RenderMap      (const std::vector<Byte> & sectors, std::span<const bool> unreadable, int partyX, int partyY, Paragraph & ioMap);
    static void       AddLegend      (std::vector<Paragraph> & ioParagraphs);
    static void       AddCharacter   (const Character & character, RecordTable & ioTable);
    static Run        MakeLabel      (const std::wstring & text);
    static Run        MakeValue      (const std::wstring & text);
    static RunColor   GetHealthColor (int hitPoints, int maxHitPoints);
    static Paragraph  MakeParagraph  (std::vector<Run> runs);
};
