#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/UltimaFields.h"
#include "Machines/Apple2/Common/UltimaSavedGame.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldEdit
//
//  One field as read and as edited. When a number field's text isn't a
//  number, `isUnreadable` is set, and `edited` is as it was.
//
////////////////////////////////////////////////////////////////////////////////

struct UltimaFieldEdit
{
    UltimaField   field;
    int64_t       original     = 0;
    int64_t       edited       = 0;
    std::wstring  originalText;           // for a text field
    std::wstring  editedText;
    bool          isUnreadable = false;

    bool  HasNewValue() const { return edited != original || editedText != originalText; }
    bool  IsChanged  () const { return isUnreadable || HasNewValue(); }
};





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit
//
//  One entry of the editor's list, a character or the party, with an edit
//  for each field that is confirmed and on the disk, and the game's rules
//  for them.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaEntryEdit
{
public:
    using Game = UltimaSavedGame::Game;

    //  A field with a value the game doesn't accept. The message is empty for
    //  a field whose control has only valid choices.
    struct Problem
    {
        UltimaField::Id  id    = UltimaField::Id::Name;
        int              index = 0;
        std::wstring     message;
    };

    UltimaEntryEdit (const UltimaSavedGame & save, std::span<const size_t> places, std::span<const UltimaField> table, UltimaField::Scope scope);

    std::vector<UltimaField>  GetFields        () const;
    UltimaFieldEdit         * Find             (UltimaField::Id id, int index = 0);
    const UltimaFieldEdit   * Find             (UltimaField::Id id, int index = 0) const;

    bool                      IsChanged        () const;
    bool                      IsDead           () const;

    //  The game's statuses, and the one on the disk when it isn't one of them.
    std::vector<wchar_t>      GetStatusChoices () const;

    std::vector<Problem>      Validate         () const;

    //  Writes the fields that changed, and no other byte.
    HRESULT                   WriteTo          (std::span<Byte> ioSectors) const;

private:
    static std::wstring_view  GetStatusLetters     (Game game);
    static int64_t            GetMost              (const UltimaField & field);
    static bool               IsNameCharacter      (wchar_t ch);
    static bool               IsNameValid          (const UltimaFieldEdit & edit);

    bool                      IsOnDisk             (const UltimaField & field) const;
    bool                      IsDeadStatus         (int64_t letter) const;
    bool                      IsValueValid         (const UltimaFieldEdit & edit) const;
    bool                      IsHitPointsLeftValid (const UltimaFieldEdit & left, const UltimaFieldEdit & most) const;
    std::wstring              MakeMessage          (const UltimaField & field) const;

    Game                          m_game = Game::Ultima1981;
    std::vector<size_t>           m_places;
    std::vector<UltimaFieldEdit>  m_edits;
};
