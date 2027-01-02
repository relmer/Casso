#include "Pch.h"

#include "CassoExplorer/UltimaCharacterPage.h"
#include "CassoExplorer/Model/UltimaCharacterText.h"
#include "CassoExplorer/UltimaAddItemsDialog.h"
#include "CassoExplorer/UltimaLevelDialog.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"
#include "Core/NumberFormat.h"
#include "Machines/Apple2/Common/Ultima5Items.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::Create
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterPage::Create (const UltimaPageHost & host, UltimaEditSession & session, size_t entry)
{
    m_host    = host;
    m_session = &session;
    m_entry   = entry;

    m_fields.Init (host, session);
    CreateFields();
    StyleLabels();

    for (AppleFilePropertiesPanel * part : { &m_header, &m_attributes, &m_condition, &m_inventoryPart, &m_flagsPart })
    {
        part->SetRowGapDip      (s_kRowGapDip);
        part->SetLabelWidthDip  (s_kFormLabelDip);
        part->SetOnChildPressed (host.focus);
    }

    AddHeader();
    AddAttributes();
    AddCondition();
    AddInventory();
    AddFlags();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::GetParts
//
////////////////////////////////////////////////////////////////////////////////

CharacterPanel::Parts UltimaCharacterPage::GetParts()
{
    CharacterPanel::Parts  parts;



    parts.header        = &m_header;
    parts.leftColumn    = &m_attributes;
    parts.rightColumn   = &m_condition;
    parts.leftColumnDip = s_kAttrColumnDip;

    if (m_hasItems)
    {
        parts.sections.push_back (&m_inventoryPart);
    }

    parts.sections.push_back (&m_flagsPart);

    return parts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::HasLevelDialog
//
//  The games whose experience is edited by level. On the page itself it is
//  read-only.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaCharacterPage::HasLevelDialog() const
{
    using Game = UltimaSavedGame::Game;

    Game  game = m_session->GetGame();



    return game == Game::Ultima3 || game == Game::Ultima4 || game == Game::Ultima5;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::HasSafePlace
//
//  The place of a party is on its page.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaCharacterPage::HasSafePlace() const
{
    return !m_session->HasParty() && !m_session->GetLocationText (m_entry).empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::IsMember
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaCharacterPage::IsMember() const
{
    return m_session->GetEntries()[m_entry].kind == UltimaEditSession::Entry::Kind::Member;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::GetMemberTip
//
//  Why the character can't be added or removed, or empty.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaCharacterPage::GetMemberTip() const
{
    return IsMember() ? m_session->GetRemoveMemberProblem (m_entry) : m_session->GetAddMemberProblem (m_entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::GetFieldTip
//
//  Why a field can't be edited, or empty.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaCharacterPage::GetFieldTip (Id id) const
{
    const UltimaEntryEdit  & edit  = m_session->GetEdit (m_entry);
    const UltimaFieldEdit  * field = edit.Find (id);



    if (field == nullptr || edit.IsLocked() || !edit.IsReadOnly (field->field))
    {
        return {};
    }

    switch (id)
    {
        case Id::HitPointsLeft: return L"The character is dead. Choose another status to change the hit points.";
        case Id::HitPointsMost: return L"In Ultima IV, the maximum hit points are 100 for each level. Use Level up... to change them.";
        case Id::MagicPoints:   return L"This class has no magic points.";
        default:                return {};
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::GetButtonDip
//
//  One width for the page's buttons, as in the Wizardry editor.
//
////////////////////////////////////////////////////////////////////////////////

int UltimaCharacterPage::GetButtonDip() const
{
    return HasSafePlace() ? CharacterPanel::GetButtonWidthDip ({ &m_addItems, &m_move }) : CharacterPanel::GetButtonWidthDip ({ &m_addItems, &m_levelUp, &m_member });
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::ChangeMember
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterPage::ChangeMember()
{
    if (IsMember())
    {
        m_session->RemoveMember (m_entry);
    }
    else
    {
        m_session->AddMember (m_entry);
    }

    Load (m_entry);
    m_host.onChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::CreateFields
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterPage::CreateFields()
{
    for (const UltimaField & field : m_session->GetFields (m_entry))
    {
        switch (field.id)
        {
            case Id::Name:
                m_hasName = true;
                m_nameEdit.SetMaxLength ((size_t) field.most);
                break;

            case Id::Experience:
                if (!HasLevelDialog())
                {
                    m_fields.AddNumber (field);
                }

                break;

            case Id::Attribute:
            case Id::HitPointsLeft:
            case Id::HitPointsMost:
            case Id::MagicPoints:
            case Id::Food:
            case Id::Gold:
                m_fields.AddNumber (field);
                break;

            case Id::Status:
            case Id::EquippedWeapon:
            case Id::EquippedArmor:
            case Id::Equipment:
            case Id::ReadiedSpell:
                m_fields.AddChoice (field);
                break;

            case Id::Mark:
            case Id::Card:
                m_fields.AddFlag (field);
                break;

            default:
                m_hasItems = m_hasItems || UltimaInventory::IsItem (field);
                break;
        }
    }

    UltimaFieldControls::StyleInput (m_nameEdit, m_host);
    m_nameEdit.SetOnChange ([this] (const std::wstring & text) { m_session->SetName (m_entry, text); m_host.onChanged(); });

    m_items.Init        ({ m_host.theme, m_host.hwnd, m_host.text, m_host.focus });
    m_items.SetOnCount  ([this] (const UltimaField & field, const std::wstring & text) { m_session->SetNumber (m_entry, field, text); FillItems(); m_host.onChanged(); });
    m_items.SetOnFinish ([this] (const UltimaField & field) { m_session->RemoveEmptyEquipment (m_entry, field); m_fields.Load (m_entry); m_host.onChanged(); });
    m_addItems.SetOnClick ([this]() { ShowAddItems(); });
    m_levelUp.SetOnClick  ([this]() { ShowLevel(); });
    m_member.SetOnClick   ([this]() { ChangeMember(); });
    m_move.SetOnClick     ([this]() { m_session->MoveToSafePlace (m_entry); m_host.onChanged(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::StyleLabels
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterPage::StyleLabels()
{
    for (DxuiLabel * label : { &m_level, &m_exp, &m_identity, &m_rowLevel, &m_location, &m_transport, &m_vehicles })
    {
        ExplorerTextStyles::Apply (*label, ExplorerTextStyles::kFormLabel);
    }

    for (DxuiLabel * label : { &m_nameLabel, &m_hpOf, &m_magicMost, &m_marksLabel, &m_cardsLabel, &m_attrLabel, &m_conditionLabel, &m_inventoryLabel, &m_locationLabel, &m_transportLabel, &m_vehiclesLabel })
    {
        UltimaFieldControls::StyleLabel (*label);
    }

    for (DxuiLabel * heading : { &m_attrLabel, &m_conditionLabel, &m_inventoryLabel })
    {
        heading->SetFontSizeDip (s_kHeadingFontDip);
    }

    ExplorerTextStyles::Apply (m_name, ExplorerTextStyles::kPropertiesName);
    m_name.SetFontSizeDip   (s_kNameFontDip);
    m_name.SetFontWeight    (DxuiFontWeight::Bold);
    m_name.SetTextAlign     (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    m_identity.SetTextRole  (DxuiTextRole::Muted);
    m_identity.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    m_level.SetTextAlign    (DxuiTextHAlign::Right, DxuiTextVAlign::Center);
    m_exp.SetTextRole       (DxuiTextRole::Muted);
    m_exp.SetTextAlign      (DxuiTextHAlign::Right, DxuiTextVAlign::Top);

    ExplorerTextStyles::Apply (m_note, ExplorerTextStyles::kFormNote);
    m_note.SetTextAlign   (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    m_note.SetElideHeight (true);

    m_nameLabel.SetText      (L"Name");
    m_attrLabel.SetText      (L"Attributes");
    m_conditionLabel.SetText (L"Condition");
    m_hpOf.SetText           (L"of");
    m_inventoryLabel.SetText (L"Inventory");
    m_marksLabel.SetText     (L"Marks");
    m_cardsLabel.SetText     (L"Cards");
    m_locationLabel.SetText  (L"Location");
    m_transportLabel.SetText (L"Transport");
    m_vehiclesLabel.SetText  (L"Vehicles");

    for (DxuiLabel * value : { &m_rowLevel, &m_location, &m_transport, &m_vehicles })
    {
        value->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::AddHeader
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterPage::AddHeader()
{
    std::vector<Row>  rows = { Row { nullptr, { { &m_name, 0 }, { &m_level, s_kLevelDip, true } }, false, s_kRowDip, true },
                               Row { nullptr, { { &m_identity, 0 }, { &m_exp, s_kExperienceDip, true } }, false, s_kLineDip, true } };



    if (HasLevelDialog())
    {
        rows.front().fields.push_back ({ &m_levelUp, GetButtonDip(), true, s_kButtonTallDip });
    }

    if (m_hasName)
    {
        rows.push_back ({ &m_nameLabel, { { &m_nameEdit, s_kNameDip } }, false, s_kRowDip });
    }

    m_header.Init (std::move (rows));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::AddAttributes
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterPage::AddAttributes()
{
    std::vector<Row>  rows = { Row { &m_attrLabel, {}, false, s_kHeadingDip, true } };



    for (const std::unique_ptr<UltimaFieldControls::Number> & number : m_fields.GetNumbers())
    {
        if (number->field.id == Id::Attribute)
        {
            rows.push_back ({ &number->label, { { &number->input, s_kShortDip } }, false, s_kRowDip });
        }
    }

    m_attributes.SetLabelWidthDip (s_kAttrLabelDip);
    m_attributes.Init (std::move (rows));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::AddCondition
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterPage::AddCondition()
{
    std::vector<Row>               rows = { Row { &m_conditionLabel, {}, false, s_kHeadingDip, true } };
    UltimaFieldControls::Number  * most = m_fields.FindNumber (Id::HitPointsMost);



    for (Id id : s_kCondition)
    {
        IDxuiControl  * control = m_fields.FindControl (id);
        bool            isLong  = id == Id::HitPointsLeft || id == Id::Experience || id == Id::Food || id == Id::Gold;
        Row             row     = { m_fields.FindLabel (id, 0), { { control, isLong ? s_kLongDip : s_kComboDip } }, false, s_kRowDip };

        if (control == nullptr)
        {
            continue;
        }

        if (id == Id::HitPointsLeft && most != nullptr)
        {
            row.fields = { { control, s_kShortDip }, { &m_hpOf, s_kOfDip }, { &most->input, s_kShortDip } };
        }
        else if (id == Id::MagicPoints)
        {
            row.fields = { { control, s_kShortDip }, { &m_magicMost, s_kMostDip } };
        }
        else if (id == Id::Experience)
        {
            row.fields.push_back ({ &m_rowLevel, s_kLevelDip });
        }

        rows.push_back (std::move (row));
    }

    for (const std::unique_ptr<UltimaFieldControls::Choice> & choice : m_fields.GetChoices())
    {
        if (choice->field.id == Id::Equipment)
        {
            rows.push_back ({ &choice->label, { { &choice->combo, s_kComboDip } }, false, s_kRowDip });
        }
    }

    m_condition.Init (std::move (rows));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::AddInventory
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterPage::AddInventory()
{
    int  buttonDip = GetButtonDip();



    m_inventoryPart.Init ({ Row { nullptr, { { &m_inventoryLabel, 0 }, { &m_addItems, buttonDip, true, s_kButtonTallDip } }, false, s_kButtonRowDip, true },
                            Row { nullptr, { { &m_items, 0 } }, false, s_kItemListDip, true } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::AddFlags
//
//  The check boxes, then whether the character is in the party, or the place
//  and the vehicles of the only character, then the note.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterPage::AddFlags()
{
    std::vector<Row>  rows;



    for (auto [id, label] : { std::pair { Id::Mark, &m_marksLabel }, std::pair { Id::Card, &m_cardsLabel } })
    {
        Row  row = { label, {}, false, s_kRowDip };

        for (const std::unique_ptr<UltimaFieldControls::Flag> & flag : m_fields.GetFlags())
        {
            if (flag->field.id == id)
            {
                row.fields.push_back ({ &flag->box, s_kFlagDip });
            }
        }

        if (!row.fields.empty())
        {
            rows.push_back (std::move (row));
        }
    }

    if (HasLevelDialog())
    {
        rows.push_back ({ &m_locationLabel, { { &m_location, 0 }, { &m_member, GetButtonDip(), true, s_kButtonTallDip } }, false, s_kRowDip });
    }

    if (HasSafePlace())
    {
        rows.push_back ({ &m_locationLabel, { { &m_location, 0 }, { &m_move, GetButtonDip(), true, s_kButtonTallDip } }, false, s_kButtonRowDip });
    }

    if (HasSafePlace() && !m_session->GetTransportText (m_entry).empty())
    {
        rows.push_back ({ &m_transportLabel, { { &m_transport, 0 } }, false, s_kLineDip });
    }

    if (!m_session->GetVehiclesText (m_entry).empty())
    {
        rows.push_back ({ &m_vehiclesLabel, { { &m_vehicles, 0 } }, false, s_kLineDip });
    }

    rows.push_back ({ &m_note, {}, false, s_kNoteDip, true });
    m_flagsPart.Init (std::move (rows));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::Load
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterPage::Load (size_t entry)
{
    const UltimaEditSession::Entry  & who = m_session->GetEntries()[entry];



    m_entry = entry;

    m_identity.SetText (UltimaCharacterText::GetIdentityLine (who.race, who.className, who.sex));
    m_nameEdit.SetText (m_session->GetName (entry));
    m_fields.Load      (entry);
    FillItems();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::FillItems
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterPage::FillItems()
{
    m_items.SetRows (UltimaInventory::GetCarriedRows (m_session->GetEdit (m_entry)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::ShowAddItems
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterPage::ShowAddItems()
{
    if (UltimaAddItemsDialog::Show (m_host.hwnd, m_host.theme, *m_session, m_entry, m_session->GetName (m_entry)))
    {
        Load (m_entry);
        m_host.onChanged();
        m_host.focus (&m_items.GetList());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::ShowLevel
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterPage::ShowLevel()
{
    if (UltimaLevelDialog::Show (m_host.hwnd, m_host.theme, *m_session, m_entry, m_random))
    {
        Load (m_entry);
        m_host.onChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::TryGetTip
//
//  Why a button or a field is disabled, or the whole note when it is cut off.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaCharacterPage::TryGetTip (POINT point, RECT & outBounds, std::wstring & outText) const
{
    RECT  button = m_levelUp.GetBounds();
    RECT  member = m_member.GetBounds();
    RECT  move   = m_move.GetBounds();
    RECT  note   = m_note.GetBounds();



    outText.clear();

    for (Id id : { Id::HitPointsLeft, Id::HitPointsMost, Id::MagicPoints })
    {
        const IDxuiControl  * control = m_fields.FindControl (id);
        RECT                  field   = control != nullptr ? control->GetBounds() : RECT {};

        if (PtInRect (&field, point))
        {
            outBounds = field;
            outText   = GetFieldTip (id);
        }
    }

    if (!outText.empty())
    {
        return true;
    }

    if (HasLevelDialog() && m_session->GetEdit (m_entry).IsLocked() && PtInRect (&button, point))
    {
        outBounds = button;
        outText   = L"The character isn't in the party.";
    }
    else if (std::wstring tip = GetMemberTip(); !tip.empty() && PtInRect (&member, point))
    {
        outBounds = member;
        outText   = tip;
    }
    else if (HasSafePlace() && !m_session->CanMoveToSafePlace (m_entry) && PtInRect (&move, point))
    {
        outBounds = move;
        outText   = L"The character is already there, at the starting place of a new game.";
    }
    else if (PtInRect (&note, point) && m_note.IsHeightCutOff())
    {
        outBounds = note;
        outText   = m_note.GetText();
    }

    return !outText.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::FindLabel
//
//  The label of an invalid field. An item's is the heading of the inventory.
//
////////////////////////////////////////////////////////////////////////////////

DxuiLabel * UltimaCharacterPage::FindLabel (const UltimaEntryEdit::Problem & problem)
{
    Id           id    = problem.id == Id::HitPointsMost ? Id::HitPointsLeft : problem.id;
    DxuiLabel  * label = m_fields.FindLabel (id, problem.index);



    if (label == nullptr)
    {
        label = id == Id::Name ? &m_nameLabel : &m_inventoryLabel;
    }

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::Refresh
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterPage::Refresh()
{
    const UltimaEntryEdit                 & edit     = m_session->GetEdit (m_entry);
    std::vector<UltimaEntryEdit::Problem>   problems = edit.Validate();
    const UltimaFieldEdit                 * exp      = edit.Find (Id::Experience);
    std::optional<int>                      level    = m_session->GetLevel (m_entry);
    UltimaFieldControls::Number           * magic    = m_fields.FindNumber (Id::MagicPoints);
    std::wstring                            levelText = level.has_value() ? std::format (L"Level {}", *level) : std::wstring();
    std::vector<std::wstring>               lines;



    m_fields.Refresh();
    m_nameLabel.SetTextRole      (DxuiTextRole::Muted);
    m_inventoryLabel.SetTextRole (DxuiTextRole::Muted);

    m_nameEdit.SetEnabled (!edit.IsLocked());
    m_levelUp.SetEnabled  (!edit.IsLocked());
    m_member.SetLabel     (IsMember() ? L"Remove from party" : L"Add to party");
    m_member.SetEnabled   (GetMemberTip().empty());
    m_move.SetEnabled     (m_session->CanMoveToSafePlace (m_entry));

    for (const UltimaEntryEdit::Problem & problem : problems)
    {
        FindLabel (problem)->SetTextRole (DxuiTextRole::Error);
        lines.push_back (problem.message);
    }

    if (edit.IsLocked())
    {
        lines.push_back (L"This companion hasn't joined the party. Add the companion to the party to make changes.");
    }
    else
    {
        std::ranges::copy (m_session->GetWarnings (m_entry), std::back_inserter (lines));
    }

    if (std::wstring place = m_session->GetSafePlaceNote (m_entry); !place.empty())
    {
        lines.push_back (std::move (place));
    }

    if (magic != nullptr)
    {
        m_magicMost.SetText (std::format (L"of {}", edit.GetMost (magic->field)));
    }

    m_name.SetText     (m_session->GetName (m_entry));
    m_level.SetText    (HasLevelDialog() ? levelText : std::wstring());
    m_rowLevel.SetText (levelText);
    m_location.SetText (HasLevelDialog() ? (IsMember() ? L"In the party" : L"Not in the party") : m_session->GetLocationText (m_entry));
    m_transport.SetText (m_session->GetTransportText (m_entry));
    m_vehicles.SetText (m_session->GetVehiclesText (m_entry));
    m_exp.SetText      (exp != nullptr && HasLevelDialog() ? L"Experience " + NumberFormat::FormatInteger (exp->edited) : std::wstring());
    m_note.SetText     (UltimaCharacterText::JoinLines (lines));
    m_note.SetTextRole (problems.empty() ? DxuiTextRole::Muted : DxuiTextRole::Error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::GetTabOrder
//
//  Level up..., the name, down the attributes, down the condition column,
//  then the inventory, the check boxes, and the button of the location.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> UltimaCharacterPage::GetTabOrder()
{
    std::vector<IDxuiControl *>  order = { HasLevelDialog() ? &m_levelUp : nullptr, m_hasName ? &m_nameEdit : nullptr };



    for (const std::unique_ptr<UltimaFieldControls::Number> & number : m_fields.GetNumbers())
    {
        if (number->field.id == Id::Attribute)
        {
            order.push_back (&number->input);
        }
    }

    for (Id id : s_kCondition)
    {
        order.push_back (m_fields.FindControl (id));

        if (id == Id::HitPointsLeft)
        {
            order.push_back (m_fields.FindControl (Id::HitPointsMost));
        }
    }

    for (const std::unique_ptr<UltimaFieldControls::Choice> & choice : m_fields.GetChoices())
    {
        if (choice->field.id == Id::Equipment)
        {
            order.push_back (&choice->combo);
        }
    }

    if (m_hasItems)
    {
        order.insert (order.end(), { &m_addItems, &m_items.GetList(), &m_items.GetCount() });
    }

    for (const std::unique_ptr<UltimaFieldControls::Flag> & flag : m_fields.GetFlags())
    {
        order.push_back (&flag->box);
    }

    if (HasLevelDialog())
    {
        order.push_back (&m_member);
    }

    if (HasSafePlace())
    {
        order.push_back (&m_move);
    }

    std::erase (order, nullptr);

    return order;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::GetAccessKeys
//
//  A key with two controls focuses the first one that is enabled.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::pair<WPARAM, IDxuiControl *>> UltimaCharacterPage::GetAccessKeys()
{
    std::vector<std::pair<WPARAM, IDxuiControl *>>  keys;
    const std::pair<WPARAM, Id>                     byId[] = { { 'T', Id::Attribute }, { 'S', Id::Status }, { 'H', Id::HitPointsLeft }, { 'H', Id::HitPointsMost }, { 'M', Id::MagicPoints }, { 'E', Id::Experience },
                                                               { 'F', Id::Food }, { 'G', Id::Gold }, { 'W', Id::EquippedWeapon }, { 'R', Id::EquippedArmor }, { 'Y', Id::ReadiedSpell } };



    if (HasLevelDialog())
    {
        keys.push_back ({ 'L', &m_levelUp });
        keys.push_back ({ 'P', &m_member });
    }

    if (HasSafePlace())
    {
        keys.push_back ({ 'V', &m_move });
    }

    if (m_hasName)
    {
        keys.push_back ({ 'A', &m_nameEdit });
    }

    if (m_hasItems)
    {
        keys.push_back ({ 'I', &m_items.GetList() });
        keys.push_back ({ 'D', &m_addItems });
    }

    for (const auto & [key, id] : byId)
    {
        keys.push_back ({ key, m_fields.FindControl (id) });
    }

    keys.push_back ({ 'W', m_fields.FindControl (Id::Equipment, Ultima5Items::kLeftHand) });
    keys.push_back ({ 'R', m_fields.FindControl (Id::Equipment, Ultima5Items::kArmor) });

    return keys;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPage::GetGroupKeys
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::pair<WPARAM, IDxuiControl *>> UltimaCharacterPage::GetGroupKeys()
{
    std::vector<std::pair<WPARAM, IDxuiControl *>>  keys;



    if (!m_fields.GetFlags().empty())
    {
        keys.push_back ({ 'K', &m_fields.GetFlags().front()->box });
    }

    return keys;
}
