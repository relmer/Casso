#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/UltimaFields.h"
#include "Machines/Apple2/Common/UltimaSavedGame.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldEdit
//
//  One field as read and as edited. When a number field's text isn't a
//  number, `isUnreadable` is set, `editedText` is the text, and `edited` is
//  as it was.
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
    bool          wasRaised    = false;   // for a count, set by an edit to any number but 0
    bool          isEquipCount = false;   // for a count, set to 1 when the item was equipped

    bool          HasNewValue  () const { return edited != original || (!isUnreadable && editedText != originalText); }
    bool          IsChanged    () const { return isUnreadable || HasNewValue(); }

    //  Whether a count is in the list of what is carried. One lowered to 0
    //  is in it until the editor closes.
    bool          IsListed     () const { return original != 0 || edited != 0 || isUnreadable || wasRaised; }

    //  The number as edited, or the text typed when it isn't a number.
    std::wstring  GetNumberText() const { return isUnreadable ? editedText : std::format (L"{}", edited); }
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

    //  The party, and a character.
    UltimaEntryEdit (const UltimaSavedGame & save, std::span<const UltimaField> table);
    UltimaEntryEdit (const UltimaSavedGame & save, const UltimaSavedGame::Character & character, std::span<const UltimaField> table);

    std::vector<UltimaField>  GetFields        () const;
    UltimaFieldEdit         * Find             (UltimaField::Id id, int index = 0);
    const UltimaFieldEdit   * Find             (UltimaField::Id id, int index = 0) const;

    bool                      IsChanged        () const;
    bool                      IsDead           () const;

    //  An Ultima IV companion who hasn't joined the party. No field can be
    //  edited.
    bool     IsLocked          () const { return m_isLocked; }
    wchar_t  GetCharacterClass () const { return m_characterClass; }
    void     SetLocked         (bool isLocked) { m_isLocked = isLocked; }

    //  The hit points left of a dead character, the magic points of a class
    //  with no magic, the vehicles, which the game counts again, the time,
    //  and the place, which only an action changes.
    bool                      IsReadOnly       (const UltimaField & field) const;

    //  The game's statuses, and the one on the disk when it isn't one of them.
    std::vector<wchar_t>      GetStatusChoices () const;

    //  The highest value for the field with the edits so far.
    int64_t                   GetMost          (const UltimaField & field) const;

    std::vector<Problem>      Validate         () const;

    //  Messages that don't prevent a write.
    std::vector<std::wstring>  GetWarnings     () const;

    //  Returns every field to the disk's value.
    void                      UndoChanges      ();

    //  Writes the fields that changed, and no other byte. The first gem of
    //  the 1981 Ultima also adds the gems' variables to the save.
    HRESULT                   WriteTo          (std::span<Byte> ioSectors) const;

private:
    static std::wstring_view  GetStatusLetters     (Game game);
    static bool               IsNameCharacter      (wchar_t ch);

    void                      ReadFields           (const UltimaSavedGame & save, std::span<const UltimaField> table, UltimaField::Scope scope);
    int64_t                   GetEdited            (UltimaField::Id id, int index) const;
    std::optional<int>        GetMostMagic         () const;
    bool                      IsNameValid          (const UltimaFieldEdit & edit) const;
    bool                      IsCountMissing       (const UltimaFieldEdit & edit) const;
    bool                      IsOnDisk             (const UltimaField & field) const;
    bool                      HasNewGems           () const;
    bool                      IsDeadStatus         (int64_t letter) const;
    bool                      IsValueValid         (const UltimaFieldEdit & edit) const;
    bool                      IsHitPointsLeftValid (const UltimaFieldEdit & left, const UltimaFieldEdit & most) const;
    std::wstring              MakeMessage          (const UltimaField & field) const;
    void                      PlaceEquipment       (const UltimaSavedGame & save, std::vector<UltimaField> & ioFields) const;
    void                      AddQuestWarnings     (std::vector<std::wstring> & ioWarnings) const;
    void                      AddEquipmentWarnings (std::vector<std::wstring> & ioWarnings) const;

    Game                          m_game           = Game::Ultima1981;
    wchar_t                       m_race           = 0;
    wchar_t                       m_characterClass = 0;
    bool                          m_isLocked       = false;
    std::vector<size_t>           m_places;
    std::vector<UltimaFieldEdit>  m_edits;
};
