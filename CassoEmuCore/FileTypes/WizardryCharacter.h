#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter
//
//  The editable fields of one character record, decoded from the bytes and
//  encoded back into them. Wizardry I, II and III have 208-byte records in
//  the character zone of SCENARIO.DATA; Wizardry V has 246-byte records
//  back to back in PLAYER.DATA, with the fields at other offsets. Wizardry
//  IV's save slots begin with Wizardry I's record, for Werdna, where the
//  experience is the keys.
//
//  Encode writes only the fields whose values differ from the record as
//  decoded, so every other byte of the record stays as it was.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryCharacter
{
public:
    enum class Game { Wizardry1, Wizardry2, Wizardry3, Wizardry4, Wizardry5 };

    static constexpr int  kAttributeCount = 6;
    static constexpr int  kLocationWords  = 3;
    static constexpr int  kSpellLevels    = 7;
    static constexpr int  kStateBytes     = 24;

    //  One possession: the item's record number and its states. Cursed and
    //  unidentified aren't read from Wizardry IV.
    struct Item
    {
        int   item       = 0;
        bool  equipped   = false;
        bool  cursed     = false;
        bool  identified = true;

        bool  operator== (const Item & other) const = default;
    };

    int                index                       = 0;
    std::wstring       name;
    std::wstring       password;
    bool               inMaze                      = false;    // Wizardry I, II and III
    bool               inParty                     = false;    // Wizardry V: in the active party
    int                race                        = 0;
    int                kind                        = 0;
    int                ageWeeks                    = 0;
    int                status                      = 0;
    int                alignment                   = 0;
    int                attributes[kAttributeCount] = {};
    uint64_t           gold                        = 0;
    uint64_t           experience                  = 0;
    int                maxLevel                    = 0;
    int                level                       = 0;
    int                hpLeft                      = 0;
    int                hpMost                      = 0;
    int                location[kLocationWords]    = {};       // x, y and level; in Wizardry V, one packed word
    Byte               mazeState[kStateBytes]      = {};       // Wizardry V: the level's flags and the party's counters
    std::vector<Item>  items;
    int                swim                        = 0;    // Wizardry V: the swimming skill before Agility; not encoded
    int                awards                      = 0;    // Wizardry I, II and III: bit n is award n; not encoded
    uint64_t           marks                       = 0;    // Wizardry V: the monsters killed; not encoded
    int                rip                         = 0;    // Wizardry V: the times the character died; not encoded
    uint64_t           spellsKnown                 = 0;    // bit n is spell n
    int                mageSp[kSpellLevels]        = {};
    int                priestSp[kSpellLevels]      = {};

    bool  operator== (const WizardryCharacter & other) const = default;

    static size_t  GetRecordBytes  (Game game);

    bool           IsSpellKnown    (int spell) const { return spell >= 0 && spell < kSpellBits && ((spellsKnown >> spell) & 1) != 0; }
    void           SetSpellKnown   (int spell, bool known);

    static void    Decode          (std::span<const Byte> record, Game game, int index, WizardryCharacter & outCharacter);
    static void    Encode          (const WizardryCharacter & original, const WizardryCharacter & edited, Game game, std::span<Byte> ioRecord);

    //  Every record of a SCENARIO.DATA or a PLAYER.DATA, with where each
    //  begins in the file. False for a file that isn't one.
    static bool    DecodeFile      (std::span<const Byte> file, bool isPlayerData, Game & outGame, std::vector<WizardryCharacter> & outRecords, std::vector<size_t> & outOffsets);

    //  The game of a scenario, from the name in its table of contents. An
    //  unknown name is read as Wizardry I.
    static Game    GetScenarioGame (const std::wstring & name);

    //  A record with a name, other than a slot not in use.
    static bool    IsListed        (const WizardryCharacter & character);
    static int     CountListed     (std::span<const Byte> file, bool isPlayerData);

    //  Out in the maze: the in-maze flag or a maze location, or in Wizardry
    //  V a maze level. The maze level is 0 in town.
    bool           IsOut           (Game game) const;

    //  In Wizardry I, II and III, the in-maze flag with no maze level: in an
    //  active party when the disk was last saved, in the castle or the maze.
    bool           IsInActiveParty (Game game) const;
    int            GetMazeLevel    (Game game) const;

    //  In Wizardry III, the award that the tavern requires.
    bool           IsDescendant    () const { return ((awards >> kAwardDescendant) & 1) != 0; }

    //  Dead or Ashes, in which the game has 0 hit points left.
    bool           IsDead          () const { return status == kStatusDead || status == kStatusAshes; }

    //  The awards as "> (completed Wizardry I), D (descendant)", or None,
    //  and Wizardry V's marks and deaths.
    static std::wstring      GetAwardsText         (int awards);
    static std::wstring      GetMarksText          (uint64_t marks, int rip);

    //  Strength, I.Q., Piety, Vitality, Agility, or Luck, in the record's order.
    static const wchar_t *   GetAttributeName      (int attribute);
    static const wchar_t *   GetShortAttributeName (int attribute);

    //  The alignments a class allows, by the Training Grounds' rule.
    static bool              IsAlignmentAllowed    (int kind, int alignment);
    static std::vector<int>  GetAllowedAlignments  (int kind);

    //  0 to 15 printable ASCII characters.
    static bool              IsValidPassword       (const std::wstring & password);

    //  The password as the game reads it from the keyboard.
    static std::wstring      GetTypedPassword      (Game game, const std::wstring & password);

    //  Whether the game can read the name from the keyboard.
    static bool              IsValidName           (const std::wstring & name);

    static constexpr int       kClassFighter    = 0;
    static constexpr int       kClassMage       = 1;
    static constexpr int       kClassPriest     = 2;
    static constexpr int       kClassThief      = 3;
    static constexpr int       kClassBishop     = 4;
    static constexpr int       kClassSamurai    = 5;
    static constexpr int       kClassLord       = 6;
    static constexpr int       kClassNinja      = 7;
    static constexpr int       kAlignUnaligned  = 0;
    static constexpr int       kAlignGood       = 1;
    static constexpr int       kAlignNeutral    = 2;
    static constexpr int       kAlignEvil       = 3;
    static constexpr int       kStrength        = 0;
    static constexpr int       kIq              = 1;
    static constexpr int       kPiety           = 2;
    static constexpr int       kVitality        = 3;
    static constexpr int       kAgility         = 4;
    static constexpr int       kLuck            = 5;
    static constexpr int       kStatusOk        = 0;
    static constexpr int       kStatusAfraid    = 1;
    static constexpr int       kStatusAsleep    = 2;
    static constexpr int       kStatusParalyzed = 3;
    static constexpr int       kStatusStoned    = 4;
    static constexpr int       kStatusDead      = 5;
    static constexpr int       kStatusAshes     = 6;
    static constexpr int       kStatusLost      = 7;
    static constexpr int       kStatusCount     = 8;

    static constexpr size_t    kPasswordMax    = 15;
    static constexpr size_t    kNameMax        = 15;
    static constexpr int       kAttributeMin   = 3;
    static constexpr int       kAttributeMax   = 18;
    static constexpr int       kAgeYearsMin    = 14;
    static constexpr int       kAgeYearsMax    = 99;
    static constexpr int       kWeeksPerYear   = 52;
    static constexpr uint64_t  kAmountMax      = 999'999'999'999ull;
    static constexpr int       kLevelMin       = 1;
    static constexpr int       kLevelMax       = 9'999;
    static constexpr int       kHpMostMin      = 1;
    static constexpr int       kHpMax          = 9'999;
    static constexpr int       kSpellBits      = 64;

    static constexpr int       kAwardChevron    = 0;
    static constexpr int       kAwardStar       = 5;
    static constexpr int       kAwardKnight     = 11;
    static constexpr int       kAwardDescendant = 13;
    static constexpr int       kAwardKeeper     = 14;

    //  Where the awards, the marks and the deaths are in a record.
    static constexpr size_t    kAwardsAt       = 206;
    static constexpr size_t    kMarksAt        = 162;
    static constexpr size_t    kRipAt          = 168;

private:
    //  Where each field begins in a game's record; kNone for a field the
    //  record doesn't have.
    struct Layout
    {
        size_t  recordBytes;
        size_t  inMaze;
        size_t  race;
        size_t  kind;
        size_t  alignment;
        size_t  status;
        size_t  age;
        size_t  itemBytes;
        size_t  itemEquipped;
        int     itemEquippedMask;
        size_t  itemCursed;
        int     itemCursedMask;
        size_t  itemIdentified;
        int     itemIdentifiedMask;
        size_t  itemNumber;
        size_t  experience;
        size_t  maxLevel;
        size_t  level;
        size_t  hpLeft;
        size_t  hpMost;
        size_t  location;
        size_t  locationWords;
        size_t  inParty;
        size_t  mazeState;
        size_t  swim;
        size_t  awards;
        size_t  marks;
        size_t  rip;
        size_t  spellsKnown;
        size_t  mageSp;
        size_t  priestSp;
        size_t  spBytes;
    };

    static constexpr size_t  kNone          = SIZE_MAX;
    static constexpr size_t  kNameAt        = 0;
    static constexpr size_t  kPasswordAt    = 16;
    static constexpr size_t  kAttributesAt  = 44;
    static constexpr size_t  kGoldAt        = 52;
    static constexpr size_t  kItemCountAt   = 58;
    static constexpr size_t  kItemsAt       = 60;
    static constexpr int     kMaxItems      = 8;
    static constexpr int     kAttributeBits = 5;
    static constexpr int     kPerWord       = 3;
    static constexpr int     kSpellWords    = 4;
    static constexpr int     kWordBits      = 16;

    static const Layout &  GetLayout       (Game game);
    static int             ReadAttribute   (std::span<const Byte> record, int attribute);
    static void            WriteAttribute  (std::span<Byte> record, int attribute, int value);
    static int             ReadPoints      (std::span<const Byte> record, const Layout & layout, size_t arrayAt, int spellLevel);
    static void            WritePoints     (std::span<Byte> record, const Layout & layout, size_t arrayAt, int spellLevel, int value);
    static void            EncodeSpells    (const WizardryCharacter & original, const WizardryCharacter & edited, const Layout & layout, std::span<Byte> ioRecord);
};
