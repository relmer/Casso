#include "Pch.h"

#include "CassoExplorer/Model/UltimaEditSession.h"
#include "CassoExplorer/Model/EditSessionTools.h"
#include "FileTypes/TitleCase.h"
#include "Machines/Apple2/Common/IUltimaGameTables.h"
#include "Machines/Apple2/Common/Ultima3Save.h"
#include "Machines/Apple2/Common/Ultima4Save.h"
#include "Machines/Apple2/Common/Ultima5Items.h"
#include "Machines/Apple2/Common/Ultima5Save.h"
#include "Machines/Apple2/Common/UltimaParty.h"
#include "Machines/Apple2/Common/UltimaPlaces.h"
#include "Machines/Apple2/Common/UltimaRules.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::Open
//
//  Fails for a disk with no Ultima saved game, and the session then has no
//  entries.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UltimaEditSession::Open (std::span<const Byte> sectors, const std::wstring & imageName)
{
    HRESULT  hr = S_OK;



    m_imageName = imageName;
    m_entries.clear();
    m_edits.clear();
    m_members.clear();

    hr = m_save.Open (sectors);
    CHR (hr);

    if (m_save.HasParty())
    {
        m_entries.push_back  ({ Entry::Kind::Party });
        m_edits.emplace_back (m_save, m_tables.GetFields (m_save.GetGame()));
    }

    for (size_t member : m_save.GetMembers())
    {
        AddCharacter (m_save.GetCharacters()[member]);
    }

    for (const UltimaSavedGame::Character & character : m_save.GetCharacters())
    {
        if (!character.isInParty)
        {
            AddCharacter (character);
        }
    }

    m_members = GetFirstMembers();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::AddCharacter
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEditSession::AddCharacter (const UltimaSavedGame::Character & character)
{
    Entry::Kind  kind = character.isInParty ? Entry::Kind::Member : Entry::Kind::Other;



    m_entries.push_back  ({ kind, character.name, character.slot, character.raceName, character.className, character.sexName });
    m_edits.emplace_back (m_save, character, m_tables.GetFields (m_save.GetGame()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::GetStatusName
//
//  The words of the game's preview. Empty for a game whose characters have no
//  status.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaEditSession::GetStatusName (wchar_t status) const
{
    switch (m_save.GetGame())
    {
        case Game::Ultima3: return Ultima3Save::GetStatusName (status);
        case Game::Ultima4: return Ultima4Save::GetStatusName (status);
        case Game::Ultima5: return Ultima5Save::GetStatusName (status);
        default:            return {};
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::GetChoiceName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaEditSession::GetChoiceName (const UltimaField & field, int value) const
{
    switch (field.id)
    {
        case UltimaField::Id::Status:         return GetStatusName ((wchar_t) value);
        case UltimaField::Id::EquippedWeapon: return UltimaRules::GetWeaponName (m_save.GetGame(), value);
        case UltimaField::Id::EquippedArmor:  return UltimaRules::GetArmorName (m_save.GetGame(), value);
        case UltimaField::Id::Equipment:      return Ultima5Items::GetEquipmentName (value);
        case UltimaField::Id::ReadiedSpell:   return UltimaRules::GetSpellName (m_save.GetGame(), value);
        case UltimaField::Id::QuestItem:      return Ultima4Save::GetStateName (Ultima4Save::GetQuestItemState (field.index, value));
        default:                              return {};
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::GetChoices
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::pair<int, std::wstring>> UltimaEditSession::GetChoices (size_t entry, const UltimaField & field) const
{
    using State = Ultima4Save::State;



    const UltimaFieldEdit                      * edit = m_edits[entry].Find (field.id, field.index);
    std::vector<int>                             values;
    std::vector<std::pair<int, std::wstring>>    choices;



    if (edit == nullptr)
    {
        return choices;
    }

    if (field.id == UltimaField::Id::Status)
    {
        std::ranges::copy (m_edits[entry].GetStatusChoices(), std::back_inserter (values));
    }
    else if (field.id == UltimaField::Id::QuestItem)
    {
        for (State state : { State::None, State::InParty, State::Used })
        {
            values.push_back (Ultima4Save::GetQuestItemValue (field.index, state));
        }
    }
    else if (field.id == UltimaField::Id::Equipment)
    {
        values = Ultima5Items::GetEquipmentChoices (field.index);
    }
    else
    {
        values.resize ((size_t) (field.most - field.least + 1));
        std::iota (values.begin(), values.end(), (int) field.least);
    }

    if (!std::ranges::contains (values, (int) edit->original))
    {
        values.push_back ((int) edit->original);
    }

    for (int value : values)
    {
        choices.emplace_back (value, GetChoiceName (field, value));
    }

    return choices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::GetNumberText
//
//  Empty for a field that can't be edited.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaEditSession::GetNumberText (size_t entry, UltimaField::Id id, int index) const
{
    const UltimaFieldEdit  * edit = m_edits[entry].Find (id, index);



    return edit == nullptr ? std::wstring() : edit->GetNumberText();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::GetName
//
//  As edited, or as on the disk in a game with no edit for it.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaEditSession::GetName (size_t entry) const
{
    const UltimaFieldEdit  * edit = m_edits[entry].Find (UltimaField::Id::Name);



    return TitleCase::FromCapitals (edit == nullptr ? m_entries[entry].name : edit->editedText);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::GetLevel
//
//  In the 1981 Ultima, for the time, in Ultima IV, the hundreds of the most
//  hit points, and in Ultima V, the level on the disk. In the other games,
//  for the experience as edited, and empty in one whose rule isn't known.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> UltimaEditSession::GetLevel (size_t entry) const
{
    constexpr int64_t        kHitsPerLevel = 100;
    bool                     isByTime      = m_save.GetGame() == Game::Ultima1981;
    const UltimaFieldEdit  * experience    = m_edits[entry].Find (isByTime ? UltimaField::Id::Time : UltimaField::Id::Experience);
    const UltimaFieldEdit  * hitPoints     = m_edits[entry].Find (UltimaField::Id::HitPointsMost);
    const UltimaFieldEdit  * level         = m_edits[entry].Find (UltimaField::Id::Level);



    if (m_save.GetGame() == Game::Ultima4 && hitPoints != nullptr)
    {
        return (int) (hitPoints->edited / kHitsPerLevel);
    }

    if (level != nullptr)
    {
        return (int) level->edited;
    }

    return experience == nullptr ? std::nullopt : UltimaRules::GetLevel (m_save.GetGame(), experience->edited);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::GetLocationText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaEditSession::GetLocationText (size_t entry) const
{
    const UltimaEntryEdit  & edit   = m_edits[entry];
    auto                     getInt = [&edit] (UltimaField::Id id) { const UltimaFieldEdit * found = edit.Find (id); return found == nullptr ? 0 : (int) found->edited; };



    if (edit.Find (UltimaField::Id::Column) == nullptr || edit.Find (UltimaField::Id::Row) == nullptr)
    {
        return {};
    }

    if (HasParty() && GetFirstMembers().empty())
    {
        return s_kNoParty;
    }

    return UltimaPlaces::GetLocationText (m_save.GetGame(), getInt (UltimaField::Id::Map), getInt (UltimaField::Id::Column), getInt (UltimaField::Id::Row));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::GetTransportText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaEditSession::GetTransportText (size_t entry) const
{
    const UltimaFieldEdit  * transport = m_edits[entry].Find (UltimaField::Id::Transport);



    return transport == nullptr ? std::wstring() : UltimaPlaces::GetTransportName (m_save.GetGame(), (int) transport->edited);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::GetMembersText
//
//  As their names are edited.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaEditSession::GetMembersText() const
{
    std::wstring  text;



    for (size_t member : m_members)
    {
        text += (text.empty() ? L"" : L", ") + GetName (member);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::GetFirstMembers
//
//  As on the disk. The entries of the members are after the party's.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<size_t> UltimaEditSession::GetFirstMembers() const
{
    std::vector<size_t>  members (m_save.GetMembers().size());



    std::iota (members.begin(), members.end(), (size_t) 1);

    return members;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::SetMembers
//
//  In Ultima IV, a companion who hasn't joined can't be edited, so one who is
//  no longer added to the party has no edits.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEditSession::SetMembers (std::vector<size_t> members)
{
    std::vector<size_t>  first = GetFirstMembers();



    m_members = std::move (members);

    for (size_t i = 0; i < m_entries.size(); i++)
    {
        bool  isMember = std::ranges::contains (m_members, i);
        bool  isLocked = GetGame() == Game::Ultima4 && !isMember && !std::ranges::contains (first, i);

        if (m_entries[i].kind == Entry::Kind::Party)
        {
            continue;
        }

        if (isLocked)
        {
            m_edits[i].UndoChanges();
        }

        m_entries[i].kind = isMember ? Entry::Kind::Member : Entry::Kind::Other;
        m_edits[i].SetLocked (isLocked);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::GetAddMemberProblem
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaEditSession::GetAddMemberProblem (size_t entry) const
{
    std::wstring  problem;



    if (!HasParty() || m_entries[entry].kind != Entry::Kind::Other)
    {
        problem = L"The character is in the party.";
    }
    else if (!m_save.CanChangeMembers())
    {
        problem = s_kDamagedMember;
    }
    else if (GetFirstMembers().empty())
    {
        problem = s_kNoParty;
    }
    else if (CountMembers() >= UltimaParty::GetMostMembers (GetGame()))
    {
        problem = L"The party is full.";
    }

    return problem;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::GetRemoveMemberProblem
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaEditSession::GetRemoveMemberProblem (size_t entry) const
{
    std::wstring  problem;



    if (m_entries[entry].kind != Entry::Kind::Member)
    {
        problem = L"The character isn't in the party.";
    }
    else if (!m_save.CanChangeMembers())
    {
        problem = s_kDamagedMember;
    }
    else if (UltimaParty::IsFirstPermanent (GetGame()) && entry == m_members.front())
    {
        problem = L"The first character can't leave the party.";
    }
    else if (CountMembers() == 1)
    {
        problem = L"The party needs at least one member.";
    }

    return problem;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::AddMember
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEditSession::AddMember (size_t entry)
{
    bool                 canAdd  = GetAddMemberProblem (entry).empty();
    std::vector<size_t>  members = m_members;



    if (canAdd)
    {
        members.push_back (entry);
        SetMembers (std::move (members));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::RemoveMember
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEditSession::RemoveMember (size_t entry)
{
    bool                 canRemove = GetRemoveMemberProblem (entry).empty();
    std::vector<size_t>  members   = m_members;



    if (canRemove)
    {
        std::erase (members, entry);
        SetMembers (std::move (members));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::IsAtSafePlace
//
//  True also for an entry with no place, or a game with no safe one.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaEditSession::IsAtSafePlace (size_t entry, bool isEdited) const
{
    bool  isAt = true;



    for (const UltimaParty::PlaceValue & place : UltimaParty::GetSafePlace (GetGame()))
    {
        const UltimaFieldEdit  * edit = m_edits[entry].Find (place.id, place.index);

        isAt = isAt && (edit == nullptr || (isEdited ? edit->edited : edit->original) == place.value);
    }

    return isAt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::CanMoveToSafePlace
//
//  By the place on the disk.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaEditSession::CanMoveToSafePlace (size_t entry) const
{
    bool  hasNoParty = HasParty() && GetFirstMembers().empty();



    return !hasNoParty && !IsAtSafePlace (entry, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::MoveToSafePlace
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEditSession::MoveToSafePlace (size_t entry)
{
    for (const UltimaParty::PlaceValue & place : UltimaParty::GetSafePlace (GetGame()))
    {
        SetValue (entry, place.id, place.index, place.value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::GetSafePlaceNote
//
//  A vehicle in use isn't on the map, and the game has no record of it after
//  the move.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaEditSession::GetSafePlaceNote (size_t entry) const
{
    const UltimaFieldEdit  * transport = m_edits[entry].Find (UltimaField::Id::Transport);
    std::wstring             name      = transport == nullptr ? std::wstring() : UltimaPlaces::GetTransportName (GetGame(), (int) transport->original);
    std::wstring             note;



    if (!CanMoveToSafePlace (entry) || !IsAtSafePlace (entry, true))
    {
        return note;
    }

    note = HasParty() ? L"The party will be outside Lord British's castle, on foot." : L"The character will be at the starting place of a new game, on foot.";

    if (transport != nullptr && transport->original != transport->edited && !name.empty() && !iswdigit (name.back()))
    {
        name[0]  = (wchar_t) towlower (name[0]);
        note    += std::format (L" The {} is lost.", name);
    }

    return note;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::GetLevelStart
//
//  The values as edited.
//
////////////////////////////////////////////////////////////////////////////////

UltimaLevelPlanner::Start UltimaEditSession::GetLevelStart (size_t entry) const
{
    const UltimaEntryEdit      & edit  = m_edits[entry];
    UltimaLevelPlanner::Start    start;
    auto                         get   = [&edit] (UltimaField::Id id) { const UltimaFieldEdit * found = edit.Find (id); return found == nullptr ? 0 : found->edited; };



    start.game          = GetGame();
    start.experience    = get (UltimaField::Id::Experience);
    start.level         = GetLevel (entry).value_or (1);
    start.hitPointsMost = get (UltimaField::Id::HitPointsMost);
    start.characterClass = edit.GetCharacterClass();

    for (int i = 0; edit.Find (UltimaField::Id::Attribute, i) != nullptr; i++)
    {
        const UltimaFieldEdit  * attribute = edit.Find (UltimaField::Id::Attribute, i);

        start.attributes.push_back     ((int) attribute->edited);
        start.mostAttributes.push_back ((int) edit.GetMost (attribute->field));
    }

    return start;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::SetValue
//
//  A number that replaces the field's text, whether it was a number or not.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEditSession::SetValue (size_t entry, UltimaField::Id id, int index, int64_t value)
{
    UltimaFieldEdit  * edit = m_edits[entry].Find (id, index);



    if (edit != nullptr)
    {
        edit->edited       = value;
        edit->isUnreadable = false;
        edit->editedText   = edit->originalText;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::GetAttributeName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaEditSession::GetAttributeName (size_t entry, int attribute) const
{
    const UltimaFieldEdit  * edit = m_edits[entry].Find (UltimaField::Id::Attribute, attribute);



    return edit == nullptr ? std::wstring() : std::wstring (edit->field.label);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::ApplyLevelPlan
//
//  As the game does it, a level gained in Ultima IV and V also returns all of
//  the hit points and sets the status to Good, and in Ultima V, returns all
//  of the magic points. A dead character stays dead.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEditSession::ApplyLevelPlan (size_t entry, const UltimaLevelPlan & plan)
{
    using Id = UltimaField::Id;



    UltimaEntryEdit  & edit     = m_edits[entry];
    UltimaFieldEdit  * left     = edit.Find (Id::HitPointsLeft);
    UltimaFieldEdit  * magic    = edit.Find (Id::MagicPoints);
    UltimaFieldEdit  * most     = edit.Find (Id::HitPointsMost);
    bool               isLess   = most != nullptr && plan.hitPointsMost < most->edited;
    bool               isHealed = plan.isRaised && UltimaLevelPlanner::HasAttributeGains (GetGame()) && !edit.IsDead();



    if (edit.IsLocked())
    {
        return;
    }

    SetValue (entry, Id::Experience,    0, plan.experience);
    SetValue (entry, Id::Level,         0, plan.level);
    SetValue (entry, Id::HitPointsMost, 0, plan.hitPointsMost);

    for (size_t i = 0; i < plan.attributes.size(); i++)
    {
        if (plan.changes[i] != 0)
        {
            SetValue (entry, Id::Attribute, (int) i, plan.attributes[i]);
        }
    }

    if (isHealed)
    {
        SetStatus (entry, L'G');
        SetValue  (entry, Id::HitPointsLeft, 0, plan.hitPointsMost);
    }
    else if (isLess && left != nullptr && !left->isUnreadable)
    {
        left->edited = (std::min) (left->edited, plan.hitPointsMost);
    }

    if (isHealed && GetGame() == Game::Ultima5 && magic != nullptr)
    {
        SetValue (entry, Id::MagicPoints, 0, edit.GetMost (magic->field));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::GetVehiclesText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaEditSession::GetVehiclesText (size_t entry) const
{
    std::wstring  text;
    bool          hasVehicles = false;



    for (const UltimaField & field : m_edits[entry].GetFields())
    {
        int64_t  count = field.id == UltimaField::Id::Vehicle ? m_edits[entry].Find (field.id, field.index)->edited : 0;



        hasVehicles = hasVehicles || field.id == UltimaField::Id::Vehicle;

        if (count != 0)
        {
            text += std::format (L"{}{} ({})", text.empty() ? L"" : L", ", field.label, count);
        }
    }

    return text.empty() && hasVehicles ? L"None" : text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::GetWarnings
//
//  The party's size is in Ultima IV's only. The first character's level is
//  the most members the game lets join.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> UltimaEditSession::GetWarnings (size_t entry) const
{
    std::vector<std::wstring>  warnings = m_edits[entry].GetWarnings();
    bool                       isParty  = m_entries[entry].kind == Entry::Kind::Party;



    if (isParty && m_save.GetGame() == Game::Ultima4 && !m_members.empty() && CountMembers() > GetLevel (m_members.front()).value_or (CountMembers()))
    {
        warnings.push_back (L"In the game, a party can't have more members than the first character's level.");
    }

    return warnings;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::SetName
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEditSession::SetName (size_t entry, const std::wstring & name)
{
    UltimaFieldEdit  * edit = m_edits[entry].Find (UltimaField::Id::Name);



    if (edit == nullptr || m_edits[entry].IsLocked())
    {
        return;
    }

    edit->editedText = name;

    if (std::ranges::none_of (edit->originalText, iswlower))
    {
        std::ranges::transform (edit->editedText, edit->editedText.begin(), [] (wchar_t c) { return (wchar_t) towupper (c); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::SetNumber
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEditSession::SetNumber (size_t entry, const UltimaField & field, const std::wstring & text)
{
    constexpr uint64_t   kMost      = (uint64_t) std::numeric_limits<int64_t>::max();
    UltimaFieldEdit    * edit       = m_edits[entry].Find (field.id, field.index);
    bool                 isReadOnly = m_edits[entry].IsReadOnly (field);
    uint64_t             value      = 0;



    if (edit == nullptr || isReadOnly || UltimaFields::IsText (edit->field.encoding))
    {
        return;
    }

    edit->isUnreadable = !EditSessionTools::TryParseNumber (text, value) || (value == 0 && field.id == UltimaField::Id::Virtue);

    edit->editedText   = edit->isUnreadable ? text : std::wstring();

    if (!edit->isUnreadable)
    {
        edit->edited    = (int64_t) (std::min) (value, kMost);
        edit->wasRaised = edit->wasRaised || edit->edited != 0;
    }

    edit->isEquipCount = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::SetStatus
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEditSession::SetStatus (size_t entry, wchar_t status)
{
    UltimaEntryEdit  & edit    = m_edits[entry];
    UltimaFieldEdit  * letter  = edit.Find (UltimaField::Id::Status);
    UltimaFieldEdit  * left    = edit.Find (UltimaField::Id::HitPointsLeft);
    bool               wasDead = edit.IsDead();



    if (letter == nullptr || letter->edited == status || edit.IsLocked())
    {
        return;
    }

    letter->edited = status;

    if (left == nullptr)
    {
        return;
    }

    if (edit.IsDead())
    {
        left->edited       = 0;
        left->isUnreadable = false;
        left->editedText.clear();
    }
    else if (wasDead && left->edited == 0)
    {
        left->edited = 1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::SetEquipped
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEditSession::SetEquipped (size_t entry, const UltimaField & field, int item)
{
    UltimaFieldEdit  * edit    = m_edits[entry].Find (field.id, field.index);
    UltimaField::Id    countId = field.id == UltimaField::Id::EquippedWeapon ? UltimaField::Id::Weapon : UltimaField::Id::Armor;
    UltimaFieldEdit  * before  = nullptr;
    UltimaFieldEdit  * after   = nullptr;



    if (edit == nullptr || edit->edited == item || m_edits[entry].IsLocked())
    {
        return;
    }

    before       = m_edits[entry].Find (countId, (int) edit->edited);
    after        = m_edits[entry].Find (countId, item);
    edit->edited = item;

    if (!UltimaRules::IsEquippedCounted (m_save.GetGame()))
    {
        return;
    }

    if (before != nullptr && before->isEquipCount)
    {
        before->edited       = 0;
        before->isEquipCount = false;
    }

    if (after != nullptr && after->edited == 0 && !after->isUnreadable && item != edit->original)
    {
        after->edited       = 1;
        after->isEquipCount = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::SetChoice
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEditSession::SetChoice (size_t entry, const UltimaField & field, int value)
{
    UltimaFieldEdit  * edit = m_edits[entry].Find (field.id, field.index);



    if (field.id == UltimaField::Id::Status)
    {
        SetStatus (entry, (wchar_t) value);
    }
    else if ((field.id == UltimaField::Id::QuestItem || field.id == UltimaField::Id::Equipment || field.id == UltimaField::Id::ReadiedSpell) && edit != nullptr)
    {
        edit->edited = value;
    }
    else
    {
        SetEquipped (entry, field, value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::RemoveEmptyEquipment
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEditSession::RemoveEmptyEquipment (size_t entry, const UltimaField & count)
{
    bool                     isWeapon = count.id == UltimaField::Id::Weapon;
    bool                     isArmor  = count.id == UltimaField::Id::Armor;
    const UltimaFieldEdit  * edit     = m_edits[entry].Find (count.id, count.index);
    UltimaFieldEdit        * equipped = m_edits[entry].Find (isWeapon ? UltimaField::Id::EquippedWeapon : UltimaField::Id::EquippedArmor);



    if ((!isWeapon && !isArmor) || edit == nullptr || equipped == nullptr || !UltimaRules::IsEquippedCounted (m_save.GetGame()))
    {
        return;
    }

    if (equipped->edited == count.index && edit->edited == 0 && !edit->isUnreadable && edit->HasNewValue())
    {
        equipped->edited = 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::SetFlag
//
//  A flag that is a whole byte can be set by any number but 0, and setting it
//  again returns to the number on the disk.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEditSession::SetFlag (size_t entry, const UltimaField & field, bool isSet)
{
    UltimaFieldEdit  * edit = m_edits[entry].Find (field.id, field.index);



    if (edit == nullptr)
    {
        return;
    }

    if (!isSet)
    {
        edit->edited = 0;
    }
    else
    {
        edit->edited = edit->original != 0 ? edit->original : 1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::SetAvatar
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEditSession::SetAvatar (size_t entry, const UltimaField & virtue, bool isAvatar)
{
    UltimaFieldEdit  * edit = m_edits[entry].Find (virtue.id, virtue.index);
    int64_t            most = virtue.most;



    if (edit == nullptr)
    {
        return;
    }

    edit->isUnreadable = false;
    edit->editedText.clear();

    if (isAvatar)
    {
        edit->edited = 0;
    }
    else
    {
        edit->edited = edit->original != 0 ? edit->original : most;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::UndoChanges
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEditSession::UndoChanges (size_t entry)
{
    m_edits[entry].UndoChanges();

    if (m_entries[entry].kind == Entry::Kind::Party)
    {
        SetMembers (GetFirstMembers());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::IsChanged
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaEditSession::IsChanged (size_t entry) const
{
    bool  isParty = m_entries[entry].kind == Entry::Kind::Party;



    return m_edits[entry].IsChanged() || (isParty && m_members != GetFirstMembers());
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::CountChanged
//
////////////////////////////////////////////////////////////////////////////////

int UltimaEditSession::CountChanged() const
{
    int  count = 0;



    for (size_t i = 0; i < m_entries.size(); i++)
    {
        bool  isCharacter = m_entries[i].kind != Entry::Kind::Party;

        if (isCharacter && m_edits[i].IsChanged())
        {
            count++;
        }
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::GetDiscardQuestion
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaEditSession::GetDiscardQuestion() const
{
    int   count          = CountChanged();
    bool  isPartyChanged = m_save.HasParty() && !m_edits.empty() && IsChanged (0);



    if (!isPartyChanged)
    {
        return EditSessionTools::GetDiscardQuestion (count, L"character");
    }

    if (count == 0)
    {
        return L"Discard changes to the party?";
    }

    return std::format (L"Discard changes to the party and {} character{}?", count, count == 1 ? L"" : L"s");
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::CanCommit
//
//  Something changed, and every value is valid.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaEditSession::CanCommit() const
{
    bool  isChanged = m_members != GetFirstMembers() || std::ranges::any_of (m_edits, &UltimaEntryEdit::IsChanged);
    bool  isValid   = std::ranges::all_of (m_edits, [] (const UltimaEntryEdit & edit) { return edit.Validate().empty(); });



    return isChanged && isValid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::BuildSectors
//
//  `outSectors` is empty after a failure.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UltimaEditSession::BuildSectors (std::vector<Byte> & outSectors) const
{
    HRESULT           hr = S_OK;
    std::vector<int>  slots;



    outSectors = m_save.GetSectors();

    for (const UltimaEntryEdit & edit : m_edits)
    {
        hr = edit.WriteTo (outSectors);
        CHR (hr);
    }

    if (m_members != GetFirstMembers())
    {
        std::ranges::transform (m_members, std::back_inserter (slots), [this] (size_t member) { return m_entries[member].slot; });

        hr = UltimaParty::SetMembers (m_save, slots, outSectors);
        CHR (hr);
    }

Error:
    if (FAILED (hr))
    {
        outSectors.clear();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::Commit
//
//  Without a valid change, nothing is written, and the outcome has no message.
//
////////////////////////////////////////////////////////////////////////////////

IRosterWriteTarget::Outcome UltimaEditSession::Commit (IRosterWriteTarget & target) const
{
    HRESULT                      hr        = S_OK;
    bool                         canCommit = CanCommit();
    IRosterWriteTarget::Outcome  outcome;
    std::vector<Byte>            sectors;



    CBR (canCommit);

    outcome.message = L"The disk wasn't changed.";

    hr = BuildSectors (sectors);
    CHR (hr);

    outcome = EditSessionTools::WriteFile (target, m_save.GetSectors(), sectors, m_imageName);

Error:
    return outcome;
}
