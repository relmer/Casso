#pragma once

#include "Pch.h"

#include "FileTypes/DecodedFile.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima4Save
//
//  An Ultima IV save disk, Disk C of the game, as the saved game: the world
//  map with the party marked, the characters, and the virtues. Measured
//  from the owner's Disk C, a DOS 3.3 disk:
//
//    tracks 0-15   the world, 256 by 256 tiles, as 16 by 16 regions of 16
//                  by 16 tiles, a region a sector in DOS logical order,
//                  outside the catalog
//    ROST          512 bytes: eight 32-byte characters, then the virtues
//    PRTY          32 bytes: the party's x and y on the world first
//
//  A character has its name in high-bit ASCII, its sex as the game's glyph
//  for it, its class from 0, its status as a letter, and its stats, hit
//  points and experience as binary-coded decimal, then its weapon and
//  armor.
//
////////////////////////////////////////////////////////////////////////////////

class Ultima4Save
{
public:
    //  Of an item with a use at the Abyss.
    enum class State
    {
        None,
        InParty,
        Used,
    };

    struct Character
    {
        std::wstring  name;
        bool          isFemale     = false;
        int           classIndex   = 0;
        wchar_t       status       = L' ';
        int           strength     = 0;
        int           dexterity    = 0;
        int           intelligence = 0;
        int           magic        = 0;
        int           hitPoints    = 0;
        int           maxHitPoints = 0;
        int           experience   = 0;
        int           weapon       = 0;
        int           armor        = 0;
    };

    //  What the party has together, and where it is.
    struct Party
    {
        int                 x          = 0;
        int                 y          = 0;
        int                 transport  = 0;
        int                 food       = 0;
        int                 gold       = 0;
        int                 torches    = 0;
        int                 gems       = 0;
        int                 keys       = 0;
        int                 sextants   = 0;
        std::vector<int>    virtues;   // 0 for an Avatar in it
        std::vector<int>    weapons;   // counts by number, hands first
        std::vector<int>    armor;
        std::vector<int>    reagents;
        std::vector<int>    mixtures;
        std::vector<bool>   stones;
        std::vector<bool>   runes;
        std::vector<State>  questItems;
        std::vector<bool>   questFlags;
    };

    static constexpr size_t  kImageBytes   = 143360;
    static constexpr int     kWorldSide    = 256;
    static constexpr int     kCharacters   = 8;
    static constexpr int     kVirtues      = 8;
    static constexpr size_t  kRosterBytes  = 512;
    static constexpr size_t  kPartyBytes   = 32;
    static constexpr size_t  kRecordBytes  = 32;

    //  The party's data in ROST.
    static constexpr size_t  kVirtuesAt    = 0x100;
    static constexpr size_t  kTorchesAt    = 0x108;
    static constexpr size_t  kGemsAt       = 0x109;
    static constexpr size_t  kKeysAt       = 0x10A;
    static constexpr size_t  kSextantsAt   = 0x10B;
    static constexpr size_t  kStonesAt     = 0x10C;       // a bit each, from the high bit
    static constexpr size_t  kRunesAt      = 0x10D;
    static constexpr size_t  kAbyssAt      = 0x10E;       // the candle, book, and bell from the low bit, and each used from bit 4
    static constexpr size_t  kKeyPartsAt   = 0x10F;       // courage, love, and truth from the low bit
    static constexpr size_t  kFoodAt       = 0x110;
    static constexpr size_t  kGoldAt       = 0x113;
    static constexpr size_t  kHornAt       = 0x115;
    static constexpr size_t  kWheelAt      = 0x116;
    static constexpr size_t  kSkullAt      = 0x117;
    static constexpr size_t  kArmorAt      = 0x118;
    static constexpr size_t  kWeaponsAt    = 0x120;
    static constexpr size_t  kReagentsAt   = 0x138;
    static constexpr size_t  kMixturesAt   = 0x140;

    //  The party's data in PRTY.
    static constexpr size_t  kXAt          = 0x00;
    static constexpr size_t  kYAt          = 0x01;
    static constexpr size_t  kLocationAt   = 0x0A;       // 0 for Britannia
    static constexpr size_t  kTransportAt  = 0x0E;
    static constexpr size_t  kSizeAt       = 0x0F;

    static constexpr Byte    kSkullUsed    = 0xFF;
    static constexpr int     kUsedShift    = 4;
    static constexpr int     kOnFoot       = 0x1F;

    //  The places in GetQuestItemNames.
    static constexpr int     kBell         = 0;
    static constexpr int     kBook         = 1;
    static constexpr int     kCandle       = 2;
    static constexpr int     kSkull        = 3;

    //  Whether a 140K DOS 3.3 disk in DOS logical order is an Ultima IV save disk.
    static bool          IsFound          (const std::vector<Byte> & sectors);

    //  The saved game as a document. `unreadable` has a flag for each of the
    //  disk's 560 sectors, set for one that couldn't be read, or is empty.
    static HRESULT       Decode           (const std::vector<Byte> & sectors, std::span<const bool> unreadable, DecodedFile & outFile, std::wstring & outError);

    //  The place in the buffer of each byte of ROST and of PRTY.
    static bool          TryFindFiles     (const std::vector<Byte> & sectors, std::vector<size_t> & outRoster, std::vector<size_t> & outParty);

    //  How many characters are in the party, from the first in ROST.
    static int           GetPartySize     (std::span<const Byte> party);

    static bool          TryReadCharacter (std::span<const Byte> record, Character & outCharacter);

    //  From the bytes of ROST and of PRTY.
    static bool          TryReadParty     (std::span<const Byte> roster, std::span<const Byte> party, Party & outParty);

    //  The tile at a place on the world, from its region's sector.
    static Byte          GetTile          (std::span<const Byte> sectors, int x, int y);

    static std::wstring  GetClassName     (int classIndex);
    static std::wstring  GetStatusName    (wchar_t letter);
    static std::wstring  GetWeaponName    (int weapon);
    static std::wstring  GetArmorName     (int armor);
    static std::wstring  GetTileName      (Byte tile);
    static uint32_t      GetTileColor     (Byte tile);
    static std::wstring  GetTransportName (int transport);
    static std::wstring  GetStateName     (State state);
    static bool          IsShip           (int transport);

    //  A quest item's value for a state: its bits in the byte of the Abyss, or
    //  the skull's byte.
    static int           GetQuestItemValue (int item, State state);
    static bool          IsQuestItemUsed   (int item, int64_t value);
    static State         GetQuestItemState (int item, int64_t value);

    //  The names in the order of the saved game.
    static std::span<const wchar_t * const>  GetWeaponNames    ();
    static std::span<const wchar_t * const>  GetArmorNames     ();
    static std::span<const wchar_t * const>  GetVirtueNames    ();
    static std::span<const wchar_t * const>  GetReagentNames   ();
    static std::span<const wchar_t * const>  GetMixtureNames   ();
    static std::span<const wchar_t * const>  GetStoneNames     ();
    static std::span<const wchar_t * const>  GetQuestItemNames ();
    static std::span<const wchar_t * const>  GetQuestFlagNames ();

private:
    static constexpr size_t  kSectorBytes   = 256;
    static constexpr int     kRegionSide    = 16;
    static constexpr size_t  kNameBytes     = 16;
    static constexpr int     kByteBits      = 8;

    static bool                          TryReadFiles       (const std::vector<Byte> & sectors, std::vector<Byte> & outRoster, std::vector<Byte> & outParty);
    static int                           ReadBcd            (std::span<const Byte> bytes, size_t at, size_t count);
    static std::vector<int>              ReadCounts         (std::span<const Byte> bytes, size_t at, size_t count);
    static std::vector<bool>             ReadBits           (Byte bits);
    static bool                          IsBcd              (Byte value);
    static void                          RenderMap          (std::span<const Byte> sectors, std::span<const bool> unreadable, int partyX, int partyY, Paragraph & ioMap);
    static void                          AddCharacter       (const Character & character, RecordTable & ioTable);
    static void                          AddLegend          (std::vector<Paragraph> & ioParagraphs);
    static void                          AddVirtues         (std::span<const Byte> roster, std::vector<Paragraph> & ioParagraphs);
    static Paragraph                     MakeParagraph      (std::vector<Run> runs);
    static Run                           MakeLabel          (const std::wstring & text);
    static Run                           MakeValue          (const std::wstring & text);
    static RunColor                      GetHealthColor     (int hitPoints, int maxHitPoints);
};
