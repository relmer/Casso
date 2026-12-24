#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/IRosterWriteTarget.h"
#include "FileTypes/WizardryCharacter.h"
#include "FileTypes/WizardryCombatFields.h"
#include "FileTypes/WizardryItemLists.h"
#include "FileTypes/WizardryItemRecords.h"
#include "FileTypes/WizardryLevelRules.h"
#include "FileTypes/WizardryMaze.h"
#include "FileTypes/WizardryScenario.h"
#include "FileTypes/WizardryText.h"

class WizardryLevelPlanner;





////////////////////////////////////////////////////////////////////////////////
//
//  RosterField
//
//  A field of a character with a text box or a drop-down, for its
//  validation message.
//
////////////////////////////////////////////////////////////////////////////////

enum class RosterField { Password, Alignment, HpLeft, HpMost, Age, Gold, Attribute };





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterEdit
//
//  One character as read and as edited. A number field whose text isn't a
//  number is listed in `unreadable`, and the number is left as it was.
//
////////////////////////////////////////////////////////////////////////////////

struct CharacterEdit
{
    struct Problem
    {
        RosterField   field     = RosterField::Password;
        int           attribute = -1;   // for an attribute, which one
        std::wstring  message;
    };

    WizardryCharacter                      original;
    WizardryCharacter                      edited;
    bool                                   lost     = false;   // Lost when the editor opened
    bool                                   restored = false;   // Lost when the editor opened, then brought back
    std::set<std::pair<RosterField, int>>  unreadable;

    bool                  IsChanged () const { return edited != original || !unreadable.empty(); }
    std::vector<Problem>  Validate  () const;
    void                  SetHpLeft (int hpLeft);
};





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession
//
//  The characters of a SCENARIO.DATA or a PLAYER.DATA, edited: the file as
//  read when the editor opened, an edit for each character listed, the
//  game's rules for the fields, and the actions that bring a character back
//  or move one into or out of the maze. Commit writes every changed
//  character in one same-size write, through an IRosterWriteTarget.
//
////////////////////////////////////////////////////////////////////////////////

class RosterEditSession
{
public:
    using Game = WizardryCharacter::Game;

    static constexpr int  kPartyMax = 6;

    //  The most characters Inspect lists in a room of Wizardry I, II and III.
    static constexpr int  kFoundMax = 5;

    //  The characters on one square of the maze, and whether a character can
    //  join them. `reason` is why not.
    struct OutParty
    {
        std::vector<size_t>  members;
        std::wstring         names;
        std::wstring         location;
        bool                 canJoin = false;
        std::wstring         reason;
    };

    //  `diskSectors` is the disk the file is on, in DOS order, for Wizardry
    //  V, whose experience table, item names and item records are in other
    //  files.
    HRESULT  Open (std::span<const Byte> fileBytes, const std::wstring & fileName, std::span<const Byte> diskSectors = {});

    //  Wizardry V's maze levels, each on another disk side: the sectors of
    //  the sides in the image's folder.
    void     SetMazeSides (std::span<const std::vector<Byte>> sides);

    Game                   GetGame       () const { return m_game; }
    const std::wstring   & GetFileName   () const { return m_fileName; }
    size_t                 GetEditCount  () const { return m_edits.size(); }
    const CharacterEdit  & GetEdit       (size_t edit) const { return m_edits[edit]; }

    //  The edits of the characters whose status isn't Lost, and of those whose
    //  status is, each in disk order.
    std::vector<size_t>    GetActive     () const;
    std::vector<size_t>    GetLost       () const;

    //  The game's labels, as displayed in the roster.
    std::wstring           GetRaceName      (int race) const;
    std::wstring           GetClassName     (int kind) const;
    std::wstring           GetStatusName    (int status) const;
    std::wstring           GetAlignmentName (int alignment) const;

    //  The statuses offered: Lost only for a character Lost when the editor
    //  opened. The alignments offered are the class's, and the one on the
    //  disk, since the game can make a pair the Training Grounds don't allow.
    std::vector<int>       GetStatusChoices    (size_t edit) const;
    std::vector<int>       GetAlignmentChoices (size_t edit) const;

    //  The password as the game reads it from the keyboard, in upper case in
    //  Wizardry III and V.
    void                   SetPassword   (size_t edit, const std::wstring & password);

    //  A character that was Lost when the editor opened gets Restore's changes
    //  too, the first time its status is one of a living character. Dead and
    //  Ashes set the hit points left to 0, and SetNumber doesn't change them
    //  until the character has another status.
    void                   SetStatus     (size_t edit, int status);
    void                   SetAlignment  (size_t edit, int alignment);

    //  A number field from its text. An age in years is stored with the
    //  original weeks past the year.
    void                   SetNumber     (size_t edit, RosterField field, int attribute, const std::wstring & text);
    std::wstring           GetNumberText (size_t edit, RosterField field, int attribute) const;

    //  The warnings. In Wizardry III, a character without the descendant
    //  mark. After a change of alignment: an equipped item whose
    //  alignment doesn't match, and Wizardry III's quest. After a change of
    //  alignment or Join party: a party that would mix Good and Evil.
    std::vector<std::wstring>  GetWarnings (size_t edit) const;

    //  A Lost character back to OK, in town.
    void                   Restore        (size_t edit);

    //  The character as it is on the disk, discarding every unsaved change.
    void                   UndoChanges    (size_t edit) { m_edits[edit].edited = m_edits[edit].original; m_edits[edit].unreadable.clear(); m_edits[edit].restored = false; }

    //  The maze actions, and a character's place as displayed beside them
    //  and in the list of parties.
    bool                   CanReturnToTown  (size_t edit) const;
    void                   ReturnToTown     (size_t edit);
    std::vector<size_t>    GetOutMembers    () const;
    bool                   CanJoinParty     (size_t edit, size_t member, std::wstring & outReason) const;
    bool                   CanJoinAnyParty  (size_t edit) const;
    void                   JoinParty        (size_t edit, size_t member);
    std::wstring           GetJoinNote      () const;
    std::wstring           DescribeLocation (size_t edit) const;

    //  Whether the character was in an active party, with no square, when the
    //  disk was last saved, and the tip for that location, or empty.
    bool                   IsInActiveParty  (size_t edit) const;
    std::wstring           GetLocationTip   (size_t edit) const;

    //  The parties out in the maze, one for each square, by level, for a
    //  character to join, and the map of a member's level with the square
    //  marked. With no map, `outNoMap` is the text in its place.
    std::vector<OutParty>  GetOutParties    (size_t edit) const;
    bool                   MakePartyMap     (size_t member, Paragraph & outMap, std::wstring & outNoMap) const;
    Paragraph              MakeMapLegend    () const;

    //  The Level dialog: whether the scenario's experience table was found,
    //  the table, and the plan's values into the edit.
    bool                                         CanChangeLevel     (std::wstring & outReason) const;
    const WizardryLevelRules::ExperienceTable  & GetExperienceTable () const { return m_experience; }
    void                                         ApplyLevelPlan     (size_t edit, const WizardryLevelPlanner & planner);

    //  The spells and abilities: the spells known, a spell added or removed
    //  with the spell points set by the game's formula, swings per round,
    //  and the abilities that follow from the class and level.
    std::vector<int>           GetKnownSpells (size_t edit) const;
    void                       SetSpellKnown  (size_t edit, int spell, bool known);
    int                        GetSwings      (size_t edit) const;
    std::vector<std::wstring>  GetAbilities   (size_t edit) const;

    //  The character's items by name, a cursed or unidentified one with its
    //  states in parentheses. By number when Wizardry V's names can't be
    //  read.
    WizardryItemLists          GetItems       (size_t edit) const;

    //  The awards on the character's sheet, or Wizardry V's marks and deaths.
    std::wstring               GetAwardsLine  (size_t edit) const;

    //  The characters with unsaved changes, and the question to ask before
    //  discarding them, empty when there are none.
    int                          CountChanged       () const;
    std::wstring                 GetDiscardQuestion () const;

    bool                         CanCommit          () const;
    std::vector<Byte>            BuildBytes         () const;
    IRosterWriteTarget::Outcome  Commit             (IRosterWriteTarget & target) const;

    //  Digits, with the thousands separators of the user's locale.
    static bool  TryParseNumber (const std::wstring & text, uint64_t & outValue);

    //  Writes `after` over `before`, the file as read. Nothing is written when
    //  the file on the disk isn't `before`.
    static IRosterWriteTarget::Outcome  WriteFile (IRosterWriteTarget & target, std::span<const Byte> before, std::span<const Byte> after, const std::wstring & fileName);

    //  Why the editor can't open on the file, or empty when it can. The count
    //  is Wizardry IV's saved games when `isSlots` is set.
    static std::wstring  GetEditBlockReason (bool isImage, bool isWriteProtected, bool isLink, int characterCount, bool isSlots = false);

private:
    bool                     IsOnSquare            (const WizardryCharacter & character, const WizardryCharacter & member) const;
    int                      CountOnSquare         (size_t member) const;
    int                      CountFoundInRoom      (size_t member) const;
    bool                     HasJoinedParty        (size_t edit) const;
    bool                     IsPartyMixed          (size_t edit) const;
    WizardryScenario::Party  MakeParty             (size_t member) const;
    bool                     MakeWizardry5PartyMap (const WizardryScenario::Party & party, Paragraph & outMap) const;
    void                     AddItemWarnings       (const WizardryCharacter & character, std::vector<std::wstring> & ioWarnings) const;
    bool                     TryLocateItem         (int item, size_t & outAt) const;
    bool                     TryGetItemAlignment   (int item, int & outAlignment) const;
    bool                     TryGetEquipment       (const WizardryCharacter & character, std::vector<WizardryCombatFields::Equipment> & outEquipment) const;
    bool                     TryGetCarriedItems    (const WizardryCharacter & character, std::vector<WizardryCombatFields::CarriedItem> & outItems) const;

    //  An item's name with its states, or "Item 9" for one with no name.
    std::wstring  GetItemText (const WizardryCharacter::Item & item) const;

    //  " (cursed, unidentified)", or empty for an item with no state.
    static std::wstring  GetItemStates (const WizardryCharacter::Item & item);

    std::vector<Byte>                       m_fileBytes;
    std::wstring                            m_fileName;
    Game                                    m_game          = Game::Wizardry1;
    WizardryScenario::Contents              m_contents;
    std::vector<CharacterEdit>              m_edits;
    std::vector<size_t>                     m_offsets;
    WizardryLevelRules::ExperienceTable     m_experience;
    bool                                    m_hasExperience = false;
    std::map<int, WizardryMaze::Level>      m_mazeLevels;               // Wizardry V, by level from 1
    std::vector<WizardryText::ItemName>     m_itemNames;                // Wizardry V, by item number
    std::vector<WizardryItemRecords::Item>  m_itemRecords;              // the same
};
