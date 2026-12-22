#pragma once

#include "Pch.h"

#include "FileTypes/WizardryCharacter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySaveSlot
//
//  One save slot of Wizardry IV's WERDNA.DATA, a block of the file for each
//  of the eight. The block begins with Werdna in Wizardry I's record, where
//  the experience is the keys: a count of keypresses, down from 999,999.
//  After the record are the three groups of summoned monsters and Werdna's
//  place in the maze. The game has no mark for a slot in use, so a free slot
//  is one with Werdna at level 0, as the game begins.
//
//  Encode writes only the fields whose values differ from the slot as
//  decoded. The rest of the block, including the words whose meaning isn't
//  known, is as it was.
//
////////////////////////////////////////////////////////////////////////////////

class WizardrySaveSlot
{
public:
    static constexpr int     kSlots       = 8;
    static constexpr size_t  kBlockBytes  = 512;
    static constexpr int     kGroups      = 3;
    static constexpr int     kNoMonster   = -1;
    static constexpr int     kMembersMin  = 1;
    static constexpr int     kMembersMax  = 9;

    //  A group of summoned monsters: how many, the monster's number, and the
    //  game's text for it. With no monster the text is left from another use.
    struct Group
    {
        int           members = 0;
        int           monster = kNoMonster;
        std::wstring  name;

        bool  operator== (const Group & other) const = default;
    };

    WizardryCharacter  werdna;
    Group              groups[kGroups];
    int                east            = 0;
    int                north           = 0;
    int                level           = 0;
    int                facing          = 0;

    bool  operator== (const WizardrySaveSlot & other) const = default;

    static void  Decode (std::span<const Byte> block, int index, WizardrySaveSlot & outSlot);
    static void  Encode (const WizardrySaveSlot & original, const WizardrySaveSlot & edited, std::span<Byte> ioBlock);

    bool  IsFree   () const          { return werdna.level < 1; }
    bool  HasGroup (int group) const { return groups[group].monster >= 0; }

    //  Where Werdna is, as the game displays it: 9 East 10 North 10 Down.
    std::wstring  GetPositionText () const;

    //  Each group as the game lists it, as Skeletons (7), or None.
    std::wstring  GetGroupsText   () const;

    //  Werdna as the game begins, for a disk with no free slot to copy.
    static std::vector<Byte>  MakeStartBlock ();

private:
    static constexpr size_t  kRecordBytes  = 208;
    static constexpr size_t  kMembersAt    = 208;
    static constexpr size_t  kMonstersAt   = 214;
    static constexpr size_t  kNamesAt      = 220;
    static constexpr size_t  kNameBytes    = 16;
    static constexpr size_t  kNameMax      = 15;
    static constexpr size_t  kEastAt       = 270;
    static constexpr size_t  kNorthAt      = 272;
    static constexpr size_t  kLevelAt      = 274;
    static constexpr size_t  kFacingAt     = 276;
};
