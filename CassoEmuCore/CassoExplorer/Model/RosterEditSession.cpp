#include "Pch.h"

#include "CassoExplorer/Model/RosterEditSession.h"
#include "CassoExplorer/Model/WizardryLevelPlanner.h"
#include "FileTypes/WizardrySpells.h"
#include "Core/NumberFormat.h"
#include "FileTypes/WizardryMaze.h"
#include "FileTypes/WizardryRoster.h"





//  An item record's name, type, alignment, and what it adds to a character's
//  hits, damage and swings, and the bias Wizardry III adds to the item number
//  of some possessions.
static constexpr size_t  s_kItemNameAt     = 0;
static constexpr size_t  s_kItemTypeAt     = 32;
static constexpr size_t  s_kItemAlignAt    = 34;
static constexpr size_t  s_kItemToHitAt    = 64;
static constexpr size_t  s_kItemDamageAt   = 70;
static constexpr size_t  s_kItemSwingsAt   = 72;
static constexpr size_t  s_kItemNameMax    = 15;
static constexpr int     s_kItemWeapon     = 0;
static constexpr int     s_kItemNumberBias = 1000;

//  The location of an unreachable character: x, y and level -1.
static constexpr int     s_kUnreachable    = -1;





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterEdit::Validate
//
//  Each field outside the game's range, with the message displayed beside
//  it. Empty when the edit can be written. A value that is the same as on
//  the disk is valid whatever it is: the Thieves Dagger makes a Ninja of any
//  alignment, and other programs can write attributes above 18. The most hit
//  points limit the ones left, so both are compared. A living character has
//  at least 1 left, unless the disk has a living character with 0. A dead
//  character's can't be edited, so they have no message. The level and the
//  experience are from the Level dialog's planner, which limits them.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CharacterEdit::Problem> CharacterEdit::Validate() const
{
    using W = WizardryCharacter;

    std::vector<Problem>  problems;
    bool                  hasHpChange = edited.hpLeft != original.hpLeft || edited.hpMost != original.hpMost;
    bool                  isLiving    = edited.status < W::kStatusDead;
    bool                  isRevived   = isLiving && original.status >= W::kStatusDead;
    int                   hpLowest    = (isRevived || (isLiving && edited.hpLeft != original.hpLeft)) ? 1 : 0;
    bool                  isHpTooLow  = (hasHpChange || isRevived) && edited.hpLeft < hpLowest;
    bool                  isHpTooHigh = hasHpChange && edited.hpLeft > edited.hpMost;
    int                   years       = edited.ageWeeks / W::kWeeksPerYear;



    for (const auto & [field, attribute] : unreadable)
    {
        problems.push_back ({ field, attribute, L"Enter a whole number." });
    }

    if (edited.password != original.password && !W::IsValidPassword (edited.password))
    {
        problems.push_back ({ RosterField::Password, -1, std::format (L"Use up to {} letters, digits, spaces, or punctuation marks.", W::kPasswordMax) });
    }

    if (edited.alignment != original.alignment && !W::IsAlignmentAllowed (edited.kind, edited.alignment))
    {
        problems.push_back ({ RosterField::Alignment, -1, L"The character's class doesn't allow this alignment." });
    }

    if (edited.hpMost != original.hpMost && (edited.hpMost < W::kHpMostMin || edited.hpMost > W::kHpMax))
    {
        problems.push_back ({ RosterField::HpMost, -1, std::format (L"Enter the most hit points from {} to {}.", W::kHpMostMin, NumberFormat::FormatInteger (W::kHpMax)) });
    }

    if (!edited.IsDead() && (isHpTooLow || isHpTooHigh))
    {
        problems.push_back ({ RosterField::HpLeft, -1, std::format (L"Enter the hit points left from {} to {}.", hpLowest, NumberFormat::FormatInteger ((std::max) (hpLowest, edited.hpMost))) });
    }

    if (edited.ageWeeks != original.ageWeeks && (years < W::kAgeYearsMin || years > W::kAgeYearsMax))
    {
        problems.push_back ({ RosterField::Age, -1, std::format (L"Enter an age from {} to {} years.", W::kAgeYearsMin, W::kAgeYearsMax) });
    }

    if (edited.gold != original.gold && edited.gold > W::kAmountMax)
    {
        problems.push_back ({ RosterField::Gold, -1, std::format (L"Enter gold from 0 to {}.", NumberFormat::FormatInteger ((int64_t) W::kAmountMax)) });
    }

    for (int i = 0; i < W::kAttributeCount; i++)
    {
        if (edited.attributes[i] != original.attributes[i] && (edited.attributes[i] < W::kAttributeMin || edited.attributes[i] > W::kAttributeMax))
        {
            problems.push_back ({ RosterField::Attribute, i, std::format (L"Enter each attribute from {} to {}.", W::kAttributeMin, W::kAttributeMax) });
        }
    }

    return problems;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterEdit::SetHpLeft
//
//  Replaces any text in the field that isn't a number.
//
////////////////////////////////////////////////////////////////////////////////

void CharacterEdit::SetHpLeft (int hpLeft)
{
    edited.hpLeft = hpLeft;
    unreadable.erase (std::make_pair (RosterField::HpLeft, -1));
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::Open
//
//  PLAYER.DATA is Wizardry V's; any other file is read as a SCENARIO.DATA.
//  A record with no name, or a slot not in use, has no edit.
//  Wizardry V's experience table, item names and item records are read from
//  the disk's sectors.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT RosterEditSession::Open (std::span<const Byte> fileBytes, const std::wstring & fileName, std::span<const Byte> diskSectors)
{
    HRESULT                         hr       = S_OK;
    bool                            isPlayer = _wcsicmp (fileName.c_str(), L"PLAYER.DATA") == 0;
    bool                            isValid  = false;
    std::vector<WizardryCharacter>  records;
    std::vector<size_t>             offsets;



    m_fileBytes.assign (fileBytes.begin(), fileBytes.end());
    m_fileName = fileName;
    m_edits.clear();
    m_offsets.clear();
    m_itemNames.clear();
    m_itemRecords.clear();

    isValid = WizardryCharacter::DecodeFile (m_fileBytes, isPlayer, m_game, records, offsets);
    CBREx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (isPlayer)
    {
        m_hasExperience = WizardryLevelRules::TryReadWizardry5Table (diskSectors, m_experience);

        if (!WizardryText::ReadItemNames (diskSectors, m_itemNames))
        {
            m_itemNames.clear();
        }

        if (!WizardryItemRecords::TryRead (diskSectors, m_itemRecords))
        {
            m_itemRecords.clear();
        }
    }
    else
    {
        isValid = WizardryScenario::ReadContents (m_fileBytes, m_contents);
        CBREx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        m_hasExperience = WizardryLevelRules::TryReadExperienceTable (m_fileBytes, m_experience);
    }

    for (size_t i = 0; i < records.size(); i++)
    {
        CharacterEdit  edit;

        if (!WizardryCharacter::IsListed (records[i]))
        {
            continue;
        }

        edit.original = records[i];
        edit.edited   = records[i];
        edit.lost     = records[i].status == WizardryCharacter::kStatusLost;

        m_edits.push_back (std::move (edit));
        m_offsets.push_back (offsets[i]);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::SetMazeSides
//
////////////////////////////////////////////////////////////////////////////////

void RosterEditSession::SetMazeSides (std::span<const std::vector<Byte>> sides)
{
    m_mazeLevels.clear();

    for (int level = 1; level <= WizardryMaze::kLevels; level++)
    {
        WizardryMaze::Level  maze;

        if (WizardryMaze::FindLevel (sides, level, maze))
        {
            m_mazeLevels.emplace (level, maze);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetActive
//
////////////////////////////////////////////////////////////////////////////////

std::vector<size_t> RosterEditSession::GetActive() const
{
    std::vector<size_t>  active;



    for (size_t i = 0; i < m_edits.size(); i++)
    {
        if (m_edits[i].edited.status != WizardryCharacter::kStatusLost)
        {
            active.push_back (i);
        }
    }

    return active;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetLost
//
////////////////////////////////////////////////////////////////////////////////

std::vector<size_t> RosterEditSession::GetLost() const
{
    std::vector<size_t>  lost;



    for (size_t i = 0; i < m_edits.size(); i++)
    {
        if (m_edits[i].edited.status == WizardryCharacter::kStatusLost)
        {
            lost.push_back (i);
        }
    }

    return lost;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetRaceName
//
//  Wizardry I to III read each label from the scenario's table of contents,
//  in capitals. Wizardry V uses the labels of its roster.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RosterEditSession::GetRaceName (int race) const
{
    if (m_game == Game::Wizardry5 || race < 0 || race >= (int) m_contents.races.size())
    {
        return WizardryRoster::GetRaceName (race);
    }

    return WizardryScenario::ToTitleCase (m_contents.races[(size_t) race]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetClassName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RosterEditSession::GetClassName (int kind) const
{
    if (m_game == Game::Wizardry5 || kind < 0 || kind >= (int) m_contents.classes.size())
    {
        return WizardryRoster::GetClassName (kind);
    }

    return WizardryScenario::ToTitleCase (m_contents.classes[(size_t) kind]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetStatusName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RosterEditSession::GetStatusName (int status) const
{
    if (m_game == Game::Wizardry5 || status < 0 || status >= (int) m_contents.statuses.size())
    {
        return WizardryRoster::GetStatusName (status);
    }

    return WizardryScenario::ToTitleCase (m_contents.statuses[(size_t) status]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetAlignmentName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RosterEditSession::GetAlignmentName (int alignment) const
{
    if (m_game == Game::Wizardry5 || alignment < 0 || alignment >= (int) m_contents.alignments.size())
    {
        return WizardryRoster::GetAlignName (alignment);
    }

    return WizardryScenario::ToTitleCase (m_contents.alignments[(size_t) alignment]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetStatusChoices
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> RosterEditSession::GetStatusChoices (size_t edit) const
{
    std::vector<int>  choices;



    for (int status = WizardryCharacter::kStatusOk; status < WizardryCharacter::kStatusLost; status++)
    {
        choices.push_back (status);
    }

    if (m_edits[edit].lost)
    {
        choices.push_back (WizardryCharacter::kStatusLost);
    }

    return choices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetAlignmentChoices
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> RosterEditSession::GetAlignmentChoices (size_t edit) const
{
    std::vector<int>  choices = WizardryCharacter::GetAllowedAlignments (m_edits[edit].edited.kind);
    int               onDisk  = m_edits[edit].original.alignment;



    if (std::find (choices.begin(), choices.end(), onDisk) == choices.end())
    {
        choices.push_back (onDisk);
        std::sort (choices.begin(), choices.end());
    }

    return choices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::SetPassword
//
////////////////////////////////////////////////////////////////////////////////

void RosterEditSession::SetPassword (size_t edit, const std::wstring & password)
{
    m_edits[edit].edited.password = WizardryCharacter::GetTypedPassword (m_game, password);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::SetStatus
//
//  A living status for a character that was Lost applies Restore first, so
//  the bytes written are Restore's with the chosen status. That includes
//  one set to Dead or Ashes and then to a living status. Choosing Lost again
//  makes the next living status a restore again.
//
//  The game has 0 hit points left for a character that is Dead or Ashes, so
//  a change to either sets 0. A living status after either sets at least 1.
//
////////////////////////////////////////////////////////////////////////////////

void RosterEditSession::SetStatus (size_t edit, int status)
{
    CharacterEdit  & character = m_edits[edit];
    bool             isLiving  = status < WizardryCharacter::kStatusDead;
    bool             wasLiving = character.edited.status < WizardryCharacter::kStatusDead;
    bool             isChanged = character.edited.status != status;



    if (character.lost && !character.restored && isLiving)
    {
        Restore (edit);
    }

    character.edited.status = status;
    character.restored      = character.restored && status != WizardryCharacter::kStatusLost;

    if (isChanged && character.edited.IsDead())
    {
        character.SetHpLeft (0);
    }
    else if (isLiving && !wasLiving && character.edited.hpLeft == 0)
    {
        character.SetHpLeft (1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::SetAlignment
//
////////////////////////////////////////////////////////////////////////////////

void RosterEditSession::SetAlignment (size_t edit, int alignment)
{
    m_edits[edit].edited.alignment = alignment;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::TryParseNumber
//
//  Digits, with the thousands separators the user's locale writes.
//
////////////////////////////////////////////////////////////////////////////////

bool RosterEditSession::TryParseNumber (const std::wstring & text, uint64_t & outValue)
{
    constexpr uint64_t  kBase  = 10;
    std::wstring        digits = NumberFormat::RemoveThousandsSeparators (text);
    uint64_t            value  = 0;



    while (!digits.empty() && iswspace (digits.back()))
    {
        digits.pop_back();
    }

    while (!digits.empty() && iswspace (digits.front()))
    {
        digits.erase (digits.begin());
    }

    if (digits.empty() || digits.size() > std::numeric_limits<uint64_t>::digits10)
    {
        return false;
    }

    for (wchar_t ch : digits)
    {
        if (ch < L'0' || ch > L'9')
        {
            return false;
        }

        value = value * kBase + (uint64_t) (ch - L'0');
    }

    outValue = value;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::SetNumber
//
//  The hit points left of a character that is Dead or Ashes don't change.
//
////////////////////////////////////////////////////////////////////////////////

void RosterEditSession::SetNumber (size_t edit, RosterField field, int attribute, const std::wstring & text)
{
    CharacterEdit      & target  = m_edits[edit];
    WizardryCharacter  & c       = target.edited;
    uint64_t             value   = 0;
    int                  clamped = 0;
    auto                 key     = std::make_pair (field, attribute);



    if (field == RosterField::HpLeft && c.IsDead())
    {
        return;
    }

    if (!TryParseNumber (text, value))
    {
        target.unreadable.insert (key);
        return;
    }

    target.unreadable.erase (key);
    clamped = (int) (std::min) (value, (uint64_t) std::numeric_limits<int16_t>::max() + 1);

    switch (field)
    {
        case RosterField::HpLeft: c.hpLeft = clamped; break;
        case RosterField::HpMost: c.hpMost = clamped; break;
        case RosterField::Gold:   c.gold   = value;   break;

        case RosterField::Age:
            c.ageWeeks = clamped * WizardryCharacter::kWeeksPerYear + target.original.ageWeeks % WizardryCharacter::kWeeksPerYear;
            break;

        case RosterField::Attribute:
            if (attribute >= 0 && attribute < WizardryCharacter::kAttributeCount)
            {
                c.attributes[attribute] = clamped;
            }

            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetNumberText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RosterEditSession::GetNumberText (size_t edit, RosterField field, int attribute) const
{
    const WizardryCharacter  & c = m_edits[edit].edited;



    switch (field)
    {
        case RosterField::HpLeft: return std::format (L"{}", c.hpLeft);
        case RosterField::HpMost: return std::format (L"{}", c.hpMost);
        case RosterField::Gold:   return std::format (L"{}", c.gold);
        case RosterField::Age:    return std::format (L"{}", c.ageWeeks / WizardryCharacter::kWeeksPerYear);

        case RosterField::Attribute:
            return (attribute >= 0 && attribute < WizardryCharacter::kAttributeCount) ? std::format (L"{}", c.attributes[attribute]) : std::wstring();

        default:
            return std::wstring();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::TryLocateItem
//
//  Where a possession's item record begins, in the scenario's item zone.
//
////////////////////////////////////////////////////////////////////////////////

bool RosterEditSession::TryLocateItem (int item, size_t & outAt) const
{
    int  number = (item >= s_kItemNumberBias) ? item - s_kItemNumberBias : item;



    return number >= 0 && number < m_contents.count[WizardryScenario::kZoneItem]
        && WizardryScenario::TryLocate (m_fileBytes, m_contents, WizardryScenario::kZoneItem, number, WizardryScenario::kItemBytes, outAt);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::TryGetItemAlignment
//
//  From the scenario's item zone, or Wizardry V's item records.
//
////////////////////////////////////////////////////////////////////////////////

bool RosterEditSession::TryGetItemAlignment (int item, int & outAlignment) const
{
    size_t  at      = 0;
    bool    isFound = (m_game == Game::Wizardry5) ? item >= 0 && item < (int) m_itemRecords.size() : TryLocateItem (item, at);



    outAlignment = !isFound                    ? WizardryCharacter::kAlignUnaligned
                 : (m_game == Game::Wizardry5) ? m_itemRecords[(size_t) item].alignment
                                               : WizardryScenario::ReadWord (m_fileBytes, at + s_kItemAlignAt);

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::TryGetEquipment
//
//  What each equipped item adds in Wizardry I, II and III, by the character's
//  alignment. False when an equipped item's record can't be read.
//
////////////////////////////////////////////////////////////////////////////////

bool RosterEditSession::TryGetEquipment (const WizardryCharacter & character, std::vector<WizardryCombatFields::Equipment> & outEquipment) const
{
    outEquipment.clear();

    for (const WizardryCharacter::Item & item : character.items)
    {
        WizardryCombatFields::Equipment  equipment;
        size_t                           at        = 0;
        int                              alignment = 0;

        if (!item.equipped)
        {
            continue;
        }

        if (!TryGetItemAlignment (item.item, alignment) || !TryLocateItem (item.item, at))
        {
            return false;
        }

        equipment.isMatch     = alignment == WizardryCharacter::kAlignUnaligned || alignment == character.alignment;
        equipment.isWeapon    = WizardryScenario::ReadWord (m_fileBytes, at + s_kItemTypeAt) == s_kItemWeapon;
        equipment.toHit       = WizardryScenario::ReadWord (m_fileBytes, at + s_kItemToHitAt);
        equipment.damageBonus = WizardryScenario::ReadWord (m_fileBytes, at + s_kItemDamageAt);
        equipment.swings      = WizardryScenario::ReadWord (m_fileBytes, at + s_kItemSwingsAt);

        outEquipment.push_back (equipment);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::TryGetCarriedItems
//
//  A Wizardry V character's items, with their records. False when one can't
//  be read.
//
////////////////////////////////////////////////////////////////////////////////

bool RosterEditSession::TryGetCarriedItems (const WizardryCharacter & character, std::vector<WizardryCombatFields::CarriedItem> & outItems) const
{
    outItems.clear();

    for (const WizardryCharacter::Item & item : character.items)
    {
        if (item.item < 0 || item.item >= (int) m_itemRecords.size())
        {
            return false;
        }

        outItems.push_back ({ m_itemRecords[(size_t) item.item], item.equipped });
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::AddItemWarnings
//
//  An equipped item with an alignment other than the character's. In Wizardry
//  V it becomes cursed when the party enters the maze or the character equips
//  it again, and the shop's Uncurse deletes a cursed item.
//
////////////////////////////////////////////////////////////////////////////////

void RosterEditSession::AddItemWarnings (const WizardryCharacter & character, std::vector<std::wstring> & ioWarnings) const
{
    for (const WizardryCharacter::Item & item : character.items)
    {
        size_t        at        = 0;
        int           alignment = 0;
        std::wstring  itemName;

        if (!item.equipped || !TryGetItemAlignment (item.item, alignment) || alignment == WizardryCharacter::kAlignUnaligned || alignment == character.alignment)
        {
            continue;
        }

        if (m_game == Game::Wizardry5)
        {
            itemName = WizardryText::GetItemName (m_itemNames, item.item, true);
        }
        else if (TryLocateItem (item.item, at))
        {
            itemName = WizardryScenario::ReadString (m_fileBytes, at + s_kItemNameAt, s_kItemNameMax);
        }

        ioWarnings.push_back (std::format (L"{} is equipped, and its alignment doesn't match. {}", WizardryScenario::ToTitleCase (itemName),
                                           (m_game == Game::Wizardry5) ? L"It will become cursed, and the shop's Uncurse destroys it." : L"The character can't equip it again."));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::HasJoinedParty
//
//  Whether the character is out at a square that isn't the disk's. A Lost
//  character's square on the disk isn't a party's.
//
////////////////////////////////////////////////////////////////////////////////

bool RosterEditSession::HasJoinedParty (size_t edit) const
{
    const CharacterEdit  & e = m_edits[edit];



    return e.edited.IsOut (m_game)
        && (e.lost || !std::equal (std::begin (e.edited.location), std::end (e.edited.location), e.original.location));
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::IsPartyMixed
//
//  Whether a Good character's party has an Evil member, or an Evil
//  character's party a Good one. A Neutral character mixes with either.
//
////////////////////////////////////////////////////////////////////////////////

bool RosterEditSession::IsPartyMixed (size_t edit) const
{
    const WizardryCharacter  & c        = m_edits[edit].edited;
    int                        opposite = (c.alignment == WizardryCharacter::kAlignGood) ? WizardryCharacter::kAlignEvil : WizardryCharacter::kAlignGood;
    bool                       isMixed  = false;



    if (!c.IsOut (m_game) || (c.alignment != WizardryCharacter::kAlignGood && c.alignment != WizardryCharacter::kAlignEvil))
    {
        return false;
    }

    for (size_t i = 0; i < m_edits.size() && !isMixed; i++)
    {
        isMixed = i != edit && m_edits[i].edited.alignment == opposite && IsOnSquare (m_edits[i].edited, c);
    }

    return isMixed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetWarnings
//
//  Wizardry III's tavern displays ** ONLY A MEMORY ** for a character without
//  the descendant mark, and doesn't add the character to the party.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> RosterEditSession::GetWarnings (size_t edit) const
{
    const WizardryCharacter     & c         = m_edits[edit].edited;
    std::vector<std::wstring>     warnings;
    bool                          isAligned = c.alignment != m_edits[edit].original.alignment;



    if (m_game == Game::Wizardry3 && !c.IsDescendant())
    {
        warnings.push_back (L"Without the descendant mark (D), this character can't join a party in the tavern.");
    }

    if (isAligned)
    {
        AddItemWarnings (c, warnings);
    }

    if ((isAligned || HasJoinedParty (edit)) && IsPartyMixed (edit))
    {
        warnings.push_back (std::format (L"{} would have Good and Evil characters, which the tavern doesn't allow in one party.",
                                         IsInActiveParty (edit) ? L"The active party" : L"The party out in the maze"));
    }

    if (isAligned && m_game == Game::Wizardry3)
    {
        warnings.push_back (L"In Wizardry III, the alignment determines which parts of the quest are open to the character.");
    }

    return warnings;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::Restore
//
//  Status OK, in town, and at least one hit point, since death of old age
//  sets the hit points to zero.
//
////////////////////////////////////////////////////////////////////////////////

void RosterEditSession::Restore (size_t edit)
{
    WizardryCharacter  & c = m_edits[edit].edited;



    m_edits[edit].restored = true;

    c.status  = WizardryCharacter::kStatusOk;
    c.inMaze  = false;
    c.inParty = false;

    std::fill (std::begin (c.location), std::end (c.location), 0);

    if (c.hpLeft == 0)
    {
        m_edits[edit].SetHpLeft (1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::CanReturnToTown
//
////////////////////////////////////////////////////////////////////////////////

bool RosterEditSession::CanReturnToTown (size_t edit) const
{
    return m_edits[edit].edited.IsOut (m_game);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::ReturnToTown
//
//  The game reads a character as out when the in-maze flag is set or a
//  location word isn't zero, so both are cleared. For Wizardry V the active
//  party's flag and the location are cleared, but not the saved counters.
//
////////////////////////////////////////////////////////////////////////////////

void RosterEditSession::ReturnToTown (size_t edit)
{
    WizardryCharacter  & c = m_edits[edit].edited;



    if (!CanReturnToTown (edit))
    {
        return;
    }

    c.inMaze  = false;
    c.inParty = false;
    std::fill (std::begin (c.location), std::end (c.location), 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::IsOnSquare
//
//  A character out in the maze, not Lost, at the member's x, y and level. In
//  Wizardry V all three are in the first word, and the others are zero.
//
////////////////////////////////////////////////////////////////////////////////

bool RosterEditSession::IsOnSquare (const WizardryCharacter & character, const WizardryCharacter & member) const
{
    return character.IsOut (m_game) && character.status != WizardryCharacter::kStatusLost
        && std::equal (std::begin (character.location), std::end (character.location), member.location);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::CountOnSquare
//
////////////////////////////////////////////////////////////////////////////////

int RosterEditSession::CountOnSquare (size_t member) const
{
    int  count = 0;



    for (const CharacterEdit & edit : m_edits)
    {
        if (IsOnSquare (edit.edited, m_edits[member].edited))
        {
            count++;
        }
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::CountFoundInRoom
//
//  The characters Inspect finds from the member's square in Wizardry I, II and
//  III: those on any square of the room, of any status, without the in-maze
//  flag. Without the level's walls, only the member's square is counted.
//
////////////////////////////////////////////////////////////////////////////////

int RosterEditSession::CountFoundInRoom (size_t member) const
{
    const WizardryCharacter  & m     = m_edits[member].edited;
    int                        level = m.GetMazeLevel (m_game);
    std::vector<bool>          room  = WizardryScenario::FindRoom (m_fileBytes, m_contents, level, m.location[0], m.location[1]);
    int                        count = 0;



    for (const CharacterEdit & edit : m_edits)
    {
        const WizardryCharacter  & c        = edit.edited;
        bool                       isOnMap  = c.location[0] >= 0 && c.location[0] < WizardryScenario::kMazeSide
                                           && c.location[1] >= 0 && c.location[1] < WizardryScenario::kMazeSide;
        bool                       isInRoom = std::equal (std::begin (c.location), std::end (c.location), m.location);

        if (c.inMaze || c.GetMazeLevel (m_game) != level)
        {
            continue;
        }

        if (!room.empty() && isOnMap)
        {
            isInRoom = room[(size_t) (c.location[1] * WizardryScenario::kMazeSide + c.location[0])];
        }

        count += isInRoom ? 1 : 0;
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetOutMembers
//
////////////////////////////////////////////////////////////////////////////////

std::vector<size_t> RosterEditSession::GetOutMembers() const
{
    std::vector<size_t>  members;



    for (size_t i = 0; i < m_edits.size(); i++)
    {
        if (m_edits[i].edited.IsOut (m_game) && m_edits[i].edited.status != WizardryCharacter::kStatusLost)
        {
            members.push_back (i);
        }
    }

    return members;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::CanJoinParty
//
//  A character in town joins a member out in the maze at a square the game
//  can reach, with fewer than six characters on it. In Wizardry I, II and
//  III, Inspect lists the first five characters in a room, so a room with
//  five can't be joined. An active party has the in-maze flag but no level.
//
////////////////////////////////////////////////////////////////////////////////

bool RosterEditSession::CanJoinParty (size_t edit, size_t member, std::wstring & outReason) const
{
    const WizardryCharacter  & c = m_edits[edit].edited;
    const WizardryCharacter  & m = m_edits[member].edited;



    outReason.clear();

    if (edit == member || c.IsOut (m_game) || c.status == WizardryCharacter::kStatusLost
        || !m.IsOut (m_game) || m.status == WizardryCharacter::kStatusLost)
    {
        return false;
    }

    if (m.GetMazeLevel (m_game) == s_kUnreachable)
    {
        outReason = L"This party is unreachable in the game.";
        return false;
    }

    if (m.GetMazeLevel (m_game) < 1)
    {
        outReason = L"No square is saved for this party.";
        return false;
    }

    if (m_game != Game::Wizardry5 && CountFoundInRoom (member) >= kFoundMax)
    {
        outReason = L"Five characters are already in this room.";
        return false;
    }

    if (CountOnSquare (member) >= kPartyMax)
    {
        outReason = L"The party is full.";
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::CanJoinAnyParty
//
////////////////////////////////////////////////////////////////////////////////

bool RosterEditSession::CanJoinAnyParty (size_t edit) const
{
    std::wstring  reason;



    for (size_t member : GetOutMembers())
    {
        if (CanJoinParty (edit, member, reason))
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::JoinParty
//
//  The member's in-maze flag and location, copied to the character. In
//  Wizardry V the level's flags and the party's counters are copied too, and
//  the active party's flag is cleared, as for a party that quit.
//
////////////////////////////////////////////////////////////////////////////////

void RosterEditSession::JoinParty (size_t edit, size_t member)
{
    std::wstring               reason;
    WizardryCharacter        & c = m_edits[edit].edited;
    const WizardryCharacter  & m = m_edits[member].edited;



    if (!CanJoinParty (edit, member, reason))
    {
        return;
    }

    c.inMaze  = m.inMaze;
    c.inParty = false;
    std::copy (std::begin (m.location),  std::end (m.location),  c.location);
    std::copy (std::begin (m.mazeState), std::end (m.mazeState), c.mazeState);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetJoinNote
//
//  Only Wizardry V has a restart of an out party. In Wizardry I, II and III,
//  a party that reaches the square picks up the characters there.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RosterEditSession::GetJoinNote() const
{
    return (m_game == Game::Wizardry5) ? std::wstring (L"The character is in the party when the game restarts the out party.")
                                       : std::wstring (L"The next party to reach the square picks up the character.");
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::DescribeLocation
//
//  Wizardry V saves a block of the level and the square in it. The block's
//  place on the level is on the level's disk side, so without that side the
//  text has the level only.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RosterEditSession::DescribeLocation (size_t edit) const
{
    const WizardryCharacter  & c     = m_edits[edit].edited;
    int                        level = c.GetMazeLevel (m_game);
    auto                       maze  = m_mazeLevels.find (level);



    if (!c.IsOut (m_game))
    {
        return L"In town";
    }

    if (level == s_kUnreachable)
    {
        return L"Unreachable";
    }

    if (IsInActiveParty (edit))
    {
        return L"In a party";
    }

    if (level < 1)
    {
        return L"Out";
    }

    if (m_game == Game::Wizardry5)
    {
        return WizardryMaze::GetPositionText (WizardryMaze::ReadSquare (c.location[0]), (maze == m_mazeLevels.end()) ? nullptr : &maze->second);
    }

    return WizardryMaze::GetPositionText (level, c.location[0], c.location[1]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::IsInActiveParty
//
////////////////////////////////////////////////////////////////////////////////

bool RosterEditSession::IsInActiveParty (size_t edit) const
{
    return m_edits[edit].edited.IsInActiveParty (m_game);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetLocationTip
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RosterEditSession::GetLocationTip (size_t edit) const
{
    return IsInActiveParty (edit) ? std::wstring (L"In an active party when the disk was last saved.") : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetOutParties
//
//  Members on one square are next to each other once sorted.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<RosterEditSession::OutParty> RosterEditSession::GetOutParties (size_t edit) const
{
    std::vector<OutParty>  parties;
    std::vector<size_t>    members = GetOutMembers();



    std::erase (members, edit);

    std::stable_sort (members.begin(), members.end(), [this] (size_t a, size_t b)
    {
        const WizardryCharacter  & first       = m_edits[a].edited;
        const WizardryCharacter  & second      = m_edits[b].edited;
        int                        firstLevel  = first.GetMazeLevel (m_game);
        int                        secondLevel = second.GetMazeLevel (m_game);

        return (firstLevel != secondLevel) ? firstLevel < secondLevel
                                           : std::lexicographical_compare (std::begin (first.location), std::end (first.location), std::begin (second.location), std::end (second.location));
    });

    for (size_t member : members)
    {
        bool  isNew = parties.empty() || !IsOnSquare (m_edits[member].edited, m_edits[parties.back().members.front()].edited);

        if (isNew)
        {
            parties.emplace_back();
            parties.back().location = DescribeLocation (member);
            parties.back().canJoin  = CanJoinParty (edit, member, parties.back().reason);
        }

        parties.back().names += (isNew ? L"" : L", ") + m_edits[member].edited.name;
        parties.back().members.push_back (member);
    }

    return parties;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::MakePartyMap
//
////////////////////////////////////////////////////////////////////////////////

bool RosterEditSession::MakePartyMap (size_t member, Paragraph & outMap, std::wstring & outNoMap) const
{
    const WizardryCharacter  & c         = m_edits[member].edited;
    int                        level     = c.GetMazeLevel (m_game);
    bool                       hasSquare = level >= 1 && c.location[0] >= 0 && c.location[0] < WizardryScenario::kMazeSide
                                        && c.location[1] >= 0 && c.location[1] < WizardryScenario::kMazeSide;
    bool                       isMade    = false;



    outMap = Paragraph();
    outNoMap.clear();

    if (m_game == Game::Wizardry5)
    {
        isMade   = MakeWizardry5PartyMap (MakeParty (member), outMap);
        outNoMap = isMade ? L"" : L"No map: the disk side for this level isn't in this folder.";
    }
    else if (!hasSquare)
    {
        outNoMap = L"No map: no square is saved for this party.";
    }
    else
    {
        isMade   = WizardryScenario::MakeLevelMap (m_fileBytes, m_contents, level, { MakeParty (member) }, outMap);
        outNoMap = isMade ? L"" : L"No map: this level isn't in the file.";
    }

    return isMade;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::MakeMapLegend
//
////////////////////////////////////////////////////////////////////////////////

Paragraph RosterEditSession::MakeMapLegend() const
{
    constexpr const wchar_t  * kpszMarked = L"The party";



    return (m_game == Game::Wizardry5) ? WizardryScenario::MakeWizardry5Legend (kpszMarked) : WizardryScenario::MakeLegend (kpszMarked);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::MakeParty
//
//  The member's square and everyone on it, as edited, for the map.
//
////////////////////////////////////////////////////////////////////////////////

WizardryScenario::Party RosterEditSession::MakeParty (size_t member) const
{
    const WizardryCharacter  & c     = m_edits[member].edited;
    WizardryScenario::Party    party;



    party.square = (m_game == Game::Wizardry5) ? WizardryMaze::ReadSquare (c.location[0])
                                               : WizardryMaze::Square { c.location[0], c.location[1], c.GetMazeLevel (m_game), 0 };

    for (const CharacterEdit & edit : m_edits)
    {
        if (IsOnSquare (edit.edited, c))
        {
            party.names.push_back (edit.edited.name);
        }
    }

    return party;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::MakeWizardry5PartyMap
//
//  The cluster of blocks with the party's square.
//
////////////////////////////////////////////////////////////////////////////////

bool RosterEditSession::MakeWizardry5PartyMap (const WizardryScenario::Party & party, Paragraph & outMap) const
{
    auto  maze = m_mazeLevels.find (party.square.level);



    if (maze == m_mazeLevels.end())
    {
        return false;
    }

    for (const WizardryMaze::Cluster & cluster : WizardryMaze::FindClusters (maze->second))
    {
        if (std::find (cluster.blocks.begin(), cluster.blocks.end(), party.square.block) != cluster.blocks.end())
        {
            WizardryScenario::MakeWizardry5Map (party.square.level, maze->second, cluster, { party }, outMap);
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::CanChangeLevel
//
////////////////////////////////////////////////////////////////////////////////

bool RosterEditSession::CanChangeLevel (std::wstring & outReason) const
{
    outReason.clear();

    if (!m_hasExperience)
    {
        outReason = L"The scenario has no experience table.";
    }

    return outReason.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::ApplyLevelPlan
//
////////////////////////////////////////////////////////////////////////////////

void RosterEditSession::ApplyLevelPlan (size_t edit, const WizardryLevelPlanner & planner)
{
    planner.Apply (m_edits[edit].edited);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetItems
//
////////////////////////////////////////////////////////////////////////////////

WizardryItemLists RosterEditSession::GetItems (size_t edit) const
{
    WizardryItemLists  lists;



    for (const WizardryCharacter::Item & item : m_edits[edit].edited.items)
    {
        (item.equipped ? lists.equipped : lists.carried).push_back (GetItemText (item));
    }

    return lists;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetItemText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RosterEditSession::GetItemText (const WizardryCharacter::Item & item) const
{
    std::wstring  itemName = (m_game == Game::Wizardry5) ? WizardryText::GetItemName (m_itemNames, item.item, item.identified)
                                                         : WizardryScenario::GetItemName (m_fileBytes, m_contents, item.item, item.identified);



    return itemName + GetItemStates (item);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetAwardsLine
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RosterEditSession::GetAwardsLine (size_t edit) const
{
    const WizardryCharacter  & c = m_edits[edit].edited;



    return (m_game == Game::Wizardry5) ? L"Marks: " + WizardryCharacter::GetMarksText (c.marks, c.rip) : L"Awards: " + WizardryCharacter::GetAwardsText (c.awards);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetItemStates
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RosterEditSession::GetItemStates (const WizardryCharacter::Item & item)
{
    std::pair<bool, const wchar_t *>  states[] = { { item.cursed, L"cursed" }, { !item.identified, L"unidentified" } };
    std::wstring                      text;



    for (const auto & [isSet, state] : states)
    {
        if (isSet)
        {
            text += (text.empty() ? L" (" : L", ") + std::wstring (state);
        }
    }

    return text.empty() ? text : text + L")";
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetKnownSpells
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> RosterEditSession::GetKnownSpells (size_t edit) const
{
    std::vector<int>  known;



    for (const WizardrySpell & spell : WizardrySpells::GetSpells (m_game))
    {
        if (m_edits[edit].edited.IsSpellKnown (spell.index))
        {
            known.push_back (spell.index);
        }
    }

    return known;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::SetSpellKnown
//
//  The spell points of every spell level are then the formula's, as the
//  inn sets them.
//
////////////////////////////////////////////////////////////////////////////////

void RosterEditSession::SetSpellKnown (size_t edit, int spell, bool known)
{
    WizardryCharacter                & c      = m_edits[edit].edited;
    WizardryLevelRules::SpellPoints    mage   = {};
    WizardryLevelRules::SpellPoints    priest = {};



    if (WizardrySpells::FindSpell (m_game, spell) == nullptr)
    {
        return;
    }

    c.SetSpellKnown (spell, known);
    WizardryLevelRules::GetSpellPoints (m_game, c.kind, c.level, c.spellsKnown, mage, priest);

    std::copy (mage.begin(),   mage.end(),   c.mageSp);
    std::copy (priest.begin(), priest.end(), c.priestSp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetSwings
//
////////////////////////////////////////////////////////////////////////////////

int RosterEditSession::GetSwings (size_t edit) const
{
    const WizardryCharacter  & c = m_edits[edit].edited;



    return WizardryLevelRules::GetSwings (m_game, c.kind, c.level);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetAbilities
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> RosterEditSession::GetAbilities (size_t edit) const
{
    return WizardryLevelRules::GetAbilities (m_game, m_edits[edit].edited);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::CountChanged
//
////////////////////////////////////////////////////////////////////////////////

int RosterEditSession::CountChanged() const
{
    return (int) std::count_if (m_edits.begin(), m_edits.end(), [] (const CharacterEdit & edit) { return edit.IsChanged(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetDiscardQuestion
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RosterEditSession::GetDiscardQuestion() const
{
    int  changed = CountChanged();



    if (changed == 0)
    {
        return std::wstring();
    }

    return std::format (L"Discard changes to {} {}?", changed, (changed == 1) ? L"character" : L"characters");
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::CanCommit
//
//  A character changed, and every changed character is valid.
//
////////////////////////////////////////////////////////////////////////////////

bool RosterEditSession::CanCommit() const
{
    bool  changed = false;



    for (const CharacterEdit & edit : m_edits)
    {
        if (!edit.IsChanged())
        {
            continue;
        }

        if (!edit.Validate().empty())
        {
            return false;
        }

        changed = true;
    }

    return changed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::BuildBytes
//
//  An edit of the level, strength or luck also sets the combat fields the
//  game computes from them. The fields of any other character are left as they
//  are, even when they differ from the rule: the game computes them only when
//  a party enters the maze or a character equips.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> RosterEditSession::BuildBytes() const
{
    std::vector<Byte>                               bytes  = m_fileBytes;
    size_t                                          length = WizardryCharacter::GetRecordBytes (m_game);
    std::vector<WizardryCombatFields::Equipment>    equipment;
    std::vector<WizardryCombatFields::CarriedItem>  items;



    for (size_t i = 0; i < m_edits.size(); i++)
    {
        const CharacterEdit  & edit    = m_edits[i];
        std::span<Byte>        record  = std::span<Byte> (bytes).subspan (m_offsets[i], length);
        bool                   isKnown = false;

        if (!edit.IsChanged())
        {
            continue;
        }

        WizardryCharacter::Encode (edit.original, edit.edited, m_game, record);

        if (!WizardryCombatFields::IsAffected (edit.original, edit.edited))
        {
            continue;
        }

        if (m_game == Game::Wizardry5)
        {
            isKnown = TryGetCarriedItems (edit.edited, items);
            WizardryCombatFields::WriteWizardry5 (edit.edited, items, isKnown, record);
        }
        else
        {
            isKnown = TryGetEquipment (edit.edited, equipment);
            WizardryCombatFields::Write (m_game, edit.edited, equipment, isKnown, record);
        }
    }

    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::Commit
//
//  Nothing is written without a valid change. OK is disabled then, so the
//  outcome has no message.
//
////////////////////////////////////////////////////////////////////////////////

IRosterWriteTarget::Outcome RosterEditSession::Commit (IRosterWriteTarget & target) const
{
    IRosterWriteTarget::Outcome  outcome;



    if (!CanCommit())
    {
        return outcome;
    }

    return WriteFile (target, m_fileBytes, BuildBytes(), m_fileName);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::WriteFile
//
//  Nothing is written when the file on the disk isn't the file read when
//  the editor opened.
//
////////////////////////////////////////////////////////////////////////////////

IRosterWriteTarget::Outcome RosterEditSession::WriteFile (IRosterWriteTarget & target, std::span<const Byte> before, std::span<const Byte> after, const std::wstring & fileName)
{
    IRosterWriteTarget::Outcome  outcome;



    if (!target.IsSameFile (before))
    {
        outcome.message = std::format (L"{} changed on the disk since the editor opened. Nothing was written.", fileName);
        return outcome;
    }

    outcome = target.Write (after);

    if (!outcome.succeeded)
    {
        outcome.message = (outcome.message.empty() ? std::wstring() : outcome.message + L"\n\n") + L"The disk wasn't changed.";
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RosterEditSession::GetEditBlockReason
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RosterEditSession::GetEditBlockReason (bool isImage, bool isWriteProtected, bool isLink, int characterCount, bool isSlots)
{
    if (!isImage || isLink)
    {
        return L"Characters can be edited only on a disk image.";
    }

    if (isWriteProtected)
    {
        return L"The disk is write-protected.";
    }

    if (characterCount <= 0)
    {
        return isSlots ? L"The disk has no saved games." : L"The disk has no characters.";
    }

    return std::wstring();
}





