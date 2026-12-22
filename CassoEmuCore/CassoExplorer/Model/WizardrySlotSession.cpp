#include "Pch.h"

#include "CassoExplorer/Model/WizardrySlotSession.h"
#include "CassoExplorer/Model/RosterEditSession.h"
#include "Core/NumberFormat.h"
#include "FileTypes/WizardryScenario.h"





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
        problems.push_back ({ SlotField::HpMost, -1, std::format (L"Enter the most hit points from {} to {}.", W::kHpMostMin, NumberFormat::FormatInteger (W::kHpMax)) });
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
//  The attributes, the spell points of each spell level, and each group's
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

        if (isBad (now.priestSp[i], was.priestSp[i], 0, kSpellPointsMax))
        {
            ioProblems.push_back ({ SlotField::PriestPoints, i, std::format (L"Enter spell points from 0 to {}.", kSpellPointsMax) });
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

HRESULT WizardrySlotSession::Open (std::span<const Byte> fileBytes, const std::wstring & fileName)
{
    HRESULT  hr       = S_OK;
    bool     hasSlots = fileBytes.size() >= WizardrySaveSlot::kSlots * WizardrySaveSlot::kBlockBytes;



    CBREx (hasSlots, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    m_fileBytes.assign (fileBytes.begin(), fileBytes.end());
    m_fileName = fileName;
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
//  WizardrySlotSession::GetStatusChoices
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> WizardrySlotSession::GetStatusChoices (int slot) const
{
    std::vector<int>  choices;
    int               inSlot  = m_edits[(size_t) slot].start.werdna.status;



    for (int status = WizardryCharacter::kStatusOk; status < WizardryCharacter::kStatusLost; status++)
    {
        choices.push_back (status);
    }

    if (std::find (choices.begin(), choices.end(), inSlot) == choices.end())
    {
        choices.push_back (inSlot);
    }

    return choices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::SetStatus
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotSession::SetStatus (int slot, int status)
{
    if (!IsFree (slot))
    {
        m_edits[(size_t) slot].edited.werdna.status = status;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::SetNumber
//
//  An age in years is stored with the slot's weeks past the year. A group
//  with no monster has no count to edit.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotSession::SetNumber (int slot, SlotField field, int index, const std::wstring & text)
{
    SlotEdit           & target  = m_edits[(size_t) slot];
    WizardryCharacter  & c       = target.edited.werdna;
    uint64_t             value   = 0;
    int                  clamped = 0;
    auto                 key     = std::make_pair (field, index);



    if (IsFree (slot) || (field == SlotField::GroupMembers && !target.edited.HasGroup (index)))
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
        case SlotField::PriestPoints: c.priestSp[index]   = clamped; break;

        case SlotField::Age:
            c.ageWeeks = clamped * WizardryCharacter::kWeeksPerYear + target.start.werdna.ageWeeks % WizardryCharacter::kWeeksPerYear;
            break;

        case SlotField::GroupMembers:
            target.edited.groups[index].members = clamped;
            break;

        default:
            break;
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
        case SlotField::PriestPoints: return std::format (L"{}", c.priestSp[index]);
        case SlotField::GroupMembers: return std::format (L"{}", edited.groups[index].members);
        default:                      return std::wstring();
    }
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
//  A game saved before Werdna has a level looks like a free slot, with fewer
//  keys than the start. Only a slot with at least the start's keys is
//  copied.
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
//  WizardrySlotSession::DescribeSlot
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySlotSession::DescribeSlot (int slot) const
{
    const WizardrySaveSlot  & edited = m_edits[(size_t) slot].edited;



    return IsFree (slot) ? std::wstring (L"Free") : std::format (L"Level {}, {}", edited.werdna.level, edited.GetPositionText());
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotSession::GetItemsText
//
//  By number: the text for the items is on another side of the game.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySlotSession::GetItemsText (int slot) const
{
    std::wstring  text;



    for (const WizardryCharacter::Item & item : m_edits[(size_t) slot].edited.werdna.items)
    {
        text += std::format (L"{}{}{}", text.empty() ? L"Item numbers " : L", ", item.item, item.equipped ? L" (equipped)" : L"");
    }

    return text.empty() ? std::wstring (L"None") : text;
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
//  The combat fields the other games compute from the level, strength and
//  luck are left as they are, since Wizardry IV's rules for them aren't
//  known.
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
////////////////////////////////////////////////////////////////////////////////

IRosterWriteTarget::Outcome WizardrySlotSession::Commit (IRosterWriteTarget & target) const
{
    IRosterWriteTarget::Outcome  outcome;



    if (!CanCommit())
    {
        outcome.message = L"Nothing was changed.";
        return outcome;
    }

    return RosterEditSession::WriteFile (target, m_fileBytes, BuildBytes(), m_fileName);
}
