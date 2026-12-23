#pragma once

#include "Pch.h"

#include "FileTypes/WizardryCharacter.h"

class WizardryMessages;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySaveSlot
//
//  One save slot of Wizardry IV's WERDNA.DATA, a block of the file for each
//  of the eight. The block begins with Werdna in Wizardry I's record, where
//  the experience is the keys: a count of keypresses, down from 999,999.
//  After the record are the three groups of summoned monsters and Werdna's
//  place in the maze.
//
//  The game has no mark for a slot in use. A slot is free only with Werdna at
//  level 0 and with the keys, the place, the facing, and the combat fields of
//  a slot never saved to. Every keypress changes the keys, and the first camp
//  changes the combat fields. A new game saved at once has the same values as
//  a slot never saved to, and has no progress to lose.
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
    static constexpr size_t  kNameBytes   = 16;
    static constexpr int     kLevelSide   = 20;

    //  A group of summoned monsters: how many, the monster's number, and the
    //  game's text for it, singular for one monster and plural for more, with
    //  the bytes the text is from. With no monster the text is left from
    //  another use.
    struct Group
    {
        int                           members   = 0;
        int                           monster   = kNoMonster;
        std::wstring                  name;
        std::array<Byte, kNameBytes>  nameBytes = {};

        bool  operator== (const Group & other) const = default;
    };

    WizardryCharacter  werdna;
    Group              groups[kGroups];
    int                east            = 0;
    int                north           = 0;
    int                level           = 0;
    int                facing          = 0;
    bool               isUsed          = false;   // from the block; an edit doesn't change it

    bool  operator== (const WizardrySaveSlot & other) const = default;

    static void  Decode (std::span<const Byte> block, int index, WizardrySaveSlot & outSlot);
    static void  Encode (const WizardrySaveSlot & original, const WizardrySaveSlot & edited, std::span<Byte> ioBlock);

    bool  IsFree   () const          { return !isUsed; }
    bool  HasGroup (int group) const { return groups[group].monster >= 0; }

    //  Whether the place is a square of a maze level.
    bool  IsInMaze () const          { return level >= 1 && east >= 0 && east < kLevelSide && north >= 0 && north < kLevelSide; }

    //  Where Werdna is, as the game displays it: 9 East 10 North 10 Down.
    //  GetPlaceText is a square of the maze. GetPositionText also has the
    //  facing, unless GetFacingText is empty.
    static std::wstring  GetPlaceText    (int east, int north, int level);
    std::wstring         GetFacingText   () const;
    std::wstring         GetPositionText () const;

    //  Each group as the game lists it, as Skeletons (7), or None.
    std::wstring  GetGroupsText   () const;

    //  Werdna's items by name, or by number without the game's messages, and
    //  which are equipped, or None.
    std::wstring  GetItemsText    (const WizardryMessages & messages) const;

    //  The same items, one on each line, or empty with none.
    std::wstring  GetItemsList    (const WizardryMessages & messages) const;

    //  A group's text as the game writes it: the length and the characters,
    //  over the bytes of the text before it.
    static void  SetName (Group & ioGroup, const std::string & name);

    //  Werdna as the game begins, for a disk with no free slot to copy.
    static std::vector<Byte>  MakeStartBlock ();

private:
    //  The saving throws, the to-hit bonus, and the damage dice and sides.
    static constexpr size_t  kCombatAt[]   = { 48, 50, 174, 184, 186 };

    //  The keys in a slot never saved to. Slot 3 of the game's disk has the
    //  lower count.
    static constexpr uint64_t  kUnusedKeys[] = { 999'996, 999'994 };

    static bool  IsUnused (std::span<const Byte> block, const WizardrySaveSlot & slot);

    static constexpr size_t  kRecordBytes  = 208;
    static constexpr size_t  kMembersAt    = 208;
    static constexpr size_t  kMonstersAt   = 214;
    static constexpr size_t  kNamesAt      = 220;
    static constexpr size_t  kNameMax      = 15;
    static constexpr size_t  kEastAt       = 270;
    static constexpr size_t  kNorthAt      = 272;
    static constexpr size_t  kLevelAt      = 274;
    static constexpr size_t  kFacingAt     = 276;
};
