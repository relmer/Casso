#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/IRosterWriteTarget.h"
#include "CassoExplorer/Model/UltimaEntryEdit.h"
#include "Machines/Apple2/Common/UltimaSavedGame.h"

class IUltimaGameTables;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession
//
//  The characters and the party of an Ultima saved game, edited: the disk's
//  sectors as read when the editor opened, and an edit for each entry of the
//  list. Commit writes every changed field in one same-size write, through an
//  IRosterWriteTarget. A field is edited only when the game's table has it
//  as confirmed, so a call to set another field has no effect.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaEditSession
{
public:
    using Game = UltimaSavedGame::Game;

    struct Entry
    {
        enum class Kind
        {
            Party,
            Member,
            Other,     // a character outside the party, or the only one of Ultima I and II
        };

        Kind          kind = Kind::Other;
        std::wstring  name;               // a character's, as on the disk
        int           slot = 0;           // a character's place in the game's list, from 0
        std::wstring  race;               // each empty in a game without it
        std::wstring  className;
        std::wstring  sex;
    };

    //  The tables must be valid as long as the session is.
    explicit UltimaEditSession (const IUltimaGameTables & tables) : m_tables (tables) {}

    //  `imageName` is for the messages of Commit.
    HRESULT                                Open             (std::span<const Byte> sectors, const std::wstring & imageName);

    Game                                   GetGame          () const { return m_save.GetGame(); }

    //  The party, the members in party order, and the other characters. Ultima
    //  I and II have one entry.
    const std::vector<Entry>             & GetEntries       () const { return m_entries; }
    const UltimaEntryEdit                & GetEdit          (size_t entry) const { return m_edits[entry]; }

    //  The fields that can be edited, in the table's order.
    std::vector<UltimaField>               GetFields        (size_t entry) const { return m_edits[entry].GetFields(); }

    std::wstring                           GetStatusName    (wchar_t status) const;

    //  The number and the text of each item in the drop-down of weapons or
    //  armor: the game's, and the one on the disk when it isn't one of them.
    std::vector<std::pair<int, std::wstring>>  GetEquippedChoices (size_t entry, const UltimaField & field) const;

    //  The number as edited, or the text typed when it isn't a number.
    std::wstring                           GetNumberText    (size_t entry, UltimaField::Id id, int index = 0) const;
    std::wstring                           GetName          (size_t entry) const;
    std::optional<int>                     GetLevel         (size_t entry) const;

    void                                   SetName          (size_t entry, const std::wstring & name);
    void                                   SetNumber        (size_t entry, const UltimaField & field, const std::wstring & text);

    //  Dead, or Ashes in Ultima III, sets the hit points left to 0, and
    //  SetNumber doesn't change them until the character has another status.
    void                                   SetStatus        (size_t entry, wchar_t status);
    void                                   SetEquipped      (size_t entry, const UltimaField & field, int item);
    void                                   SetFlag          (size_t entry, const UltimaField & field, bool isSet);

    std::vector<UltimaEntryEdit::Problem>  Validate         (size_t entry) const { return m_edits[entry].Validate(); }

    //  Messages that don't prevent a write.
    std::vector<std::wstring>              GetWarnings      (size_t entry) const { return m_edits[entry].GetWarnings(); }

    //  Returns the entry to the disk's values. The other entries aren't
    //  changed.
    void                                   UndoChanges      (size_t entry);

    //  The characters with unsaved changes. The party isn't in the count.
    int                                    CountChanged     () const;

    //  The message box text before the changes are discarded, empty when
    //  nothing changed.
    std::wstring                           GetDiscardQuestion() const;

    bool                                   CanCommit        () const;

    //  The disk's sectors with every edit. Fails for a value its field can't
    //  store, which Validate reports.
    HRESULT                                BuildSectors     (std::vector<Byte> & outSectors) const;
    IRosterWriteTarget::Outcome            Commit           (IRosterWriteTarget & target) const;

private:
    void                                   AddCharacter     (const UltimaSavedGame::Character & character);

    const IUltimaGameTables       & m_tables;
    UltimaSavedGame                 m_save;
    std::wstring                    m_imageName;
    std::vector<Entry>              m_entries;
    std::vector<UltimaEntryEdit>    m_edits;
};
