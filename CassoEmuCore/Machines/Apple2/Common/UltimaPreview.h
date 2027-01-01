#pragma once

#include "Pch.h"

#include "FileTypes/DecodedFile.h"
#include "Machines/Apple2/Common/UltimaFields.h"
#include "Machines/Apple2/Common/UltimaSavedGame.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreview
//
//  The characters and the party's stores of any Ultima saved game, as the
//  preview displays them. The values are from the fields of the character
//  editor, so every field that can be edited is in the preview.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaPreview
{
public:
    //  Adds a table for the members and one for the other characters, and in
    //  Ultima IV and V, one for the party's stores. Adds nothing when the
    //  sectors have no saved game.
    static void  AddCharacters (std::span<const Byte> sectors, std::vector<Paragraph> & ioParagraphs);

    //  The line over the map: where the party or the player is. Empty when
    //  the sectors have no saved game.
    static std::wstring  GetPlaceText (std::span<const Byte> sectors);

private:
    using Game = UltimaSavedGame::Game;
    using Id   = UltimaField::Id;

    struct Value
    {
        UltimaField  field;
        int64_t      number = 0;
    };

    //  A value with the label beside it, and which line of a character it is
    //  on where the view is too narrow for a table.
    struct Column
    {
        enum class Line { Heading, Health, Gold };

        std::wstring  label;
        std::wstring  shortLabel;
        Run           value;
        Line          line = Line::Health;
    };

    //  The fields in a list, by identifier.
    struct List
    {
        const wchar_t    * pszLabel;
        std::vector<Id>    ids;
    };

    static std::vector<Value>          ReadValues       (const UltimaSavedGame & save, std::span<const size_t> places, UltimaField::Scope scope);
    static std::optional<int64_t>      Find             (std::span<const Value> values, Id id);
    static int                         CountFields      (std::span<const Value> values, Id id);
    static bool                        IsCounter        (std::span<const Value> values, Id id);
    static std::optional<int>          GetLevel         (Game game, std::span<const Value> values);
    static std::wstring                GetStatusName    (Game game, wchar_t status);
    static bool                        IsDead           (Game game, std::span<const Value> values);
    static RunColor                    GetHealthColor   (int64_t hitPoints, int64_t most);
    static std::vector<Column>         GetColumns       (Game game, const UltimaSavedGame::Character & character, std::span<const Value> values);
    static std::vector<Column>         GetAttributes    (std::span<const Value> values);
    static std::vector<Column>         GetCounters      (std::span<const Value> values);
    static std::vector<Column>         GetVirtues       (std::span<const Value> values);
    static std::vector<std::wstring>   GetEquipped      (Game game, std::span<const Value> values);
    static std::wstring                GetItemText      (const Value & value);
    static std::wstring                Join             (std::span<const std::wstring> items);
    static std::vector<Run>            MakeHeading      (std::span<const Column> columns);
    static Paragraph                   MakePairs        (std::span<const Column> columns);
    static Paragraph                   MakeGoldLine     (std::span<const Column> columns, std::span<const Column> counters);
    static std::vector<std::wstring>   GetListed        (const List & list, std::span<const Value> values);
    static std::vector<Value>          GetCarried       (Game game, std::span<const Value> values);
    static void                        AddDetail        (const wchar_t * label, const std::wstring & text, std::vector<Paragraph> & ioDetails);
    static void                        AddLists         (std::span<const List> lists, std::span<const Value> values, std::vector<Paragraph> & ioDetails);
    static void                        AddCharacter     (const UltimaSavedGame & save, const UltimaSavedGame::Character & character, RecordTable & ioTable);
    static void                        AddParty         (const UltimaSavedGame & save, std::vector<Paragraph> & ioParagraphs);
    static void                        AddTable         (std::shared_ptr<RecordTable> table, std::vector<Paragraph> & ioParagraphs);

    static const List  s_kLists[];
    static const List  s_kHonors[];
    static const List  s_kCarried;
    static const List  s_kNotCarried[];
};
