#include "Pch.h"

#include "FileTypes/WizardryRoster.h"
#include "FileTypes/WizardryCharacter.h"
#include "FileTypes/WizardryMessages.h"
#include "FileTypes/WizardrySaveSlot.h"
#include "FileTypes/WizardryScenario.h"
#include "Core/NumberFormat.h"
#include "Core/UnicodeSymbols.h"





static constexpr const wchar_t *  s_kRaces[]    = { L"No race", L"Human", L"Elf", L"Dwarf", L"Gnome", L"Hobbit" };
static constexpr const wchar_t *  s_kClasses[]  = { L"Fighter", L"Mage", L"Priest", L"Thief", L"Bishop", L"Samurai", L"Lord", L"Ninja" };
static constexpr const wchar_t *  s_kAligns[]   = { L"Unaligned", L"Good", L"Neutral", L"Evil" };
static constexpr const wchar_t *  s_kStatuses[] = { L"OK", L"Afraid", L"Asleep", L"Paralyzed", L"Stoned", L"Dead", L"Ashes", L"Lost" };





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryRoster::IsRecord
//
//  A name of 1 to 15 characters, and a race, class, alignment and status in
//  the game's ranges.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryRoster::IsRecord (std::span<const Byte> bytes, size_t at)
{
    int   length = bytes[at + kNameAt];
    bool  fits   = length >= 1 && length <= (int) kShortStringMax;



    fits = fits && WizardryScenario::ReadWord (bytes, at + kRaceAt)   >= 0 && WizardryScenario::ReadWord (bytes, at + kRaceAt)   <= kMaxRace;
    fits = fits && WizardryScenario::ReadWord (bytes, at + kClassAt)  >= 0 && WizardryScenario::ReadWord (bytes, at + kClassAt)  <= kMaxClass;
    fits = fits && WizardryScenario::ReadWord (bytes, at + kAlignAt)  >= 0 && WizardryScenario::ReadWord (bytes, at + kAlignAt)  <= kMaxAlign;
    fits = fits && WizardryScenario::ReadWord (bytes, at + kStatusAt) >= 0 && WizardryScenario::ReadWord (bytes, at + kStatusAt) <= kMaxStatus;

    return fits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryRoster::Matches
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryRoster::Matches (const FileFacts & facts, std::span<const Byte> bytes)
{
    return IsPlayerData (facts, bytes) || IsWerdnaData (facts, bytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryRoster::IsPlayerData
//
//  PLAYER.DATA with at least one record, every record's fields in range.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryRoster::IsPlayerData (const FileFacts & facts, std::span<const Byte> bytes)
{
    bool  named = _stricmp (facts.name.c_str(), "PLAYER.DATA") == 0;
    bool  fits  = named && bytes.size() >= kCharacterBytes;



    for (size_t at = 0; fits && at + kCharacterBytes <= bytes.size(); at += kCharacterBytes)
    {
        fits = IsRecord (bytes, at);
    }

    return fits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryRoster::IsWerdnaData
//
//  WERDNA.DATA with a block for each save slot, each block's record a name
//  of 1 to 15 characters.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryRoster::IsWerdnaData (const FileFacts & facts, std::span<const Byte> bytes)
{
    bool  named = _stricmp (facts.name.c_str(), "WERDNA.DATA") == 0;
    bool  fits  = named && bytes.size() >= kSlots * kSlotBytes;



    for (int slot = 0; fits && slot < kSlots; slot++)
    {
        int  length = bytes[(size_t) slot * kSlotBytes + kNameAt];

        fits = length >= 1 && length <= (int) kShortStringMax;
    }

    return fits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryRoster::ListSlots
//
//  Each save slot saved to, as a row: its number in bold, then Werdna's name,
//  level, race, class, alignment, status, hit points, age in years, gold,
//  keys and item count. Under it are the attributes, the summoned groups,
//  Werdna's place, and, with the game's messages, the equipped items and the
//  carried ones. After the table is how many slots are free. Returns how many
//  are listed.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryRoster::ListSlots (std::span<const Byte> bytes, const WizardryMessages & messages, std::vector<Paragraph> & ioParagraphs)
{
    auto  slots  = std::make_shared<RecordTable>();
    int   listed = 0;
    int   unused = 0;



    slots->headings = { L"Save slot", L"Name", L"Level", L"Race", L"Class", L"Alignment", L"Status", L"Hit points", L"Age", L"Gold", L"Keys", L"Items" };

    for (int slot = 0; slot < kSlots; slot++)
    {
        size_t               at     = (size_t) slot * kSlotBytes;
        int                  level  = WizardryScenario::ReadWord (bytes, at + kWLevelAt);
        int                  status = WizardryScenario::ReadWord (bytes, at + kWStatusAt);
        int                  left   = WizardryScenario::ReadWord (bytes, at + kWHpLeftAt);
        int                  most   = WizardryScenario::ReadWord (bytes, at + kWHpMaxAt);
        RunColor             color  = (status == 0) ? RunColor::Good : RunColor::Bad;
        RunColor             hp     = WizardryScenario::GetHpColor (left, most);
        RecordTable::Record  record;
        WizardrySaveSlot     saved;

        WizardrySaveSlot::Decode (bytes.subspan (at, kSlotBytes), slot, saved);

        if (saved.IsFree())
        {
            continue;
        }

        std::wstring  number = std::format (L"{}", slot + 1);
        std::wstring  name   = saved.GetDisplayName();
        std::wstring  race   = GetRaceName  (saved.werdna.race);
        std::wstring  kind   = GetClassName (saved.werdna.kind);
        std::wstring  align  = GetAlignName (saved.werdna.alignment);
        std::wstring  shown  = GetStatusName (status);
        std::wstring  hits   = std::format (L"{}/{}", NumberFormat::FormatInteger (left), NumberFormat::FormatInteger (most));
        std::wstring  age    = std::format (L"{}", WizardryScenario::ReadWord (bytes, at + kWAgeAt) / kWeeksPerYear);
        std::wstring  gold   = NumberFormat::FormatInteger ((int64_t) WizardryScenario::ReadAmount (bytes, at + kWGoldAt));
        std::wstring  keys   = NumberFormat::FormatInteger ((int64_t) WizardryScenario::ReadAmount (bytes, at + kWKeysAt));
        std::wstring  items  = std::format (L"{}", (std::clamp) (WizardryScenario::ReadWord (bytes, at + kWItemCountAt), 0, 8));

        record.cells = { Run { number, true }, Run { name, true }, Run { std::format (L"{}", level) }, Run { race, false, true, false, RunColor::Muted },
                         Run { kind, false, true, false, RunColor::Muted }, Run { align, false, true, false, RunColor::Muted },
                         Run { shown, true, false, false, color }, Run { hits, true, false, false, hp }, Run { age }, Run { gold }, Run { keys }, Run { items } };

        record.card.push_back (WizardryScenario::MakeParagraph ({ Run { L"Save slot ", false, false, false, RunColor::Muted },
                                                                  Run { number, true },
                                                                  Run { L"   " + name, true },
                                                                  Run { L"   Level ", false, false, false, RunColor::Muted },
                                                                  Run { std::format (L"{}", level), true, false, false, RunColor::Keyword },
                                                                  Run { std::format (L" {} {}, {}", race, kind, align), false, true, false, RunColor::Muted } }));
        record.card.push_back (WizardryScenario::MakeParagraph ({ Run { L"Status ", false, false, false, RunColor::Muted },
                                                                  Run { shown, true, false, false, color },
                                                                  Run { L"   HP ", false, false, false, RunColor::Muted },
                                                                  Run { hits, true, false, false, hp },
                                                                  Run { L"   Age ", false, false, false, RunColor::Muted },
                                                                  Run { age, true, false, false, RunColor::Keyword },
                                                                  Run { L"   Gold ", false, false, false, RunColor::Muted },
                                                                  Run { gold, true, false, false, RunColor::Keyword },
                                                                  Run { L"   Keys ", false, false, false, RunColor::Muted },
                                                                  Run { keys, true, false, false, RunColor::Keyword },
                                                                  Run { L"   Items ", false, false, false, RunColor::Muted },
                                                                  Run { items, true, false, false, RunColor::Keyword } }));

        record.details.push_back (WizardryScenario::MakeAttributeLine (saved.werdna.attributes));
        record.details.push_back (WizardryScenario::MakeDetail (L"Summoned groups", { Run { saved.GetGroupsText() } }));
        record.details.push_back (WizardryScenario::MakeDetail (L"Position", { Run { saved.GetPositionText() } }));

        if (messages.IsOpen())
        {
            WizardryItemLists  lists = saved.GetItems (messages);

            record.details.push_back (WizardryScenario::MakeDetail (WizardryItemLists::s_kpszEquipped, { Run { WizardryItemLists::Join (lists.equipped) } }));
            record.details.push_back (WizardryScenario::MakeDetail (WizardryItemLists::s_kpszCarried, { Run { WizardryItemLists::Join (lists.carried) } }));
        }

        slots->records.push_back (std::move (record));
        listed++;
    }

    slots->title = std::format (L"Saved game: {} {}", listed, (listed == 1) ? L"save slot" : L"save slots");

    if (listed > 0)
    {
        Paragraph  table;

        table.table = slots;
        ioParagraphs.push_back (std::move (table));
    }
    else
    {
        ioParagraphs.push_back (WizardryScenario::MakeParagraph ({ Run { slots->title, true } }));
        ioParagraphs.push_back (Paragraph());
        ioParagraphs.push_back (WizardryScenario::MakeParagraph ({ Run { L"No game saved yet." } }));
    }

    unused = kSlots - listed;

    ioParagraphs.push_back (Paragraph());
    ioParagraphs.push_back (WizardryScenario::MakeParagraph ({ Run { (unused == 0) ? std::wstring (L"No slots are free.")
                                                                   : (unused == 1) ? std::wstring (L"1 slot is free.")
                                                                                   : std::format (L"{} slots are free.", unused) } }));

    return listed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryRoster::GetRaceName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryRoster::GetRaceName (int race)
{
    return (race >= 0 && race <= kMaxRace) ? s_kRaces[race] : std::format (L"{}", race);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryRoster::GetClassName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryRoster::GetClassName (int kind)
{
    return (kind >= 0 && kind <= kMaxClass) ? s_kClasses[kind] : std::format (L"{}", kind);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryRoster::GetAlignName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryRoster::GetAlignName (int align)
{
    return (align >= 0 && align <= kMaxAlign) ? s_kAligns[align] : std::format (L"{}", align);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryRoster::GetStatusName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryRoster::GetStatusName (int status)
{
    return (status >= 0 && status <= kMaxStatus) ? s_kStatuses[status] : std::format (L"{}", status);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryRoster::ListRoster
//
//  Each character with a slot in use, as the roster of Wizardry I, II and
//  III: the name in bold, the alignment, race, class and level, the status
//  in green when OK and red otherwise, the hit points, the age in years,
//  the gold and the experience. A character with a square in the maze has
//  the status Out, in the maze, and a dead one's name is red. The word at
//  38 isn't listed: the game clears it at the next start. Under it, a line
//  with the attributes, one with the marks and deaths on the character's
//  sheet, and with the game's item text, a line with the equipped items and
//  one with the carried ones.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryRoster::ListRoster (std::span<const Byte> bytes, const std::vector<WizardryText::ItemName> & items, std::vector<Paragraph> & ioParagraphs)
{
    auto  roster = std::make_shared<RecordTable>();
    int   listed = 0;



    roster->headings    = { L"Name", L"Level", L"Race", L"Class", L"Alignment", L"Status", L"Hit points", L"Age", L"Gold", L"Experience" };
    roster->notInFields = { 1, 2, 3, 4, 8, 9 };

    for (size_t at = 0; at + kCharacterBytes <= bytes.size(); at += kCharacterBytes)
    {
        int                  status = WizardryScenario::ReadWord (bytes, at + kStatusAt);
        int                  left   = WizardryScenario::ReadWord (bytes, at + kHpLeftAt);
        int                  most   = WizardryScenario::ReadWord (bytes, at + kHpMaxAt);
        bool                 isDead = status == WizardryCharacter::kStatusDead || status == WizardryCharacter::kStatusAshes;
        bool                 isOut  = !isDead && WizardryMaze::ReadSquare (WizardryScenario::ReadWord (bytes, at + WizardryMaze::kLocationAt)).level >= 1;
        RunColor             color  = (status == WizardryCharacter::kStatusOk && !isOut) ? RunColor::Good : RunColor::Bad;
        RunColor             live   = isDead ? RunColor::Bad : RunColor::Text;
        RunColor             hp     = WizardryScenario::GetHpColor (left, most);
        RecordTable::Record  record;
        WizardryCharacter    character;
        Paragraph            line;

        if (status == kStatusLost)
        {
            continue;
        }

        std::wstring  name  = WizardryScenario::ReadString (bytes, at + kNameAt, kShortStringMax);
        std::wstring  level = std::format (L"{}", WizardryScenario::ReadWord (bytes, at + kLevelAt));
        std::wstring  race  = GetRaceName  (WizardryScenario::ReadWord (bytes, at + kRaceAt));
        std::wstring  kind  = GetClassName (WizardryScenario::ReadWord (bytes, at + kClassAt));
        std::wstring  align = GetAlignName (WizardryScenario::ReadWord (bytes, at + kAlignAt));
        std::wstring  shown = isOut ? std::wstring (L"Out, in the maze") : GetStatusName (status);
        std::wstring  hits  = std::format (L"{}/{}", NumberFormat::FormatInteger (left), NumberFormat::FormatInteger (most));
        std::wstring  age   = std::format (L"{}", WizardryScenario::ReadWord (bytes, at + kAgeAt) / kWeeksPerYear);
        std::wstring  gold  = NumberFormat::FormatInteger ((int64_t) WizardryScenario::ReadAmount (bytes, at + kGoldAt));
        std::wstring  exp   = NumberFormat::FormatInteger ((int64_t) WizardryScenario::ReadAmount (bytes, at + kExperienceAt));
        std::wstring  marks = NumberFormat::FormatInteger ((int64_t) WizardryScenario::ReadAmount (bytes, at + WizardryCharacter::kMarksAt));
        std::wstring  rip   = NumberFormat::FormatInteger (WizardryScenario::ReadWord (bytes, at + WizardryCharacter::kRipAt));

        record.cells = { Run { name, true, false, false, live }, Run { level }, Run { race, false, true, false, RunColor::Muted },
                         Run { kind, false, true, false, RunColor::Muted }, Run { align, false, true, false, RunColor::Muted },
                         Run { shown, true, false, false, color }, Run { hits, true, false, false, hp }, Run { age }, Run { gold }, Run { exp } };

        record.heading = WizardryScenario::MakeCharacterHeading (name, live, align, race, kind, level);

        record.card.push_back (WizardryScenario::MakeParagraph (record.heading));
        record.card.push_back (WizardryScenario::MakeParagraph ({ Run { L"Status ", false, false, false, RunColor::Muted },
                                                                  Run { shown, true, false, false, color },
                                                                  Run { L"   HP ", false, false, false, RunColor::Muted },
                                                                  Run { hits, true, false, false, hp },
                                                                  Run { L"   Age ", false, false, false, RunColor::Muted },
                                                                  Run { age, true, false, false, RunColor::Keyword } }));

        WizardryCharacter::Decode (bytes.subspan (at, kCharacterBytes), WizardryCharacter::Game::Wizardry5, 0, character);
        record.details.push_back (WizardryScenario::MakeAttributeLine (character.attributes));
        //  A table has the gold and experience in columns, so the gap after them
        //  is one of the runs it omits.
        line = WizardryScenario::MakeGoldLine (gold, exp);
        line.runs.push_back (Run { L"   " });
        line.cellRuns = (int) line.runs.size();
        line.runs.push_back (Run { std::wstring (L"Marks") + s_kchNoBreakSpace, false, false, false, RunColor::Muted, 0, L"Monsters killed" });
        line.runs.push_back (Run { marks, true, false, false, RunColor::Keyword, 0, L"Monsters killed" });
        line.runs.push_back (Run { L"   " });
        line.runs.push_back (Run { std::wstring (L"RIP") + s_kchNoBreakSpace, false, false, false, RunColor::Muted, 0, L"Deaths" });
        line.runs.push_back (Run { rip, true, false, false, RunColor::Keyword, 0, L"Deaths" });
        record.details.push_back (std::move (line));

        if (!items.empty())
        {
            AddItems (bytes.subspan (at, kCharacterBytes), items, record.details);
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
        ioParagraphs.push_back (WizardryScenario::MakeParagraph ({ Run { roster->title, true } }));
        ioParagraphs.push_back (Paragraph());
        ioParagraphs.push_back (WizardryScenario::MakeParagraph ({ Run { L"No characters." } }));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryRoster::AddItems
//
//  The line of a character's equipped items, and the line of the carried ones.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryRoster::AddItems (std::span<const Byte> record, const std::vector<WizardryText::ItemName> & items, std::vector<Paragraph> & ioParagraphs)
{
    WizardryCharacter  character;
    std::vector<Run>   equipped;
    std::vector<Run>   carried;



    WizardryCharacter::Decode (record, WizardryCharacter::Game::Wizardry5, 0, character);

    for (const WizardryCharacter::Item & item : character.items)
    {
        WizardryScenario::AddItem (WizardryText::GetItemName (items, item.item, item.identified), item.cursed, item.identified, item.equipped ? equipped : carried);
    }

    ioParagraphs.push_back (WizardryScenario::MakeItemLine (true,  std::move (equipped)));
    ioParagraphs.push_back (WizardryScenario::MakeItemLine (false, std::move (carried)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryRoster::FindParties
//
//  Every character out in the maze and not Lost, by its square. The word at
//  38 is the active party's flag, set by a quick save in the maze too, so it
//  isn't checked.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<WizardryScenario::Party> WizardryRoster::FindParties (std::span<const Byte> bytes)
{
    std::vector<WizardryScenario::Party>  parties;



    for (size_t at = 0; at + kCharacterBytes <= bytes.size(); at += kCharacterBytes)
    {
        int                      word = WizardryScenario::ReadWord (bytes, at + WizardryMaze::kLocationAt);
        WizardryScenario::Party  member;

        member.square = WizardryMaze::ReadSquare (word);
        member.order  = { word, 0 };
        member.names  = { WizardryScenario::ReadString (bytes, at + kNameAt, kShortStringMax) };

        if (member.square.level >= 1 && WizardryScenario::ReadWord (bytes, at + kStatusAt) != kStatusLost)
        {
            WizardryScenario::AddToParty (member, parties);
        }
    }

    WizardryScenario::NumberParties (parties);

    return parties;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryRoster::DrawLevels
//
//  Where each party out in the maze is, then the map of each level that has
//  its disk side among the other disks, under a heading. A level with blocks
//  apart from the rest has a picture for each group. Without the side of a
//  party's level, the party's line has the side to add.
//
//  Every map's size is added first, then each level is drawn in order. Until
//  the sides are read, which levels are there and where a party is on its
//  level aren't known, so each level has only its heading.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryRoster::DrawLevels (std::span<const Byte> bytes, const DecodeOptions & options, std::vector<Paragraph> & ioParagraphs)
{
    //  A map to draw and its paragraph.
    struct PendingMap
    {
        size_t                 at       = 0;
        int                    number   = 0;
        WizardryMaze::Level    level;
        WizardryMaze::Cluster  cluster;
    };

    WizardryMaze::Level                   level;
    std::vector<PendingMap>               maps;
    std::vector<WizardryScenario::Party>  parties   = FindParties (bytes);
    Paragraph                             legend    = WizardryScenario::MakeWizardry5Legend (WizardryScenario::GetPartyMark (parties));
    bool                                  hasLegend = false;
    bool                                  isStopped = false;



    if (!parties.empty())
    {
        ioParagraphs.push_back (Paragraph());
    }

    for (const WizardryScenario::Party & party : parties)
    {
        bool          hasSide = WizardryMaze::FindLevel (options.otherDisks, party.square.level, level);
        std::wstring  text    = WizardryScenario::GetPartyLabel (party) + WizardryMaze::GetPositionText (party.square, hasSide ? &level : nullptr);

        ioParagraphs.push_back (WizardryScenario::MakeParagraph ({ Run { (hasSide || options.areSidesPending) ? text : text + L".", true } }));

        if (!hasSide && !options.areSidesPending && party.square.level <= WizardryMaze::kLevels)
        {
            ioParagraphs.back().runs.push_back (Run { std::format (L" That level's map is on disk side {}. Add that side's disk image to this folder to see the map.", (wchar_t) (L'A' + party.square.level)),
                                                      false, false, false, RunColor::Muted });
        }
    }

    for (int each = 1; each <= WizardryMaze::kLevels; each++)
    {
        bool  hasSide = WizardryMaze::FindLevel (options.otherDisks, each, level);

        if (!hasSide && !options.areSidesPending)
        {
            continue;
        }

        AddHeading (std::format (L"Level {}", each), legend, hasLegend, ioParagraphs);

        if (!hasSide)
        {
            continue;
        }

        for (const WizardryMaze::Cluster & cluster : WizardryMaze::FindClusters (level))
        {
            maps.push_back (PendingMap { ioParagraphs.size(), each, level, cluster });
            ioParagraphs.push_back (WizardryScenario::ReserveMap (cluster.width, cluster.height));
        }
    }

    isStopped = !options.drawMaps || (options.onMapsDrawn && !options.onMapsDrawn (ioParagraphs));

    for (size_t i = 0; i < maps.size() && !isStopped; i++)
    {
        const PendingMap  & map         = maps[i];
        bool                isLevelDone = i + 1 == maps.size() || maps[i + 1].number != map.number;

        WizardryScenario::MakeWizardry5Map (map.number, map.level, map.cluster, parties, ioParagraphs[map.at]);

        isStopped = isLevelDone && options.onMapsDrawn && !options.onMapsDrawn (ioParagraphs);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryRoster::GetSlotsText
//
//  The saved games on a level and their verb: Save slot 1 is, or Save slots
//  1, 2, and 3 are.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryRoster::GetSlotsText (const std::vector<WizardrySaveSlot> & slots, int level)
{
    std::vector<int>  numbers;
    std::wstring      text;



    for (const WizardrySaveSlot & slot : slots)
    {
        if (slot.level == level)
        {
            numbers.push_back (slot.werdna.index + 1);
        }
    }

    for (size_t i = 0; i < numbers.size(); i++)
    {
        bool  isLast = i + 1 == numbers.size();

        text += (i == 0) ? L"" : !isLast ? L", " : (i == 1) ? L" and " : L", and ";
        text += std::format (L"{}", numbers[i]);
    }

    return (numbers.size() == 1) ? std::format (L"Save slot {} is", text) : std::format (L"Save slots {} are", text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryRoster::DrawSlotMaps
//
//  The map of each Wizardry IV maze level that has its disk side among the
//  other disks, with the saved games' slots marked, as DrawLevels draws
//  Wizardry V's. A level with a saved game and no side has a line with the
//  side to add. The levels are in the order of the number the game displays.
//
//  The place of a saved game doesn't need the sides, so it is under its slot
//  already. Without the disk there is no table of the levels, and no map.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryRoster::DrawSlotMaps (std::span<const Byte> bytes, const DecodeOptions & options, std::vector<Paragraph> & ioParagraphs)
{
    //  A map to draw and its paragraph.
    struct PendingMap
    {
        size_t             at    = 0;
        int                level = 0;
        std::vector<Byte>  record;
    };

    std::vector<WizardrySaveSlot>  slots;
    std::vector<PendingMap>        maps;
    std::vector<int>               levels ((size_t) WizardryMaze::CountWizardry4Levels (options.diskSectors));
    Paragraph                      legend;
    bool                           hasLine   = false;
    bool                           hasLegend = false;
    bool                           isStopped = false;



    for (int slot = 0; slot < kSlots; slot++)
    {
        WizardrySaveSlot  saved;

        WizardrySaveSlot::Decode (bytes.subspan ((size_t) slot * kSlotBytes, kSlotBytes), slot, saved);

        if (!saved.IsFree() && saved.IsInMaze() && saved.level <= (int) levels.size())
        {
            slots.push_back (std::move (saved));
        }
    }

    std::iota (levels.begin(), levels.end(), 1);
    std::sort (levels.begin(), levels.end(), [] (int a, int b) { return WizardryMaze::GetDisplayedLevel (a) < WizardryMaze::GetDisplayedLevel (b); });

    for (int level : levels)
    {
        PendingMap  map  { 0, level, {} };
        int         side = WizardryMaze::FindWizardry4Side (options.diskSectors, level);
        bool        isSaved = std::any_of (slots.begin(), slots.end(), [level] (const WizardrySaveSlot & slot) { return slot.level == level; });

        if (WizardryMaze::FindWizardry4Level (options.diskSectors, options.otherDisks, level, map.record) || options.areSidesPending)
        {
            maps.push_back (std::move (map));
            continue;
        }

        if (!isSaved || side == 0)
        {
            continue;
        }

        if (!hasLine)
        {
            ioParagraphs.push_back (Paragraph());
            hasLine = true;
        }

        ioParagraphs.push_back (WizardryScenario::MakeParagraph ({ Run { std::format (L"{} on level {}.", GetSlotsText (slots, level), WizardryMaze::GetDisplayedLevel (level)), true },
                                                                   Run { std::format (L" That level's map is on disk side {}. Add that side's disk image to this folder to see the map.", (wchar_t) (L'A' + side - 1)),
                                                                         false, false, false, RunColor::Muted } }));
    }

    legend = WizardryScenario::MakeLegend (slots.empty() ? L"" : L"Saved game");

    for (PendingMap & map : maps)
    {
        AddHeading (std::format (L"Level {}", WizardryMaze::GetDisplayedLevel (map.level)), legend, hasLegend, ioParagraphs);

        map.at = ioParagraphs.size();

        if (!map.record.empty())
        {
            ioParagraphs.push_back (WizardryScenario::ReserveMap (WizardryScenario::kMazeSide, WizardryScenario::kMazeSide));
        }
    }

    isStopped = !options.drawMaps || (options.onMapsDrawn && !options.onMapsDrawn (ioParagraphs));

    for (size_t i = 0; i < maps.size() && !isStopped; i++)
    {
        if (!maps[i].record.empty())
        {
            WizardryScenario::MakeWizardry4Map (maps[i].record, maps[i].level, slots, ioParagraphs[maps[i].at]);

            isStopped = options.onMapsDrawn && !options.onMapsDrawn (ioParagraphs);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryRoster::AddHeading
//
//  A level's heading, with the legend before the first.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryRoster::AddHeading (const std::wstring & heading, const Paragraph & legend, bool & ioHasLegend, std::vector<Paragraph> & ioParagraphs)
{
    if (!ioHasLegend)
    {
        ioParagraphs.push_back (Paragraph());
        ioParagraphs.push_back (legend);
        ioHasLegend = true;
    }

    ioParagraphs.push_back (Paragraph());
    ioParagraphs.push_back (WizardryScenario::MakeParagraph ({ Run { heading, true } }));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryRoster::Decode
//
////////////////////////////////////////////////////////////////////////////////

HRESULT WizardryRoster::Decode (std::span<const Byte> bytes, const FileFacts & facts, const DecodeOptions & options, DecodedFile & outFile, std::wstring & outError)
{
    HRESULT                               hr      = S_OK;
    bool                                  isValid = Matches (facts, bytes);
    std::vector<WizardryText::ItemName>   items;
    WizardryMessages                      messages;



    outFile        = DecodedFile();
    outFile.format = FileFormat::WizardryRoster;
    outFile.kind   = DecodedFile::Kind::Document;

    CBRFEx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), outError = L"The roster's records can't be read.");

    if (IsWerdnaData (facts, bytes))
    {
        outFile.paragraphs.push_back (WizardryScenario::MakeParagraph ({ Run { L"Wizardry IV: The Return of Werdna", true } }));
        outFile.paragraphs.push_back (Paragraph());

        //  Without the disk the file came from, the items aren't listed.
        hr = messages.OpenDisk (options.diskSectors);
        IGNORE_RETURN_VALUE (hr, S_OK);

        outFile.rosterCharacters = ListSlots (bytes, messages, outFile.paragraphs);
        outFile.rosterIsSlots    = true;

        if (options.levelMaps)
        {
            DrawSlotMaps (bytes, options, outFile.paragraphs);
        }
    }
    else
    {
        outFile.paragraphs.push_back (WizardryScenario::MakeParagraph ({ Run { L"Wizardry V: Heart of the Maelstrom", true } }));
        outFile.paragraphs.push_back (Paragraph());
        //  Without the disk the file came from, the items aren't listed.
        if (!WizardryText::ReadItemNames (options.diskSectors, items))
        {
            items.clear();
        }

        ListRoster (bytes, items, outFile.paragraphs);

        if (options.levelMaps)
        {
            DrawLevels (bytes, options, outFile.paragraphs);
        }

        outFile.rosterCharacters = WizardryCharacter::CountListed (bytes, true);
    }

Error:
    return hr;
}
