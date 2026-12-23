#include "Pch.h"

#include "CassoExplorer/Model/WizardrySlotSession.h"
#include "CassoExplorer/Model/RosterEditSession.h"
#include "CassoExplorer/Model/WizardryCharacterText.h"
#include "Core/NumberFormat.h"
#include "Core/UnicodeSymbols.h"
#include "FileTypes/WizardryMaze.h"
#include "FileTypes/WizardryRoster.h"
#include "FileTypes/WizardryScenario.h"
#include "FileTypes/WizardrySpells.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SlotEdit::Validate
//
//  A value that is the same as in the slot is valid whatever it is, since
//  the game wrote it. The most hit points limit the ones left, so both are
//  compared.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<SlotEdit::Problem> SlotEdit::Validate() const
{
    using W = WizardryCharacter;

    std::vector<Problem>       problems;
    const WizardryCharacter  & now         = edited.werdna;
    const WizardryCharacter  & was         = start.werdna;
    bool                       hasHpChange = now.hpLeft != was.hpLeft || now.hpMost != was.hpMost;
    int                        years       = now.ageWeeks / W::kWeeksPerYear;



    if (edited.IsFree())
    {
        return problems;
    }

    for (const auto & [field, index] : unreadable)
    {
        problems.push_back ({ field, index, L"Enter a whole number." });
    }

    if (now.hpMost != was.hpMost && (now.hpMost < W::kHpMostMin || now.hpMost > W::kHpMax))
    {
        problems.push_back ({ SlotField::HpMost, -1, std::format (L"Enter the maximum hit points from {} to {}.", W::kHpMostMin, NumberFormat::FormatInteger (W::kHpMax)) });
    }

    if (hasHpChange && (now.hpLeft < 0 || now.hpLeft > now.hpMost))
    {
        problems.push_back ({ SlotField::HpLeft, -1, std::format (L"Enter the hit points left from 0 to {}.", NumberFormat::FormatInteger ((std::max) (0, now.hpMost))) });
    }

    if (now.ageWeeks != was.ageWeeks && (years < W::kAgeYearsMin || years > kAgeYearsMax))
    {
        problems.push_back ({ SlotField::Age, -1, std::format (L"Enter an age from {} to {} years.", W::kAgeYearsMin, kAgeYearsMax) });
    }

    if (now.gold != was.gold && now.gold > W::kAmountMax)
    {
        problems.push_back ({ SlotField::Gold, -1, std::format (L"Enter gold from 0 to {}.", NumberFormat::FormatInteger ((int64_t) W::kAmountMax)) });
    }

    if (now.experience != was.experience && now.experience > kKeysMax)
    {
        problems.push_back ({ SlotField::Keys, -1, std::format (L"Enter keys from 0 to {}.", NumberFormat::FormatInteger ((int64_t) kKeysMax)) });
    }

    AddRangeProblems (problems);

    return problems;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlotEdit::AddRangeProblems
//
//  The attributes, the mage spell points of each level, and each group's
//  count.
//
////////////////////////////////////////////////////////////////////////////////

void SlotEdit::AddRangeProblems (std::vector<Problem> & ioProblems) const
{
    using W = WizardryCharacter;

    const WizardryCharacter  & now   = edited.werdna;
    const WizardryCharacter  & was   = start.werdna;
    auto                       isBad = [] (int value, int before, int least, int most) { return value != before && (value < least || value > most); };



    for (int i = 0; i < W::kAttributeCount; i++)
    {
        if (isBad (now.attributes[i], was.attributes[i], W::kAttributeMin, W::kAttributeMax))
        {
            ioProblems.push_back ({ SlotField::Attribute, i, std::format (L"Enter each attribute from {} to {}.", W::kAttributeMin, W::kAttributeMax) });
        }
    }

    for (int i = 0; i < W::kSpellLevels; i++)
    {
        if (isBad (now.mageSp[i], was.mageSp[i], 0, kSpellPointsMax))
        {
            ioProblems.push_back ({ SlotField::MagePoints, i, std::format (L"Enter spell points from 0 to {}.", kSpellPointsMax) });
        }
    }

    for (int i = 0; i < WizardrySaveSlot::kGroups; i++)
    {
        if (isBad (edited.groups[i].members, start.groups[i].members, WizardrySaveSlot::kMembersMin, WizardrySaveSlot::kMembersMax))
        {
            ioProblems.push_back ({ SlotField::GroupMembers, i, std::format (L"Enter {} to {} monsters in a group.", WizardrySaveSlot::kMembersMin, WizardrySaveSlot::kMembersMax) });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::Open
//
////////////////////////////////////////////////////////////////////////////////

HRESULT WizardrySlotSession::Open (std::span<const Byte> fileBytes, const std::wstring & fileName, const WizardryMessages & messages)
{
    HRESULT  hr       = S_OK;
    bool     hasSlots = fileBytes.size() >= WizardrySaveSlot::kSlots * WizardrySaveSlot::kBlockBytes;



    CBREx (hasSlots, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    m_fileBytes.assign (fileBytes.begin(), fileBytes.end());
    m_fileName = fileName;
    m_messages = messages;
    m_edits.assign ((size_t) WizardrySaveSlot::kSlots, SlotEdit());

    for (int slot = 0; slot < WizardrySaveSlot::kSlots; slot++)
    {
        UndoChanges (slot);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::GetDiskBlock
//
////////////////////////////////////////////////////////////////////////////////

std::span<const Byte> WizardrySlotSession::GetDiskBlock (int slot) const
{
    return std::span<const Byte> (m_fileBytes).subspan ((size_t) slot * WizardrySaveSlot::kBlockBytes, WizardrySaveSlot::kBlockBytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::SetBlock
//
//  The slot has these bytes and no edits.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotSession::SetBlock (int slot, std::span<const Byte> block)
{
    SlotEdit  & edit = m_edits[(size_t) slot];



    edit.block.assign (block.begin(), block.end());
    edit.unreadable.clear();

    WizardrySaveSlot::Decode (edit.block, slot, edit.start);
    edit.edited = edit.start;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::BuildBlock
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> WizardrySlotSession::BuildBlock (int slot) const
{
    const SlotEdit     & edit  = m_edits[(size_t) slot];
    std::vector<Byte>    block = edit.block;



    WizardrySaveSlot::Encode (edit.start, edit.edited, block);

    return block;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::IsChanged
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySlotSession::IsChanged (int slot) const
{
    std::vector<Byte>      block = BuildBlock (slot);
    std::span<const Byte>  disk  = GetDiskBlock (slot);



    return !m_edits[(size_t) slot].unreadable.empty() || !std::equal (block.begin(), block.end(), disk.begin(), disk.end());
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::GetSlots
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> WizardrySlotSession::GetSlots (bool isFree) const
{
    std::vector<int>  slots;



    for (int slot = 0; slot < (int) m_edits.size(); slot++)
    {
        if (IsFree (slot) == isFree)
        {
            slots.push_back (slot);
        }
    }

    return slots;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::SetNumber
//
//  An age in years is stored with the slot's weeks past the year. A group
//  with no monster has no count to edit. No count is edited when the
//  monster names can't be read.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotSession::SetNumber (int slot, SlotField field, int index, const std::wstring & text)
{
    SlotEdit           & target  = m_edits[(size_t) slot];
    WizardryCharacter  & c       = target.edited.werdna;
    uint64_t             value   = 0;
    int                  clamped = 0;
    auto                 key     = std::make_pair (field, index);



    if (IsFree (slot) || (field == SlotField::GroupMembers && (!target.edited.HasGroup (index) || !CanEditGroups (slot))))
    {
        return;
    }

    if (!RosterEditSession::TryParseNumber (text, value))
    {
        target.unreadable.insert (key);
        return;
    }

    target.unreadable.erase (key);
    clamped = (int) (std::min) (value, (uint64_t) std::numeric_limits<int16_t>::max() + 1);

    switch (field)
    {
        case SlotField::HpLeft:       c.hpLeft            = clamped; break;
        case SlotField::HpMost:       c.hpMost            = clamped; break;
        case SlotField::Gold:         c.gold              = value;   break;
        case SlotField::Keys:         c.experience        = value;   break;
        case SlotField::Attribute:    c.attributes[index] = clamped; break;
        case SlotField::MagePoints:   c.mageSp[index]     = clamped; break;

        case SlotField::Age:
            c.ageWeeks = clamped * WizardryCharacter::kWeeksPerYear + target.start.werdna.ageWeeks % WizardryCharacter::kWeeksPerYear;
            break;

        case SlotField::GroupMembers:
            SetMembers (slot, index, clamped);
            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::SetSpellKnown
//
//  The spell points aren't changed: the record has only the points left, and
//  they are edited in the spell point fields.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotSession::SetSpellKnown (int slot, int spell, bool isKnown)
{
    const WizardrySpell  * found = WizardrySpells::FindSpell (WizardryCharacter::Game::Wizardry4, spell);



    if (!IsFree (slot) && found != nullptr && found->isMage)
    {
        m_edits[(size_t) slot].edited.werdna.SetSpellKnown (spell, isKnown);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::SetMembers
//
//  The game stores a group's name in the singular for one monster and in the
//  plural for more, so an edited count has the matching form from the game's
//  messages. That also corrects a name that didn't match its count in the
//  slot. The slot's count has the slot's name.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotSession::SetMembers (int slot, int group, int members)
{
    SlotEdit                       & edit  = m_edits[(size_t) slot];
    const WizardrySaveSlot::Group  & was   = edit.start.groups[group];
    WizardrySaveSlot::Group        & now   = edit.edited.groups[group];
    std::string                      name;



    now         = was;
    now.members = members;

    if (members <= 0 || members == was.members)
    {
        return;
    }

    if (m_messages.TryGetMonsterName (was.monster, members == 1, name))
    {
        WizardrySaveSlot::SetName (now, name);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::GetNumberText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySlotSession::GetNumberText (int slot, SlotField field, int index) const
{
    const WizardrySaveSlot   & edited = m_edits[(size_t) slot].edited;
    const WizardryCharacter  & c      = edited.werdna;



    switch (field)
    {
        case SlotField::HpLeft:       return std::format (L"{}", c.hpLeft);
        case SlotField::HpMost:       return std::format (L"{}", c.hpMost);
        case SlotField::Age:          return std::format (L"{}", c.ageWeeks / WizardryCharacter::kWeeksPerYear);
        case SlotField::Gold:         return std::format (L"{}", c.gold);
        case SlotField::Keys:         return std::format (L"{}", c.experience);
        case SlotField::Attribute:    return std::format (L"{}", c.attributes[index]);
        case SlotField::MagePoints:   return std::format (L"{}", c.mageSp[index]);
        case SlotField::GroupMembers: return std::format (L"{}", edited.groups[index].members);
        default:                      return std::wstring();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::CanEditGroups
//
//  An edited count can need either form of a name, so each group's monster
//  must have both.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySlotSession::CanEditGroups (int slot) const
{
    const WizardrySaveSlot  & edited = m_edits[(size_t) slot].edited;
    std::string               name;



    for (int i = 0; i < WizardrySaveSlot::kGroups; i++)
    {
        int  monster = edited.groups[i].monster;

        if (edited.HasGroup (i) && (!m_messages.TryGetMonsterName (monster, true, name) || !m_messages.TryGetMonsterName (monster, false, name)))
        {
            return false;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::HasPriestPoints
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySlotSession::HasPriestPoints (int slot) const
{
    const auto  & points = m_edits[(size_t) slot].edited.werdna.priestSp;



    return std::any_of (std::begin (points), std::end (points), [] (int count) { return count != 0; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::CanHeal
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySlotSession::CanHeal (int slot) const
{
    const WizardryCharacter  & c = m_edits[(size_t) slot].edited.werdna;



    return !IsFree (slot) && (c.status != WizardryCharacter::kStatusOk || c.hpLeft != c.hpMost);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::Heal
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotSession::Heal (int slot)
{
    SlotEdit  & edit = m_edits[(size_t) slot];



    if (!CanHeal (slot))
    {
        return;
    }

    edit.edited.werdna.status = WizardryCharacter::kStatusOk;
    edit.edited.werdna.hpLeft = edit.edited.werdna.hpMost;
    edit.unreadable.erase (std::make_pair (SlotField::HpLeft, -1));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::CanCopy
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySlotSession::CanCopy (int slot) const
{
    return !IsFree (slot) && m_edits[(size_t) slot].Validate().empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::CopyTo
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotSession::CopyTo (int slot, int target)
{
    if (slot != target && CanCopy (slot))
    {
        SetBlock (target, BuildBlock (slot));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::GetStartBlock
//
//  A game saved before Werdna has a level isn't free, so it is never copied.
//  Some free slots have fewer keys than the start, and they aren't copied
//  either.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> WizardrySlotSession::GetStartBlock() const
{
    std::vector<Byte>  start = WizardrySaveSlot::MakeStartBlock();
    WizardrySaveSlot   decoded;
    uint64_t           keys  = 0;



    WizardrySaveSlot::Decode (start, 0, decoded);
    keys = decoded.werdna.experience;

    for (int slot = 0; slot < WizardrySaveSlot::kSlots; slot++)
    {
        std::span<const Byte>  disk = GetDiskBlock (slot);

        WizardrySaveSlot::Decode (disk, slot, decoded);

        if (decoded.IsFree() && decoded.werdna.experience >= keys)
        {
            return std::vector<Byte> (disk.begin(), disk.end());
        }
    }

    return start;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::FreeSlot
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotSession::FreeSlot (int slot)
{
    if (CanFree (slot))
    {
        SetBlock (slot, GetStartBlock());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::GetSlotName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySlotSession::GetSlotName (int slot)
{
    return std::format (L"Slot {}", slot + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::GetTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySlotSession::GetTitle (int slot) const
{
    return IsFree (slot) ? std::format (L"Save slot {}", slot + 1) : m_edits[(size_t) slot].edited.GetDisplayName();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::GetIdentity
//
//  The title of a used slot is the record's name, so the slot's number is
//  here. A title that has the number already is without it.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySlotSession::GetIdentity (int slot) const
{
    const WizardryCharacter  & c      = m_edits[(size_t) slot].edited.werdna;
    std::wstring               line   = WizardryCharacterText::GetIdentityLine (WizardryRoster::GetAlignName (c.alignment), WizardryRoster::GetRaceName (c.race), WizardryRoster::GetClassName (c.kind));
    std::wstring               number = std::format (L"Save slot {}", slot + 1);



    return (GetTitle (slot) == number) ? line : std::format (L"{} {} {}", number, s_kpszMiddleDot, line);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::GetListRow
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySlotSession::GetListRow (int slot, size_t & outMutedAt) const
{
    const WizardryCharacter  & c    = m_edits[(size_t) slot].edited.werdna;
    std::wstring               text = GetSlotName (slot);



    if (!IsFree (slot) && GetTitle (slot) == c.name)
    {
        text += L"  " + c.name;
    }

    outMutedAt = text.size();

    return IsFree (slot) ? text : std::format (L"{}  Level {}", text, c.level);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::DescribeSlot
//
//  Werdna's level, then the maze level and the place on it.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySlotSession::DescribeSlot (int slot) const
{
    const WizardrySaveSlot  & edited = m_edits[(size_t) slot].edited;



    return IsFree (slot) ? std::wstring (L"Free")
                         : std::format (L"Level {}, on level {}, {}{}", edited.werdna.level, WizardryMaze::GetDisplayedLevel (edited.level),
                                        WizardryMaze::GetOffsetText (edited.east, edited.north), edited.GetFacingText());
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::GetItems
//
////////////////////////////////////////////////////////////////////////////////

WizardryItemLists WizardrySlotSession::GetItems (int slot) const
{
    return m_edits[(size_t) slot].edited.GetItems (m_messages);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::GetSpellName
//
//  Wizardry I's name when the game's can't be read.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySlotSession::GetSpellName (int spell) const
{
    const WizardrySpell  * known = WizardrySpells::FindSpell (WizardryCharacter::Game::Wizardry4, spell);
    std::wstring           name;



    if (!m_messages.TryGetSpellName (spell, name) && known != nullptr)
    {
        name = known->name;
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::GetSpellsLine
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySlotSession::GetSpellsLine (int slot) const
{
    std::vector<std::wstring>  names;



    for (const WizardrySpell & spell : WizardrySpells::GetSpells (WizardryCharacter::Game::Wizardry4))
    {
        if (m_edits[(size_t) slot].edited.werdna.IsSpellKnown (spell.index))
        {
            names.push_back (GetSpellName (spell.index));
        }
    }

    return WizardryCharacterText::GetKnownSpellsLine (names);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::GetCopyNote
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySlotSession::GetCopyNote (int target) const
{
    return IsFree (target) ? std::format (L"{} is free.", GetSlotName (target))
                           : std::format (L"{} has a saved game. The copy replaces it.", GetSlotName (target));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::GetCopyQuestion
//
//  Empty for a free target, which has nothing to replace.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySlotSession::GetCopyQuestion (int slot, int target) const
{
    return IsFree (target) ? std::wstring()
                           : std::format (L"Replace slot {}?\n\nIts saved game is replaced by a copy of slot {}.", target + 1, slot + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::GetFreeQuestion
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySlotSession::GetFreeQuestion (int slot) const
{
    return std::format (L"Free slot {}?\n\nIts saved game is replaced by the start of a new game.", slot + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::CountChanged
//
////////////////////////////////////////////////////////////////////////////////

int WizardrySlotSession::CountChanged() const
{
    int  changed = 0;



    for (int slot = 0; slot < (int) m_edits.size(); slot++)
    {
        changed += IsChanged (slot) ? 1 : 0;
    }

    return changed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::GetDiscardQuestion
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySlotSession::GetDiscardQuestion() const
{
    int  changed = CountChanged();



    if (changed == 0)
    {
        return std::wstring();
    }

    return std::format (L"Discard changes to {} {}?", changed, (changed == 1) ? L"saved game" : L"saved games");
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::CanCommit
//
//  A slot changed, and every slot is valid.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySlotSession::CanCommit() const
{
    bool  isValid = std::all_of (m_edits.begin(), m_edits.end(), [] (const SlotEdit & edit) { return edit.Validate().empty(); });



    return isValid && CountChanged() > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::BuildBytes
//
//  The combat fields that depend on strength and luck are left as they are.
//  The game computes them again when the player opens camp.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> WizardrySlotSession::BuildBytes() const
{
    std::vector<Byte>  bytes = m_fileBytes;



    for (int slot = 0; slot < (int) m_edits.size(); slot++)
    {
        std::vector<Byte>  block = BuildBlock (slot);

        std::copy (block.begin(), block.end(), bytes.begin() + (size_t) slot * WizardrySaveSlot::kBlockBytes);
    }

    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::Commit
//
//  Nothing is written without a valid change. OK is disabled then, so the
//  outcome has no message.
//
////////////////////////////////////////////////////////////////////////////////

IRosterWriteTarget::Outcome WizardrySlotSession::Commit (IRosterWriteTarget & target) const
{
    IRosterWriteTarget::Outcome  outcome;



    if (!CanCommit())
    {
        return outcome;
    }

    return RosterEditSession::WriteFile (target, m_fileBytes, BuildBytes(), m_fileName);
}
