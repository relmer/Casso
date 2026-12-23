#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/IRosterWriteTarget.h"
#include "FileTypes/WizardryMessages.h"
#include "FileTypes/WizardrySaveSlot.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SlotField
//
//  An editable field of a saved game, for its validation message.
//
////////////////////////////////////////////////////////////////////////////////

enum class SlotField { HpLeft, HpMost, Age, Gold, Keys, Attribute, MagePoints, GroupMembers };





////////////////////////////////////////////////////////////////////////////////
//
//  SlotEdit
//
//  One save slot as edited. The edits apply to `block`: the slot's bytes on
//  the disk, or the bytes put in their place by a copy or by freeing the
//  slot. A number field whose text isn't a number is listed in `unreadable`,
//  and the number is left as it was.
//
////////////////////////////////////////////////////////////////////////////////

struct SlotEdit
{
    struct Problem
    {
        SlotField     field = SlotField::HpLeft;
        int           index = -1;   // for an attribute, a spell level or a group, which one
        std::wstring  message;
    };

    std::vector<Byte>                    block;
    WizardrySaveSlot                     start;      // decoded from `block`
    WizardrySaveSlot                     edited;
    std::set<std::pair<SlotField, int>>  unreadable;

    //  Empty for a free slot, and for one whose fields are in the ranges
    //  below or as they are in `block`.
    std::vector<Problem>  Validate () const;

    //  The most years that fit the record's word of weeks. Werdna starts at
    //  100, past the other games' most.
    static constexpr int       kAgeYearsMax    = 629;
    static constexpr uint64_t  kKeysMax        = 999'999;
    static constexpr int       kSpellPointsMax = 9;

private:
    void  AddRangeProblems (std::vector<Problem> & ioProblems) const;
};





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession
//
//  The save slots of Wizardry IV's WERDNA.DATA, edited: the file as read
//  when the editor opened, an edit for each slot, and the actions that heal
//  Werdna, copy a saved game and free a slot. Commit writes every changed
//  slot in one same-size write, through an IRosterWriteTarget. The names of
//  monsters, items, and spells are from the game's messages, on the same disk.
//
////////////////////////////////////////////////////////////////////////////////

class WizardrySlotSession
{
public:
    HRESULT  Open (std::span<const Byte> fileBytes, const std::wstring & fileName, const WizardryMessages & messages = WizardryMessages());

    const SlotEdit  & GetEdit      (int slot) const { return m_edits[(size_t) slot]; }
    bool              IsFree       (int slot) const { return m_edits[(size_t) slot].edited.IsFree(); }
    bool              IsChanged    (int slot) const;

    //  The slots with a saved game, and the free ones, as edited.
    std::vector<int>  GetUsed      () const { return GetSlots (false); }
    std::vector<int>  GetFree      () const { return GetSlots (true); }

    //  A number field from its text. A free slot isn't edited.
    void              SetNumber        (int slot, SlotField field, int index, const std::wstring & text);
    std::wstring      GetNumberText    (int slot, SlotField field, int index) const;

    //  False when a group's monster has no name in the game's messages, as
    //  when they can't be read. The counts of the slot's groups aren't edited
    //  then.
    bool              CanEditGroups    (int slot) const;

    //  Werdna has no priest spells, so priest spell points are displayed only
    //  for a slot with some, and aren't edited.
    bool              HasPriestPoints  (int slot) const;

    //  Adds or removes a mage spell. A free slot isn't edited, and neither is
    //  a priest spell.
    void              SetSpellKnown    (int slot, int spell, bool isKnown);

    //  Status OK, and the hit points left set to the most. The record has no
    //  most for the spell points, so they aren't set.
    bool              CanHeal          (int slot) const;
    void              Heal             (int slot);

    //  A saved game, with its edits, into another slot.
    bool              CanCopy          (int slot) const;
    void              CopyTo           (int slot, int target);

    //  The slot as the game begins, from a slot never saved to or, with
    //  none, from WizardrySaveSlot::MakeStartBlock.
    bool              CanFree          (int slot) const { return !IsFree (slot); }
    void              FreeSlot         (int slot);

    //  The slot as it is on the disk, discarding every unsaved change.
    void              UndoChanges      (int slot) { SetBlock (slot, GetDiskBlock (slot)); }

    //  The dialog's text: a slot's number, its header's title and the line
    //  under it, its row in the list with where the muted part starts, its
    //  contents for the list of slots to copy to, its items, a spell's name,
    //  the spells Werdna knows, and what a copy or a freed slot replaces.
    static std::wstring  GetSlotName     (int slot);
    std::wstring         GetTitle        (int slot) const;
    std::wstring         GetIdentity     (int slot) const;
    std::wstring         GetListRow      (int slot, size_t & outMutedAt) const;
    std::wstring         DescribeSlot    (int slot) const;
    WizardryItemLists    GetItems        (int slot) const;
    std::wstring         GetSpellName    (int spell) const;
    std::wstring         GetSpellsLine   (int slot) const;
    std::wstring         GetCopyNote     (int target) const;
    std::wstring         GetCopyQuestion (int slot, int target) const;
    std::wstring         GetFreeQuestion (int slot) const;

    //  The slots with unsaved changes, and the question before
    //  discarding them, empty when there are none.
    int                          CountChanged       () const;
    std::wstring                 GetDiscardQuestion () const;

    bool                         CanCommit          () const;
    std::vector<Byte>            BuildBytes         () const;
    IRosterWriteTarget::Outcome  Commit             (IRosterWriteTarget & target) const;

private:
    std::vector<int>       GetSlots      (bool isFree) const;
    std::span<const Byte>  GetDiskBlock  (int slot) const;
    std::vector<Byte>      BuildBlock    (int slot) const;
    std::vector<Byte>      GetStartBlock () const;
    void                   SetBlock      (int slot, std::span<const Byte> block);
    void                   SetMembers    (int slot, int group, int members);

    WizardryMessages       m_messages;
    std::vector<Byte>      m_fileBytes;
    std::wstring           m_fileName;
    std::vector<SlotEdit>  m_edits;
};
