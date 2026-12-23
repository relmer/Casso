#pragma once

#include "Pch.h"

#include "FileTypes/FileFormatTable.h"
#include "FileTypes/WizardryMaze.h"

class WizardrySaveSlot;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario
//
//  The SCENARIO.DATA file of Wizardry I, II and III as the saved game: the
//  roster of characters with each one's inventory, and a map of each maze
//  level with each party's square marked. The game saves its characters to
//  the same file as its monsters and items, which aren't listed.
//
//  The file is records of UCSD Pascal types. Block 0 is the table of
//  contents: the scenario's name as a STRING[40], then four arrays of eight
//  words, one word for each zone (none, mazes, monsters, rewards, items,
//  characters, special characters, experience): the records in each pair of
//  blocks, the records in the zone, a word unused, and the zone's first
//  block. The names of the races, classes, statuses and alignments follow
//  as STRING[9] and STRING[8], each padded to a whole word. Record n of a
//  zone is in the two blocks at its first block plus 2 * (n div records per
//  pair), at n mod records per pair times the record's size.
//
//  The record types are from Thomas William Ewers' re-engineered Pascal
//  source of Wizardry I. A string is a length byte and its characters; an
//  integer, a Boolean and an enumeration are each a word, low byte first;
//  a packed array puts its elements in whole words from bit 0, none across
//  a word; and a money or experience amount is three words of four decimal
//  digits each, low first. A maze level is 20 by 20 squares, x east and y
//  north, with a wall on each side of each square, open, a wall, a door or
//  a hidden door, and a special square type from a table of 16 for each.
//
//  A file matches by its name and a table of contents whose zones fit the
//  record sizes.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryScenario
{
public:
    static bool     Matches (const FileFacts & facts, std::span<const Byte> bytes);
    static HRESULT  Decode  (std::span<const Byte> bytes, const FileFacts & facts, const DecodeOptions & options, DecodedFile & outFile, std::wstring & outError);

    enum Zone
    {
        kZoneMaze      = 1,
        kZoneMonster   = 2,
        kZoneReward    = 3,
        kZoneItem      = 4,
        kZoneCharacter = 5,
        kZoneCount     = 8,
    };

    static constexpr size_t  kBlockBytes     = 512;
    static constexpr size_t  kPairBytes      = 1024;
    static constexpr size_t  kMazeBytes      = 894;
    static constexpr size_t  kMonsterBytes   = 158;
    static constexpr size_t  kItemBytes      = 78;
    static constexpr size_t  kCharacterBytes = 208;
    static constexpr int     kMazeSide       = 20;

    //  The 16 special square types of a maze level, two to a byte.
    static constexpr size_t  kSquareTypesAt    = 760;
    static constexpr size_t  kSquareTypesBytes = 8;

    //  The table of contents' fields.
    struct Contents
    {
        std::wstring               name;
        int                        perPair[kZoneCount]    = {};
        int                        count[kZoneCount]      = {};
        int                        firstBlock[kZoneCount] = {};
        std::vector<std::wstring>  races;
        std::vector<std::wstring>  classes;
        std::vector<std::wstring>  statuses;
        std::vector<std::wstring>  alignments;
    };

    static bool  ReadContents (std::span<const Byte> bytes, Contents & outContents);

    //  Where record n of a zone begins, or false when it isn't in the file.
    static bool  TryLocate    (std::span<const Byte> bytes, const Contents & contents, int zone, int index, size_t size, size_t & outAt);

    //  The characters out in the maze on one square. `number` counts the
    //  parties from 1 in the order of their levels and squares, or is 0 for
    //  the only one. `order` is the square as the record has it.
    struct Party
    {
        int                        number = 0;
        WizardryMaze::Square       square;
        std::array<int, 2>         order  = {};
        std::vector<std::wstring>  names;
    };

    //  Adds a character to the party on its square, or to a new one.
    //  NumberParties is called after the last one.
    static void          AddToParty    (const Party & member, std::vector<Party> & ioParties);
    static void          NumberParties (std::vector<Party> & ioParties);

    //  "Party: " or "Party 2: ", and the legend's text for the marks: "The
    //  party", "Party" for more than one, or empty for none.
    static std::wstring  GetPartyLabel (const Party & party);
    static std::wstring  GetPartyMark  (const std::vector<Party> & parties);

    //  A maze level as a picture in 32-bit BGRA pixels, north at the top.
    static void  RenderLevel  (std::span<const Byte> level, std::vector<uint32_t> & outBgra, int & outWidth, int & outHeight);

    //  A maze level, from 1, as a paragraph with its picture and a tip for
    //  each square, and the square of each party on the level marked. False
    //  when the level isn't in the file.
    static bool  MakeLevelMap (std::span<const Byte> bytes, const Contents & contents, int level, const std::vector<Party> & parties, Paragraph & outMap);

    //  A cluster of the blocks of a Wizardry V level, `number`, as
    //  MakeLevelMap makes a level, with the parties in the cluster marked, and
    //  the legend of such maps, with text for the marks, or none when it is
    //  empty.
    static void       MakeWizardry5Map    (int number, const WizardryMaze::Level & level, const WizardryMaze::Cluster & cluster, const std::vector<Party> & parties, Paragraph & outMap);
    static Paragraph  MakeWizardry5Legend (const std::wstring & marked);

    //  A level's record of Wizardry IV as MakeLevelMap makes a level, with the
    //  number of each saved game's slot on its square. The legend is that of
    //  the maps with every kind of square, with text for the marked square, or
    //  none when it is empty.
    static void       MakeWizardry4Map    (std::span<const Byte> record, int level, const std::vector<WizardrySaveSlot> & slots, Paragraph & outMap);
    static Paragraph  MakeLegend          (const std::wstring & marked);

    //  A map's size, with no picture yet.
    static Paragraph  ReserveMap          (int columns, int rows);

    //  The game's number in Roman numerals and its title, from the name in
    //  the table of contents.
    static std::wstring  GetTitle (const std::wstring & name);

    //  A name from the game, in capitals, with each word capitalized.
    static std::wstring  ToTitleCase (const std::wstring & name);

    //  The parties out in the maze, from the characters' records, numbered.
    static std::vector<Party>  FindParties (std::span<const Byte> bytes, const Contents & contents);

    //  The squares of the room at a place on a maze level, from 1: every
    //  square with a way to it through open sides. Square (x, y) is at
    //  y * kMazeSide + x. Empty when the place isn't in the file.
    static std::vector<bool>  FindRoom (std::span<const Byte> bytes, const Contents & contents, int level, int x, int y);

    //  Fields of UCSD Pascal records, as the game writes them.
    static int           ReadWord      (std::span<const Byte> bytes, size_t at);
    static uint64_t      ReadAmount    (std::span<const Byte> bytes, size_t at);
    static std::wstring  ReadString    (std::span<const Byte> bytes, size_t at, size_t maximum);
    static void          WriteWord     (std::span<Byte> bytes, size_t at, int value);
    static void          WriteAmount   (std::span<Byte> bytes, size_t at, uint64_t value);
    static void          WriteString   (std::span<Byte> bytes, size_t at, size_t maximum, const std::wstring & text);
    static RunColor      GetHpColor    (int left, int max);
    static Paragraph     MakeParagraph (std::vector<Run> runs);
    static Paragraph     MakeDetail    (const wchar_t * label, std::vector<Run> value);

    //  A character's name, alignment, race, class, and level, and the line of its
    //  six attributes, for the previews of every game.
    static std::vector<Run>  MakeCharacterHeading (const std::wstring & name, RunColor nameColor, const std::wstring & align, const std::wstring & race, const std::wstring & kind, const std::wstring & level);
    static Paragraph         MakeAttributeLine    (std::span<const int> attributes);
    static Paragraph         MakeGoldLine         (const std::wstring & gold, const std::wstring & experience);

    //  An item's name and states at the end of a list of items, and the list
    //  as the preview's line of equipped or carried items.
    static void          AddItem       (const std::wstring & itemName, bool cursed, bool identified, std::vector<Run> & ioItems);
    static Paragraph     MakeItemLine  (bool isEquipped, std::vector<Run> items);

    //  An item's true name, or before it is identified, its unknown one.
    static std::wstring  GetItemName   (std::span<const Byte> bytes, const Contents & contents, int item, bool identified);

private:
    static constexpr size_t  kNameField        = 40;
    static constexpr size_t  kNameWords        = 42;
    static constexpr size_t  kZoneArrayBytes   = 16;
    static constexpr size_t  kPerPairAt        = kNameWords;
    static constexpr size_t  kCountAt          = kPerPairAt + kZoneArrayBytes;
    static constexpr size_t  kFirstBlockAt     = kCountAt + 2 * kZoneArrayBytes;
    static constexpr size_t  kRacesAt          = kFirstBlockAt + kZoneArrayBytes;
    static constexpr size_t  kNameSlotBytes    = 10;
    static constexpr int     kRaceCount        = 6;
    static constexpr int     kClassCount       = 8;
    static constexpr int     kStatusCount      = 8;
    static constexpr int     kAlignmentCount   = 4;
    static constexpr size_t  kStringBytes      = 16;
    static constexpr size_t  kShortStringMax   = 15;
    static constexpr int     kDigitsPerWord    = 10000;
    static constexpr int     kWallBits         = 2;
    static constexpr int     kFightBits        = 1;
    static constexpr int     kExtraBits        = 4;
    static constexpr size_t  kWallRowBytes     = 6;
    static constexpr size_t  kFightRowBytes    = 4;
    static constexpr size_t  kExtraRowBytes    = 10;
    static constexpr size_t  kWestAt           = 0;
    static constexpr size_t  kSouthAt          = 120;
    static constexpr size_t  kEastAt           = 240;
    static constexpr size_t  kNorthAt          = 360;
    static constexpr size_t  kFightsAt         = 480;
    static constexpr size_t  kExtraAt          = 560;
    static constexpr int     kWordBits         = 16;

    //  What a wall reader returns for a side that isn't drawn.
    static constexpr int     kNoSide           = -1;

    //  A square's fill color, 0 for none, and whether it has a special
    //  square's dot.
    struct SquareLook
    {
        uint32_t  fill    = 0;
        bool      special = false;
    };

    //  A marked square, its row counted from the south: the number drawn on
    //  it, or 0 for none, and the lines its tip has after the place.
    struct Mark
    {
        int                        column = 0;
        int                        row    = 0;
        int                        number = 0;
        std::vector<std::wstring>  lines;
    };

    using WallReader = std::function<int (int x, int y, int direction)>;
    using LookReader = std::function<SquareLook (int x, int y)>;

    static void          RenderGrid   (int columns, int rows, const WallReader & getWall, const LookReader & getLook, std::vector<uint32_t> & outBgra, int & outWidth, int & outHeight);
    static void          DrawMark     (int column, int row, int rows, int width, std::vector<uint32_t> & ioBgra);
    static void          DrawNumber   (int number, bool hasMore, int column, int row, int rows, Paragraph & ioMap);
    static void          AddMarks     (const std::vector<Mark> & marks, int rows, Paragraph & ioMap);
    static Mark          MakeMark     (const Party & party, int column, int row);
    static int           ReadPacked   (std::span<const Byte> bytes, size_t at, size_t rowBytes, int bits, int x, int y);
    static std::wstring  GetName      (const std::vector<std::wstring> & names, int index);

    static void          ListRoster     (std::span<const Byte> bytes, const Contents & contents, std::vector<Paragraph> & ioParagraphs, std::vector<std::wstring> & ioNotes);
    static void          AddItems       (std::span<const Byte> bytes, const Contents & contents, size_t at, bool isEquipped, std::vector<Paragraph> & ioParagraphs);
    static void          AddItemStates  (bool cursed, bool identified, std::vector<Run> & ioRuns);
    static void          DrawLevels     (std::span<const Byte> bytes, const Contents & contents, const DecodeOptions & options, std::vector<Paragraph> & ioParagraphs, std::vector<std::wstring> & ioNotes);
    static bool          IsPartyActive  (std::span<const Byte> bytes, const Contents & contents);
    static void          AddSquareTips  (std::span<const Byte> level, Paragraph & ioMap);
    static void          SetTipGrid     (int columns, int rows, Paragraph & ioMap);
    static void          SetPing        (int column, int row, int rows, Paragraph & ioMap);
};
