#include "Pch.h"

#include "Machines/Apple2/Common/UltimaPreview.h"
#include "Core/NumberFormat.h"
#include "Core/UnicodeSymbols.h"
#include "Machines/Apple2/Common/Ultima3Save.h"
#include "Machines/Apple2/Common/Ultima4Save.h"
#include "Machines/Apple2/Common/Ultima5Items.h"
#include "Machines/Apple2/Common/Ultima5Save.h"
#include "Machines/Apple2/Common/UltimaGameTables.h"
#include "Machines/Apple2/Common/UltimaPlaces.h"
#include "Machines/Apple2/Common/UltimaRules.h"





const UltimaPreview::List  UltimaPreview::s_kLists[] =
{
    { L"Weapons",           Id::Weapon,      Id::Weapon      },
    { L"Armor",             Id::Armor,       Id::Armor       },
    { L"Rings and amulets", Id::Jewelry,     Id::Jewelry     },
    { L"Spells",            Id::Spell,       Id::Spell       },
    { L"Reagents",          Id::Reagent,     Id::Reagent     },
    { L"Mixtures",          Id::Mixture,     Id::Mixture     },
    { L"Scrolls",           Id::Scroll,      Id::Scroll      },
    { L"Potions",           Id::Potion,      Id::Potion      },
    { L"Gems",              Id::Gem,         Id::Gem         },
    { L"Items",             Id::Item,        Id::Item        },
    { L"Special items",     Id::SpecialItem, Id::SpecialItem },
    { L"Vehicles",          Id::Vehicle,     Id::Vehicle     },
    { L"Marks",             Id::Mark,        Id::Mark        },
    { L"Cards",             Id::Card,        Id::Card        },
    { L"Stones",            Id::Stone,       Id::Stone       },
    { L"Runes",             Id::Rune,        Id::Rune        },
    { L"Quest items",       Id::QuestItem,   Id::QuestFlag   },
};





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::ReadValues
//
//  A number that can't be read is 0. In Ultima V, each equipment value is
//  from the slot with an item for its place.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<UltimaPreview::Value> UltimaPreview::ReadValues (const UltimaSavedGame & save, std::span<const size_t> places, UltimaField::Scope scope)
{
    constexpr size_t                           kFirstSlot = Ultima5Save::kNameBytes + Ultima5Save::kRecordBytes;
    static const UltimaGameTables              s_tables;
    HRESULT                                    hr         = S_OK;
    std::vector<Byte>                          bytes      = UltimaSavedGame::ReadBytes (save.GetSectors(), places);
    std::array<size_t, Ultima5Items::kPlaces>  slots      = {};
    std::vector<Value>                         values;



    if (bytes.size() >= kFirstSlot + Ultima5Save::kSlots)
    {
        slots = Ultima5Items::GetSlots (std::span (bytes).subspan (kFirstSlot, Ultima5Save::kSlots));
    }

    for (const UltimaField & field : s_tables.GetFields (save.GetGame()))
    {
        Value  value { field };

        if (field.scope != scope || UltimaFields::IsText (field.encoding))
        {
            continue;
        }

        if (field.id == Id::Equipment)
        {
            value.field.offset = kFirstSlot + slots[(size_t) field.index];
        }

        hr = UltimaFields::Read (bytes, value.field, value.number);
        IGNORE_RETURN_VALUE (hr, S_OK);

        values.push_back (std::move (value));
    }

    return values;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::Find
//
//  The first field with the identifier.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int64_t> UltimaPreview::Find (std::span<const Value> values, Id id)
{
    auto  found = std::ranges::find_if (values, [id] (const Value & value) { return value.field.id == id; });



    return found == values.end() ? std::nullopt : std::optional<int64_t> (found->number);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::CountFields
//
////////////////////////////////////////////////////////////////////////////////

int UltimaPreview::CountFields (std::span<const Value> values, Id id)
{
    return (int) std::ranges::count_if (values, [id] (const Value & value) { return value.field.id == id; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::IsCounter
//
//  Of a count with a label, as the torches, in place of a list of items. The
//  gems are a list in Ultima I, and a count in the later games.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaPreview::IsCounter (std::span<const Value> values, Id id)
{
    bool  isCount = id == Id::Torch || id == Id::Gem || id == Id::Key || id == Id::Powder || id == Id::Tool || id == Id::Sextant;



    return isCount && CountFields (values, id) == 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::GetLevel
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> UltimaPreview::GetLevel (Game game, std::span<const Value> values)
{
    constexpr int64_t       kHitsPerLevel = 100;
    std::optional<int64_t>  stored        = Find (values, Id::Level);
    std::optional<int64_t>  most          = Find (values, Id::HitPointsMost);
    std::optional<int64_t>  experience    = Find (values, game == Game::Ultima1981 ? Id::Time : Id::Experience);



    if (stored.has_value())
    {
        return (int) *stored;
    }

    if (game == Game::Ultima4)
    {
        return (int) (most.value_or (0) / kHitsPerLevel);
    }

    return UltimaRules::GetLevel (game, experience.value_or (0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::GetStatusName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaPreview::GetStatusName (Game game, wchar_t status)
{
    return game == Game::Ultima3 ? Ultima3Save::GetStatusName (status)
         : game == Game::Ultima4 ? Ultima4Save::GetStatusName (status)
                                 : Ultima5Save::GetStatusName (status);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::IsDead
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaPreview::IsDead (Game game, std::span<const Value> values)
{
    int64_t  status = Find (values, Id::Status).value_or (0);



    return status == L'D' || (game == Game::Ultima3 && status == L'A');
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::GetHealthColor
//
//  Green at full hit points, red at a quarter or less, and the text color
//  between.
//
////////////////////////////////////////////////////////////////////////////////

RunColor UltimaPreview::GetHealthColor (int64_t hitPoints, int64_t most)
{
    constexpr int64_t  kLowQuarters = 4;



    return (most > 0 && hitPoints >= most)       ? RunColor::Good
         : (hitPoints * kLowQuarters <= most)    ? RunColor::Bad
                                                 : RunColor::Text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::GetColumns
//
//  The name and what is in the italics after it, then on one line of a card,
//  the status, hit points, and magic points, and on the next, the
//  experience, food, and gold.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<UltimaPreview::Column> UltimaPreview::GetColumns (Game game, const UltimaSavedGame::Character & character, std::span<const Value> values)
{
    constexpr int           kSecondLine = 2;
    RunColor                nameColor   = IsDead (game, values) ? RunColor::Bad : RunColor::Text;
    std::optional<int>      level       = GetLevel (game, values);
    std::optional<int64_t>  status      = Find (values, Id::Status);
    int64_t                 left        = Find (values, Id::HitPointsLeft).value_or (0);
    std::optional<int64_t>  most        = Find (values, Id::HitPointsMost);
    std::optional<int64_t>  magic       = Find (values, Id::MagicPoints);
    std::vector<Column>     columns;



    columns.push_back ({ L"Name", L"Name", Run { character.name, true, false, false, nameColor }, 0 });

    for (auto [label, text] : { std::pair (L"Race", character.raceName), std::pair (L"Class", character.className), std::pair (L"Sex", character.sexName) })
    {
        if (!text.empty())
        {
            text[0] = (wchar_t) towupper (text[0]);
            columns.push_back ({ label, label, Run { text, false, true, false, RunColor::Muted }, 0 });
        }
    }

    if (level.has_value())
    {
        columns.push_back ({ L"Level", L"Level", Run { std::format (L"{}", *level) }, 0 });
    }

    if (status.has_value())
    {
        columns.push_back ({ L"Status", L"Status", Run { GetStatusName (game, (wchar_t) *status), true, false, false, *status == L'G' ? RunColor::Good : RunColor::Bad } });
    }

    columns.push_back ({ L"Hit points", L"HP", most.has_value() ? Run { NumberFormat::FormatInteger (left) + L" / " + NumberFormat::FormatInteger (*most), true, false, false, GetHealthColor (left, *most) }
                                                               : Run { NumberFormat::FormatInteger (left) } });

    if (magic.has_value())
    {
        columns.push_back ({ L"Magic points", L"MP", Run { NumberFormat::FormatInteger (*magic) } });
    }

    for (const Value & value : values)
    {
        if (value.field.id == Id::Experience || value.field.id == Id::Food || value.field.id == Id::Gold)
        {
            columns.push_back ({ value.field.label, value.field.id == Id::Experience ? L"Exp" : value.field.label, Run { NumberFormat::FormatInteger (value.number) }, kSecondLine });
        }
    }

    return columns;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::GetAttributes
//
//  The short labels are the first three letters.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<UltimaPreview::Column> UltimaPreview::GetAttributes (std::span<const Value> values)
{
    constexpr size_t     kShortLetters = 3;
    std::vector<Column>  columns;



    for (const Value & value : values)
    {
        if (value.field.id == Id::Attribute)
        {
            std::wstring  label = value.field.label;

            columns.push_back ({ label, label.substr (0, kShortLetters), Run { NumberFormat::FormatInteger (value.number) } });
        }
    }

    return columns;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::GetCounters
//
////////////////////////////////////////////////////////////////////////////////

std::vector<UltimaPreview::Column> UltimaPreview::GetCounters (std::span<const Value> values)
{
    std::vector<Column>  columns;



    for (const Value & value : values)
    {
        if (IsCounter (values, value.field.id))
        {
            columns.push_back ({ value.field.label, value.field.label, Run { NumberFormat::FormatInteger (value.number) } });
        }
    }

    return columns;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::GetVirtues
//
//  The game stores 0 for a virtue in which the player is an Avatar.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<UltimaPreview::Column> UltimaPreview::GetVirtues (std::span<const Value> values)
{
    std::vector<Column>  columns;



    for (const Value & value : values)
    {
        if (value.field.id == Id::Virtue)
        {
            columns.push_back ({ value.field.label, value.field.label, Run { value.number == 0 ? std::wstring (L"Avatar") : NumberFormat::FormatInteger (value.number) } });
        }
    }

    return columns;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::GetEquipped
//
//  The weapon, the armor, and the spell, without the ones that are none.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> UltimaPreview::GetEquipped (Game game, std::span<const Value> values)
{
    std::vector<std::wstring>  items;



    for (const Value & value : values)
    {
        int  item = (int) value.number;

        if (item == 0)
        {
            continue;
        }

        switch (value.field.id)
        {
            case Id::EquippedWeapon: items.push_back (UltimaRules::GetWeaponName     (game, item)); break;
            case Id::EquippedArmor:  items.push_back (UltimaRules::GetArmorName      (game, item)); break;
            case Id::ReadiedSpell:   items.push_back (UltimaRules::GetSpellName      (game, item)); break;
            case Id::Equipment:      items.push_back (Ultima5Items::GetEquipmentName (item));       break;
            default:                                                                                break;
        }
    }

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::GetItemText
//
//  The name, and the count of an item with more than one, as "Dagger (3)".
//  Empty for an item with a count of 0.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaPreview::GetItemText (const Value & value)
{
    std::wstring  text = value.field.label;



    if (value.number == 0)
    {
        return {};
    }

    if (value.field.id == Id::QuestItem)
    {
        return text + (Ultima4Save::IsQuestItemUsed (value.field.index, value.number) ? L" (used)" : L"");
    }

    return value.number > 1 ? std::format (L"{} ({})", text, NumberFormat::FormatInteger (value.number)) : text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::Join
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaPreview::Join (std::span<const std::wstring> items)
{
    std::wstring  text;



    for (const std::wstring & item : items)
    {
        text += (text.empty() ? L"" : L", ") + item;
    }

    return text.empty() ? L"None" : text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::MakeHeading
//
//  As "GOLF   Elf wizard, female, level 5".
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Run> UltimaPreview::MakeHeading (std::span<const Column> columns)
{
    std::wstring  text;
    std::wstring  word;



    for (const Column & column : columns)
    {
        if (column.line == 0 && column.label == L"Level")
        {
            text += L", level " + column.value.text;
        }
        else if (column.line == 0 && column.label != L"Name")
        {
            word    = column.value.text;
            word[0] = text.empty() ? word[0] : (wchar_t) towlower (word[0]);
            text   += (text.empty() ? L"" : column.label == L"Class" ? L" " : L", ") + word;
        }
    }

    return { columns.front().value, Run { L"   " + text, false, true, false, RunColor::Muted } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::MakePairs
//
//  Each label with its value beside it, and three spaces between two pairs.
//  The space in a pair doesn't break, so a line breaks between two pairs. The
//  other spaces of a label don't break either.
//
////////////////////////////////////////////////////////////////////////////////

Paragraph UltimaPreview::MakePairs (std::span<const Column> columns)
{
    Paragraph  paragraph;



    for (const Column & column : columns)
    {
        std::wstring  gap   = paragraph.runs.empty() ? L"" : L"   ";
        Run           value = column.value;

        for (auto & [label, runs] : { std::pair (column.label, &paragraph.runs), std::pair (column.shortLabel, &paragraph.shortRuns) })
        {
            std::wstring  text = label;

            std::ranges::replace (text, L' ', s_kchNoBreakSpace);
            runs->push_back (Run { gap + text + s_kchNoBreakSpace, false, false, false, RunColor::Muted });
        }

        if (!value.bold)
        {
            value.bold  = true;
            value.color = RunColor::Keyword;
        }

        std::ranges::replace (value.text, L' ', s_kchNoBreakSpace);
        paragraph.runs.push_back      (value);
        paragraph.shortRuns.push_back (value);
    }

    return paragraph;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::AddDetail
//
////////////////////////////////////////////////////////////////////////////////

void UltimaPreview::AddDetail (const wchar_t * label, const std::wstring & text, std::vector<Paragraph> & ioDetails)
{
    Paragraph  paragraph;



    paragraph.runs = { Run { label, false, false, false, RunColor::Muted }, Run { L"\t" }, Run { text, true, false, false, RunColor::Keyword } };
    ioDetails.push_back (std::move (paragraph));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::AddLists
//
////////////////////////////////////////////////////////////////////////////////

void UltimaPreview::AddLists (std::span<const Value> values, std::vector<Paragraph> & ioDetails)
{
    for (const List & list : s_kLists)
    {
        std::vector<std::wstring>  items;
        bool                       isInGame = false;

        for (const Value & value : values)
        {
            bool          isListed = (value.field.id == list.first || value.field.id == list.second) && !IsCounter (values, value.field.id);
            std::wstring  text     = isListed ? GetItemText (value) : std::wstring();

            isInGame = isInGame || isListed;

            if (!text.empty())
            {
                items.push_back (text);
            }
        }

        if (isInGame)
        {
            AddDetail (list.pszLabel, Join (items), ioDetails);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::AddCharacter
//
////////////////////////////////////////////////////////////////////////////////

void UltimaPreview::AddCharacter (const UltimaSavedGame & save, const UltimaSavedGame::Character & character, RecordTable & ioTable)
{
    std::vector<Value>    values     = ReadValues (save, character.places, UltimaField::Scope::Character);
    std::vector<Column>   columns    = GetColumns (save.GetGame(), character, values);
    std::vector<Column>   counters   = GetCounters (values);
    int                   lines      = 0;
    RecordTable::Record   record;



    ioTable.headings.clear();

    for (size_t i = 0; i < columns.size(); i++)
    {
        ioTable.headings.push_back (columns[i].label);
        record.cells.push_back (columns[i].value);
        lines = (std::max) (lines, columns[i].line);

        if (columns[i].line == 0)
        {
            ioTable.notInFields.insert (i);
        }
    }

    record.heading = MakeHeading (columns);
    record.card.push_back (Paragraph { .runs = record.heading });

    for (int line = 1; line <= lines; line++)
    {
        std::vector<Column>  onLine;

        std::ranges::copy_if (columns, std::back_inserter (onLine), [line] (const Column & column) { return column.line == line; });
        record.card.push_back (MakePairs (onLine));
    }

    record.details.push_back (MakePairs (GetAttributes (values)));

    if (!counters.empty())
    {
        record.details.push_back (MakePairs (counters));
    }

    AddDetail (L"Equipped", Join (GetEquipped (save.GetGame(), values)), record.details);
    AddLists  (values, record.details);
    ioTable.records.push_back (std::move (record));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::AddParty
//
//  The food, the gold, and the other counts are the columns of a table, and
//  one line in a narrower view.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaPreview::AddParty (const UltimaSavedGame & save, std::vector<Paragraph> & ioParagraphs)
{
    std::vector<Value>    values   = ReadValues (save, save.GetPartyPlaces(), UltimaField::Scope::Party);
    std::vector<Column>   columns;
    std::vector<Column>   counters = GetCounters (values);
    std::vector<Column>   virtues  = GetVirtues (values);
    auto                  table    = std::make_shared<RecordTable>();
    RecordTable::Record   record;
    Paragraph             line;



    for (const Value & value : values)
    {
        if (value.field.id == Id::Food || value.field.id == Id::Gold)
        {
            columns.push_back ({ value.field.label, value.field.label, Run { NumberFormat::FormatInteger (value.number) } });
        }
    }

    if (columns.empty())
    {
        return;
    }

    columns.insert (columns.end(), counters.begin(), counters.end());

    for (size_t i = 0; i < columns.size(); i++)
    {
        table->headings.push_back (columns[i].label);
        table->notInFields.insert (i);
        record.cells.push_back (columns[i].value);
    }

    line           = MakePairs (columns);
    record.heading = line.runs;
    record.card.push_back (std::move (line));
    AddLists (values, record.details);

    if (!virtues.empty())
    {
        line = MakePairs (virtues);
        line.runs.insert (line.runs.begin(), { Run { L"Virtues", false, false, false, RunColor::Muted }, Run { L"\t" } });
        line.shortRuns.clear();
        record.details.push_back (std::move (line));
    }

    table->title = L"Party";
    table->records.push_back (std::move (record));
    AddTable (std::move (table), ioParagraphs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::AddTable
//
////////////////////////////////////////////////////////////////////////////////

void UltimaPreview::AddTable (std::shared_ptr<RecordTable> table, std::vector<Paragraph> & ioParagraphs)
{
    Paragraph  paragraph;



    if (!table->records.empty())
    {
        paragraph.table = std::move (table);
        ioParagraphs.push_back (Paragraph());
        ioParagraphs.push_back (std::move (paragraph));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::AddCharacters
//
////////////////////////////////////////////////////////////////////////////////

void UltimaPreview::AddCharacters (std::span<const Byte> sectors, std::vector<Paragraph> & ioParagraphs)
{
    HRESULT          hr      = S_OK;
    UltimaSavedGame  save;
    auto             members = std::make_shared<RecordTable>();
    auto             others  = std::make_shared<RecordTable>();



    hr = save.Open (sectors);
    BAIL_OUT_IF (FAILED (hr), hr);

    if (save.HasParty())
    {
        members->title = L"In the party";
        others->title  = save.GetMembers().empty() ? L"Roster" : L"Not in the party";
    }

    for (size_t member : save.GetMembers())
    {
        AddCharacter (save, save.GetCharacters()[member], *members);
    }

    for (const UltimaSavedGame::Character & character : save.GetCharacters())
    {
        if (!character.isInParty)
        {
            AddCharacter (save, character, *others);
        }
    }

    AddTable (std::move (members), ioParagraphs);
    AddTable (std::move (others),  ioParagraphs);
    AddParty (save, ioParagraphs);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview::GetPlaceText
//
//  A game with no party has one character, and the place is the character's.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaPreview::GetPlaceText (std::span<const Byte> sectors)
{
    HRESULT             hr   = S_OK;
    std::wstring        text;
    std::vector<Value>  values;
    UltimaSavedGame     save;
    auto                find = [&values] (Id id) { return (int) Find (values, id).value_or (0); };



    hr = save.Open (sectors);
    BAIL_OUT_IF (FAILED (hr), hr);

    values = save.HasParty() ? ReadValues (save, save.GetPartyPlaces(), UltimaField::Scope::Party)
                             : ReadValues (save, save.GetCharacters().front().places, UltimaField::Scope::Character);
    text   = UltimaPlaces::GetSavedGameText (save.GetGame(), save.HasParty(), find (Id::Map), find (Id::Column), find (Id::Row));

Error:
    return text;
}
