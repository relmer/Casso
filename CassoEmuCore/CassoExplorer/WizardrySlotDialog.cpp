#include "Pch.h"

#include "CassoExplorer/WizardrySlotDialog.h"
#include "CassoExplorer/Model/IRosterWriteTarget.h"
#include "CassoExplorer/Model/WizardryCharacterText.h"
#include "CassoExplorer/Model/WizardryListKeys.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"
#include "CassoExplorer/WizardryCharacterDialog.h"
#include "CassoExplorer/WizardrySlotCopyDialog.h"
#include "FileTypes/WizardryRoster.h"





//  The attributes' labels, in the record's order.
static constexpr const wchar_t *  s_kAttributeNames[WizardryCharacter::kAttributeCount] =
{
    L"Strength", L"I.Q.", L"Piety", L"Vitality", L"Agility", L"Luck",
};





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::Show
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySlotDialog::Show (HWND owner, const IDxuiTheme * theme, const std::wstring & title, WizardrySlotSession & session, IRosterWriteTarget & target)
{
    HRESULT                               hr        = S_OK;
    std::unique_ptr<WizardrySlotDialog>   dialog    = std::make_unique<WizardrySlotDialog>();
    DxuiWindow::CreateParams              params;
    bool                                  isWritten = false;



    dialog->m_theme   = theme;
    dialog->m_session = &session;
    dialog->m_target  = &target;

    params.title                    = title;
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { s_kWidthDip, s_kHeightDip };
    params.minSizeDip               = { s_kWidthDip, s_kHeightDip };
    params.resizable                = true;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = dialog->Create (params);
    CHRA (hr);

    dialog->SetTheme (theme);

    isWritten = dialog->ShowModalDialog (IDOK) == IDOK;

Error:
    return isWritten;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::OnCreate()
{
    std::vector<int>  used = m_session->GetUsed();



    CreateInputs();
    CreateLabels();
    CreateControls();
    CreateRows();

    m_body = CreateDialogContent<WizardryCharacterPanel>();
    m_body->Init ({ &m_list, &m_header, &m_attributes, &m_condition, &m_pointsPart, &m_groupsPart, &m_actionsPart, nullptr });
    m_body->SetOnChildPressed ([this] (IDxuiControl * child) { FocusControl (child); });
    m_body->SetIsItemRow      ([this] (int row) { return IsItemRow (row); });
    m_body->SetOnListKey      ([this] (WPARAM vk) { return OnListKey (vk); });
    m_body->SetTextRenderer   (GetTextRenderer());

    for (AppleFilePropertiesPanel * part : { &m_header, &m_attributes, &m_condition, &m_pointsPart, &m_groupsPart, &m_actionsPart })
    {
        part->SetOnChildPressed ([this] (IDxuiControl * child) { FocusControl (child); });
    }

    CreateButtons();

    //  Alt and the first letter of each label, or another of its letters
    //  when that one is taken.
    m_body->SetAccessKeys ({ { 'N', &m_list }, { 'T', &m_attrs[0] }, { 'I', &m_hpLeft }, { 'G', &m_age }, { 'D', &m_gold }, { 'K', &m_keys },
                             { 'M', &m_mage[0] }, { 'A', &m_allSpells }, { 'O', &m_members[0] }, { 'L', &m_allItems }, { 'R', &m_heal }, { 'C', &m_copy }, { 'F', &m_free }, { 'U', m_undo } });

    FillList();
    SelectSlot (used.empty() ? 0 : used[0]);
    SetTabOrder();
    SetInitialFocus (&m_list);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::CreateButtons
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::CreateButtons()
{
    m_undo = AddDialogButton (L"Undo changes", 0, DxuiButtonRow::Anchor::Left);
    m_undo->SetOnClick ([this]() { m_session->UndoChanges (m_current); m_actionNote.clear(); ReloadSlot(); });

    m_ok = AddDialogButton (L"OK", IDOK);
    m_ok->SetOnClick ([this]() { if (Commit()) { EndDialog (IDOK); } });

    AddDialogButton (L"Cancel", IDCANCEL)->SetOnClick ([this]() { Cancel(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::SetTabOrder
//
//  The list, down the attributes column, down the condition column, and
//  through the sections below. The dialog's buttons follow in their row's
//  order.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::SetTabOrder()
{
    std::vector<IDxuiControl *>  order = { &m_list };
    int                          index = 0;
    auto                         add   = [&] (std::span<DxuiTextInput> inputs) { for (DxuiTextInput & input : inputs) { order.push_back (&input); } };



    add (m_attrs);

    for (IDxuiControl * control : std::initializer_list<IDxuiControl *> { &m_hpLeft, &m_hpMost, &m_age, &m_gold, &m_keys })
    {
        order.push_back (control);
    }

    add (m_mage);
    order.push_back (&m_allSpells);
    add (m_members);
    order.push_back (&m_allItems);

    for (IDxuiControl * control : std::initializer_list<IDxuiControl *> { &m_heal, &m_copy, &m_free })
    {
        order.push_back (control);
    }

    for (IDxuiControl * control : order)
    {
        control->SetTabIndex (index++);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::CreateInputs
//
//  Every number field, listed in m_numbers so that loading, enabling and
//  validating them is the same for all.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::CreateInputs()
{
    using W = WizardryCharacter;

    m_numbers = { { &m_hpLeft, SlotField::HpLeft, -1, &m_hpLabel },
                  { &m_hpMost, SlotField::HpMost, -1, &m_hpLabel },
                  { &m_age,    SlotField::Age,    -1, &m_ageLabel },
                  { &m_gold,   SlotField::Gold,   -1, &m_goldLabel },
                  { &m_keys,   SlotField::Keys,   -1, &m_keysLabel } };

    for (int i = 0; i < W::kAttributeCount; i++)
    {
        m_attrs[i].SetMaxLength (2);
        m_attrs[i].SetSpinRange (W::kAttributeMin, W::kAttributeMax);
        m_numbers.push_back ({ &m_attrs[i], SlotField::Attribute, i, &m_attrNames[i] });
    }

    for (int i = 0; i < W::kSpellLevels; i++)
    {
        m_mage[i].SetMaxLength (1);
        m_mage[i].SetSpinRange (0, SlotEdit::kSpellPointsMax);
        m_numbers.push_back ({ &m_mage[i], SlotField::MagePoints, i, &m_mageLabel });
    }

    for (int i = 0; i < WizardrySaveSlot::kGroups; i++)
    {
        m_members[i].SetMaxLength (1);
        m_members[i].SetSpinRange (WizardrySaveSlot::kMembersMin, WizardrySaveSlot::kMembersMax);
        m_numbers.push_back ({ &m_members[i], SlotField::GroupMembers, i, &m_groupLabels[i] });
    }

    m_age.SetSpinRange (W::kAgeYearsMin, SlotEdit::kAgeYearsMax);

    for (const NumberInput & number : m_numbers)
    {
        SlotField  field = number.field;
        int        index = number.index;

        number.input->SetTheme        (m_theme);
        number.input->SetHwnd         (GetHwnd());
        number.input->SetTextRenderer (GetTextRenderer());
        number.input->SetOnChange     ([this, field, index] (const std::wstring & text)
        {
            if (!m_loading)
            {
                m_session->SetNumber (m_current, field, index, text);
                UpdateState();
            }
        });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::CreateLabels
//
//  The headings and the field labels are muted, below the values.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::CreateLabels()
{
    std::vector<std::pair<DxuiLabel *, std::wstring>>  headings = { { &m_attrLabel, L"Attributes" }, { &m_conditionLabel, L"Condition" }, { &m_pointsLabel, L"Spell points" }, { &m_groupsLabel, L"Summoned groups" } };
    std::vector<std::pair<DxuiLabel *, std::wstring>>  labels   = { { &m_statusLabel, L"Status" }, { &m_hpLabel, L"Hit points" }, { &m_hpOf, L"of" }, { &m_ageLabel, L"Age" }, { &m_ageYears, L"years" },
                                                                    { &m_goldLabel, L"Gold" }, { &m_keysLabel, L"Keys" }, { &m_mageLabel, L"Mage" }, { &m_priestLabel, L"Priest" },
                                                                    { &m_positionLabel, L"Position" }, { &m_itemsLabel, L"Items" } };
    std::vector<DxuiLabel *>                           values   = { &m_identity, &m_level, &m_status, &m_position, &m_spellLine };



    for (int i = 0; i < WizardryCharacter::kAttributeCount; i++)
    {
        labels.push_back ({ &m_attrNames[i], s_kAttributeNames[i] });
    }

    for (int i = 0; i < WizardrySaveSlot::kGroups; i++)
    {
        labels.push_back ({ &m_groupLabels[i], std::format (L"Group {}", i + 1) });
        values.push_back (&m_monsters[i]);
    }

    for (int i = 0; i < WizardryCharacter::kSpellLevels; i++)
    {
        headings.push_back ({ &m_pointLevels[i], std::format (L"{}", i + 1) });
        values.push_back   (&m_priest[i]);
    }

    for (auto & [label, text] : headings)
    {
        ExplorerTextStyles::Apply (*label, ExplorerTextStyles::kPropertiesLabel);
        label->SetFontSizeDip (s_kHeadingFontDip);
        label->SetTextAlign   (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
        label->SetText        (text);
    }

    for (auto & [label, text] : labels)
    {
        ExplorerTextStyles::Apply (*label, ExplorerTextStyles::kPropertiesLabel);
        label->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
        label->SetText      (text);
    }

    for (DxuiLabel * label : values)
    {
        ExplorerTextStyles::Apply (*label, ExplorerTextStyles::kFormLabel);
        label->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    }

    for (DxuiLabel & level : m_pointLevels)
    {
        level.SetTextAlign (DxuiTextHAlign::Center, DxuiTextVAlign::Center);
    }

    for (DxuiLabel & points : m_priest)
    {
        points.SetTextAlign (DxuiTextHAlign::Center, DxuiTextVAlign::Center);
    }

    ExplorerTextStyles::Apply (m_name, ExplorerTextStyles::kPropertiesName);
    m_name.SetFontSizeDip   (s_kNameFontDip);
    m_name.SetFontWeight    (DxuiFontWeight::Bold);
    m_name.SetTextAlign     (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    m_identity.SetTextRole  (DxuiTextRole::Muted);
    m_identity.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    m_level.SetTextAlign    (DxuiTextHAlign::Right, DxuiTextVAlign::Center);

    for (DxuiLabel * label : { &m_items, &m_note })
    {
        ExplorerTextStyles::Apply (*label, ExplorerTextStyles::kFormNote);
        label->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    }

    m_spellLine.SetElide      (DxuiElide::Tail);
    m_items.SetTextRole       (DxuiTextRole::Body);
    m_itemsLabel.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::CreateControls
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::CreateControls()
{
    m_heal.SetOnClick ([this]() { Heal(); });
    m_copy.SetOnClick ([this]() { CopySlot(); });
    m_free.SetOnClick ([this]() { FreeSlot(); });

    m_allSpells.SetOnClick ([this]() { ListSpells(); });
    m_allItems.SetOnClick  ([this]() { ListItems(); });

    m_list.SetTheme               (m_theme);
    m_list.SetOwnerWindow         (GetHwnd());
    m_list.SetColumns             ({ DxuiListView::Column { L"Slot", 0, true } });
    m_list.SetShowHeader          (false);
    m_list.SetAlwaysShowSelection (true);
    m_list.SetOutlineFocusedRow   (true);
    m_list.SetRowBackground       (WizardryCharacterPanel::GetInsetColor (*m_theme));
    m_list.SetOnSelectionChanged  ([this] (int row) { OnListSelection (row); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::CreateRows
//
//  The header, the two columns and the sections below, in Tab order. The
//  priest spell points are visible only for a slot with some.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::CreateRows()
{
    using Row   = AppleFilePropertiesPanel::Row;
    using Field = AppleFilePropertiesPanel::Field;

    std::vector<Row>    attributes = { Row { &m_attrLabel, {}, false, s_kHeadingDip, true } };
    std::vector<Row>    groups     = { Row { &m_groupsLabel, {}, false, s_kHeadingDip, true } };
    std::vector<Field>  levels;
    std::vector<Field>  mage;
    std::vector<Field>  priest;
    auto                fit        = [] (const DxuiButton & button) { return DxuiButtonRow::GetWidthForLabel (button.GetAccessibleName()); };



    for (int i = 0; i < WizardryCharacter::kAttributeCount; i++)
    {
        attributes.push_back ({ &m_attrNames[i], { { &m_attrs[i], s_kAttrInputDip } }, false, s_kRowDip });
    }

    for (int i = 0; i < WizardryCharacter::kSpellLevels; i++)
    {
        levels.push_back ({ &m_pointLevels[i], s_kPointsDip });
        mage.push_back   ({ &m_mage[i],        s_kPointsDip });
        priest.push_back ({ &m_priest[i],      s_kPointsDip });
    }

    levels.push_back ({ &m_allSpells, fit (m_allSpells), true, s_kButtonDip });

    for (int i = 0; i < WizardrySaveSlot::kGroups; i++)
    {
        groups.push_back ({ &m_groupLabels[i], { { &m_members[i], s_kShortDip }, { &m_monsters[i], 0 } }, false, s_kRowDip });
    }

    for (AppleFilePropertiesPanel * part : { &m_header, &m_attributes, &m_condition, &m_pointsPart, &m_groupsPart, &m_actionsPart })
    {
        part->SetRowGapDip     (s_kRowGapDip);
        part->SetLabelWidthDip (s_kFormLabelDip);
    }

    m_header.SetLabelWidthDip     (0);
    m_attributes.SetLabelWidthDip (s_kAttrLabelDip);

    m_header.Init ({ Row { nullptr, { { &m_name, 0 }, { &m_level, s_kLevelDip, true } }, false, s_kRowDip, true },
                     Row { nullptr, { { &m_identity, 0 } }, false, s_kLineDip, true } });

    m_attributes.Init (std::move (attributes));

    m_condition.Init ({ Row { &m_conditionLabel, {}, false, s_kHeadingDip, true },
                        Row { &m_statusLabel,    { { &m_status, 0 } }, false, s_kRowDip },
                        Row { &m_hpLabel,        { { &m_hpLeft, s_kShortDip }, { &m_hpOf, s_kOfDip }, { &m_hpMost, s_kShortDip } }, false, s_kRowDip },
                        Row { &m_ageLabel,       { { &m_age,    s_kShortDip }, { &m_ageYears, s_kYearsDip } }, false, s_kRowDip },
                        Row { &m_goldLabel,      { { &m_gold,   s_kGoldDip } }, false, s_kRowDip },
                        Row { &m_keysLabel,      { { &m_keys,   s_kGoldDip } }, false, s_kRowDip } });

    m_pointsPart.Init ({ Row { &m_pointsLabel, std::move (levels), false, s_kHeadingDip },
                         Row { &m_mageLabel,   std::move (mage),   false, s_kRowDip },
                         Row { &m_priestLabel, std::move (priest), false, s_kRowDip },
                         Row { nullptr,        { { &m_spellLine, 0 } }, false, s_kLineDip, true } });

    m_groupsPart.Init (std::move (groups));

    m_actionsPart.Init ({ Row { &m_positionLabel, { { &m_position, 0 } }, false, s_kRowDip },
                          Row { &m_itemsLabel,    { { &m_items,    0 }, { &m_allItems, fit (m_allItems), true, s_kButtonDip } }, false, s_kItemsDip },
                          Row { nullptr,          { { &m_heal, fit (m_heal), false, s_kButtonDip }, { &m_copy, fit (m_copy), false, s_kButtonDip }, { &m_free, fit (m_free), false, s_kButtonDip } }, false, s_kRowDip, true },
                          Row { &m_note,          {}, false, s_kNoteDip, true } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::FillList
//
//  The slots with a saved game, then the free ones, each in disk order, under
//  a heading.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::FillList()
{
    std::vector<std::vector<DxuiListView::Cell>>  rows;



    m_rowSlots.clear();

    AddListPart (L"Saved games", m_session->GetUsed(), rows);
    AddListPart (L"Free",        m_session->GetFree(), rows);

    m_list.SetRows (std::move (rows));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::AddListPart
//
//  A heading is a muted row. The slots under it are indented a step, each
//  with the level muted after the slot's number.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::AddListPart (const wchar_t * heading, const std::vector<int> & slots, std::vector<std::vector<DxuiListView::Cell>> & ioRows)
{
    DxuiListView::Cell  title { heading };



    if (slots.empty())
    {
        return;
    }

    title.dim = true;
    ioRows.push_back ({ title });
    m_rowSlots.push_back (s_kNoSlot);

    for (int slot : slots)
    {
        std::wstring        rest = m_session->IsFree (slot) ? std::wstring() : std::format (L"  Level {}", m_session->GetEdit (slot).edited.werdna.level);
        DxuiListView::Cell  cell { WizardrySlotSession::GetSlotName (slot) + rest };

        cell.treeDepth = 0;

        if (!rest.empty())
        {
            cell.dimRanges = { { (int) (cell.text.size() - rest.size()), (int) cell.text.size() } };
        }

        ioRows.push_back ({ cell });
        m_rowSlots.push_back (slot);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::OnListSelection
//
//  A heading can't be selected: the selection moves on to the next slot in
//  the direction it moved, or back to the one selected before at the end.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::OnListSelection (int row)
{
    int  step = (row < m_listRow) ? -1 : 1;
    int  next = row;



    if (row < 0 || (size_t) row >= m_rowSlots.size())
    {
        return;
    }

    while (next >= 0 && (size_t) next < m_rowSlots.size() && !IsItemRow (next))
    {
        next += step;
    }

    if (!IsItemRow (next))
    {
        next = IsItemRow (m_listRow) ? m_listRow : 1;
    }

    SelectSlot (m_rowSlots[(size_t) next]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::IsItemRow
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySlotDialog::IsItemRow (int row) const
{
    return row >= 0 && (size_t) row < m_rowSlots.size() && m_rowSlots[(size_t) row] != s_kNoSlot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::OnListKey
//
//  A key that moves in the list selects the slot it lands on.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySlotDialog::OnListKey (WPARAM vk)
{
    std::vector<bool>  isItem;
    int                row    = -1;



    for (int slot : m_rowSlots)
    {
        isItem.push_back (slot != s_kNoSlot);
    }

    row = WizardryListKeys::GetTargetRow (isItem, m_listRow, vk, m_list.GetVisibleRowCapacity());

    if (row < 0)
    {
        return false;
    }

    if (row != m_listRow)
    {
        SelectSlot (m_rowSlots[(size_t) row]);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::SelectSlot
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::SelectSlot (int slot)
{
    auto  row = std::find (m_rowSlots.begin(), m_rowSlots.end(), slot);



    if (row == m_rowSlots.end())
    {
        return;
    }

    if (slot != m_current)
    {
        m_actionNote.clear();
    }

    m_current = slot;
    m_listRow = (int) (row - m_rowSlots.begin());
    m_list.SetSelectedRow (m_listRow);

    LoadFields();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::ReloadSlot
//
//  The list filled again, as after a slot moves to the other group, with the
//  current slot selected and its fields loaded.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::ReloadSlot()
{
    FillList();
    SelectSlot (m_current);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::LoadFields
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::LoadFields()
{
    const WizardrySaveSlot     & slot     = m_session->GetEdit (m_current).edited;
    bool                         isFree   = slot.IsFree();
    bool                         isPriest = m_session->HasPriestPoints (m_current);



    m_loading = true;

    m_status.SetText         (WizardryRoster::GetStatusName (slot.werdna.status));
    m_priestLabel.SetVisible (isPriest);

    for (int i = 0; i < WizardryCharacter::kSpellLevels; i++)
    {
        m_priest[i].SetText    (std::format (L"{}", slot.werdna.priestSp[i]));
        m_priest[i].SetVisible (isPriest);
    }

    for (const NumberInput & number : m_numbers)
    {
        bool  isNoGroup = number.field == SlotField::GroupMembers && !slot.HasGroup (number.index);

        number.input->SetText (isNoGroup ? std::wstring() : m_session->GetNumberText (m_current, number.field, number.index));
    }

    m_name.SetText        (WizardrySlotSession::GetSlotName (m_current));
    m_level.SetText       (isFree ? std::wstring (L"Free") : std::format (L"Level {}", slot.werdna.level));
    m_identity.SetText    (WizardryCharacterText::GetIdentityLine (WizardryRoster::GetAlignName (slot.werdna.alignment), WizardryRoster::GetRaceName (slot.werdna.race), WizardryRoster::GetClassName (slot.werdna.kind)));
    m_position.SetText    (slot.GetPositionText());
    m_items.SetText       (m_session->GetItemsText (m_current));
    m_allItems.SetEnabled (!m_session->GetItemsList (m_current).empty());

    m_spellLine.SetText    (m_session->GetSpellsLine (m_current));
    m_allSpells.SetEnabled (!m_session->GetSpellsText (m_current).empty());

    m_loading = false;

    EnableFields();
    UpdateState();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::EnableFields
//
//  A free slot's fields, and the count of a group with no monster, can't be
//  edited. No count can when the monster names can't be read.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::EnableFields()
{
    const WizardrySaveSlot  & slot     = m_session->GetEdit (m_current).edited;
    bool                      isUsed   = !slot.IsFree();
    bool                      canCount = m_session->CanEditGroups (m_current);



    for (const NumberInput & number : m_numbers)
    {
        number.input->SetEnabled (isUsed && (number.field != SlotField::GroupMembers || (canCount && slot.HasGroup (number.index))));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::UpdateState
//
//  The label of each invalid field in red, the note with the fields'
//  messages, each once, the slot's actions, and OK. An edit of a group's
//  count can change its monster's name to the singular or the plural.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::UpdateState()
{
    const WizardrySaveSlot          & slot     = m_session->GetEdit (m_current).edited;
    std::vector<SlotEdit::Problem>    problems = m_session->GetEdit (m_current).Validate();
    std::vector<std::wstring>         lines;
    std::wstring                      note;



    for (int i = 0; i < WizardrySaveSlot::kGroups; i++)
    {
        m_monsters[i].SetText (slot.HasGroup (i) ? slot.groups[i].name : std::wstring (L"None"));
    }

    for (const NumberInput & number : m_numbers)
    {
        number.label->SetTextRole (DxuiTextRole::Muted);
    }

    for (const SlotEdit::Problem & problem : problems)
    {
        for (const NumberInput & number : m_numbers)
        {
            if (number.field == problem.field && number.index == problem.index)
            {
                number.label->SetTextRole (DxuiTextRole::Error);
            }
        }

        if (std::find (lines.begin(), lines.end(), problem.message) == lines.end())
        {
            lines.push_back (problem.message);
        }
    }

    if (m_session->IsFree (m_current))
    {
        lines.push_back (L"This slot is free. A saved game can be copied to it.");
    }
    else if (!m_session->CanEditGroups (m_current))
    {
        lines.push_back (L"The monster names on this disk can't be read, so the group sizes can't be changed.");
    }

    if (!m_actionNote.empty())
    {
        lines.push_back (m_actionNote);
    }

    for (const std::wstring & line : lines)
    {
        note += (note.empty() ? L"" : L"\n") + line;
    }

    m_note.SetText     (note);
    m_note.SetTextRole (problems.empty() ? DxuiTextRole::Muted : DxuiTextRole::Error);
    m_heal.SetEnabled  (m_session->CanHeal (m_current));
    m_copy.SetEnabled  (m_session->CanCopy (m_current));
    m_free.SetEnabled  (m_session->CanFree (m_current));
    m_undo->SetEnabled (m_session->IsChanged (m_current));
    m_ok->SetEnabled   (m_session->CanCommit());

    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::Relayout
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::Relayout()
{
    const DxuiDpiScaler  * scaler = GetScaler();



    if (scaler != nullptr)
    {
        Layout (GetBounds(), *scaler);
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::Heal
//
//  The button is disabled afterward, so the focus moves to the hit points.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::Heal()
{
    m_session->Heal (m_current);
    LoadFields();
    FocusControl (&m_hpLeft);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::CopySlot
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::CopySlot()
{
    int  target = 0;



    if (!WizardrySlotCopyDialog::Show (GetHwnd(), m_theme, *m_session, m_current, target))
    {
        return;
    }

    m_session->CopyTo (m_current, target);
    m_actionNote = std::format (L"Slot {} was copied to slot {}.", m_current + 1, target + 1);
    ReloadSlot();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::FreeSlot
//
//  After the message box, where Enter and Esc cancel. The button is disabled
//  afterward, so the focus moves to the list.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::FreeSlot()
{
    std::wstring  question = m_session->GetFreeQuestion (m_current);
    int           choice   = DxuiMessageBox (GetHwnd(), m_theme, question.c_str(), L"Edit saved games", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2, { L"Free slot", L"Cancel" });



    if (choice != IDOK)
    {
        return;
    }

    m_session->FreeSlot (m_current);
    m_actionNote.clear();
    ReloadSlot();
    FocusControl (&m_list);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::ListSpells
//
//  Every known spell, since the line under the spell points is cut to the
//  dialog's width. The spells aren't editable: Werdna starts with every mage
//  spell and can't cast a priest spell.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::ListSpells()
{
    std::wstring  title = std::format (L"{}: Spells", WizardrySlotSession::GetSlotName (m_current));
    std::wstring  text  = m_session->GetSpellsText (m_current);



    DxuiMessageBox (GetHwnd(), m_theme, text.c_str(), title.c_str(), MB_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::ListItems
//
//  Every item, one on each line, since a long list doesn't fit in the Items
//  row.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::ListItems()
{
    std::wstring  title = std::format (L"{}: Items", WizardrySlotSession::GetSlotName (m_current));
    std::wstring  text  = m_session->GetItemsList (m_current);



    DxuiMessageBox (GetHwnd(), m_theme, text.c_str(), title.c_str(), MB_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::Commit
//
//  False, after a message box, when nothing could be written.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySlotDialog::Commit()
{
    IRosterWriteTarget::Outcome  outcome;



    if (!m_session->CanCommit())
    {
        return false;
    }

    outcome = m_session->Commit (*m_target);

    if (!outcome.succeeded)
    {
        DxuiMessageBox (GetHwnd(), m_theme, outcome.message.c_str(), L"Edit saved games", MB_OK | MB_ICONWARNING);
    }

    return outcome.succeeded;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::Cancel
//
//  Cancel, Esc and the close box. Unsaved changes are discarded only after
//  the message box, where Enter and Esc go back to the editor.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::Cancel()
{
    std::wstring  question = m_session->GetDiscardQuestion();
    int           choice   = IDOK;



    if (!question.empty())
    {
        choice = DxuiMessageBox (GetHwnd(), m_theme, question.c_str(), L"Edit saved games", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2, { L"Discard", L"Keep editing" });
    }

    if (choice == IDOK)
    {
        EndDialog (IDCANCEL);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotDialog::Paint
//
//  The margins around the card in a shade apart from the card's fill.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotDialog::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT  bounds = GetBounds();



    painter.FillRect ((float) bounds.left, (float) bounds.top, (float) (bounds.right - bounds.left), (float) (bounds.bottom - bounds.top), theme.Background());

    DxuiDialogWindow::Paint (painter, text, theme);
}





