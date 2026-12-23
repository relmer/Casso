#include "Pch.h"

#include "FileTypes/WizardryScenario.h"
#include "FileTypes/WizardryText.h"
#include "FileTypes/WizardryCharacter.h"
#include "FileTypes/WizardryItemLists.h"
#include "FileTypes/WizardrySaveSlot.h"
#include "Core/NumberFormat.h"
#include "Core/UnicodeSymbols.h"





static constexpr size_t  s_kItemNameAt         = 0;
static constexpr size_t  s_kItemUnknownAt      = 16;

static constexpr size_t  s_kCharNameAt         = 0;
static constexpr size_t  s_kCharInMazeAt       = 32;
static constexpr size_t  s_kCharRaceAt         = 34;
static constexpr size_t  s_kCharClassAt        = 36;
static constexpr size_t  s_kCharAgeAt          = 38;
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

//  The maze level, after x and y in the location.
static constexpr size_t  s_kLocationLevelAt    = 4;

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

//  The digits of the numbers on marked squares, in rows of three dots, the
//  left dot the high bit.
static constexpr Byte  s_kDigits[10][5] =
{
    { 7, 5, 5, 5, 7 },
    { 2, 6, 2, 2, 7 },
    { 7, 1, 7, 4, 7 },
    { 7, 1, 7, 1, 7 },
    { 5, 5, 7, 1, 1 },
    { 7, 4, 7, 1, 7 },
    { 7, 4, 7, 5, 7 },
    { 7, 1, 1, 1, 1 },
    { 7, 5, 7, 5, 7 },
    { 7, 5, 7, 1, 7 },
};

//  The special square types the map fills: stairs, darkness, and rock or
//  water.
static constexpr int  s_kSquareStairs   = 1;
static constexpr int  s_kSquareDarkness = 5;
static constexpr int  s_kSquareRock     = 9;

//  A side of a square: open, a wall, a door or a hidden door.
static constexpr int  s_kSideOpen       = 0;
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
        name = WizardryText::GetItemCase (ReadString (bytes, at + (identified ? s_kItemNameAt : s_kItemUnknownAt), kShortStringMax));
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::ListRoster
//
//  Each character with a slot in use as a short block, which reads in a
//  narrow pane: the name in bold, the alignment, race, class and level; the
//  status, hit points and age in years; the attributes; the gold and the
//  experience; a line with the awards on its sheet, for a character with
//  any; and a line with its equipped items and one with its carried items.
//  A character
//  with the in-maze flag has the game's status OUT, or In a party
//  with no maze level saved, since the flag is also set in the castle. One
//  with a status other than OK is in red.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::ListRoster (std::span<const Byte> bytes, const Contents & contents, std::vector<Paragraph> & ioParagraphs, std::vector<std::wstring> & ioNotes)
{
    auto  roster = std::make_shared<RecordTable>();
    int   listed = 0;



    roster->headings    = { L"Name", L"Level", L"Race", L"Class", L"Alignment", L"Status", L"Hit points", L"Age", L"Gold", L"Experience" };
    roster->notInFields = { 1, 2, 3, 4, 8, 9 };

    for (int i = 0; i < contents.count[kZoneCharacter]; i++)
    {
        size_t               at        = 0;
        int                  status    = 0;
        int                  awards    = 0;
        int                  depth     = 0;
        bool                 inMaze    = false;
        std::wstring         shown;
        std::wstring         name;
        std::wstring         race;
        std::wstring         kind;
        std::wstring         align;
        RunColor             color     = RunColor::Text;
        RunColor             nameColor = RunColor::Text;
        RecordTable::Record  record;
        WizardryCharacter    character;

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

        depth = ReadWord (bytes, at + s_kCharLocationAt + s_kLocationLevelAt);
        shown = !inMaze     ? ToTitleCase (GetName (contents.statuses, status))
              : depth == 0  ? std::wstring (L"In a party")
                            : std::wstring (L"Out, in the maze");
        name  = ReadString (bytes, at + s_kCharNameAt, kShortStringMax);
        race  = ToTitleCase (GetName (contents.races,      ReadWord (bytes, at + s_kCharRaceAt)));
        kind  = ToTitleCase (GetName (contents.classes,    ReadWord (bytes, at + s_kCharClassAt)));
        align = ToTitleCase (GetName (contents.alignments, ReadWord (bytes, at + s_kCharAlignAt)));
        color = (status == 0 && !inMaze) ? RunColor::Good : RunColor::Bad;

        //  A dead character's name is red as well.
        nameColor = (status == s_kStatusDead || status == s_kStatusAshes) ? RunColor::Bad : RunColor::Text;

        std::wstring  level   = std::format (L"{}", ReadWord (bytes, at + s_kCharLevelAt));
        std::wstring  hits    = std::format (L"{}/{}", ReadWord (bytes, at + s_kCharHpLeftAt), ReadWord (bytes, at + s_kCharHpMaxAt));
        std::wstring  age     = std::format (L"{}", ReadWord (bytes, at + s_kCharAgeAt) / WizardryCharacter::kWeeksPerYear);
        std::wstring  gold    = NumberFormat::FormatInteger ((int64_t) ReadAmount (bytes, at + s_kCharGoldAt));
        std::wstring  exp     = NumberFormat::FormatInteger ((int64_t) ReadAmount (bytes, at + s_kCharExperienceAt));
        RunColor      hpColor = GetHpColor (ReadWord (bytes, at + s_kCharHpLeftAt), ReadWord (bytes, at + s_kCharHpMaxAt));

        record.cells = { Run { name, true, false, false, nameColor }, Run { level }, Run { race, false, true, false, RunColor::Muted },
                         Run { kind, false, true, false, RunColor::Muted }, Run { align, false, true, false, RunColor::Muted },
                         Run { shown, true, false, false, color }, Run { hits, true, false, false, hpColor }, Run { age }, Run { gold }, Run { exp } };

        record.heading = MakeCharacterHeading (name, nameColor, align, race, kind, level);

        record.card.push_back (MakeParagraph (record.heading));
        record.card.push_back (MakeParagraph ({ Run { L"Status ", false, false, false, RunColor::Muted },
                                                Run { shown, true, false, false, color },
                                                Run { L"   HP ", false, false, false, RunColor::Muted },
                                                Run { hits, true, false, false, hpColor },
                                                Run { L"   Age ", false, false, false, RunColor::Muted },
                                                Run { age, true, false, false, RunColor::Keyword } }));

        WizardryCharacter::Decode (bytes.subspan (at, kCharacterBytes), WizardryCharacter::Game::Wizardry1, i, character);
        record.details.push_back (MakeAttributeLine (character.attributes));
        record.details.push_back (MakeGoldLine (gold, exp));

        awards = (uint16_t) ReadWord (bytes, at + WizardryCharacter::kAwardsAt);

        if (awards != 0)
        {
            record.details.push_back (MakeDetail (L"Awards", { Run { WizardryCharacter::GetAwardsText (awards) } }));
        }

        AddItems (bytes, contents, at, true,  record.details);
        AddItems (bytes, contents, at, false, record.details);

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
//  WizardryScenario::AddItems
//
//  The items of the character at `at` that are equipped, or the ones that
//  aren't.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::AddItems (std::span<const Byte> bytes, const Contents & contents, size_t at, bool isEquipped, std::vector<Paragraph> & ioParagraphs)
{
    std::vector<Run>  items;
    int               count = (std::clamp) (ReadWord (bytes, at + s_kCharItemCountAt), 0, s_kMaxPossessions);



    for (int i = 0; i < count; i++)
    {
        size_t        item       = at + s_kCharItemsAt + (size_t) i * s_kPossessionBytes;
        bool          cursed     = ReadWord (bytes, item + s_kPossCursedAt)     != 0;
        bool          identified = ReadWord (bytes, item + s_kPossIdentifiedAt) != 0;
        std::wstring  itemName   = GetItemName (bytes, contents, ReadWord (bytes, item + s_kPossItemAt), identified);

        if ((ReadWord (bytes, item + s_kPossEquippedAt) != 0) != isEquipped)
        {
            continue;
        }

        AddItem (itemName, cursed, identified, items);
    }

    ioParagraphs.push_back (MakeItemLine (isEquipped, std::move (items)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::AddItem
//
//  With a comma after the item before it. A cursed item's name is red, and an
//  unidentified item has its unknown name in gray italics.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::AddItem (const std::wstring & itemName, bool cursed, bool identified, std::vector<Run> & ioItems)
{
    if (!ioItems.empty())
    {
        ioItems.push_back (Run { L", " });
    }

    ioItems.push_back (Run { itemName, false, !identified, false, cursed ? RunColor::Bad : identified ? RunColor::Text : RunColor::Muted });
    AddItemStates (cursed, identified, ioItems);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::MakeItemLine
//
//  The items after the list's label. An empty list is "None".
//
////////////////////////////////////////////////////////////////////////////////

Paragraph WizardryScenario::MakeItemLine (bool isEquipped, std::vector<Run> items)
{
    if (items.empty())
    {
        items.push_back (Run { WizardryItemLists::s_kpszNone });
    }

    return MakeDetail (isEquipped ? WizardryItemLists::s_kpszEquipped : WizardryItemLists::s_kpszCarried, std::move (items));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::AddItemStates
//
//  An item's states, after its name, each with its mark in its color: a
//  skull before cursed and a question mark before unidentified. Nothing for
//  an item in neither of them.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::AddItemStates (bool cursed, bool identified, std::vector<Run> & ioRuns)
{
    std::vector<Run>  states;



    if (cursed)
    {
        states.push_back (Run { std::wstring (s_kpszSkull) + L" cursed", false, false, false, RunColor::Bad });
    }

    if (!identified)
    {
        states.push_back (Run { std::wstring (s_kpszUnknownMark) + L" unidentified", false, true, false, RunColor::Muted });
    }

    for (Run & state : states)
    {
        ioRuns.push_back (Run { L" " });
        ioRuns.push_back (std::move (state));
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
//  WizardryScenario::MakeDetail
//
//  A line under a record: a label in the muted color, and its value in the
//  next column.
//
////////////////////////////////////////////////////////////////////////////////

Paragraph WizardryScenario::MakeDetail (const wchar_t * label, std::vector<Run> value)
{
    Paragraph  paragraph = MakeParagraph (std::move (value));



    paragraph.runs.insert (paragraph.runs.begin(), { Run { label, false, false, false, RunColor::Muted }, Run { L"\t" } });

    return paragraph;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::MakeCharacterHeading
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Run> WizardryScenario::MakeCharacterHeading (const std::wstring & name, RunColor nameColor, const std::wstring & align, const std::wstring & race, const std::wstring & kind, const std::wstring & level)
{
    return { Run { name, true, false, false, nameColor }, Run { std::format (L"   {} {} {}, level {}", align, race, kind, level), false, true, false, RunColor::Muted } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::MakeAttributeLine
//
//  With a no-break space before each value, so a line never ends between an
//  attribute and its value. The shorter form has three-letter labels.
//
////////////////////////////////////////////////////////////////////////////////

Paragraph WizardryScenario::MakeAttributeLine (std::span<const int> attributes)
{
    Paragraph         line;
    std::vector<Run>  longRuns;
    std::vector<Run>  shortRuns;



    for (int i = 0; i < (int) attributes.size(); i++)
    {
        std::wstring  gap = (i == 0) ? L"" : L"   ";
        Run           value { std::format (L"{}", attributes[(size_t) i]), true, false, false, RunColor::Keyword };

        longRuns.push_back  (Run { gap + WizardryCharacter::GetAttributeName (i) + s_kchNoBreakSpace, false, false, false, RunColor::Muted });
        longRuns.push_back  (value);
        shortRuns.push_back (Run { gap + WizardryCharacter::GetShortAttributeName (i) + s_kchNoBreakSpace, false, false, false, RunColor::Muted });
        shortRuns.push_back (value);
    }

    line           = MakeParagraph (std::move (longRuns));
    line.shortRuns = std::move (shortRuns);

    return line;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::MakeGoldLine
//
//  The gold and experience are also in the record's cells.
//
////////////////////////////////////////////////////////////////////////////////

Paragraph WizardryScenario::MakeGoldLine (const std::wstring & gold, const std::wstring & experience)
{
    Paragraph  line = MakeParagraph ({ Run { std::wstring (L"Gold") + s_kchNoBreakSpace, false, false, false, RunColor::Muted },
                                       Run { gold, true, false, false, RunColor::Keyword },
                                       Run { std::wstring (L"   Exp") + s_kchNoBreakSpace, false, false, false, RunColor::Muted },
                                       Run { experience, true, false, false, RunColor::Keyword } });



    line.cellRuns = (int) line.runs.size();

    return line;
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
//  filled, and a dot on any other special square. Each side is drawn by its
//  type in the level: a black wall, a brown door in the middle of a wall, a
//  dotted brown hidden door, or a faint grid line where it is open.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::RenderLevel (std::span<const Byte> level, std::vector<uint32_t> & outBgra, int & outWidth, int & outHeight)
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



    RenderGrid (kMazeSide, kMazeSide, getWall, getLook, outBgra, outWidth, outHeight);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::RenderGrid
//
//  A maze of columns by rows squares as RenderLevel draws it, each square's
//  sides and fill from the readers. A wall reader's direction is 0 for
//  north, 1 east, 2 south and 3 west, and it returns kNoSide for a side that
//  isn't drawn.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::RenderGrid (int columns, int rows, const WallReader & getWall, const LookReader & getLook, std::vector<uint32_t> & outBgra, int & outWidth, int & outHeight)
{
    Paragraph  space  = ReserveMap (columns, rows);
    int        width  = space.width;
    int        height = space.height;



    outWidth  = width;
    outHeight = height;
    outBgra.assign ((size_t) width * (size_t) height, s_kMapPaper);

    auto  fill = [&] (int x, int y, int w, int h, uint32_t argb)
    {
        int  left  = (std::max) (0, x);
        int  right = (std::min) (width, x + w);

        for (int row = (std::max) (0, y); right > left && row < (std::min) (height, y + h); row++)
        {
            std::fill_n (outBgra.data() + (size_t) row * (size_t) width + (size_t) left, (size_t) (right - left), argb);
        }
    };

    //  One side of a square, from (x, y) along its length, across or down. A
    //  wall or an open side is one rectangle.
    auto  drawSide = [&] (int x, int y, bool across, int kind)
    {
        if (kind == kNoSide)
        {
            return;
        }

        if (kind == 0 || kind == s_kSideWall)
        {
            int       thick = (kind == 0) ? 1 : s_kWallPixels;
            int       first = thick / 2;
            uint32_t  argb  = (kind == 0) ? s_kMapGrid : s_kMapWall;

            fill (across ? x : x - first, across ? y - first : y, across ? s_kMapCell + 1 : thick, across ? thick : s_kMapCell + 1, argb);
            return;
        }

        for (int i = 0; i <= s_kMapCell; i++)
        {
            bool      middle = i > s_kMapCell / 4 && i < s_kMapCell - s_kMapCell / 4;
            uint32_t  argb   = !middle ? s_kMapWall : (kind == s_kSideHiddenDoor && (i / 2) % 2 != 0) ? s_kMapPaper : s_kMapDoor;
            int       thick  = middle ? s_kDoorPixels : s_kWallPixels;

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

    for (int y = 0; y < rows; y++)
    {
        for (int x = 0; x < columns; x++)
        {
            int         left = s_kMapBorder + x * s_kMapCell;
            int         top  = s_kMapBorder + (rows - 1 - y) * s_kMapCell;
            SquareLook  look = getLook (x, y);

            if (look.fill != 0)
            {
                fill (left, top, s_kMapCell, s_kMapCell, look.fill);
            }

            if (look.special)
            {
                fill (left + s_kMapCell / 2 - 2, top + s_kMapCell / 2 - 2, 5, 5, s_kMapSpecial);
            }
        }
    }

    //  The sides last, over the fills.
    for (int y = 0; y < rows; y++)
    {
        for (int x = 0; x < columns; x++)
        {
            int  left = s_kMapBorder + x * s_kMapCell;
            int  top  = s_kMapBorder + (rows - 1 - y) * s_kMapCell;

            drawSide (left,              top,              true,  getWall (x, y, 0));
            drawSide (left,              top + s_kMapCell, true,  getWall (x, y, 2));
            drawSide (left,              top,              false, getWall (x, y, 3));
            drawSide (left + s_kMapCell, top,              false, getWall (x, y, 1));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::DrawMark
//
//  The circle on a marked square, its row counted from the south.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::DrawMark (int column, int row, int rows, int width, std::vector<uint32_t> & ioBgra)
{
    int  radius  = s_kMapCell / 3;
    int  centerX = s_kMapBorder + column * s_kMapCell + s_kMapCell / 2;
    int  centerY = s_kMapBorder + (rows - 1 - row) * s_kMapCell + s_kMapCell / 2;



    for (int dy = -radius; dy <= radius; dy++)
    {
        for (int dx = -radius; dx <= radius; dx++)
        {
            int  distance = dx * dx + dy * dy;

            if (distance <= radius * radius)
            {
                ioBgra[(size_t) (centerY + dy) * (size_t) width + (size_t) (centerX + dx)] = (distance >= (radius - 1) * (radius - 1)) ? s_kMapPartyEdge : s_kMapParty;
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::DrawNumber
//
//  A mark's number in the circle on its square, with a plus sign after it
//  when more marks are on the square.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::DrawNumber (int number, bool hasMore, int column, int row, int rows, Paragraph & ioMap)
{
    static constexpr int  kColumns  = 3;
    static constexpr int  kRows     = 5;
    static constexpr int  kDot      = 2;
    static constexpr int  kGap      = 1;
    static constexpr int  kPlusSide = 5;
    std::string           digits    = std::to_string (number);
    int                   advance   = kColumns * kDot + kGap;
    int                   numberX   = (int) digits.size() * advance - kGap;
    int                   whole     = numberX + (hasMore ? kGap + kPlusSide : 0);
    int                   left      = s_kMapBorder + column * s_kMapCell + (s_kMapCell - whole) / 2;
    int                   top       = s_kMapBorder + (rows - 1 - row) * s_kMapCell + (s_kMapCell - kRows * kDot) / 2;
    int                   plusLeft  = left + numberX + kGap;
    int                   plusTop   = top + (kRows * kDot - kPlusSide) / 2;
    auto                  put       = [&ioMap] (int x, int y) { ioMap.picture[(size_t) y * (size_t) ioMap.width + (size_t) x] = s_kMapPaper; };



    for (size_t i = 0; i < digits.size(); i++)
    {
        const Byte  * dots = s_kDigits[digits[i] - '0'];

        for (int y = 0; y < kRows * kDot; y++)
        {
            for (int x = 0; x < kColumns * kDot; x++)
            {
                if ((dots[y / kDot] >> (kColumns - 1 - x / kDot)) & 1)
                {
                    put (left + (int) i * advance + x, top + y);
                }
            }
        }
    }

    for (int i = 0; hasMore && i < kPlusSide; i++)
    {
        put (plusLeft + i,             plusTop + kPlusSide / 2);
        put (plusLeft + kPlusSide / 2, plusTop + i);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::AddMarks
//
//  A circle on each marked square, the first mark's number in it, and each
//  mark's lines after the place in the square's tip, the first of them with
//  the circle's color. The ping is on the first mark's square.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::AddMarks (const std::vector<Mark> & marks, int rows, Paragraph & ioMap)
{
    std::map<std::pair<int, int>, std::vector<int>>  numbers;



    if (!marks.empty())
    {
        SetPing (marks.front().column, marks.front().row, rows, ioMap);
    }

    for (const Mark & mark : marks)
    {
        numbers[{ mark.column, mark.row }].push_back (mark.number);
    }

    //  Each goes in right after the place, so the last is first.
    for (auto mark = marks.rbegin(); mark != marks.rend(); mark++)
    {
        PictureTip                                     & tip   = ioMap.tips[(size_t) (rows - 1 - mark->row) * (size_t) ioMap.tipColumns + (size_t) mark->column];
        std::vector<std::pair<uint32_t, std::wstring>>   lines;

        for (const std::wstring & line : mark->lines)
        {
            lines.push_back ({ lines.empty() ? s_kMapParty : 0, line });
        }

        tip.lines.insert (tip.lines.begin() + 1, lines.begin(), lines.end());
    }

    for (const auto & [square, each] : numbers)
    {
        DrawMark (square.first, square.second, rows, ioMap.width, ioMap.picture);

        if (each.front() > 0)
        {
            DrawNumber (each.front(), each.size() > 1, square.first, square.second, rows, ioMap);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::MakeMark
//
//  A party's mark, with its members in the tip, no more than kNamesPerLine
//  to a line, since a tip with colors doesn't wrap.
//
////////////////////////////////////////////////////////////////////////////////

WizardryScenario::Mark WizardryScenario::MakeMark (const Party & party, int column, int row)
{
    static constexpr size_t  kNamesPerLine = 6;
    Mark                     mark          { column, row, party.number, {} };
    std::wstring             line          = (party.number == 0) ? std::wstring (L"The party: ") : GetPartyLabel (party);



    for (size_t i = 0; i < party.names.size(); i++)
    {
        bool  isLast = i + 1 == party.names.size();

        line += party.names[i] + (isLast ? L"" : L",");

        if (isLast || (i + 1) % kNamesPerLine == 0)
        {
            mark.lines.push_back (std::move (line));
            line.clear();
        }
        else
        {
            line += L" ";
        }
    }

    return mark;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::ReserveMap
//
////////////////////////////////////////////////////////////////////////////////

Paragraph WizardryScenario::ReserveMap (int columns, int rows)
{
    Paragraph  space;



    space.width   = columns * s_kMapCell + 2 * s_kMapBorder + 1;
    space.height  = rows    * s_kMapCell + 2 * s_kMapBorder + 1;
    space.canZoom = true;

    return space;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::AddToParty
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::AddToParty (const Party & member, std::vector<Party> & ioParties)
{
    auto  party = std::find_if (ioParties.begin(), ioParties.end(), [&member] (const Party & each)
    {
        return each.square.level == member.square.level && each.order == member.order;
    });



    if (party == ioParties.end())
    {
        ioParties.push_back (member);
    }
    else
    {
        party->names.insert (party->names.end(), member.names.begin(), member.names.end());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::NumberParties
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::NumberParties (std::vector<Party> & ioParties)
{
    std::sort (ioParties.begin(), ioParties.end(), [] (const Party & a, const Party & b)
    {
        return std::tie (a.square.level, a.order) < std::tie (b.square.level, b.order);
    });

    for (size_t i = 0; i < ioParties.size() && ioParties.size() > 1; i++)
    {
        ioParties[i].number = (int) i + 1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::GetPartyLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryScenario::GetPartyLabel (const Party & party)
{
    return (party.number == 0) ? std::wstring (L"Party: ") : std::format (L"Party {}: ", party.number);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::GetPartyMark
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryScenario::GetPartyMark (const std::vector<Party> & parties)
{
    return parties.empty() ? L"" : (parties.size() == 1) ? L"The party" : L"Party";
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::FindParties
//
//  A character's record has the square its party lies on when it died or
//  disbanded in the maze, as x, y and the level from 1. Only a character with
//  a slot in use counts.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<WizardryScenario::Party> WizardryScenario::FindParties (std::span<const Byte> bytes, const Contents & contents)
{
    std::vector<Party>  parties;



    for (int i = 0; i < contents.count[kZoneCharacter]; i++)
    {
        size_t  at = 0;
        Party   member;

        if (!TryLocate (bytes, contents, kZoneCharacter, i, kCharacterBytes, at) || bytes[at + s_kCharNameAt] == 0
            || ReadWord (bytes, at + s_kCharStatusAt) == s_kStatusLost)
        {
            continue;
        }

        member.square.x     = ReadWord (bytes, at + s_kCharLocationAt);
        member.square.y     = ReadWord (bytes, at + s_kCharLocationAt + 2);
        member.square.level = ReadWord (bytes, at + s_kCharLocationAt + s_kLocationLevelAt);
        member.order        = { member.square.x, member.square.y };
        member.names        = { ReadString (bytes, at + s_kCharNameAt, kShortStringMax) };

        if (member.square.level >= 1 && member.square.level <= contents.count[kZoneMaze]
            && member.square.x >= 0 && member.square.x < kMazeSide && member.square.y >= 0 && member.square.y < kMazeSide)
        {
            AddToParty (member, parties);
        }
    }

    NumberParties (parties);

    return parties;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::IsPartyActive
//
//  Whether a character with a slot in use has the in-maze flag, which the
//  games set for the active party in the castle and in the maze.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryScenario::IsPartyActive (std::span<const Byte> bytes, const Contents & contents)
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
//  WizardryScenario::FindRoom
//
//  The games' search for lost characters: from the place, through each side
//  that is open, where a door is not. The level wraps at its edges.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<bool> WizardryScenario::FindRoom (std::span<const Byte> bytes, const Contents & contents, int level, int x, int y)
{
    static constexpr struct { size_t at; int east; int north; }  s_kSides[] =
    {
        { kNorthAt, 0, 1 }, { kEastAt, 1, 0 }, { kSouthAt, 0, -1 }, { kWestAt, -1, 0 },
    };
    size_t                            at      = 0;
    bool                              isThere = level >= 1 && level <= contents.count[kZoneMaze] && x >= 0 && x < kMazeSide && y >= 0 && y < kMazeSide
                                             && TryLocate (bytes, contents, kZoneMaze, level - 1, kMazeBytes, at);
    std::vector<bool>                 room;
    std::vector<std::pair<int, int>>  pending;



    if (!isThere)
    {
        return room;
    }

    room.resize ((size_t) (kMazeSide * kMazeSide));
    room[(size_t) (y * kMazeSide + x)] = true;
    pending.push_back ({ x, y });

    while (!pending.empty())
    {
        auto  [fromX, fromY] = pending.back();

        pending.pop_back();

        for (const auto & side : s_kSides)
        {
            int     toX    = (fromX + side.east  + kMazeSide) % kMazeSide;
            int     toY    = (fromY + side.north + kMazeSide) % kMazeSide;
            size_t  square = (size_t) (toY * kMazeSide + toX);

            if (room[square] || ReadPacked (bytes, at + side.at, kWallRowBytes, kWallBits, fromX, fromY) != s_kSideOpen)
            {
                continue;
            }

            room[square] = true;
            pending.push_back ({ toX, toY });
        }
    }

    return room;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::MakeLevelMap
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryScenario::MakeLevelMap (std::span<const Byte> bytes, const Contents & contents, int level, const std::vector<Party> & parties, Paragraph & outMap)
{
    size_t                 at      = 0;
    bool                   isThere = level >= 1 && level <= contents.count[kZoneMaze] && TryLocate (bytes, contents, kZoneMaze, level - 1, kMazeBytes, at);
    std::span<const Byte>  maze;
    std::vector<Mark>      marks;



    outMap = Paragraph();

    if (!isThere)
    {
        return false;
    }

    maze = bytes.subspan (at, kMazeBytes);

    RenderLevel   (maze, outMap.picture, outMap.width, outMap.height);
    AddSquareTips (maze, outMap);

    outMap.canZoom = true;

    for (const Party & party : parties)
    {
        if (party.square.level == level)
        {
            marks.push_back (MakeMark (party, party.square.x, party.square.y));
        }
    }

    AddMarks (marks, kMazeSide, outMap);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::DrawLevels
//
//  Where each party is, what the maps' colors indicate, and each maze level
//  as a picture under a heading, with each party's square marked on its
//  level. A square is saved only for a party that died or disbanded in the
//  maze. A party that was active when the disk was last saved has a line
//  about that.
//
//  Every map's size is added first, then each level is drawn in order.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::DrawLevels (std::span<const Byte> bytes, const Contents & contents, const DecodeOptions & options, std::vector<Paragraph> & ioParagraphs, std::vector<std::wstring> & ioNotes)
{
    std::vector<Party>   parties   = FindParties (bytes, contents);
    size_t               at        = 0;
    bool                 isThere   = true;
    bool                 isStopped = false;
    std::vector<size_t>  maps;



    if (!parties.empty())
    {
        ioParagraphs.push_back (Paragraph());
    }

    for (const Party & party : parties)
    {
        ioParagraphs.push_back (MakeParagraph ({ Run { GetPartyLabel (party) + WizardryMaze::GetPositionText (party.square.level, party.square.x, party.square.y), true } }));
    }

    if (parties.empty() && IsPartyActive (bytes, contents))
    {
        ioParagraphs.push_back (Paragraph());
        ioParagraphs.push_back (MakeParagraph ({ Run { L"A party was active when the disk was last saved, in the castle or in the maze, and no square is saved for it. To return it to town, choose Recover in the boot disk's Utilities menu.", false, false, false, RunColor::Muted } }));
    }

    if (contents.count[kZoneMaze] < 1)
    {
        return;
    }

    ioParagraphs.push_back (Paragraph());
    ioParagraphs.push_back (MakeLegend (GetPartyMark (parties)));

    for (int each = 1; isThere && each <= contents.count[kZoneMaze]; each++)
    {
        isThere = TryLocate (bytes, contents, kZoneMaze, each - 1, kMazeBytes, at);

        if (!isThere)
        {
            ioNotes.push_back (std::format (L"The file ends before maze level {}.", each));
            continue;
        }

        ioParagraphs.push_back (Paragraph());
        ioParagraphs.push_back (MakeParagraph ({ Run { std::format (L"Level {}", each), true } }));
        maps.push_back         (ioParagraphs.size());
        ioParagraphs.push_back (ReserveMap (kMazeSide, kMazeSide));
    }

    isStopped = !options.drawMaps || (options.onMapsDrawn && !options.onMapsDrawn (ioParagraphs));

    for (size_t i = 0; i < maps.size() && !isStopped; i++)
    {
        MakeLevelMap (bytes, contents, (int) i + 1, parties, ioParagraphs[maps[i]]);

        isStopped = options.onMapsDrawn && !options.onMapsDrawn (ioParagraphs);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::MakeLegend
//
//  What the colors of a map of Wizardry I to IV indicate.
//
////////////////////////////////////////////////////////////////////////////////

Paragraph WizardryScenario::MakeLegend (const std::wstring & marked)
{
    std::vector<Run>  entries;
    Paragraph         legend;



    if (!marked.empty())
    {
        entries.push_back (Run { marked + L"   ", false, false, false, RunColor::Muted, s_kMapParty });
    }

    entries.push_back (Run { L"Door   ",          false, false, false, RunColor::Muted, s_kMapDoor    });
    entries.push_back (Run { L"Stairs   ",        false, false, false, RunColor::Muted, s_kMapStairs  });
    entries.push_back (Run { L"Darkness   ",      false, false, false, RunColor::Muted, s_kMapDark    });
    entries.push_back (Run { L"Rock or water   ", false, false, false, RunColor::Muted, s_kMapRock    });
    entries.push_back (Run { L"Fight zone   ",    false, false, false, RunColor::Muted, s_kMapFight   });
    entries.push_back (Run { L"Special square",   false, false, false, RunColor::Muted, s_kMapSpecial });

    legend          = MakeParagraph (std::move (entries));
    legend.isLegend = true;

    return legend;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::MakeWizardry4Map
//
//  Each square's tip starts with its place, then has a line for each saved
//  game there.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::MakeWizardry4Map (std::span<const Byte> record, int level, const std::vector<WizardrySaveSlot> & slots, Paragraph & outMap)
{
    std::span<const Byte>  maze = record.first (kMazeBytes);
    std::vector<Mark>      marks;



    outMap = Paragraph();

    RenderLevel   (maze, outMap.picture, outMap.width, outMap.height);
    AddSquareTips (maze, outMap);

    outMap.canZoom = true;

    for (const WizardrySaveSlot & slot : slots)
    {
        if (slot.level == level && slot.IsInMaze())
        {
            marks.push_back (Mark { slot.east, slot.north, slot.werdna.index + 1, { std::format (L"Save slot {}{}", slot.werdna.index + 1, slot.GetFacingText()) } });
        }
    }

    AddMarks (marks, kMazeSide, outMap);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::MakeWizardry5Map
//
//  The picture is the rectangle around the cluster. A place in it that is in
//  no block is filled as rock. A square can be dark and have stairs or be a
//  special square too: stairs have the stairs' color, and the tip has both.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::MakeWizardry5Map (int number, const WizardryMaze::Level & level, const WizardryMaze::Cluster & cluster, const std::vector<Party> & parties, Paragraph & outMap)
{
    static constexpr const wchar_t *  s_kSides[] = { L"north", L"east", L"south", L"west" };
    static constexpr int              kDirections = 4;
    std::vector<Mark>                 marks;
    std::vector<int>                  sides ((size_t) cluster.width * (size_t) cluster.height * kDirections, kNoSide);
    auto  getPoint = [&cluster] (int x, int y)
    {
        return WizardryMaze::Point { cluster.left + x, cluster.bottom + y };
    };
    auto  getWall = [&sides, &cluster] (int x, int y, int direction)
    {
        return sides[((size_t) y * (size_t) cluster.width + (size_t) x) * kDirections + (size_t) direction];
    };
    auto  isRock = [getWall] (int x, int y)
    {
        return getWall (x, y, 0) == kNoSide;
    };
    auto  getFeature = [&level, getPoint] (int x, int y)
    {
        return WizardryMaze::GetFeature (level, getPoint (x, y));
    };
    auto  isDark = [&level, getPoint] (int x, int y)
    {
        return WizardryMaze::IsDark (level, getPoint (x, y));
    };
    auto  getLook = [isRock, getFeature, isDark] (int x, int y)
    {
        WizardryMaze::Feature  feature = getFeature (x, y);
        SquareLook             look;

        look.fill    = isRock (x, y)                              ? s_kMapRock
                     : (feature == WizardryMaze::Feature::Stairs) ? s_kMapStairs
                     : isDark (x, y)                              ? s_kMapDark
                                                                  : 0;
        look.special = feature == WizardryMaze::Feature::Special;

        return look;
    };



    outMap = Paragraph();

    //  Every side is read once here, and more than once below. Rock has no
    //  sides.
    for (size_t i = 0; i < sides.size(); i += kDirections)
    {
        WizardryMaze::Point  point = getPoint ((int) (i / kDirections) % cluster.width, (int) (i / kDirections) / cluster.width);

        for (int direction = 0; direction < kDirections && WizardryMaze::FindBlock (level, point) >= 0; direction++)
        {
            sides[i + (size_t) direction] = WizardryMaze::GetWall (level, point, direction);
        }
    }

    RenderGrid (cluster.width, cluster.height, getWall, getLook, outMap.picture, outMap.width, outMap.height);
    SetTipGrid (cluster.width, cluster.height, outMap);

    for (int y = 0; y < cluster.height; y++)
    {
        for (int x = 0; x < cluster.width; x++)
        {
            PictureTip             & tip     = outMap.tips[(size_t) (cluster.height - 1 - y) * (size_t) cluster.width + (size_t) x];
            WizardryMaze::Point      point   = getPoint (x, y);
            WizardryMaze::Feature    feature = getFeature (x, y);

            tip.lines.push_back ({ 0, WizardryMaze::GetOffsetText (point.x - WizardryMaze::kStairs, point.y - WizardryMaze::kStairs) });

            if (isRock (x, y))                                     { tip.lines.push_back ({ s_kMapRock,    L"Rock" });           }
            else if (feature == WizardryMaze::Feature::Stairs)     { tip.lines.push_back ({ s_kMapStairs,  L"Stairs" });         }
            else if (feature == WizardryMaze::Feature::Special)    { tip.lines.push_back ({ s_kMapSpecial, L"Special square" }); }

            if (isDark (x, y))
            {
                tip.lines.push_back ({ s_kMapDark, L"Darkness" });
            }

            for (int direction = 0; direction < kDirections; direction++)
            {
                int  kind = getWall (x, y, direction);

                if (kind == s_kSideDoor)            { tip.lines.push_back ({ s_kMapDoor, std::format (L"Door to the {}",        s_kSides[direction]) }); }
                else if (kind == s_kSideHiddenDoor) { tip.lines.push_back ({ s_kMapDoor, std::format (L"Hidden door to the {}", s_kSides[direction]) }); }
            }
        }
    }

    outMap.canZoom = true;

    for (const Party & party : parties)
    {
        WizardryMaze::Point  point     = (party.square.level == number) ? WizardryMaze::GetPoint (party.square, level) : WizardryMaze::Point();
        int                  column    = point.x - cluster.left;
        int                  row       = point.y - cluster.bottom;
        bool                 isInside  = column >= 0 && column < cluster.width && row >= 0 && row < cluster.height;

        if (party.square.level == number && isInside && !isRock (column, row))
        {
            marks.push_back (MakeMark (party, column, row));
        }
    }

    AddMarks (marks, cluster.height, outMap);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::MakeWizardry5Legend
//
////////////////////////////////////////////////////////////////////////////////

Paragraph WizardryScenario::MakeWizardry5Legend (const std::wstring & marked)
{
    std::vector<Run>  entries;
    Paragraph         legend;



    if (!marked.empty())
    {
        entries.push_back (Run { marked + L"   ", false, false, false, RunColor::Muted, s_kMapParty });
    }

    entries.push_back (Run { L"Door   ",        false, false, false, RunColor::Muted, s_kMapDoor    });
    entries.push_back (Run { L"Stairs   ",      false, false, false, RunColor::Muted, s_kMapStairs  });
    entries.push_back (Run { L"Darkness   ",    false, false, false, RunColor::Muted, s_kMapDark    });
    entries.push_back (Run { L"Rock   ",        false, false, false, RunColor::Muted, s_kMapRock    });
    entries.push_back (Run { L"Special square", false, false, false, RunColor::Muted, s_kMapSpecial });

    legend          = MakeParagraph (std::move (entries));
    legend.isLegend = true;

    return legend;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::SetTipGrid
//
//  An empty tip for each square of a map.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::SetTipGrid (int columns, int rows, Paragraph & ioMap)
{
    ioMap.tipCell    = s_kMapCell;
    ioMap.tipLeft    = s_kMapBorder;
    ioMap.tipTop     = s_kMapBorder;
    ioMap.tipColumns = columns;
    ioMap.tips.assign ((size_t) columns * (size_t) rows, PictureTip());
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::SetPing
//
//  A ping at the middle of a square, its row counted from the south.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::SetPing (int column, int row, int rows, Paragraph & ioMap)
{
    ioMap.pingX = s_kMapBorder + column * s_kMapCell + s_kMapCell / 2;
    ioMap.pingY = s_kMapBorder + (rows - 1 - row) * s_kMapCell + s_kMapCell / 2;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryScenario::AddSquareTips
//
//  A tip for each square of the map: where it is, then the
//  square's kind, a fight zone, and each door, a line each, with the color
//  the map draws it in.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryScenario::AddSquareTips (std::span<const Byte> level, Paragraph & ioMap)
{
    static constexpr struct { size_t at; const wchar_t * side; }  s_kSides[] =
    {
        { kNorthAt, L"north" }, { kEastAt, L"east" }, { kSouthAt, L"south" }, { kWestAt, L"west" },
    };



    SetTipGrid (kMazeSide, kMazeSide, ioMap);

    for (int y = 0; y < kMazeSide; y++)
    {
        for (int x = 0; x < kMazeSide; x++)
        {
            PictureTip &  tip   = ioMap.tips[(size_t) (kMazeSide - 1 - y) * kMazeSide + (size_t) x];
            int           extra = ReadPacked (level, kExtraAt, kExtraRowBytes, kExtraBits, x, y);
            int           type  = ReadPacked (level, kSquareTypesAt, 0, kExtraBits, 0, extra);

            tip.lines.push_back ({ 0, std::format (L"{} east, {} north", x, y) });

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

    outFile        = DecodedFile();
    outFile.format = FileFormat::WizardryScenario;
    outFile.kind   = DecodedFile::Kind::Document;

    CBRFEx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), outError = L"The scenario's table of contents can't be read.");

    outFile.paragraphs.push_back (MakeParagraph ({ Run { GetTitle (contents.name), true } }));

    ListRoster (bytes, contents, outFile.paragraphs, outFile.notes);

    if (options.levelMaps)
    {
        DrawLevels (bytes, contents, options, outFile.paragraphs, outFile.notes);
    }

    outFile.rosterCharacters = WizardryCharacter::CountListed (bytes, false);

Error:
    return hr;
}
