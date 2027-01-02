#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/IRosterWriteTarget.h"
#include "CassoExplorer/Model/UltimaEntryEdit.h"
#include "CassoExplorer/Model/UltimaLevelPlanner.h"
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
    static constexpr const wchar_t *  s_kNoParty       = L"No party is formed on this disk.";
    static constexpr const wchar_t *  s_kDamagedMember = L"The record of a party member is damaged on this disk.";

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

    //  False for Ultima I and II, which have one character and no party.
    bool                                   HasParty         () const { return m_save.HasParty(); }

    //  The party, the members in party order, and the other characters. Ultima
    //  I and II have one entry.
    const std::vector<Entry>             & GetEntries       () const { return m_entries; }
    const UltimaEntryEdit                & GetEdit          (size_t entry) const { return m_edits[entry]; }

    //  The fields that can be edited, in the table's order.
    std::vector<UltimaField>               GetFields        (size_t entry) const { return m_edits[entry].GetFields(); }

    std::wstring                           GetStatusName    (wchar_t status) const;

    //  The number and the text of each item in a field's drop-down: the game's,
    //  and the one on the disk when it isn't one of them.
    std::vector<std::pair<int, std::wstring>>  GetChoices (size_t entry, const UltimaField & field) const;
    void                                       SetChoice  (size_t entry, const UltimaField & field, int value);

    //  The number as edited, or the text typed when it isn't a number.
    std::wstring                           GetNumberText    (size_t entry, UltimaField::Id id, int index = 0) const;

    //  A name in capitals on the disk has only its first letters in capitals
    //  here, and an edit of it is written in capitals.
    std::wstring                           GetName          (size_t entry) const;
    std::optional<int>                     GetLevel         (size_t entry) const;

    //  Where the character or the party is, and for a character, how it
    //  travels. Empty when the entry doesn't have a place.
    std::wstring                           GetLocationText  (size_t entry) const;
    std::wstring                           GetTransportText (size_t entry) const;

    //  The move to a safe place. It can't be done from there. The note is about
    //  the move, and is empty when the place isn't changed.
    bool                                   CanMoveToSafePlace (size_t entry) const;
    void                                   MoveToSafePlace    (size_t entry);
    std::wstring                           GetSafePlaceNote   (size_t entry) const;

    //  Who is in the party. The reason is empty when the change can be made.
    //  The entries' positions don't change, and a new member is the last one.
    std::wstring                           GetAddMemberProblem    (size_t entry) const;
    std::wstring                           GetRemoveMemberProblem (size_t entry) const;
    void                                   AddMember              (size_t entry);
    void                                   RemoveMember           (size_t entry);

    //  The entries of the members, in party order.
    const std::vector<size_t>            & GetMembers       () const { return m_members; }

    //  The names in party order, with commas between them.
    std::wstring                           GetMembersText   () const;
    int                                    CountMembers     () const { return (int) m_members.size(); }

    //  For the Level dialog.
    UltimaLevelPlanner::Start              GetLevelStart    (size_t entry) const;
    std::wstring                           GetAttributeName (size_t entry, int attribute) const;
    void                                   ApplyLevelPlan   (size_t entry, const UltimaLevelPlan & plan);

    //  The vehicles of the only character of Ultima I, as "Horse (1), Raft
    //  (2)", or None. Empty in the other games.
    std::wstring                           GetVehiclesText  (size_t entry) const;

    void                                   SetName          (size_t entry, const std::wstring & name);
    void                                   SetNumber        (size_t entry, const UltimaField & field, const std::wstring & text);

    //  Dead, or Ashes in Ultima III, sets the hit points left to 0, and
    //  SetNumber doesn't change them until the character has another status.
    void                                   SetStatus        (size_t entry, wchar_t status);

    //  In a game whose counts include the equipped item, an item with a count
    //  of 0 gets a count of 1, until another item is equipped.
    void                                   SetEquipped      (size_t entry, const UltimaField & field, int item);

    //  Called when the edit of a count ends. In the same games, an equipped
    //  item with a count of 0 is no longer equipped.
    void  RemoveEmptyEquipment (size_t entry, const UltimaField & count);
    void  SetFlag              (size_t entry, const UltimaField & field, bool isSet);

    //  A complete virtue in Ultima IV, which is 0 on the disk. One that is
    //  no longer complete is the number on the disk, or 99.
    void  SetAvatar            (size_t entry, const UltimaField & virtue, bool isAvatar);

    std::vector<UltimaEntryEdit::Problem>  Validate         (size_t entry) const { return m_edits[entry].Validate(); }

    //  Messages that don't prevent a write.
    std::vector<std::wstring>              GetWarnings      (size_t entry) const;

    //  The party's changes include its members.
    bool                                   IsChanged        (size_t entry) const;

    //  Returns the entry to the disk's values. The party's include its
    //  members.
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
    void                                   SetValue         (size_t entry, UltimaField::Id id, int index, int64_t value);
    std::wstring                           GetChoiceName    (const UltimaField & field, int value) const;
    std::vector<size_t>                    GetFirstMembers  () const;
    void                                   SetMembers       (std::vector<size_t> members);
    bool                                   IsAtSafePlace    (size_t entry, bool isEdited) const;

    const IUltimaGameTables       & m_tables;
    UltimaSavedGame                 m_save;
    std::wstring                    m_imageName;
    std::vector<Entry>              m_entries;
    std::vector<UltimaEntryEdit>    m_edits;
    std::vector<size_t>             m_members;           // entries, in party order
};
