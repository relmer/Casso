#include "Pch.h"

#include "FileTypes/WizardryScenario.h"
#include "FileTypes/WizardryCharacter.h"
#include "Core/NumberFormat.h"
#include "Core/UnicodeSymbols.h"





static constexpr size_t  s_kItemNameAt         = 0;
static constexpr size_t  s_kItemUnknownAt      = 16;

static constexpr size_t  s_kCharNameAt         = 0;
static constexpr size_t  s_kCharInMazeAt       = 32;
static constexpr size_t  s_kCharRaceAt         = 34;
static constexpr size_t  s_kCharClassAt        = 36;
static constexpr size_t  s_kCharStatusAt       = 40;
static constexpr size_t  s_kCharAlignAt        = 42;
static constexpr size_t  s_kCharGoldAt         = 52;
static constexpr size_t  s_kCharItemCountAt    = 58;
static constexpr size_t  s_kCharItemsAt        = 60;
static constexpr size_t  s_kCharExperienceAt   = 124;
static constexpr size_t  s_kCharLevelAt        = 132;
static constexpr size_t  s_kCharHpLeftAt       = 134;
static constexpr size_t  s_kCharHpMaxAt        = 136;
static constexpr size_t  s_kCharLocationAt     = 200;

//  An item in a character's inventory: equipped, cursed and identified,
//  each a Boolean, and the item's record number.
static constexpr size_t  s_kPossessionBytes    = 8;
static constexpr size_t  s_kPossEquippedAt     = 0;
static constexpr size_t  s_kPossCursedAt       = 2;
static constexpr size_t  s_kPossIdentifiedAt   = 4;
static constexpr size_t  s_kPossItemAt         = 6;
static constexpr int     s_kMaxPossessions     = 8;

//  The statuses of a dead character, dead and ashes, and of one whose slot
//  is free. A character with the last status can't join a party.
static constexpr int     s_kStatusDead         = 5;
static constexpr int     s_kStatusAshes        = 6;
static constexpr int     s_kStatusLost         = 7;

//  Wizardry III adds this to the item number of some possessions, such as
//  the ones a new character buys at the trading post.
static constexpr int     s_kItemNumberBias     = 1000;

//  Each scenario's title, by the name in its table of contents.
static constexpr struct { const wchar_t * name; const wchar_t * title; }  s_kTitles[] =
{
    { L"PROVING GROUNDS OF THE MAD OVERLORD!", L"Wizardry I: Proving Grounds of the Mad Overlord" },
    { L"THE KNIGHT OF DIAMONDS",               L"Wizardry II: The Knight of Diamonds"            },
    { L"THE LEGACY OF LLYLGAMYN",              L"Wizardry III: Legacy of Llylgamyn"              },
};

//  The mark of an item that isn't identified.
static constexpr const wchar_t *  s_kpszUnknownMark = L"?";

//  The map's square size and border, and its colors, as 0xAARRGGBB.
static constexpr int       s_kMapCell        = 24;
static constexpr int       s_kMapBorder      = 4;
static constexpr int       s_kWallPixels     = 3;
static constexpr int       s_kDoorPixels     = 7;
static constexpr uint32_t  s_kMapPaper       = 0xFFFFFFFF;
static constexpr uint32_t  s_kMapGrid        = 0xFFE6E6E6;
static constexpr uint32_t  s_kMapWall        = 0xFF202020;
static constexpr uint32_t  s_kMapDoor        = 0xFFC0601A;
static constexpr uint32_t  s_kMapFight       = 0xFFFBE0E0;
static constexpr uint32_t  s_kMapStairs      = 0xFFCFE0FF;
static constexpr uint32_t  s_kMapDark        = 0xFFA8A8A8;
static constexpr uint32_t  s_kMapRock        = 0xFF6E6E6E;
static constexpr uint32_t  s_kMapSpecial     = 0xFF8A8A8A;
static constexpr uint32_t  s_kMapParty       = 0xFF12B05A;
static constexpr uint32_t  s_kMapPartyEdge   = 0xFF0A5C2E;

//  The special square types the map fills: stairs, darkness, and rock or
//  water.
static constexpr int  s_kSquareStairs   = 1;
static constexpr int  s_kSquareDarkness = 5;
static constexpr int  s_kSquareRock     = 9;

//  A side of a square: open, a wall, a door or a hidden door.
static constexpr int  s_kSideWall       = 1;
static constexpr int  s_kSideDoor       = 2;
static constexpr int  s_kSideHiddenDoor = 3;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::ReadWord
//
//  Signed, as Pascal's INTEGER.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryScenario::ReadWord (std::span<const Byte> bytes, size_t at)
{
    return (int) (int16_t) (bytes[at] | (bytes[at + 1] << 8));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::ReadAmount
//
////////////////////////////////////////////////////////////////////////////////

uint64_t WizardryScenario::ReadAmount (std::span<const Byte> bytes, size_t at)
{
    uint64_t  low  = (uint64_t) std::max (0, ReadWord (bytes, at));
    uint64_t  mid  = (uint64_t) std::max (0, ReadWord (bytes, at + 2));
    uint64_t  high = (uint64_t) std::max (0, ReadWord (bytes, at + 4));



    return (high * kDigitsPerWord + mid) * kDigitsPerWord + low;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::ReadString
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryScenario::ReadString (std::span<const Byte> bytes, size_t at, size_t maximum)
{
    size_t        length = std::min ((size_t) bytes[at], maximum);
    std::wstring  text;



    for (size_t i = 0; i < length; i++)
    {
        wchar_t  ch = (wchar_t) (bytes[at + 1 + i] & 0x7F);

        text.push_back ((ch < L' ' || ch == 0x7F) ? L'?' : ch);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::WriteWord
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::WriteWord (std::span<Byte> bytes, size_t at, int value)
{
    bytes[at]     = (Byte) (value & 0xFF);
    bytes[at + 1] = (Byte) ((value >> 8) & 0xFF);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::WriteAmount
//
//  Three words of four decimal digits each, low first.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::WriteAmount (std::span<Byte> bytes, size_t at, uint64_t value)
{
    WriteWord (bytes, at,     (int) (value % kDigitsPerWord));
    WriteWord (bytes, at + 2, (int) ((value / kDigitsPerWord) % kDigitsPerWord));
    WriteWord (bytes, at + 4, (int) (value / kDigitsPerWord / kDigitsPerWord));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::WriteString
//
//  A length byte and up to `maximum` characters. The bytes past the text
//  are cleared to zero.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::WriteString (std::span<Byte> bytes, size_t at, size_t maximum, const std::wstring & text)
{
    size_t  length = std::min (text.size(), maximum);



    bytes[at] = (Byte) length;

    for (size_t i = 0; i < maximum; i++)
    {
        bytes[at + 1 + i] = (i < length) ? (Byte) (text[i] & 0x7F) : (Byte) 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::ReadPacked
//
//  Element y of row x of a packed two-dimensional array, each row whole
//  words, each element `bits` wide from bit 0 of its word.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryScenario::ReadPacked (std::span<const Byte> bytes, size_t at, size_t rowBytes, int bits, int x, int y)
{
    int     perWord = kWordBits / bits;
    size_t  wordAt  = at + (size_t) x * rowBytes + 2 * (size_t) (y / perWord);
    int     word    = bytes[wordAt] | (bytes[wordAt + 1] << 8);



    return (word >> ((y % perWord) * bits)) & ((1 << bits) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::GetName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryScenario::GetName (const std::vector<std::wstring> & names, int index)
{
    return (index >= 0 && index < (int) names.size()) ? names[(size_t) index] : std::format (L"{}", index);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::ReadContents
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryScenario::ReadContents (std::span<const Byte> bytes, Contents & outContents)
{
    bool    isValid = bytes.size() >= kBlockBytes && bytes[0] >= 1 && bytes[0] <= kNameField;
    size_t  at      = kRacesAt;



    outContents = Contents();

    if (!isValid)
    {
        return false;
    }

    outContents.name = ReadString (bytes, 0, kNameField);

    for (int zone = 0; zone < kZoneCount; zone++)
    {
        outContents.perPair[zone]    = ReadWord (bytes, kPerPairAt    + 2 * (size_t) zone);
        outContents.count[zone]      = ReadWord (bytes, kCountAt      + 2 * (size_t) zone);
        outContents.firstBlock[zone] = ReadWord (bytes, kFirstBlockAt + 2 * (size_t) zone);
    }

    for (int i = 0; i < kRaceCount; i++, at += kNameSlotBytes)
    {
        outContents.races.push_back (ReadString (bytes, at, kNameSlotBytes - 1));
    }

    for (int i = 0; i < kClassCount; i++, at += kNameSlotBytes)
    {
        outContents.classes.push_back (ReadString (bytes, at, kNameSlotBytes - 1));
    }

    for (int i = 0; i < kStatusCount; i++, at += kNameSlotBytes)
    {
        outContents.statuses.push_back (ReadString (bytes, at, kNameSlotBytes - 2));
    }

    for (int i = 0; i < kAlignmentCount; i++, at += kNameSlotBytes)
    {
        outContents.alignments.push_back (ReadString (bytes, at, kNameSlotBytes - 1));
    }

    //  Each zone's records must fit a pair of blocks.
    isValid = isValid && outContents.perPair[kZoneMaze]      >= 1 && (size_t) outContents.perPair[kZoneMaze]      * kMazeBytes      <= kPairBytes;
    isValid = isValid && outContents.perPair[kZoneMonster]   >= 1 && (size_t) outContents.perPair[kZoneMonster]   * kMonsterBytes   <= kPairBytes;
    isValid = isValid && outContents.perPair[kZoneItem]      >= 1 && (size_t) outContents.perPair[kZoneItem]      * kItemBytes      <= kPairBytes;
    isValid = isValid && outContents.perPair[kZoneCharacter] >= 1 && (size_t) outContents.perPair[kZoneCharacter] * kCharacterBytes <= kPairBytes;

    for (int zone = kZoneMaze; isValid && zone <= kZoneCharacter; zone++)
    {
        isValid = outContents.count[zone] >= 0 && outContents.firstBlock[zone] > 0;
    }

    return isValid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::TryLocate
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryScenario::TryLocate (std::span<const Byte> bytes, const Contents & contents, int zone, int index, size_t size, size_t & outAt)
{
    int     perPair = contents.perPair[zone];
    size_t  block   = (size_t) contents.firstBlock[zone] + 2 * (size_t) (index / perPair);



    outAt = block * kBlockBytes + (size_t) (index % perPair) * size;

    return outAt + size <= bytes.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::Matches
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryScenario::Matches (const FileFacts & facts, std::span<const Byte> bytes)
{
    Contents  contents;
    bool      named = _stricmp (facts.name.c_str(), "SCENARIO.DATA") == 0;



    return named && ReadContents (bytes, contents);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::GetItemName
//
//  An item's name as it appears in a character's inventory: its true name
//  once identified, its unknown name before, such as SWORD for a LONG SWORD.
//  An item number past the table with s_kItemNumberBias added is the item
//  the number less the bias.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryScenario::GetItemName (std::span<const Byte> bytes, const Contents & contents, int item, bool identified)
{
    size_t        at   = 0;
    std::wstring  name = std::format (L"Item {}", item);



    if (item >= contents.count[kZoneItem] && item - s_kItemNumberBias >= 0 && item - s_kItemNumberBias < contents.count[kZoneItem])
    {
        item -= s_kItemNumberBias;
    }

    if (item >= 0 && item < contents.count[kZoneItem] && TryLocate (bytes, contents, kZoneItem, item, kItemBytes, at))
    {
        name = ReadString (bytes, at + (identified ? s_kItemNameAt : s_kItemUnknownAt), kShortStringMax);
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::ListRoster
//
//  Each character with a slot in use as a short block, which reads in a
//  narrow pane: the name in bold and the level, race, class and alignment;
//  the status, hit points, gold and experience; and a line for each item
//  in its inventory, its name followed by its states in parentheses: a
//  green check for equipped, a red skull for cursed, and a question mark
//  for unidentified, with the unknown name in gray italics. A character in
//  the maze has the game's status OUT, and one with a status other than OK
//  is in red.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::ListRoster (std::span<const Byte> bytes, const Contents & contents, std::vector<Paragraph> & ioParagraphs, std::vector<std::wstring> & ioNotes)
{
    auto  roster = std::make_shared<RecordTable>();
    int   listed = 0;



    roster->headings = { L"Name", L"Level", L"Race", L"Class", L"Alignment", L"Status", L"Hit points", L"Gold", L"Experience" };



    for (int i = 0; i < contents.count[kZoneCharacter]; i++)
    {
        size_t               at        = 0;
        int                  status    = 0;
        int                  items     = 0;
        bool                 inMaze    = false;
        std::wstring         shown;
        std::wstring         name;
        std::wstring         race;
        std::wstring         kind;
        std::wstring         align;
        RunColor             color     = RunColor::Text;
        RunColor             nameColor = RunColor::Text;
        RecordTable::Record  record;

        if (!TryLocate (bytes, contents, kZoneCharacter, i, kCharacterBytes, at))
        {
            ioNotes.push_back (std::format (L"The file ends before character {}.", i));
            break;
        }

        status = ReadWord (bytes, at + s_kCharStatusAt);
        inMaze = ReadWord (bytes, at + s_kCharInMazeAt) != 0;

        if (bytes[at + s_kCharNameAt] == 0 || status == s_kStatusLost)
        {
            continue;
        }

        shown = inMaze ? std::wstring (L"Out, in the maze") : ToTitleCase (GetName (contents.statuses, status));
        name  = ReadString (bytes, at + s_kCharNameAt, kShortStringMax);
        race  = ToTitleCase (GetName (contents.races,      ReadWord (bytes, at + s_kCharRaceAt)));
        kind  = ToTitleCase (GetName (contents.classes,    ReadWord (bytes, at + s_kCharClassAt)));
        align = ToTitleCase (GetName (contents.alignments, ReadWord (bytes, at + s_kCharAlignAt)));
        color = (status == 0 && !inMaze) ? RunColor::Good : RunColor::Bad;

        //  A dead character's name is red as well.
        nameColor = (status == s_kStatusDead || status == s_kStatusAshes) ? RunColor::Bad : RunColor::Text;

        std::wstring  level   = std::format (L"{}", ReadWord (bytes, at + s_kCharLevelAt));
        std::wstring  hits    = std::format (L"{}/{}", ReadWord (bytes, at + s_kCharHpLeftAt), ReadWord (bytes, at + s_kCharHpMaxAt));
        std::wstring  gold    = NumberFormat::FormatInteger ((int64_t) ReadAmount (bytes, at + s_kCharGoldAt));
        std::wstring  exp     = NumberFormat::FormatInteger ((int64_t) ReadAmount (bytes, at + s_kCharExperienceAt));
        RunColor      hpColor = GetHpColor (ReadWord (bytes, at + s_kCharHpLeftAt), ReadWord (bytes, at + s_kCharHpMaxAt));

        record.cells = { Run { name, true, false, false, nameColor }, Run { level }, Run { race, false, true, false, RunColor::Muted },
                         Run { kind, false, true, false, RunColor::Muted }, Run { align, false, true, false, RunColor::Muted },
                         Run { shown, true, false, false, color }, Run { hits, true, false, false, hpColor }, Run { gold }, Run { exp } };

        record.card.push_back (MakeParagraph ({ Run { name, true, false, false, nameColor },
                                                Run { L"   Level ", false, false, false, RunColor::Muted },
                                                Run { level, true, false, false, RunColor::Keyword },
                                                Run { std::format (L" {} {}, {}", race, kind, align), false, true, false, RunColor::Muted } }));
        record.card.push_back (MakeParagraph ({ Run { L"Status ", false, false, false, RunColor::Muted },
                                                Run { shown, true, false, false, color },
                                                Run { L"   HP ", false, false, false, RunColor::Muted },
                                                Run { hits, true, false, false, hpColor },
                                                Run { L"   Gold ", false, false, false, RunColor::Muted },
                                                Run { gold, true, false, false, RunColor::Keyword },
                                                Run { L"   Exp ", false, false, false, RunColor::Muted },
                                                Run { exp, true, false, false, RunColor::Keyword } }));

        items = (std::clamp) (ReadWord (bytes, at + s_kCharItemCountAt), 0, s_kMaxPossessions);

        for (int k = 0; k < items; k++)
        {
            size_t        item       = at + s_kCharItemsAt + (size_t) k * s_kPossessionBytes;
            bool          equipped   = ReadWord (bytes, item + s_kPossEquippedAt)   != 0;
            bool          cursed     = ReadWord (bytes, item + s_kPossCursedAt)     != 0;
            bool          identified = ReadWord (bytes, item + s_kPossIdentifiedAt) != 0;
            std::wstring  itemName   = GetItemName (bytes, contents, ReadWord (bytes, item + s_kPossItemAt), identified);
            Paragraph     line       = MakeParagraph ({ Run { L"      " },
                                                        Run { itemName, false, !identified, false, cursed ? RunColor::Bad : identified ? RunColor::Text : RunColor::Muted },
                                                        Run { L"\t" } });

            AddItemStates (equipped, cursed, identified, line.runs);
            record.details.push_back (std::move (line));
        }

        roster->records.push_back (std::move (record));
        listed++;
    }

    roster->title = std::format (L"Saved game: {} {}", listed, (listed == 1) ? L"character" : L"characters");

    if (listed > 0)
    {
        Paragraph  table;

        table.table = roster;
        ioParagraphs.push_back (std::move (table));
    }
    else
    {
        ioParagraphs.push_back (MakeParagraph ({ Run { roster->title, true } }));
        ioParagraphs.push_back (Paragraph());
        ioParagraphs.push_back (MakeParagraph ({ Run { L"No characters." } }));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::GetHpColor
//
//  Green at full hit points, red at a quarter or less.
//
////////////////////////////////////////////////////////////////////////////////

RunColor WizardryScenario::GetHpColor (int left, int max)
{
    RunColor  color = RunColor::Text;



    if (max > 0 && left >= max)
    {
        color = RunColor::Good;
    }
    else if (left * 4 <= max)
    {
        color = RunColor::Bad;
    }

    return color;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::AddItemStates
//
//  An item's states, in the column after its name, each with its mark in
//  its color: a check before equipped, a skull before cursed and a question
//  mark before unidentified. Nothing for an item in none of them.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::AddItemStates (bool equipped, bool cursed, bool identified, std::vector<Run> & ioRuns)
{
    std::vector<Run>  states;



    if (equipped)
    {
        states.push_back (Run { std::wstring (s_kpszCheckMark) + L" equipped", false, false, false, RunColor::Good });
    }

    if (cursed)
    {
        states.push_back (Run { std::wstring (s_kpszSkull) + L" cursed", false, false, false, RunColor::Bad });
    }

    if (!identified)
    {
        states.push_back (Run { std::wstring (s_kpszUnknownMark) + L" unidentified", false, true, false, RunColor::Muted });
    }

    for (size_t i = 0; i < states.size(); i++)
    {
        if (i > 0)
        {
            ioRuns.push_back (Run { L"   " });
        }

        ioRuns.push_back (std::move (states[i]));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::MakeParagraph
//
////////////////////////////////////////////////////////////////////////////////

Paragraph WizardryScenario::MakeParagraph (std::vector<Run> runs)
{
    Paragraph  paragraph;



    paragraph.runs = std::move (runs);

    return paragraph;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::ToTitleCase
//
//  A name from the game, in capitals, with each word's first letter a
//  capital and the rest lowercase: HUMAN as Human, P-LYZE as P-lyze. OK
//  and any other name of two letters or fewer is returned as it is.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryScenario::ToTitleCase (const std::wstring & name)
{
    std::wstring  text      = name;
    bool          wordStart = true;



    if (text.size() > 2)
    {
        for (wchar_t & c : text)
        {
            c         = wordStart ? c : (wchar_t) towlower (c);
            wordStart = c == L' ';
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::RenderLevel
//
//  North at the top, each square s_kMapCell pixels: a pink fight zone, a
//  blue stair square, a gray dark one and a dark gray rock or water one
//  filled, a dot on any other special square, and a green circle on the
//  party's. Each side is drawn by its type in the level: a black wall, a brown
//  door in the middle of a wall, a dotted brown hidden door, or a faint
//  grid line where it is open.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::RenderLevel (std::span<const Byte> level, int partyX, int partyY, std::vector<uint32_t> & outBgra, int & outWidth, int & outHeight)
{
    static constexpr size_t  s_kSideTables[] = { kNorthAt, kEastAt, kSouthAt, kWestAt };
    auto  getWall = [level] (int x, int y, int direction)
    {
        return ReadPacked (level, s_kSideTables[direction], kWallRowBytes, kWallBits, x, y);
    };
    auto  getLook = [level] (int x, int y)
    {
        SquareLook  look;
        int         extra = ReadPacked (level, kExtraAt, kExtraRowBytes, kExtraBits, x, y);
        int         type  = ReadPacked (level, kSquareTypesAt, 0, kExtraBits, 0, extra);
        bool        fight = ReadPacked (level, kFightsAt, kFightRowBytes, kFightBits, x, y) != 0;

        look.fill    = (type == s_kSquareStairs)   ? s_kMapStairs
                     : (type == s_kSquareDarkness) ? s_kMapDark
                     : (type == s_kSquareRock)     ? s_kMapRock
                     : fight                       ? s_kMapFight
                                                   : 0;
        look.special = type > 0 && type != s_kSquareStairs && type != s_kSquareDarkness && type != s_kSquareRock;

        return look;
    };



    RenderGrid (kMazeSide, getWall, getLook, partyX, partyY, outBgra, outWidth, outHeight);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::RenderGrid
//
//  A maze of side by side squares as RenderLevel draws it, each square's
//  sides and fill from the readers. A wall reader's direction is 0 for
//  north, 1 east, 2 south and 3 west.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::RenderGrid (int squares, const WallReader & getWall, const LookReader & getLook, int partyX, int partyY, std::vector<uint32_t> & outBgra, int & outWidth, int & outHeight)
{
    int  side = squares * s_kMapCell + 2 * s_kMapBorder + 1;



    outWidth  = side;
    outHeight = side;
    outBgra.assign ((size_t) side * (size_t) side, s_kMapPaper);

    auto  fill = [&] (int x, int y, int w, int h, uint32_t argb)
    {
        for (int row = (std::max) (0, y); row < (std::min) (side, y + h); row++)
        {
            for (int column = (std::max) (0, x); column < (std::min) (side, x + w); column++)
            {
                outBgra[(size_t) row * (size_t) side + (size_t) column] = argb;
            }
        }
    };

    //  One side of a square, from (x, y) along its length, across or down.
    auto  drawSide = [&] (int x, int y, bool across, int kind)
    {

        for (int i = 0; i <= s_kMapCell; i++)
        {
            bool      middle = i > s_kMapCell / 4 && i < s_kMapCell - s_kMapCell / 4;
            uint32_t  argb   = (kind == s_kSideWall)                                             ? s_kMapWall
                             : (kind == s_kSideDoor)                                             ? (middle ? s_kMapDoor : s_kMapWall)
                             : (kind == s_kSideHiddenDoor)                                       ? (middle ? ((i / 2) % 2 == 0 ? s_kMapDoor : s_kMapPaper) : s_kMapWall)
                                                                                                 : s_kMapGrid;
            int       thick  = (kind == 0) ? 1 : (middle && kind != s_kSideWall) ? s_kDoorPixels : s_kWallPixels;

            if (across)
            {
                fill (x + i, y - thick / 2, 1, thick, argb);
            }
            else
            {
                fill (x - thick / 2, y + i, thick, 1, argb);
            }
        }
    };

    for (int y = 0; y < squares; y++)
    {
        for (int x = 0; x < squares; x++)
        {
            int         left = s_kMapBorder + x * s_kMapCell;
            int         top  = s_kMapBorder + (squares - 1 - y) * s_kMapCell;
            SquareLook  look = getLook (x, y);

            if (look.fill != 0)
            {
                fill (left, top, s_kMapCell, s_kMapCell, look.fill);
            }

            if (look.special)
            {
                fill (left + s_kMapCell / 2 - 2, top + s_kMapCell / 2 - 2, 5, 5, s_kMapSpecial);
            }

            if (x == partyX && y == partyY)
            {
                int  center = s_kMapCell / 2;
                int  radius = s_kMapCell / 3;

                for (int dy = -radius; dy <= radius; dy++)
                {
                    for (int dx = -radius; dx <= radius; dx++)
                    {
                        int  distance = dx * dx + dy * dy;

                        if (distance <= radius * radius)
                        {
                            fill (left + center + dx, top + center + dy, 1, 1, (distance >= (radius - 1) * (radius - 1)) ? s_kMapPartyEdge : s_kMapParty);
                        }
                    }
                }
            }
        }
    }

    //  The sides last, over the fills.
    for (int y = 0; y < squares; y++)
    {
        for (int x = 0; x < squares; x++)
        {
            int  left = s_kMapBorder + x * s_kMapCell;
            int  top  = s_kMapBorder + (squares - 1 - y) * s_kMapCell;

            drawSide (left,              top,              true,  getWall (x, y, 0));
            drawSide (left,              top + s_kMapCell, true,  getWall (x, y, 2));
            drawSide (left,              top,              false, getWall (x, y, 3));
            drawSide (left + s_kMapCell, top,              false, getWall (x, y, 1));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::FindParty
//
//  Where the party is: the square a character's record saves, the place a
//  party that fell in the maze lies, as x, y and the level from 1. Only a
//  character with a slot in use counts.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryScenario::FindParty (std::span<const Byte> bytes, const Contents & contents, int & outX, int & outY, int & outLevel)
{
    bool  found = false;



    for (int i = 0; !found && i < contents.count[kZoneCharacter]; i++)
    {
        size_t  at = 0;

        if (TryLocate (bytes, contents, kZoneCharacter, i, kCharacterBytes, at) && bytes[at + s_kCharNameAt] != 0
            && ReadWord (bytes, at + s_kCharStatusAt) != s_kStatusLost)
        {
            outX     = ReadWord (bytes, at + s_kCharLocationAt);
            outY     = ReadWord (bytes, at + s_kCharLocationAt + 2);
            outLevel = ReadWord (bytes, at + s_kCharLocationAt + 4);
            found    = outLevel >= 1 && outLevel <= contents.count[kZoneMaze]
                    && outX >= 0 && outX < kMazeSide && outY >= 0 && outY < kMazeSide;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::IsPartyOut
//
//  Whether a character with a slot in use is out in the maze.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryScenario::IsPartyOut (std::span<const Byte> bytes, const Contents & contents)
{
    bool  out = false;



    for (int i = 0; !out && i < contents.count[kZoneCharacter]; i++)
    {
        size_t  at = 0;

        out = TryLocate (bytes, contents, kZoneCharacter, i, kCharacterBytes, at) && bytes[at + s_kCharNameAt] != 0
           && ReadWord (bytes, at + s_kCharStatusAt) != s_kStatusLost && ReadWord (bytes, at + s_kCharInMazeAt) != 0;
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::DrawPartyLevel
//
//  The maze level the party is on as a picture, with the party's square
//  marked, and what its colors indicate. A square is saved only for a party
//  that died in the maze; a party still out there when the game was turned
//  off has a line in place of the map.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::DrawPartyLevel (std::span<const Byte> bytes, const Contents & contents, std::vector<Paragraph> & ioParagraphs, std::vector<std::wstring> & ioNotes)
{
    int        x     = 0;
    int        y     = 0;
    int        level = 0;
    size_t     at    = 0;
    Paragraph  map;
    Paragraph  legend;



    if (!FindParty (bytes, contents, x, y, level))
    {
        if (IsPartyOut (bytes, contents))
        {
            ioParagraphs.push_back (Paragraph());
            ioParagraphs.push_back (MakeParagraph ({ Run { L"No map: the party is still in the maze, and no square is saved for it. To get them back, choose Recover in the boot disk's Utilities menu.", false, false, false, RunColor::Muted } }));
        }

        return;
    }

    if (!TryLocate (bytes, contents, kZoneMaze, level - 1, kMazeBytes, at))
    {
        ioNotes.push_back (std::format (L"The file ends before maze level {}.", level));
        return;
    }

    RenderLevel (bytes.subspan (at, kMazeBytes), x, y, map.picture, map.width, map.height);
    AddSquareTips (bytes.subspan (at, kMazeBytes), x, y, map);

    //  A ping at the middle of the party's square, and the map zooms and pans.
    map.pingX   = s_kMapBorder + x * s_kMapCell + s_kMapCell / 2;
    map.pingY   = s_kMapBorder + (kMazeSide - 1 - y) * s_kMapCell + s_kMapCell / 2;
    map.canZoom = true;

    ioParagraphs.push_back (Paragraph());
    ioParagraphs.push_back (MakeParagraph ({ Run { std::format (L"Maze level {}, the party at {} east, {} north", level, x, y), true } }));
    ioParagraphs.push_back (std::move (map));
    legend = MakeParagraph ({ Run { L"The party   ",     false, false, false, RunColor::Muted, s_kMapParty   },
                              Run { L"Door   ",          false, false, false, RunColor::Muted, s_kMapDoor    },
                              Run { L"Stairs   ",        false, false, false, RunColor::Muted, s_kMapStairs  },
                              Run { L"Darkness   ",      false, false, false, RunColor::Muted, s_kMapDark    },
                              Run { L"Rock or water   ", false, false, false, RunColor::Muted, s_kMapRock    },
                              Run { L"Fight zone   ",    false, false, false, RunColor::Muted, s_kMapFight   },
                              Run { L"Special square",   false, false, false, RunColor::Muted, s_kMapSpecial } });

    legend.isLegend = true;
    ioParagraphs.push_back (std::move (legend));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::DrawWizardry5Level
//
//  A Wizardry V level as DrawPartyLevel draws one, from the walls block of
//  its disk side. The block has each square's east and north sides; its west
//  and south sides are its neighbors' east and north.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::DrawWizardry5Level (std::span<const Byte> walls, const WizardryMaze::Square & party, std::vector<Paragraph> & ioParagraphs)
{
    static constexpr const wchar_t *  s_kSides[] = { L"north", L"east", L"south", L"west" };
    Paragraph                         map;
    Paragraph                         legend;
    auto  getWall = [walls] (int x, int y, int direction)
    {
        return (direction == 0) ? WizardryMaze::GetWall (walls, x,     y,     true)
             : (direction == 1) ? WizardryMaze::GetWall (walls, x,     y,     false)
             : (direction == 2) ? WizardryMaze::GetWall (walls, x,     y - 1, true)
                                : WizardryMaze::GetWall (walls, x - 1, y,     false);
    };
    auto  getLook = [] (int, int) { return SquareLook(); };



    RenderGrid (WizardryMaze::kSide, getWall, getLook, party.x, party.y, map.picture, map.width, map.height);

    map.tipCell    = s_kMapCell;
    map.tipLeft    = s_kMapBorder;
    map.tipTop     = s_kMapBorder;
    map.tipColumns = WizardryMaze::kSide;
    map.tips.assign ((size_t) WizardryMaze::kSide * WizardryMaze::kSide, PictureTip());

    for (int y = 0; y < WizardryMaze::kSide; y++)
    {
        for (int x = 0; x < WizardryMaze::kSide; x++)
        {
            PictureTip &  tip = map.tips[(size_t) (WizardryMaze::kSide - 1 - y) * WizardryMaze::kSide + (size_t) x];

            tip.lines.push_back ({ 0, std::format (L"{} east, {} north", x, y) });

            if (x == party.x && y == party.y)
            {
                tip.lines.push_back ({ s_kMapParty, L"The party" });
            }

            for (int direction = 0; direction < 4; direction++)
            {
                int  kind = getWall (x, y, direction);

                if (kind == s_kSideDoor)            { tip.lines.push_back ({ s_kMapDoor, std::format (L"Door to the {}",        s_kSides[direction]) }); }
                else if (kind == s_kSideHiddenDoor) { tip.lines.push_back ({ s_kMapDoor, std::format (L"Hidden door to the {}", s_kSides[direction]) }); }
            }
        }
    }

    map.pingX   = s_kMapBorder + party.x * s_kMapCell + s_kMapCell / 2;
    map.pingY   = s_kMapBorder + (WizardryMaze::kSide - 1 - party.y) * s_kMapCell + s_kMapCell / 2;
    map.canZoom = true;

    ioParagraphs.push_back (Paragraph());
    ioParagraphs.push_back (MakeParagraph ({ Run { std::format (L"Maze level {}, the party at {} east, {} north", party.level, party.x, party.y), true } }));
    ioParagraphs.push_back (std::move (map));
    legend = MakeParagraph ({ Run { L"The party   ", false, false, false, RunColor::Muted, s_kMapParty },
                              Run { L"Door",         false, false, false, RunColor::Muted, s_kMapDoor  } });

    legend.isLegend = true;
    ioParagraphs.push_back (std::move (legend));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::AddSquareTips
//
//  A tip for each square of the map: where it is, then the party, the
//  square's kind, a fight zone, and each door, a line each, with the color
//  the map draws it in.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::AddSquareTips (std::span<const Byte> level, int partyX, int partyY, Paragraph & ioMap)
{
    static constexpr struct { size_t at; const wchar_t * side; }  s_kSides[] =
    {
        { kNorthAt, L"north" }, { kEastAt, L"east" }, { kSouthAt, L"south" }, { kWestAt, L"west" },
    };



    ioMap.tipCell    = s_kMapCell;
    ioMap.tipLeft    = s_kMapBorder;
    ioMap.tipTop     = s_kMapBorder;
    ioMap.tipColumns = kMazeSide;
    ioMap.tips.assign ((size_t) kMazeSide * kMazeSide, PictureTip());

    for (int y = 0; y < kMazeSide; y++)
    {
        for (int x = 0; x < kMazeSide; x++)
        {
            PictureTip &  tip   = ioMap.tips[(size_t) (kMazeSide - 1 - y) * kMazeSide + (size_t) x];
            int           extra = ReadPacked (level, kExtraAt, kExtraRowBytes, kExtraBits, x, y);
            int           type  = ReadPacked (level, kSquareTypesAt, 0, kExtraBits, 0, extra);

            tip.lines.push_back ({ 0, std::format (L"{} east, {} north", x, y) });

            if (x == partyX && y == partyY)          { tip.lines.push_back ({ s_kMapParty,   L"The party" });       }
            if (type == s_kSquareStairs)             { tip.lines.push_back ({ s_kMapStairs,  L"Stairs" });          }
            else if (type == s_kSquareDarkness)      { tip.lines.push_back ({ s_kMapDark,    L"Darkness" });        }
            else if (type == s_kSquareRock)          { tip.lines.push_back ({ s_kMapRock,    L"Rock or water" });   }
            else if (type > 0)                       { tip.lines.push_back ({ s_kMapSpecial, L"Special square" });  }

            if (ReadPacked (level, kFightsAt, kFightRowBytes, kFightBits, x, y) != 0)
            {
                tip.lines.push_back ({ s_kMapFight, L"Fight zone" });
            }

            for (const auto & side : s_kSides)
            {
                int  kind = ReadPacked (level, side.at, kWallRowBytes, kWallBits, x, y);

                if (kind == s_kSideDoor)
                {
                    tip.lines.push_back ({ s_kMapDoor, std::format (L"Door to the {}", side.side) });
                }
                else if (kind == s_kSideHiddenDoor)
                {
                    tip.lines.push_back ({ s_kMapDoor, std::format (L"Hidden door to the {}", side.side) });
                }
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::GetTitle
//
//  The game's number in Roman numerals and its title, for a scenario with
//  a known name, or "Wizardry:" and the name as the file has it.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryScenario::GetTitle (const std::wstring & name)
{
    std::wstring  title = L"Wizardry: " + name;



    for (const auto & known : s_kTitles)
    {
        if (name == known.name)
        {
            title = known.title;
        }
    }

    return title;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::Decode
//
////////////////////////////////////////////////////////////////////////////////

HRESULT WizardryScenario::Decode (std::span<const Byte> bytes, const FileFacts & facts, const DecodeOptions & options, DecodedFile & outFile, std::wstring & outError)
{
    HRESULT   hr      = S_OK;
    Contents  contents;
    bool      isValid = ReadContents (bytes, contents);



    UNREFERENCED_PARAMETER (facts);
    UNREFERENCED_PARAMETER (options);

    outFile        = DecodedFile();
    outFile.format = FileFormat::WizardryScenario;
    outFile.kind   = DecodedFile::Kind::Document;

    CBRFEx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), outError = L"The scenario's table of contents can't be read.");

    outFile.paragraphs.push_back (MakeParagraph ({ Run { GetTitle (contents.name), true } }));

    DrawPartyLevel (bytes, contents, outFile.paragraphs, outFile.notes);

    if (outFile.paragraphs.size() > 1)
    {
        outFile.paragraphs.push_back (Paragraph());
    }

    ListRoster     (bytes, contents, outFile.paragraphs, outFile.notes);

    outFile.rosterCharacters = WizardryCharacter::CountListed (bytes, false);

Error:
    return hr;
}
