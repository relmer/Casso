#include "Pch.h"

#include "CassoExplorer/Model/UltimaEditSession.h"
#include "CassoExplorer/Model/EditSessionTools.h"
#include "Machines/Apple2/Common/IUltimaGameTables.h"
#include "Machines/Apple2/Common/Ultima3Save.h"
#include "Machines/Apple2/Common/Ultima4Save.h"
#include "Machines/Apple2/Common/Ultima5Save.h"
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
//  UltimaEditSession::GetChoices
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::pair<int, std::wstring>> UltimaEditSession::GetChoices (size_t entry, const UltimaField & field) const
{
    const UltimaFieldEdit                      * edit     = m_edits[entry].Find (field.id, field.index);
    bool                                         isWeapon = field.id == UltimaField::Id::EquippedWeapon;
    std::vector<int>                             items;
    std::vector<std::pair<int, std::wstring>>    choices;



    if (edit == nullptr)
    {
        return choices;
    }

    if (field.id == UltimaField::Id::Status)
    {
        for (wchar_t status : m_edits[entry].GetStatusChoices())
        {
            choices.emplace_back (status, GetStatusName (status));
        }

        return choices;
    }

    for (int item = (int) field.least; item <= (int) field.most; item++)
    {
        items.push_back (item);
    }

    if (!std::ranges::contains (items, (int) edit->original))
    {
        items.push_back ((int) edit->original);
    }

    for (int item : items)
    {
        choices.emplace_back (item, isWeapon ? UltimaRules::GetWeaponName (m_save.GetGame(), item) : UltimaRules::GetArmorName (m_save.GetGame(), item));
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



    return UltimaSavedGame::GetDisplayName (edit == nullptr ? m_entries[entry].name : edit->editedText);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::GetLevel
//
//  For the experience as edited. Empty in a game whose rule isn't known.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> UltimaEditSession::GetLevel (size_t entry) const
{
    const UltimaFieldEdit  * edit = m_edits[entry].Find (UltimaField::Id::Experience);



    return edit == nullptr ? std::nullopt : UltimaRules::GetLevel (m_save.GetGame(), edit->edited);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSession::SetName
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEditSession::SetName (size_t entry, const std::wstring & name)
{
    UltimaFieldEdit  * edit = m_edits[entry].Find (UltimaField::Id::Name);



    if (edit == nullptr)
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

    edit->isUnreadable = !EditSessionTools::TryParseNumber (text, value);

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



    if (letter == nullptr || letter->edited == status)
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



    if (edit == nullptr || edit->edited == item)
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
    if (field.id == UltimaField::Id::Status)
    {
        SetStatus (entry, (wchar_t) value);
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
//  UltimaEditSession::UndoChanges
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEditSession::UndoChanges (size_t entry)
{
    m_edits[entry].UndoChanges();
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
    bool  isPartyChanged = m_save.HasParty() && !m_edits.empty() && m_edits.front().IsChanged();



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
    bool  isChanged = std::ranges::any_of (m_edits, &UltimaEntryEdit::IsChanged);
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
    HRESULT  hr = S_OK;



    outSectors = m_save.GetSectors();

    for (const UltimaEntryEdit & edit : m_edits)
    {
        hr = edit.WriteTo (outSectors);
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





