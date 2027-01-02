#include "Pch.h"

#include "FileTypes/WizardryCharacter.h"
#include "Core/NumberFormat.h"
#include "Core/UnicodeSymbols.h"
#include "FileTypes/WizardryMaze.h"
#include "FileTypes/WizardryScenario.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::GetLayout
//
//  Wizardry I's record is from the TCHAR type of its Pascal source: the
//  spells known are a packed array of 50 bits in four words after the most
//  hit points, then the mage's and the priest's spell points, seven words
//  each. Wizardry V's has the race, class and alignment two bytes earlier,
//  the age after the status, possessions of an item number and a word of
//  flags, 64 bits of spells known, and spell points of a byte each. Bit 0 of
//  a possession's flags is set for an equipped item, bit 1 for an identified
//  one, and bit 2 for one that is cursed, or was equipped by a character of
//  another alignment. The word at 38 is set for a character in
//  the active party, the maze location is one packed word, and the level's
//  flags and the party's counters are saved at 206. The byte at 192 is the
//  swimming skill, less the part from Agility. The monsters killed are three
//  words at 162, as the gold is, and the times the character died are the
//  word at 168.
//
//  In Wizardry I, II and III, the word at 206 has a bit for each award on
//  the character's sheet.
//
//  In Wizardry IV the meaning of the words from 202 to 206 isn't known, and
//  the place in the maze is after the record, so the in-maze flag and the
//  location aren't read.
//
////////////////////////////////////////////////////////////////////////////////

const WizardryCharacter::Layout & WizardryCharacter::GetLayout (Game game)
{
    static constexpr Layout  kScenario =
    {
        .recordBytes = 208, .inMaze = 32, .race = 34, .kind = 36, .alignment = 42, .status = 40, .age = 38,
        .itemBytes = 8, .itemEquipped = 0, .itemEquippedMask = 0xFFFF, .itemCursed = 2, .itemCursedMask = 0xFFFF,
        .itemIdentified = 4, .itemIdentifiedMask = 0xFFFF, .itemNumber = 6, .experience = 124, .maxLevel = 130, .level = 132,
        .hpLeft = 134, .hpMost = 136, .location = 200, .locationWords = kLocationWords, .inParty = kNone, .mazeState = kNone,
        .swim = kNone, .awards = kAwardsAt, .marks = kNone, .rip = kNone,
        .spellsKnown = 138, .mageSp = 146, .priestSp = 160, .spBytes = 2,
    };
    static constexpr Layout  kSaveSlot =
    {
        .recordBytes = 208, .inMaze = kNone, .race = 34, .kind = 36, .alignment = 42, .status = 40, .age = 38,
        .itemBytes = 8, .itemEquipped = 0, .itemEquippedMask = 0xFFFF, .itemCursed = kNone, .itemCursedMask = 0,
        .itemIdentified = kNone, .itemIdentifiedMask = 0, .itemNumber = 6, .experience = 124, .maxLevel = 130, .level = 132,
        .hpLeft = 134, .hpMost = 136, .location = kNone, .locationWords = 0, .inParty = kNone, .mazeState = kNone,
        .swim = kNone, .awards = kNone, .marks = kNone, .rip = kNone,
        .spellsKnown = 138, .mageSp = 146, .priestSp = 160, .spBytes = 2,
    };
    static constexpr Layout  kPlayer =
    {
        .recordBytes = 246, .inMaze = kNone, .race = 32, .kind = 34, .alignment = 36, .status = 40, .age = 42,
        .itemBytes = 4, .itemEquipped = 2, .itemEquippedMask = 1, .itemCursed = 2, .itemCursedMask = 4,
        .itemIdentified = 2, .itemIdentifiedMask = 2, .itemNumber = 0, .experience = 92, .maxLevel = 98, .level = 100,
        .hpLeft = 102, .hpMost = 104, .location = 170, .locationWords = 1, .inParty = 38, .mazeState = 206,
        .swim = 192, .awards = kNone, .marks = kMarksAt, .rip = kRipAt,
        .spellsKnown = 106, .mageSp = 114, .priestSp = 122, .spBytes = 1,
    };



    switch (game)
    {
        case Game::Wizardry4: return kSaveSlot;
        case Game::Wizardry5: return kPlayer;
        default:              return kScenario;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::GetRecordBytes
//
////////////////////////////////////////////////////////////////////////////////

size_t WizardryCharacter::GetRecordBytes (Game game)
{
    return GetLayout (game).recordBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::ReadAttribute
//
//  The attributes are five bits each, three to a word from bit 0.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryCharacter::ReadAttribute (std::span<const Byte> record, int attribute)
{
    size_t  at    = kAttributesAt + 2 * (size_t) (attribute / kPerWord);
    int     shift = (attribute % kPerWord) * kAttributeBits;



    return (WizardryScenario::ReadWord (record, at) >> shift) & ((1 << kAttributeBits) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::WriteAttribute
//
//  The other bits of the attribute's word stay as they are.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacter::WriteAttribute (std::span<Byte> record, int attribute, int value)
{
    size_t  at    = kAttributesAt + 2 * (size_t) (attribute / kPerWord);
    int     shift = (attribute % kPerWord) * kAttributeBits;
    int     mask  = ((1 << kAttributeBits) - 1) << shift;
    int     word  = WizardryScenario::ReadWord (record, at);



    WizardryScenario::WriteWord (record, at, (word & ~mask) | ((value << shift) & mask));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::ReadPoints
//
//  The spell points of one spell level, from 0, a word or a byte by the
//  game's layout.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryCharacter::ReadPoints (std::span<const Byte> record, const Layout & layout, size_t arrayAt, int spellLevel)
{
    size_t  at = arrayAt + layout.spBytes * (size_t) spellLevel;



    return (layout.spBytes == 1) ? record[at] : WizardryScenario::ReadWord (record, at);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::WritePoints
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacter::WritePoints (std::span<Byte> record, const Layout & layout, size_t arrayAt, int spellLevel, int value)
{
    size_t  at = arrayAt + layout.spBytes * (size_t) spellLevel;



    if (layout.spBytes == 1)
    {
        record[at] = (Byte) value;
    }
    else
    {
        WizardryScenario::WriteWord (record, at, value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::Decode
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacter::Decode (std::span<const Byte> record, Game game, int index, WizardryCharacter & outCharacter)
{
    const Layout  & layout = GetLayout (game);
    int             count  = std::clamp (WizardryScenario::ReadWord (record, kItemCountAt), 0, kMaxItems);



    outCharacter = WizardryCharacter();

    outCharacter.index      = index;
    outCharacter.name       = WizardryScenario::ReadString (record, kNameAt,     kNameMax);
    outCharacter.password   = WizardryScenario::ReadString (record, kPasswordAt, kPasswordMax);
    outCharacter.inMaze     = layout.inMaze != kNone && WizardryScenario::ReadWord (record, layout.inMaze) != 0;
    outCharacter.inParty    = layout.inParty != kNone && WizardryScenario::ReadWord (record, layout.inParty) != 0;
    outCharacter.race       = WizardryScenario::ReadWord   (record, layout.race);
    outCharacter.kind       = WizardryScenario::ReadWord   (record, layout.kind);
    outCharacter.ageWeeks   = WizardryScenario::ReadWord   (record, layout.age);
    outCharacter.status     = WizardryScenario::ReadWord   (record, layout.status);
    outCharacter.alignment  = WizardryScenario::ReadWord   (record, layout.alignment);
    outCharacter.gold       = WizardryScenario::ReadAmount (record, kGoldAt);
    outCharacter.experience = WizardryScenario::ReadAmount (record, layout.experience);
    outCharacter.maxLevel   = WizardryScenario::ReadWord   (record, layout.maxLevel);
    outCharacter.level      = WizardryScenario::ReadWord   (record, layout.level);
    outCharacter.hpLeft     = WizardryScenario::ReadWord   (record, layout.hpLeft);
    outCharacter.hpMost     = WizardryScenario::ReadWord   (record, layout.hpMost);
    outCharacter.swim       = layout.swim != kNone ? record[layout.swim] : 0;
    outCharacter.awards     = layout.awards != kNone ? (uint16_t) WizardryScenario::ReadWord (record, layout.awards) : 0;
    outCharacter.marks      = layout.marks != kNone ? WizardryScenario::ReadAmount (record, layout.marks) : 0;
    outCharacter.rip        = layout.rip != kNone ? WizardryScenario::ReadWord (record, layout.rip) : 0;

    for (int i = 0; i < kAttributeCount; i++)
    {
        outCharacter.attributes[i] = ReadAttribute (record, i);
    }

    for (size_t i = 0; i < layout.locationWords; i++)
    {
        outCharacter.location[i] = WizardryScenario::ReadWord (record, layout.location + 2 * i);
    }

    if (layout.mazeState != kNone)
    {
        std::copy_n (record.begin() + layout.mazeState, kStateBytes, outCharacter.mazeState);
    }

    for (int i = 0; i < kSpellWords; i++)
    {
        outCharacter.spellsKnown |= (uint64_t) (uint16_t) WizardryScenario::ReadWord (record, layout.spellsKnown + 2 * (size_t) i) << (kWordBits * i);
    }

    for (int i = 0; i < kSpellLevels; i++)
    {
        outCharacter.mageSp[i]   = ReadPoints (record, layout, layout.mageSp,   i);
        outCharacter.priestSp[i] = ReadPoints (record, layout, layout.priestSp, i);
    }

    for (int i = 0; i < count; i++)
    {
        size_t  at = kItemsAt + (size_t) i * layout.itemBytes;
        Item    item;

        item.item       = WizardryScenario::ReadWord (record, at + layout.itemNumber);
        item.equipped   = (WizardryScenario::ReadWord (record, at + layout.itemEquipped) & layout.itemEquippedMask) != 0;
        item.cursed     = layout.itemCursed     != kNone && (WizardryScenario::ReadWord (record, at + layout.itemCursed) & layout.itemCursedMask) != 0;
        item.identified = layout.itemIdentified == kNone || (WizardryScenario::ReadWord (record, at + layout.itemIdentified) & layout.itemIdentifiedMask) != 0;

        outCharacter.items.push_back (item);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::Encode
//
//  Each field that differs between `original` and `edited`, into the record
//  `original` was decoded from. A new password is stored as the game reads
//  it from the keyboard. The race, class, items, swimming skill, awards,
//  marks and deaths are not written.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacter::Encode (const WizardryCharacter & original, const WizardryCharacter & edited, Game game, std::span<Byte> ioRecord)
{
    const Layout  & layout   = GetLayout (game);
    std::wstring    password = GetTypedPassword (game, edited.password);



    if (edited.name != original.name)
    {
        WizardryScenario::WriteString (ioRecord, kNameAt, kNameMax, edited.name);
    }

    if (edited.password != original.password && password != original.password)
    {
        WizardryScenario::WriteString (ioRecord, kPasswordAt, kPasswordMax, password);
    }

    if (layout.inMaze != kNone && edited.inMaze != original.inMaze)
    {
        WizardryScenario::WriteWord (ioRecord, layout.inMaze, edited.inMaze ? 1 : 0);
    }

    if (layout.inParty != kNone && edited.inParty != original.inParty)
    {
        WizardryScenario::WriteWord (ioRecord, layout.inParty, edited.inParty ? 1 : 0);
    }

    for (auto [field, before, after] : { std::tuple<size_t, int, int> { layout.age,       original.ageWeeks,  edited.ageWeeks  },
                                         std::tuple<size_t, int, int> { layout.status,    original.status,    edited.status    },
                                         std::tuple<size_t, int, int> { layout.alignment, original.alignment, edited.alignment },
                                         std::tuple<size_t, int, int> { layout.maxLevel,  original.maxLevel,  edited.maxLevel  },
                                         std::tuple<size_t, int, int> { layout.level,     original.level,     edited.level     },
                                         std::tuple<size_t, int, int> { layout.hpLeft,    original.hpLeft,    edited.hpLeft    },
                                         std::tuple<size_t, int, int> { layout.hpMost,    original.hpMost,    edited.hpMost    } })
    {
        if (before != after)
        {
            WizardryScenario::WriteWord (ioRecord, field, after);
        }
    }

    if (edited.gold != original.gold)
    {
        WizardryScenario::WriteAmount (ioRecord, kGoldAt, edited.gold);
    }

    if (edited.experience != original.experience)
    {
        WizardryScenario::WriteAmount (ioRecord, layout.experience, edited.experience);
    }

    for (int i = 0; i < kAttributeCount; i++)
    {
        if (edited.attributes[i] != original.attributes[i])
        {
            WriteAttribute (ioRecord, i, edited.attributes[i]);
        }
    }

    for (size_t i = 0; i < layout.locationWords; i++)
    {
        if (edited.location[i] != original.location[i])
        {
            WizardryScenario::WriteWord (ioRecord, layout.location + 2 * i, edited.location[i]);
        }
    }

    if (layout.mazeState != kNone && !std::equal (std::begin (edited.mazeState), std::end (edited.mazeState), original.mazeState))
    {
        std::copy_n (edited.mazeState, kStateBytes, ioRecord.begin() + layout.mazeState);
    }

    EncodeSpells (original, edited, layout, ioRecord);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::EncodeSpells
//
//  Each word of the spells known and each spell level's points that
//  differ.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacter::EncodeSpells (const WizardryCharacter & original, const WizardryCharacter & edited, const Layout & layout, std::span<Byte> ioRecord)
{
    for (int i = 0; i < kSpellWords; i++)
    {
        int  before = (uint16_t) (original.spellsKnown >> (kWordBits * i));
        int  after  = (uint16_t) (edited.spellsKnown   >> (kWordBits * i));

        if (before != after)
        {
            WizardryScenario::WriteWord (ioRecord, layout.spellsKnown + 2 * (size_t) i, after);
        }
    }

    for (int i = 0; i < kSpellLevels; i++)
    {
        if (edited.mageSp[i] != original.mageSp[i])
        {
            WritePoints (ioRecord, layout, layout.mageSp, i, edited.mageSp[i]);
        }

        if (edited.priestSp[i] != original.priestSp[i])
        {
            WritePoints (ioRecord, layout, layout.priestSp, i, edited.priestSp[i]);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::SetSpellKnown
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacter::SetSpellKnown (int spell, bool known)
{
    uint64_t  bit = 0;



    if (spell < 0 || spell >= kSpellBits)
    {
        return;
    }

    bit         = 1ull << spell;
    spellsKnown = known ? (spellsKnown | bit) : (spellsKnown & ~bit);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::GetScenarioGame
//
////////////////////////////////////////////////////////////////////////////////

WizardryCharacter::Game WizardryCharacter::GetScenarioGame (const std::wstring & name)
{
    static constexpr struct { const wchar_t * name; Game game; }  s_kGames[] =
    {
        { L"THE KNIGHT OF DIAMONDS",  Game::Wizardry2 },
        { L"THE LEGACY OF LLYLGAMYN", Game::Wizardry3 },
    };
    Game  game = Game::Wizardry1;



    for (const auto & known : s_kGames)
    {
        if (name == known.name)
        {
            game = known.game;
        }
    }

    return game;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::DecodeFile
//
//  A scenario's records are in its character zone, by its table of
//  contents. A PLAYER.DATA is records back to back from its start.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryCharacter::DecodeFile (std::span<const Byte> file, bool isPlayerData, Game & outGame, std::vector<WizardryCharacter> & outRecords, std::vector<size_t> & outOffsets)
{
    WizardryScenario::Contents  contents;
    size_t                      bytes    = GetRecordBytes (Game::Wizardry5);
    size_t                      at       = 0;
    bool                        isValid  = true;



    outRecords.clear();
    outOffsets.clear();

    if (isPlayerData)
    {
        outGame = Game::Wizardry5;

        for (at = 0; at + bytes <= file.size(); at += bytes)
        {
            outRecords.emplace_back();
            Decode (file.subspan (at, bytes), outGame, (int) outRecords.size() - 1, outRecords.back());
            outOffsets.push_back (at);
        }

        return !outRecords.empty();
    }

    isValid = WizardryScenario::ReadContents (file, contents);

    if (!isValid)
    {
        return false;
    }

    outGame = GetScenarioGame (contents.name);
    bytes   = GetRecordBytes (outGame);

    for (int i = 0; i < contents.count[WizardryScenario::kZoneCharacter]; i++)
    {
        if (!WizardryScenario::TryLocate (file, contents, WizardryScenario::kZoneCharacter, i, bytes, at))
        {
            break;
        }

        outRecords.emplace_back();
        Decode (file.subspan (at, bytes), outGame, i, outRecords.back());
        outOffsets.push_back (at);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::IsListed
//
//  Each game fills a slot not in use with the name UNSET and status Lost.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryCharacter::IsListed (const WizardryCharacter & character)
{
    bool  isUnset = character.name == L"UNSET" && character.status == kStatusLost;



    return !character.name.empty() && !isUnset;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::CountListed
//
////////////////////////////////////////////////////////////////////////////////

int WizardryCharacter::CountListed (std::span<const Byte> file, bool isPlayerData)
{
    Game                            game  = Game::Wizardry1;
    std::vector<WizardryCharacter>  records;
    std::vector<size_t>             offsets;



    if (!DecodeFile (file, isPlayerData, game, records, offsets))
    {
        return 0;
    }

    return (int) std::count_if (records.begin(), records.end(), IsListed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::IsOut
//
//  In Wizardry I, II and III, the word at 206, after the location, is the
//  awards on the character's sheet and isn't part of the location.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryCharacter::IsOut (Game game) const
{
    if (game == Game::Wizardry5)
    {
        return GetMazeLevel (game) != 0;
    }

    return inMaze || std::any_of (std::begin (location), std::end (location), [] (int word) { return word != 0; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::IsInActiveParty
//
//  The games set the in-maze flag for each member of the active party, in the
//  castle too, and save a square only when the party disbands or dies in the
//  maze. Poison sets the first location word, so only the level is checked.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryCharacter::IsInActiveParty (Game game) const
{
    return game != Game::Wizardry5 && inMaze && GetMazeLevel (game) == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::GetMazeLevel
//
////////////////////////////////////////////////////////////////////////////////

int WizardryCharacter::GetMazeLevel (Game game) const
{
    constexpr int  kLevelWord = 2;



    return (game == Game::Wizardry5) ? WizardryMaze::ReadSquare (location[0]).level : location[kLevelWord];
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::GetAwardsText
//
//  Each award as the letter on the character's sheet and its meaning. The
//  letters are the games' table, the same one in Wizardry I, II and III. The
//  rest of its letters are for bits that none of the three games sets, so an
//  award of that kind has its bit number in place of a meaning.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryCharacter::GetAwardsText (int awards)
{
    static constexpr wchar_t                                           s_kLetters[]  = L">!$#&*<?BCPKODG@";
    static constexpr struct { int award; const wchar_t * meaning; }    s_kMeanings[] =
    {
        { kAwardChevron,    L"completed Wizardry I" },
        { kAwardStar,       L"Star of Llylgamyn"    },
        { kAwardKnight,     L"Knight of Llylgamyn"  },
        { kAwardDescendant, L"descendant"           },
        { kAwardKeeper,     L"Keeper of the Staff"  },
    };
    std::wstring  text;



    for (int award = 0; award < kWordBits; award++)
    {
        std::wstring  meaning = std::format (L"bit {}", award);

        if (((awards >> award) & 1) == 0)
        {
            continue;
        }

        for (const auto & known : s_kMeanings)
        {
            if (known.award == award)
            {
                meaning = known.meaning;
            }
        }

        text += std::format (L"{}{} ({})", text.empty() ? L"" : L", ", s_kLetters[award], meaning);
    }

    return text.empty() ? std::wstring (L"None") : text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::GetMarksText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryCharacter::GetMarksText (uint64_t marks, int rip)
{
    return std::format (L"{} (monsters killed) {} RIP: {} (deaths)", NumberFormat::FormatInteger ((int64_t) marks), s_kpszMiddleDot, NumberFormat::FormatInteger (rip));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::GetAttributeName
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * WizardryCharacter::GetAttributeName (int attribute)
{
    static constexpr const wchar_t *  s_kNames[kAttributeCount] = { L"Strength", L"I.Q.", L"Piety", L"Vitality", L"Agility", L"Luck" };



    return (attribute >= 0 && attribute < kAttributeCount) ? s_kNames[attribute] : L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::GetShortAttributeName
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * WizardryCharacter::GetShortAttributeName (int attribute)
{
    static constexpr const wchar_t *  s_kNames[kAttributeCount] = { L"Str", L"I.Q.", L"Pie", L"Vit", L"Agl", L"Lck" };



    return (attribute >= 0 && attribute < kAttributeCount) ? s_kNames[attribute] : L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::IsAlignmentAllowed
//
//  Fighter and Mage any; Priest not Neutral; Thief not Good; Bishop not
//  Neutral; Samurai not Evil; Lord Good; Ninja Evil.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryCharacter::IsAlignmentAllowed (int kind, int alignment)
{
    bool  isAligned = alignment >= kAlignGood && alignment <= kAlignEvil;



    if (!isAligned)
    {
        return false;
    }

    switch (kind)
    {
        case kClassPriest:
        case kClassBishop:
            return alignment != kAlignNeutral;

        case kClassThief:
            return alignment != kAlignGood;

        case kClassSamurai:
            return alignment != kAlignEvil;

        case kClassLord:
            return alignment == kAlignGood;

        case kClassNinja:
            return alignment == kAlignEvil;

        default:
            return true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::GetAllowedAlignments
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> WizardryCharacter::GetAllowedAlignments (int kind)
{
    std::vector<int>  allowed;



    for (int alignment = kAlignGood; alignment <= kAlignEvil; alignment++)
    {
        if (IsAlignmentAllowed (kind, alignment))
        {
            allowed.push_back (alignment);
        }
    }

    return allowed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::IsValidPassword
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryCharacter::IsValidPassword (const std::wstring & password)
{
    return password.size() <= kPasswordMax
        && std::all_of (password.begin(), password.end(), [] (wchar_t ch) { return ch >= L' ' && ch <= L'~'; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::IsValidName
//
//  A name has at least one character that isn't a space, since a name that is
//  empty is a free slot in the roster.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryCharacter::IsValidName (const std::wstring & name)
{
    return name.size() <= kNameMax
        && std::all_of (name.begin(), name.end(), [] (wchar_t ch) { return ch >= L' ' && ch <= L'~'; })
        && std::any_of (name.begin(), name.end(), [] (wchar_t ch) { return ch != L' '; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacter::GetTypedPassword
//
//  Wizardry III and V subtract 32 from each key above 95, so a letter is read
//  in upper case, and a password stored with a lower case letter can never be
//  typed. The keys ` { | } ~ are read as @ [ \ ] ^. Wizardry I and II read
//  each key as typed.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryCharacter::GetTypedPassword (Game game, const std::wstring & password)
{
    constexpr wchar_t  kLastUnchanged = 95;
    constexpr wchar_t  kCaseOffset    = 32;
    std::wstring       typed          = password;



    if (game != Game::Wizardry3 && game != Game::Wizardry5)
    {
        return typed;
    }

    for (wchar_t & ch : typed)
    {
        if (ch > kLastUnchanged && ch <= L'~')
        {
            ch = (wchar_t) (ch - kCaseOffset);
        }
    }

    return typed;
}





