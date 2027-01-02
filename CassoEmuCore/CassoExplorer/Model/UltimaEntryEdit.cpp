#include "Pch.h"

#include "CassoExplorer/Model/UltimaEntryEdit.h"
#include "Core/NumberFormat.h"
#include "Machines/Apple2/Common/Ultima1981Save.h"
#include "Machines/Apple2/Common/Ultima4Save.h"
#include "Machines/Apple2/Common/Ultima5Items.h"
#include "Machines/Apple2/Common/Ultima5Save.h"
#include "Machines/Apple2/Common/UltimaRules.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::UltimaEntryEdit
//
//  The party.
//
////////////////////////////////////////////////////////////////////////////////

UltimaEntryEdit::UltimaEntryEdit (const UltimaSavedGame & save, std::span<const UltimaField> table) :
    m_game   (save.GetGame()),
    m_places (save.GetPartyPlaces().begin(), save.GetPartyPlaces().end())
{
    ReadFields (save, table, UltimaField::Scope::Party);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::UltimaEntryEdit
//
//  A character.
//
////////////////////////////////////////////////////////////////////////////////

UltimaEntryEdit::UltimaEntryEdit (const UltimaSavedGame & save, const UltimaSavedGame::Character & character, std::span<const UltimaField> table) :
    m_game           (save.GetGame()),
    m_race           (character.race),
    m_characterClass (character.characterClass),
    m_isLocked       (save.GetGame() == Game::Ultima4 && !character.isInParty),
    m_places         (character.places)
{
    std::vector<UltimaField>  fields (table.begin(), table.end());



    if (m_game == Game::Ultima5)
    {
        PlaceEquipment (save, fields);
    }

    ReadFields (save, fields, UltimaField::Scope::Character);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::ReadFields
//
//  A number that isn't valid in its encoding is edited as the number the
//  preview displays for it. A gem that isn't in the save has a count of 0.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEntryEdit::ReadFields (const UltimaSavedGame & save, std::span<const UltimaField> table, UltimaField::Scope scope)
{
    HRESULT            hr         = S_OK;
    std::vector<Byte>  record     = UltimaSavedGame::ReadBytes (save.GetSectors(), m_places);
    bool               canAddGems = m_game == Game::Ultima1981 && Ultima1981Save::CanAddGems (save.GetSectors());



    for (const UltimaField & field : table)
    {
        UltimaFieldEdit  edit;
        bool             isAddable = canAddGems && field.id == UltimaField::Id::Gem;

        if (field.scope != scope || !field.isConfirmed || (!IsOnDisk (field) && !isAddable))
        {
            continue;
        }

        edit.field = field;

        if (UltimaFields::IsText (field.encoding))
        {
            hr = UltimaFields::ReadText (record, field, edit.originalText);
        }
        else
        {
            hr = UltimaFields::Read (record, field, edit.original);
        }

        IGNORE_RETURN_VALUE (hr, S_OK);

        edit.edited     = edit.original;
        edit.editedText = edit.originalText;

        m_edits.push_back (std::move (edit));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::PlaceEquipment
//
//  The game stores a character's equipment in any order, so each equipment
//  field gets the offset of the slot with an item for its place.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEntryEdit::PlaceEquipment (const UltimaSavedGame & save, std::vector<UltimaField> & ioFields) const
{
    constexpr size_t                             kFirst = Ultima5Save::kNameBytes + Ultima5Save::kRecordBytes;
    std::vector<Byte>                            record = UltimaSavedGame::ReadBytes (save.GetSectors(), m_places);
    std::array<size_t, Ultima5Items::kPlaces>    slots;



    if (record.size() < kFirst + Ultima5Save::kSlots)
    {
        return;
    }

    slots = Ultima5Items::GetSlots (std::span (record).subspan (kFirst, Ultima5Save::kSlots));

    for (UltimaField & field : ioFields)
    {
        if (field.id == UltimaField::Id::Equipment)
        {
            field.offset = kFirst + slots[(size_t) field.index];
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::IsOnDisk
//
//  Whether every byte of the field has a place in the disk's sectors.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaEntryEdit::IsOnDisk (const UltimaField & field) const
{
    size_t  bytes = UltimaFields::GetByteCount (field);



    if (field.offset > m_places.size() || m_places.size() - field.offset < bytes)
    {
        return false;
    }

    return std::ranges::none_of (std::span (m_places).subspan (field.offset, bytes), [] (size_t place) { return place == UltimaFields::kNoPlace; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::HasNewGems
//
//  Whether a gem that isn't in the save has a count.
//
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaEntryEdit::HasNewGems() const
{
    return std::ranges::any_of (m_edits, [this] (const UltimaFieldEdit & edit) { return edit.HasNewValue() && !IsOnDisk (edit.field); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::GetFields
//
////////////////////////////////////////////////////////////////////////////////

std::vector<UltimaField> UltimaEntryEdit::GetFields() const
{
    std::vector<UltimaField>  fields;



    for (const UltimaFieldEdit & edit : m_edits)
    {
        fields.push_back (edit.field);
    }

    return fields;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::Find
//
//  Null for a field that can't be edited.
//
////////////////////////////////////////////////////////////////////////////////

const UltimaFieldEdit * UltimaEntryEdit::Find (UltimaField::Id id, int index) const
{
    auto  found = std::ranges::find_if (m_edits, [id, index] (const UltimaFieldEdit & edit) { return edit.field.id == id && edit.field.index == index; });



    return found == m_edits.end() ? nullptr : &*found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::Find
//
////////////////////////////////////////////////////////////////////////////////

UltimaFieldEdit * UltimaEntryEdit::Find (UltimaField::Id id, int index)
{
    return const_cast<UltimaFieldEdit *> (std::as_const (*this).Find (id, index));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::IsChanged
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaEntryEdit::IsChanged() const
{
    return std::ranges::any_of (m_edits, &UltimaFieldEdit::IsChanged);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::IsDeadStatus
//
//  Ashes is a status in Ultima III only.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaEntryEdit::IsDeadStatus (int64_t letter) const
{
    return letter == L'D' || (letter == L'A' && m_game == Game::Ultima3);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::IsDead
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaEntryEdit::IsDead() const
{
    const UltimaFieldEdit  * status = Find (UltimaField::Id::Status);



    return status != nullptr && IsDeadStatus (status->edited);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::IsReadOnly
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaEntryEdit::IsReadOnly (const UltimaField & field) const
{
    using Id = UltimaField::Id;



    bool  isLeft  = field.id == Id::HitPointsLeft && IsDead();
    bool  isMagic = field.id == Id::MagicPoints && !UltimaRules::HasMagic (m_game, m_characterClass);
    bool  isMost  = field.id == Id::HitPointsMost && m_game == Game::Ultima4;
    bool  isPlace = field.id == Id::Map || field.id == Id::Column || field.id == Id::Row || field.id == Id::Transport;



    return m_isLocked || isLeft || isMost || isMagic || isPlace || field.id == Id::Vehicle || field.id == Id::Time;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::GetStatusLetters
//
////////////////////////////////////////////////////////////////////////////////

std::wstring_view UltimaEntryEdit::GetStatusLetters (Game game)
{
    switch (game)
    {
        case Game::Ultima3:
            return L"GPDA";

        case Game::Ultima4:
            return L"GPSD";

        case Game::Ultima5:
            return L"GPSDC";

        default:
            return {};
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::GetStatusChoices
//
////////////////////////////////////////////////////////////////////////////////

std::vector<wchar_t> UltimaEntryEdit::GetStatusChoices() const
{
    const UltimaFieldEdit  * status  = Find (UltimaField::Id::Status);
    std::wstring_view        letters = GetStatusLetters (m_game);
    std::vector<wchar_t>     choices;



    if (status == nullptr)
    {
        return choices;
    }

    choices.assign (letters.begin(), letters.end());

    if (!letters.contains ((wchar_t) status->original))
    {
        choices.push_back ((wchar_t) status->original);
    }

    return choices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::GetEdited
//
//  0 for a field that can't be edited.
//
////////////////////////////////////////////////////////////////////////////////

int64_t UltimaEntryEdit::GetEdited (UltimaField::Id id, int index) const
{
    const UltimaFieldEdit  * edit = Find (id, index);



    return edit == nullptr ? 0 : edit->edited;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::GetMostMagic
//
//  For the attributes as they are edited. No limit when there is no
//  intelligence in the game's table.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> UltimaEntryEdit::GetMostMagic() const
{
    const UltimaFieldEdit  * intelligence = Find (UltimaField::Id::Attribute, UltimaRules::kIntelligence);
    int64_t                  wisdom       = GetEdited (UltimaField::Id::Attribute, UltimaRules::kWisdom);



    if (intelligence == nullptr)
    {
        return std::nullopt;
    }

    return UltimaRules::GetMostMagic (m_game, m_characterClass, (int) intelligence->edited, (int) wisdom);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::GetMost
//
//  The least of the table's most, the most the field can store, and the most
//  the game's rule allows for the character.
//
////////////////////////////////////////////////////////////////////////////////

int64_t UltimaEntryEdit::GetMost (const UltimaField & field) const
{
    std::optional<int>  rule;
    int64_t             most = field.most;



    if (UltimaFields::IsText (field.encoding))
    {
        return most;
    }

    if (field.id == UltimaField::Id::Attribute)
    {
        rule = UltimaRules::GetMostAttribute (m_game, m_race, field.index);
    }
    else if (field.id == UltimaField::Id::MagicPoints)
    {
        rule = GetMostMagic();
    }

    most = (std::min) (most, UltimaFields::GetMost (field.encoding));

    return rule.has_value() ? (std::min) (most, (int64_t) *rule) : most;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::IsNameCharacter
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaEntryEdit::IsNameCharacter (wchar_t ch)
{
    return (ch >= L'A' && ch <= L'Z') || (ch >= L'a' && ch <= L'z') || (ch >= L'0' && ch <= L'9') || ch == L' ';
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::IsNameValid
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaEntryEdit::IsNameValid (const UltimaFieldEdit & edit) const
{
    const std::wstring  & name = edit.editedText;



    return !name.empty() && (int64_t) name.size() <= GetMost (edit.field) && std::ranges::all_of (name, IsNameCharacter);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::IsValueValid
//
//  A value equal to the one on the disk is always valid, and so is a virtue
//  of 0, which is an Avatar in it.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaEntryEdit::IsValueValid (const UltimaFieldEdit & edit) const
{
    if (edit.isUnreadable)
    {
        return false;
    }

    if (!edit.HasNewValue())
    {
        return true;
    }

    if (UltimaFields::IsText (edit.field.encoding))
    {
        return IsNameValid (edit);
    }

    if (edit.field.id == UltimaField::Id::Status)
    {
        return GetStatusLetters (m_game).contains ((wchar_t) edit.edited);
    }

    if (edit.field.id == UltimaField::Id::Virtue && edit.edited == 0)
    {
        return true;
    }

    return edit.edited >= edit.field.least && edit.edited <= GetMost (edit.field);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::IsHitPointsLeftValid
//
//  In a game that also has a most. A living character needs at least 1, but
//  one with 0 on the disk is valid until an edit of the hit points or of a
//  dead status.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaEntryEdit::IsHitPointsLeftValid (const UltimaFieldEdit & left, const UltimaFieldEdit & most) const
{
    const UltimaFieldEdit  * status    = Find (UltimaField::Id::Status);
    bool                     isRevived = status != nullptr && IsDeadStatus (status->original) && !IsDead();
    bool                     isEdited  = left.HasNewValue() || isRevived;



    if (left.isUnreadable)
    {
        return false;
    }

    if (IsDead() || (!isEdited && !most.HasNewValue()))
    {
        return true;
    }

    return left.edited >= (isEdited ? 1 : 0) && left.edited <= most.edited && (!left.HasNewValue() || left.edited <= GetMost (left.field));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::IsCountMissing
//
//  Whether, after an edit of the count or of the equipped item, that item has
//  a count of 0, in a game whose count includes the equipped one.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaEntryEdit::IsCountMissing (const UltimaFieldEdit & edit) const
{
    bool                     isWeapon = edit.field.id == UltimaField::Id::Weapon;
    bool                     isArmor  = edit.field.id == UltimaField::Id::Armor;
    const UltimaFieldEdit  * equipped = Find (isWeapon ? UltimaField::Id::EquippedWeapon : UltimaField::Id::EquippedArmor);



    if ((!isWeapon && !isArmor) || equipped == nullptr || !UltimaRules::IsEquippedCounted (m_game))
    {
        return false;
    }

    return equipped->edited == edit.field.index && edit.edited == 0 && (edit.HasNewValue() || equipped->HasNewValue());
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::MakeMessage
//
//  Every message for an invalid field, except for text that isn't a number.
//  Empty for a status or an equipped item, which are chosen from a list.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaEntryEdit::MakeMessage (const UltimaField & field) const
{
    const UltimaFieldEdit  * hitPoints = Find (UltimaField::Id::HitPointsMost);
    std::wstring             least     = NumberFormat::FormatInteger (field.least);
    std::wstring             most      = NumberFormat::FormatInteger (GetMost (field));
    std::wstring             label     = field.label;



    if (!label.empty())
    {
        label[0] = (wchar_t) towlower (label[0]);
    }

    switch (field.id)
    {
        case UltimaField::Id::Name:
            return std::format (L"Use 1 to {} letters, digits, or spaces.", most);

        case UltimaField::Id::HitPointsLeft:
            if (hitPoints != nullptr)
            {
                most = NumberFormat::FormatInteger ((std::min) (hitPoints->edited, GetMost (field)));

                return std::format (L"Enter the hit points left from 1 to {}.", most);
            }

            return std::format (L"Enter hit points from {} to {}.", least, most);

        case UltimaField::Id::HitPointsMost:
            return std::format (L"Enter the maximum hit points from {} to {}.", least, most);

        case UltimaField::Id::MagicPoints:
            return std::format (L"Enter the magic points from {} to {}.", least, most);

        case UltimaField::Id::Experience:
            return std::format (L"Enter the experience from {} to {}.", least, most);

        case UltimaField::Id::Food:
            return std::format (L"Enter food from {} to {}.", least, most);

        case UltimaField::Id::Gold:
            return std::format (L"Enter {} from {} to {}.", m_game == Game::Ultima1 ? L"coin" : L"gold", least, most);

        case UltimaField::Id::Attribute:
            return std::format (L"Enter the {} from {} to {}.", label, least, most);

        case UltimaField::Id::Virtue:
            return std::format (L"Enter each virtue from {} to {}, or check Avatar.", least, most);

        case UltimaField::Id::Status:
        case UltimaField::Id::EquippedWeapon:
        case UltimaField::Id::EquippedArmor:
        case UltimaField::Id::Equipment:
        case UltimaField::Id::ReadiedSpell:
            return {};

        default:
            return std::format (L"{}: enter a count from {} to {}.", field.label, least, most);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::Validate
//
//  The hit points left aren't compared with a most that is itself invalid.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<UltimaEntryEdit::Problem> UltimaEntryEdit::Validate() const
{
    const UltimaFieldEdit  * most     = Find (UltimaField::Id::HitPointsMost);
    std::vector<Problem>     problems;



    for (const UltimaFieldEdit & edit : m_edits)
    {
        bool  isCompared = edit.field.id == UltimaField::Id::HitPointsLeft && most != nullptr && IsValueValid (*most);
        bool  isValid    = isCompared ? IsHitPointsLeftValid (edit, *most) : IsValueValid (edit);
        bool  isNumber   = !edit.isUnreadable || edit.field.id == UltimaField::Id::Virtue;

        if (!isValid)
        {
            problems.push_back ({ edit.field.id, edit.field.index, isNumber ? MakeMessage (edit.field) : L"Enter a whole number." });
        }
        else if (IsCountMissing (edit))
        {
            problems.push_back ({ edit.field.id, edit.field.index, std::format (L"{} is equipped, so its count must be at least 1.", edit.field.label) });
        }
    }

    return problems;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::AddQuestWarnings
//
//  For quest progress that the game can't produce.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEntryEdit::AddQuestWarnings (std::vector<std::wstring> & ioWarnings) const
{
    using Id   = UltimaField::Id;
    using Save = Ultima4Save;



    bool  isBellUsed   = Save::IsQuestItemUsed (Save::kBell,   GetEdited (Id::QuestItem, Save::kBell));
    bool  isBookUsed   = Save::IsQuestItemUsed (Save::kBook,   GetEdited (Id::QuestItem, Save::kBook));
    bool  isCandleUsed = Save::IsQuestItemUsed (Save::kCandle, GetEdited (Id::QuestItem, Save::kCandle));



    for (const UltimaFieldEdit & edit : m_edits)
    {
        bool  isAvatar = edit.field.id == Id::Virtue && edit.edited == 0 && !edit.isUnreadable;



        if (isAvatar && Find (Id::Rune, edit.field.index) != nullptr && GetEdited (Id::Rune, edit.field.index) == 0)
        {
            ioWarnings.push_back (std::format (L"The party is an Avatar in {} without its rune. The game can't produce this.", edit.field.label));
        }
    }

    if ((isBookUsed && !isBellUsed) || (isCandleUsed && !isBookUsed))
    {
        ioWarnings.push_back (L"The bell, book, and candle are used in that order in the game.");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::AddEquipmentWarnings
//
//  For equipment that Ultima V doesn't let the character put on. The strength
//  needs of every item are added.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEntryEdit::AddEquipmentWarnings (std::vector<std::wstring> & ioWarnings) const
{
    using Id = UltimaField::Id;



    int  left     = (int) GetEdited (Id::Equipment, Ultima5Items::kLeftHand);
    int  right    = (int) GetEdited (Id::Equipment, Ultima5Items::kRightHand);
    int  strength = (int) GetEdited (Id::Attribute, UltimaRules::kStrength);
    int  need     = 0;



    for (int place = 0; place < Ultima5Items::kPlaces; place++)
    {
        need += Ultima5Items::GetStrengthNeed ((int) GetEdited (Id::Equipment, place));
    }

    if (left != 0 && right != 0 && (Ultima5Items::NeedsBothHands (left) || Ultima5Items::NeedsBothHands (right)))
    {
        int  item = Ultima5Items::NeedsBothHands (left) ? left : right;



        ioWarnings.push_back (std::format (L"The character needs both hands to use {} in the game.", Ultima5Items::GetEquipmentName (item)));
    }

    if (need > strength)
    {
        ioWarnings.push_back (std::format (L"The character needs a strength of {} to use all of this equipment in the game.", need));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::GetWarnings
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> UltimaEntryEdit::GetWarnings() const
{
    int                        weapon   = (int) GetEdited (UltimaField::Id::EquippedWeapon, 0);
    int                        armor    = (int) GetEdited (UltimaField::Id::EquippedArmor, 0);
    int                        strength = (int) GetEdited (UltimaField::Id::Attribute, UltimaRules::kStrength);
    int                        agility  = (int) GetEdited (UltimaField::Id::Attribute, UltimaRules::kAgility);
    std::vector<std::wstring>  warnings;



    if (!UltimaRules::HasAttributeFor (m_game, weapon, agility))
    {
        warnings.push_back (std::format (L"The character needs a higher agility to use {} in the game.", UltimaRules::GetWeaponName (m_game, weapon)));
    }

    if (!UltimaRules::HasAttributeFor (m_game, armor, strength))
    {
        warnings.push_back (std::format (L"The character needs a higher strength to use {} in the game.", UltimaRules::GetArmorName (m_game, armor)));
    }

    if (!UltimaRules::CanUseWeapon (m_game, m_characterClass, weapon))
    {
        warnings.push_back (std::format (L"The character's class can't use {} in the game.", UltimaRules::GetWeaponName (m_game, weapon)));
    }

    if (!UltimaRules::CanUseArmor (m_game, m_characterClass, armor))
    {
        warnings.push_back (std::format (L"The character's class can't use {} in the game.", UltimaRules::GetArmorName (m_game, armor)));
    }

    AddQuestWarnings     (warnings);
    AddEquipmentWarnings (warnings);

    return warnings;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::UndoChanges
//
////////////////////////////////////////////////////////////////////////////////

void UltimaEntryEdit::UndoChanges()
{
    for (UltimaFieldEdit & edit : m_edits)
    {
        edit.edited       = edit.original;
        edit.editedText   = edit.originalText;
        edit.isUnreadable = false;
        edit.wasRaised    = false;
        edit.isEquipCount = false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEntryEdit::WriteTo
//
//  Fields can share a byte, so each is written over the ones before it. After
//  a failure the sectors can have some of the fields.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UltimaEntryEdit::WriteTo (std::span<Byte> ioSectors) const
{
    HRESULT              hr     = S_OK;
    std::vector<size_t>  places = m_places;
    std::vector<Byte>    record;



    if (HasNewGems())
    {
        hr = Ultima1981Save::AddGems (ioSectors, places);
        CHR (hr);
    }

    record = UltimaSavedGame::ReadBytes (ioSectors, places);

    for (const UltimaFieldEdit & edit : m_edits)
    {
        size_t  end = edit.field.offset + UltimaFields::GetByteCount (edit.field);

        if (!edit.HasNewValue())
        {
            continue;
        }

        if (UltimaFields::IsText (edit.field.encoding))
        {
            hr = UltimaFields::WriteText (record, edit.field, edit.editedText);
            CHR (hr);
        }
        else
        {
            hr = UltimaFields::Write (record, edit.field, edit.edited);
            CHR (hr);
        }

        for (size_t i = edit.field.offset; i < end; i++)
        {
            size_t  place     = places[i];
            bool    isInRange = place < ioSectors.size();

            CBRAEx (isInRange, E_INVALIDARG);
            ioSectors[place] = record[i];
        }
    }

Error:
    return hr;
}





