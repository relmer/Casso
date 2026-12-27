#pragma once

#include "Pch.h"

#include "FileTypes/DecodedFile.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3Save
//
//  An Ultima III player disk, which has no catalog, as the saved game: the
//  world map with the party marked, the characters in the party, and the
//  rest of the roster. Measured from two player disks and the scenario
//  side of the original disk, in DOS logical sector order:
//
//    track 3 sector 5      the party: the transport's tile, the party's
//                          size, its x and y on the map, and the roster
//                          slot of each member, counting from 1
//    track 3 sector 6      the members' characters, in party order
//    track 3 sectors 7-11  the roster, 20 characters
//    track 3 sector 13 to  the world map, 64 by 64 tiles, a row at a time
//    track 4 sector 12
//
//  Another release of the game has the same data, each part one sector later.
//
//  A character is 64 bytes: the name in high-bit ASCII, the status, race,
//  class and sex as letters, and the stats, hit points, experience, food
//  and gold as binary-coded decimal.
//
////////////////////////////////////////////////////////////////////////////////

class Ultima3Save
{
public:
    struct Character
    {
        std::wstring  name;
        wchar_t       status         = L' ';
        wchar_t       race           = L' ';
        wchar_t       characterClass = L' ';
        wchar_t       sex            = L' ';
        int           strength       = 0;
        int           dexterity      = 0;
        int           intelligence   = 0;
        int           wisdom         = 0;
        int           magic          = 0;
        int           hitPoints      = 0;
        int           maxHitPoints   = 0;
        int           experience     = 0;
        int           food           = 0;
        int           gold           = 0;
        int           armor          = 0;
        int           weapon         = 0;
        int           torches        = 0;
        int           gems           = 0;
        int           keys           = 0;
        int           powders        = 0;

        //  Bit n is set for Quest n: the cards, then the marks.
        Byte          quests         = 0;

        //  How many of each, by the numbers GetArmorName and GetWeaponName
        //  take. Skin and hands aren't counted, so their counts are 0.
        std::array<int, 8>   armorCounts  = {};
        std::array<int, 16>  weaponCounts = {};
    };

    enum class Quest
    {
        CardOfLove,
        CardOfSol,
        CardOfMoons,
        CardOfDeath,
        MarkOfForce,
        MarkOfFire,
        MarkOfSnake,
        MarkOfKings,
    };

    struct Party
    {
        int               x     = 0;
        int               y     = 0;
        int               size  = 0;
        std::vector<int>  slots;            // each member's roster slot, from 0
    };

    //  The places in the buffer of the party's data, the members' characters,
    //  the roster and the map.
    struct Layout
    {
        size_t  partyAt   = 0;
        size_t  membersAt = 0;
        size_t  rosterAt  = 0;
        size_t  mapAt     = 0;
    };

    static constexpr size_t  kImageBytes  = 143360;
    static constexpr size_t  kPartyBytes  = 16;
    static constexpr size_t  kRecordBytes = 64;
    static constexpr int     kMapSide     = 64;
    static constexpr int     kRosterSlots = 20;
    static constexpr int     kMaxParty    = 4;

    //  The party's data.
    static constexpr size_t  kTransportAt = 0x00;
    static constexpr size_t  kSizeAt      = 0x01;
    static constexpr size_t  kLocationAt  = 0x02;       // 0 for Sosaria
    static constexpr size_t  kColumnAt    = 0x03;
    static constexpr size_t  kRowAt       = 0x04;
    static constexpr size_t  kSlotsAt     = 0x06;       // from 1
    static constexpr int     kOnFoot      = 0x7E;

    //  In a character's record.
    static constexpr size_t  kInPartyAt   = 0x10;
    static constexpr Byte    kInParty     = 0xFF;

    //  Whether a 140K disk in DOS logical order is an Ultima III player disk.
    static bool          IsFound          (std::span<const Byte> sectors);

    //  Where a disk that IsFound accepts has its characters.
    static bool          TryFindLayout    (std::span<const Byte> sectors, Layout & outLayout);

    //  The saved game as a document. `unreadable` has a flag for each of the
    //  disk's 560 sectors, set for one that couldn't be read, or is empty.
    static HRESULT       Decode           (std::span<const Byte> sectors, std::span<const bool> unreadable, DecodedFile & outFile, std::wstring & outError);

    static std::wstring  GetTransportName (int transport);
    static bool          TryReadParty     (std::span<const Byte> sectors, const Layout & layout, Party & outParty);
    static bool          TryReadCharacter (std::span<const Byte> record, Character & outCharacter);
    static bool          HasQuest         (const Character & character, Quest quest);

    //  The map in 32-bit BGRA pixels, the party's tile marked and each row
    //  an unreadable sector covers hatched.
    static void          RenderMap        (std::span<const Byte> sectors, std::span<const bool> unreadable, const Layout & layout, int partyX, int partyY, std::vector<uint32_t> & outBgra, int & outWidth, int & outHeight);

    static std::wstring  GetRaceName      (wchar_t letter);
    static std::wstring  GetClassName     (wchar_t letter);
    static std::wstring  GetSexName       (wchar_t letter);
    static std::wstring  GetStatusName    (wchar_t letter);
    static std::wstring  GetArmorName     (int armor);
    static std::wstring  GetWeaponName    (int weapon);

    //  Every name, by the item's number.
    static std::span<const wchar_t * const>  GetArmorNames  ();
    static std::span<const wchar_t * const>  GetWeaponNames ();

private:
    static constexpr int     kSectorsPerTrack = 16;
    static constexpr size_t  kSectorBytes     = 256;
    static constexpr size_t  kNameBytes       = 14;
    static constexpr size_t  kPartyAt         = (3 * kSectorsPerTrack + 5)  * kSectorBytes;
    static constexpr size_t  kMembersAt       = (3 * kSectorsPerTrack + 6)  * kSectorBytes;
    static constexpr size_t  kRosterAt        = (3 * kSectorsPerTrack + 7)  * kSectorBytes;
    static constexpr size_t  kMapAt           = (3 * kSectorsPerTrack + 13) * kSectorBytes;
    static constexpr size_t  kMapBytes        = (size_t) kMapSide * kMapSide;
    static constexpr int     kLayouts         = 2;

    static bool                          IsLayoutFound      (std::span<const Byte> sectors, const Layout & layout);
    static int                           ReadBcd            (std::span<const Byte> bytes, size_t at, size_t count);
    static bool                          IsBcd              (Byte value);
    static void                          AddCharacter       (const Character & character, RecordTable & ioTable);
    static void                          AddLegend          (std::vector<Paragraph> & ioParagraphs);
    static void                          LabelMap           (std::span<const Byte> sectors, std::span<const bool> unreadable, const Layout & layout, int partyX, int partyY, Paragraph & ioMap);
    static Paragraph                     MakeParagraph      (std::vector<Run> runs);
    static Run                           MakeLabel          (const std::wstring & text);
    static Run                           MakeValue          (const std::wstring & text);
    static RunColor                      GetHealthColor     (int hitPoints, int maxHitPoints);
    static Paragraph                     MakeTableParagraph (std::shared_ptr<const RecordTable> table);
    static std::shared_ptr<RecordTable>  MakeTable          ();
};
