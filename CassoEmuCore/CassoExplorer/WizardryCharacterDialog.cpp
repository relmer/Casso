#include "Pch.h"

#include "CassoExplorer/WizardryCharacterDialog.h"
#include "CassoExplorer/Model/IRosterWriteTarget.h"
#include "CassoExplorer/Model/WizardryCharacterText.h"
#include "CassoExplorer/Model/WizardryListKeys.h"
#include "CassoExplorer/WizardryJoinDialog.h"
#include "CassoExplorer/WizardryLevelDialog.h"
#include "CassoExplorer/WizardrySpellBookDialog.h"
#include "FileTypes/WizardrySpells.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"
#include "Core/NumberFormat.h"
#include "Core/UnicodeSymbols.h"
#include "FileTypes/WizardryLevelRules.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterPanel::OnEveryMouse
//
//  The spell grid gets every move, so its hover ends when the pointer leaves.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterPanel::OnEveryMouse (const DxuiMouseEvent & ev)
{
    bool  taken = false;



    CharacterPanel::OnEveryMouse (ev);

    if (m_grid != nullptr && (ev.kind == DxuiMouseEventKind::Move || ev.kind == DxuiMouseEventKind::Leave))
    {
        taken = m_grid->OnMouse (ev);
        IGNORE_RETURN_VALUE (taken, false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::Show
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::Show (HWND owner, const IDxuiTheme * theme, const std::wstring & title, RosterEditSession & session, IRosterWriteTarget & target,
                                    std::function<void()> onWritten)
{
    HRESULT                                    hr     = S_OK;
    std::unique_ptr<WizardryCharacterDialog>   dialog = std::make_unique<WizardryCharacterDialog>();
    DxuiWindow::CreateParams                   params;



    if (session.GetEditCount() == 0)
    {
        return;
    }

    dialog->m_theme   = theme;
    dialog->m_session = &session;
    dialog->m_target  = &target;
    dialog->m_onWritten = std::move (onWritten);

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

    if (FAILED (hr))
    {
        return;
    }

    dialog->SetTheme (theme);

    dialog->ShowModalDialog (IDOK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::OnCreate()
{
    CreateFields();
    CreateRows();

    m_body = CreateDialogContent<WizardryCharacterPanel>();
    m_body->Init ({ &m_list, &m_header, &m_attributes, &m_condition, { &m_spellsPart, &m_abilitiesPart, &m_locationPart } });
    m_body->SetGrid           (&m_grid);
    m_body->SetOnChildPressed ([this] (IDxuiControl * child) { FocusControl (child); });
    m_body->SetOnMouse        ([this] (const DxuiMouseEvent & ev) { ShowTip (ev); });
    m_body->SetIsItemRow      ([this] (int row) { return IsItemRow (row); });
    m_body->SetOnListKey      ([this] (WPARAM vk) { return OnListKey (vk); });
    m_body->SetTextRenderer   (GetTextRenderer());
    m_body->SetOnFitRows      ([this]() { return FitRows(); });

    m_tip.SetPopupHost (GetPopupHost());
    m_tip.SetTheme     (*m_theme);
    SetDialogTickIntervalMs (s_kTipTickMs);

    for (AppleFilePropertiesPanel * part : { &m_header, &m_attributes, &m_condition, &m_spellsPart, &m_abilitiesPart, &m_locationPart })
    {
        part->SetOnChildPressed ([this] (IDxuiControl * child) { FocusControl (child); });
    }

    m_undo = AddDialogButton (L"Undo changes", 0, DxuiButtonRow::Anchor::Left);
    m_undo->SetOnClick ([this]() { m_session->UndoChanges (m_current); m_joinNote.clear(); FillList(); SelectEdit (m_current); });

    //  Alt and the first letter of each label, or of its control when the
    //  letter is taken.
    SetAccessKeys ({ { 'P', &m_password }, { 'H', &m_show }, { 'C', &m_clear }, { 'S', &m_status }, { 'A', &m_align },
                     { 'L', &m_levelButton }, { 'I', &m_hpLeft }, { 'G', &m_age }, { 'D', &m_gold },
                     { 'T', &m_attrs[0] }, { 'R', &m_returnToTown }, { 'J', &m_joinParty }, { 'O', &m_restore }, { 'U', m_undo }, { 'E', &m_nameEdit },
                     { 'N', &m_list }, { 'K', &m_grid }, { 'B', &m_spellBook }, { 'M', &m_allItems } });

    m_ok = AddDialogButton (L"OK", IDOK);
    m_ok->SetOnClick ([this]() { if (Commit()) { EndDialog (IDOK); m_onWritten(); } });
    AddDialogButton (L"Cancel", IDCANCEL)->SetOnClick ([this]() { Cancel(); });

    FillList();
    SelectEdit ((m_rowEdits.size() < 2) ? 0 : m_rowEdits[1]);
    SetTabOrder();
    SetInitialFocus (&m_list);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::SetTabOrder
//
//  The roster, Level up... and the name, then down the attributes column,
//  down the condition column, and through the sections below. The dialog's buttons
//  follow in their row's order.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::SetTabOrder()
{
    std::vector<IDxuiControl *>  order = { &m_list, &m_levelButton, &m_nameEdit };
    int                          index = 0;



    for (DxuiTextInput & attr : m_attrs)
    {
        order.push_back (&attr);
    }

    for (IDxuiControl * control : std::initializer_list<IDxuiControl *> { &m_status, &m_align, &m_hpLeft, &m_hpMost, &m_age, &m_gold, &m_password, &m_show, &m_clear,
                                                                           &m_grid, &m_spellBook, &m_allItems, &m_returnToTown, &m_joinParty, &m_restore })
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
//  WizardryCharacterDialog::CreateFields
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::CreateFields()
{
    std::vector<DxuiTextInput *>  inputs   = { &m_nameEdit, &m_password, &m_hpLeft, &m_hpMost, &m_age, &m_gold };
    std::vector<DxuiLabel *>      labels   = { &m_identity, &m_level, &m_exp, &m_passwordLabel, &m_statusLabel, &m_alignLabel, &m_hpLabel, &m_hpOf,
                                               &m_ageLabel, &m_ageYears, &m_goldLabel, &m_equippedLabel, &m_carriedLabel, &m_locationLabel, &m_location, &m_spellLine, &m_nameLabel };
    std::vector<DxuiLabel *>      headings = { &m_attrLabel, &m_conditionLabel, &m_spellsLabel, &m_abilitiesLabel };



    for (DxuiTextInput & attr : m_attrs)
    {
        inputs.push_back (&attr);
    }

    for (DxuiLabel & name : m_attrNames)
    {
        labels.push_back (&name);
    }

    for (DxuiLabel * label : labels)
    {
        ExplorerTextStyles::Apply (*label, ExplorerTextStyles::kFormLabel);
        label->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    }

    //  The headings and the field labels are muted, below the values.
    for (DxuiLabel * heading : headings)
    {
        ExplorerTextStyles::Apply (*heading, ExplorerTextStyles::kPropertiesLabel);
        heading->SetFontSizeDip (s_kHeadingFontDip);
        heading->SetTextAlign   (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    }

    for (DxuiLabel * label : GetFieldLabels())
    {
        ExplorerTextStyles::Apply (*label, ExplorerTextStyles::kPropertiesLabel);
    }

    for (DxuiTextInput * input : inputs)
    {
        input->SetTheme        (m_theme);
        input->SetHwnd         (GetHwnd());
        input->SetTextRenderer (GetTextRenderer());
    }

    ExplorerTextStyles::Apply (m_name, ExplorerTextStyles::kPropertiesName);
    m_name.SetFontSizeDip (s_kNameFontDip);
    m_name.SetFontWeight  (DxuiFontWeight::Bold);

    m_name.SetTextAlign   (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    m_identity.SetTextRole (DxuiTextRole::Muted);
    m_identity.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    m_level.SetTextAlign   (DxuiTextHAlign::Right, DxuiTextVAlign::Center);
    m_exp.SetTextRole      (DxuiTextRole::Muted);
    m_exp.SetTextAlign     (DxuiTextHAlign::Right, DxuiTextVAlign::Top);
    ExplorerTextStyles::Apply (m_awards, ExplorerTextStyles::kFormNote);
    m_awards.SetTextAlign  (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    m_spellLine.SetElide   (DxuiElide::Tail);

    ExplorerTextStyles::Apply (m_note, ExplorerTextStyles::kFormNote);
    m_note.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    ExplorerTextStyles::Apply (m_statusHint, ExplorerTextStyles::kFormNote);
    m_statusHint.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    ExplorerTextStyles::Apply (m_abilities, ExplorerTextStyles::kFormNote);
    m_abilities.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);

    for (DxuiLabel * label : { &m_equipped, &m_carried })
    {
        ExplorerTextStyles::Apply (*label, ExplorerTextStyles::kFormNote);
        label->SetTextRole  (DxuiTextRole::Body);
        label->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    }

    m_equippedLabel.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    m_carriedLabel.SetTextAlign  (DxuiTextHAlign::Left, DxuiTextVAlign::Top);

    for (DxuiLabel * label : { &m_awards, &m_statusHint, &m_abilities, &m_equipped, &m_carried, &m_note })
    {
        label->SetElideHeight (true);
    }

    m_attrLabel.SetText      (L"Attributes");
    m_conditionLabel.SetText (L"Condition");
    m_spellsLabel.SetText    (L"Spells (casts left / max)");
    m_abilitiesLabel.SetText (L"Abilities");
    m_nameLabel.SetText      (L"Name");
    m_passwordLabel.SetText  (L"Password");
    m_statusLabel.SetText    (L"Status");
    m_alignLabel.SetText     (L"Alignment");
    m_hpLabel.SetText        (L"Hit points");
    m_hpOf.SetText           (L"of");
    m_ageLabel.SetText       (L"Age");
    m_ageYears.SetText       (L"years");
    m_goldLabel.SetText      (L"Gold");
    m_equippedLabel.SetText  (WizardryItemLists::s_kpszEquipped);
    m_carriedLabel.SetText   (WizardryItemLists::s_kpszCarried);
    m_locationLabel.SetText  (L"Location");

    for (int i = 0; i < WizardryCharacter::kAttributeCount; i++)
    {
        int  attribute = i;

        m_attrNames[i].SetText (WizardryCharacter::GetAttributeName (i));
        m_attrs[i].SetMaxLength (2);
        m_attrs[i].SetSpinRange (WizardryCharacter::kAttributeMin, WizardryCharacter::kAttributeMax);
        m_attrs[i].SetOnChange ([this, attribute] (const std::wstring & text) { OnNumberChanged (RosterField::Attribute, attribute, text); });
    }

    m_nameEdit.SetMaxLength (WizardryCharacter::kNameMax);
    m_nameEdit.SetOnChange  ([this] (const std::wstring & text) { OnName (text); });
    m_password.SetMaxLength (WizardryCharacter::kPasswordMax);
    m_password.SetOnChange  ([this] (const std::wstring & text) { OnPassword (text); });
    m_show.SetSingleLineLabel (true);
    m_show.SetOnChange  ([this] (bool) { LoadPassword(); Invalidate(); });
    m_clear.SetOnClick  ([this]() { m_session->SetPassword (m_current, L""); LoadPassword(); UpdateState(); });

    m_age.SetSpinRange   (WizardryCharacter::kAgeYearsMin, WizardryCharacter::kAgeYearsMax);

    for (DxuiTextInput * input : { &m_hpLeft, &m_hpMost, &m_gold })
    {
        CharacterPanel::GroupDigits (*input);
    }

    m_hpLeft.SetOnChange ([this] (const std::wstring & text) { OnNumberChanged (RosterField::HpLeft,     -1, text); });
    m_hpMost.SetOnChange ([this] (const std::wstring & text) { OnNumberChanged (RosterField::HpMost,     -1, text); });
    m_age.SetOnChange    ([this] (const std::wstring & text) { OnNumberChanged (RosterField::Age,        -1, text); });
    m_gold.SetOnChange   ([this] (const std::wstring & text) { OnNumberChanged (RosterField::Gold,       -1, text); });

    for (DxuiComboBox * combo : { &m_status, &m_align })
    {
        combo->SetPopupHost (GetPopupHost());
    }

    m_status.SetSelect ([this] (int index) { OnStatus (index); });
    m_align.SetSelect  ([this] (int index) { if (!m_loading && index >= 0 && index < (int) m_alignShown.size())  { m_session->SetAlignment (m_current, m_alignShown[(size_t) index]);  UpdateState(); } });

    m_returnToTown.SetOnClick ([this]() { m_session->ReturnToTown (m_current); m_joinNote.clear(); RefreshList(); LoadFields(); });
    m_joinParty.SetOnClick    ([this]() { ShowJoinDialog(); });
    m_restore.SetOnClick      ([this]() { m_session->Restore (m_current); RefreshList(); LoadFields(); });
    m_levelButton.SetOnClick  ([this]() { ShowLevelDialog(); });
    m_spellBook.SetOnClick    ([this]() { ShowSpellBook(); });
    m_allItems.SetOnClick     ([this]() { ListItems(); });
    m_grid.SetOnCellChange    ([this] (const WizardrySpellGrid::Cell & cell) { OnSpellCell (cell); });

    m_list.SetTheme               (m_theme);
    m_list.SetOwnerWindow         (GetHwnd());
    m_list.SetColumns             ({ DxuiListView::Column { L"Character", 0, true } });
    m_list.SetShowHeader          (false);
    m_list.SetAlwaysShowSelection (true);
    m_list.SetOutlineFocusedRow   (true);
    m_list.SetRowBackground       (CharacterPanel::GetInsetColor (*m_theme));
    m_list.SetOnSelectionChanged  ([this] (int row) { OnListSelection (row); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::CreateRows
//
//  The header, the two columns and the sections below, in Tab order.
//  Every row is visible for every character, so the sheet keeps one size.
//  The line about the status has room for two lines, with or without text.
//  So do the awards of Wizardry I, II and III, whose abilities never take
//  more than five lines. Wizardry V has one line of marks and deaths, and a
//  Ninja's abilities take six. The heights of the abilities, the items and
//  the note are set by FitRows, within the total of their heights here.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::CreateRows()
{
    using Row = AppleFilePropertiesPanel::Row;

    constexpr int               kRowDip      = s_kRowDip;
    bool                        isWizardry5  = m_session->GetGame() == RosterEditSession::Game::Wizardry5;
    int                         awardsDip    = isWizardry5 ? s_kLineDip : s_kAwardsDip;
    int                         abilitiesDip = (isWizardry5 ? s_kAbilityLinesV : s_kAbilityLines) * s_kNoteLineDip;
    std::vector<Row>            attributes;
    int                         buttonDip    = CharacterPanel::GetButtonWidthDip ({ &m_levelButton, &m_clear, &m_spellBook, &m_allItems, &m_returnToTown, &m_joinParty, &m_restore });



    //  The gap before the second row of items comes off the rows' total.
    m_limits  = { .total         = abilitiesDip + s_kItemsDip + s_kNoteDip - s_kRowGapDip,
                  .abilitiesRoom = abilitiesDip,
                  .line          = s_kNoteLineDip,
                  .equippedMin   = s_kButtonDip,
                  .itemsMax      = s_kItemsDip,
                  .noteMax       = s_kNoteDip };
    m_heights = WizardrySheetLayout::Fit ({}, m_limits);

    for (AppleFilePropertiesPanel * part : { &m_header, &m_attributes, &m_condition, &m_spellsPart, &m_abilitiesPart, &m_locationPart })
    {
        part->SetRowGapDip (s_kRowGapDip);
    }

    m_header.SetLabelWidthDip (s_kFormLabelDip);
    m_header.Init ({ Row { nullptr, { { &m_name, 0 }, { &m_level, s_kLevelDip, true }, { &m_levelButton, buttonDip, true, s_kButtonDip } }, false, kRowDip, true },
                     Row { nullptr, { { &m_identity, 0 }, { &m_exp, s_kExperienceDip, true } }, false, s_kLineDip, true },
                     Row { &m_nameLabel, { { &m_nameEdit, s_kNameDip, false, kRowDip }, { &m_awards, 0 } }, false, (std::max) (awardsDip, kRowDip) } });

    attributes.push_back ({ &m_attrLabel, {}, false, s_kHeadingDip, true });

    for (int i = 0; i < WizardryCharacter::kAttributeCount; i++)
    {
        attributes.push_back ({ &m_attrNames[i], { { &m_attrs[i], s_kAttrInputDip } }, false, kRowDip });
    }

    m_attributes.SetLabelWidthDip (s_kAttrLabelDip);
    m_attributes.Init (std::move (attributes));

    m_condition.SetLabelWidthDip (s_kFormLabelDip);
    m_condition.Init ({ Row { &m_conditionLabel, {}, false, s_kHeadingDip, true },
                        Row { &m_statusLabel,    { { &m_status, s_kComboDip } }, false, kRowDip },
                        Row { nullptr,           { { &m_statusHint, 0 } }, false, s_kStatusHintDip },
                        Row { &m_alignLabel,     { { &m_align,  s_kComboDip } }, false, kRowDip },
                        Row { &m_hpLabel,        { { &m_hpLeft, s_kShortDip }, { &m_hpOf, s_kOfDip }, { &m_hpMost, s_kShortDip } }, false, kRowDip },
                        Row { &m_ageLabel,       { { &m_age,    s_kShortDip }, { &m_ageYears, s_kYearsDip } }, false, kRowDip },
                        Row { &m_goldLabel,      { { &m_gold,   s_kGoldDip } }, false, kRowDip },
                        Row { &m_passwordLabel,  { { &m_password, 0 }, { &m_show, s_kCheckDip, true }, { &m_clear, buttonDip, true, s_kButtonDip } }, false, kRowDip } });

    m_spellsPart.Init ({ Row { nullptr, { { &m_spellsLabel, 0 }, { &m_spellBook, buttonDip, true, s_kButtonDip } }, false, s_kHeadingDip, true },
                         Row { nullptr, { { &m_grid, 0 } }, false, m_grid.GetHeightDip(), true },
                         Row { nullptr, { { &m_spellLine, 0 } }, false, s_kLineDip, true } });

    m_abilitiesPart.Init ({ Row { &m_abilitiesLabel, {}, false, s_kHeadingDip, true },
                            Row { &m_abilities,      {}, false, m_heights.abilities, true } });

    m_locationPart.SetLabelWidthDip (s_kFormLabelDip);
    m_locationPart.Init ({ Row { &m_equippedLabel, { { &m_equipped, 0 }, { &m_allItems, buttonDip, true, s_kButtonDip } }, false, m_heights.equipped },
                           Row { &m_carriedLabel,  { { &m_carried, 0 } }, false, m_heights.carried },
                           Row { &m_locationLabel, { { &m_location, 0 }, { &m_returnToTown, buttonDip, true, s_kButtonDip }, { &m_joinParty, buttonDip, true, s_kButtonDip },
                                                     { &m_restore, buttonDip, true, s_kButtonDip } }, false, kRowDip },
                           Row { &m_note,          {}, false, m_heights.note, true } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::GetFieldLabels
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiLabel *> WizardryCharacterDialog::GetFieldLabels()
{
    std::vector<DxuiLabel *>  labels = { &m_nameLabel, &m_statusLabel, &m_alignLabel, &m_hpLabel, &m_hpOf, &m_ageLabel, &m_ageYears, &m_goldLabel, &m_passwordLabel, &m_equippedLabel, &m_carriedLabel, &m_locationLabel };



    for (DxuiLabel & name : m_attrNames)
    {
        labels.push_back (&name);
    }

    return labels;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::FillList
//
//  The characters in town, those in an active party, those in the maze, then
//  the Lost characters, each in disk order, under a heading.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::FillList()
{
    std::vector<std::vector<DxuiListView::Cell>>        rows;
    std::vector<size_t>                                 town;
    std::vector<size_t>                                 party;
    std::vector<size_t>                                 maze;
    std::vector<size_t>                                 lost    = m_session->GetLost();
    std::pair<const wchar_t *, std::vector<size_t> *>   parts[] = { { L"In town", &town }, { L"In a party", &party }, { L"In the maze", &maze }, { L"Lost", &lost } };



    for (size_t edit : m_session->GetActive())
    {
        std::vector<size_t>  & part = m_session->IsInActiveParty (edit) ? party
                                    : m_session->CanReturnToTown (edit) ? maze
                                                                        : town;

        part.push_back (edit);
    }

    m_rowEdits.clear();

    //  A heading is a muted row of its own; the characters under it are
    //  indented a step, each with its class and level muted after the name.
    for (auto & [heading, part] : parts)
    {
        DxuiListView::Cell  title { heading };

        if (part->empty())
        {
            continue;
        }

        title.dim = true;
        rows.push_back ({ title });
        m_rowEdits.push_back (s_kNoEdit);

        for (size_t edit : *part)
        {
            const WizardryCharacter  & c    = m_session->GetEdit (edit).edited;
            std::wstring               rest = m_session->GetClassName (c.kind) + std::format (L" {}", c.level);
            DxuiListView::Cell         cell { c.name + L"  " + rest };

            cell.treeDepth = 0;
            cell.dimRanges = { { (int) (cell.text.size() - rest.size()), (int) cell.text.size() } };
            rows.push_back ({ cell });
            m_rowEdits.push_back (edit);
        }
    }

    m_list.SetRows (std::move (rows));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::OnListSelection
//
//  A heading can't be selected: the selection moves on to the next
//  character in the direction it moved, or back the other way at the end.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::OnListSelection (int row)
{
    int  step = (row < m_listRow) ? -1 : 1;
    int  next = row;



    //  A click below the rows clears the list's selection.
    if (row < 0 || (size_t) row >= m_rowEdits.size())
    {
        m_list.SetSelectedRow (m_listRow);
        return;
    }

    while (next >= 0 && (size_t) next < m_rowEdits.size() && m_rowEdits[(size_t) next] == s_kNoEdit)
    {
        next += step;
    }

    if (next < 0 || (size_t) next >= m_rowEdits.size())
    {
        next = (m_listRow >= 0 && (size_t) m_listRow < m_rowEdits.size()) ? m_listRow : 1;
    }

    m_listRow = next;
    SelectEdit (m_rowEdits[(size_t) next]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::OnStatus
//
//  Dead, Ashes, and a living status after either can change the hit points
//  left. A Lost character given another status is in another group of the
//  roster. Text in the hit points field that isn't a number isn't replaced
//  until the session has a new value for the field.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::OnStatus (int index)
{
    if (m_loading || index < 0 || index >= (int) m_statusShown.size())
    {
        return;
    }

    m_session->SetStatus (m_current, m_statusShown[(size_t) index]);

    if (!m_session->GetEdit (m_current).unreadable.contains ({ RosterField::HpLeft, -1 }))
    {
        m_loading = true;
        m_hpLeft.SetText (m_session->GetNumberText (m_current, RosterField::HpLeft, -1));
        m_loading = false;
    }

    RefreshList();
    UpdateState();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::IsItemRow
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryCharacterDialog::IsItemRow (int row) const
{
    return row >= 0 && (size_t) row < m_rowEdits.size() && m_rowEdits[(size_t) row] != s_kNoEdit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::OnListKey
//
//  A key that moves in the roster selects the character it lands on.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryCharacterDialog::OnListKey (WPARAM vk)
{
    std::vector<bool>  isItem;
    int                row    = -1;



    for (size_t edit : m_rowEdits)
    {
        isItem.push_back (edit != s_kNoEdit);
    }

    row = WizardryListKeys::GetTargetRow (isItem, m_listRow, vk, m_list.GetVisibleRowCapacity());

    if (row < 0)
    {
        return false;
    }

    if (row != m_listRow)
    {
        SelectEdit (m_rowEdits[(size_t) row]);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::RefreshList
//
//  The list filled again, as after a character moves to another group,
//  with the current character selected.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::RefreshList()
{
    auto  row = m_rowEdits.end();



    FillList();

    row = std::find (m_rowEdits.begin(), m_rowEdits.end(), m_current);

    if (row != m_rowEdits.end())
    {
        m_listRow = (int) (row - m_rowEdits.begin());
        m_list.SetSelectedRow (m_listRow);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::SelectEdit
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::SelectEdit (size_t edit)
{
    auto  row = std::find (m_rowEdits.begin(), m_rowEdits.end(), edit);



    if (row == m_rowEdits.end())
    {
        return;
    }

    m_current = edit;
    m_joinNote.clear();
    m_show.SetChecked (false);
    m_listRow = (int) (row - m_rowEdits.begin());
    m_list.SetSelectedRow (m_listRow);

    LoadFields();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::LoadPassword
//
//  Hidden, the field contains a bullet for each character and can't be
//  edited. With Show checked, the field contains the password to read or
//  change.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::LoadPassword()
{
    const std::wstring  & password = m_session->GetEdit (m_current).edited.password;
    bool                  shown    = m_show.IsChecked();



    m_loading = true;
    m_password.SetText    (shown ? password : std::wstring (password.size(), s_kchBullet));
    m_password.SetEnabled (shown);
    m_loading = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::OnPassword
//
//  A letter typed in lower case is replaced by the one the game reads, with
//  the caret in the same place.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::OnPassword (const std::wstring & text)
{
    std::wstring  typed = text;
    size_t        caret = m_password.GetCaret();



    if (m_loading || !m_show.IsChecked())
    {
        return;
    }

    m_session->SetPassword (m_current, typed);

    if (m_session->GetEdit (m_current).edited.password != typed)
    {
        LoadPassword();
        m_password.SetSelection (caret, caret);
    }

    UpdateState();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::OnName
//
//  A letter that the session changed to upper case is changed in the field,
//  with the caret in the same place.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::OnName (const std::wstring & text)
{
    size_t  caret = m_nameEdit.GetCaret();



    if (m_loading)
    {
        return;
    }

    m_session->SetName (m_current, text);

    if (m_session->GetEdit (m_current).edited.name != text)
    {
        m_loading = true;
        m_nameEdit.SetText      (m_session->GetEdit (m_current).edited.name);
        m_nameEdit.SetSelection (caret, caret);
        m_loading = false;
    }

    RefreshList();
    UpdateState();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::LoadFields
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::LoadFields()
{
    const CharacterEdit      & edit  = m_session->GetEdit (m_current);
    const WizardryCharacter  & c     = edit.edited;
    std::vector<std::wstring>  items;
    WizardryItemLists          lists = m_session->GetItems (m_current);
    auto                       index = [] (const std::vector<int> & shown, int value) { auto found = std::find (shown.begin(), shown.end(), value); return (found == shown.end()) ? -1 : (int) (found - shown.begin()); };



    m_loading = true;

    m_nameEdit.SetText (c.name);
    LoadPassword();
    m_loading = true;

    m_statusShown = m_session->GetStatusChoices (m_current);
    m_alignShown  = m_session->GetAlignmentChoices (m_current);

    for (int status : m_statusShown)
    {
        items.push_back (m_session->GetStatusName (status));
    }

    m_status.SetItems    (items);
    m_status.SetSelected (index (m_statusShown, c.status));
    items.clear();

    for (int alignment : m_alignShown)
    {
        items.push_back (m_session->GetAlignmentName (alignment));
    }

    m_align.SetItems    (items);
    m_align.SetSelected (index (m_alignShown, c.alignment));

    m_level.SetText  (std::format (L"Level {}", c.level));
    m_exp.SetText    (L"Experience " + NumberFormat::FormatInteger ((int64_t) c.experience));
    m_hpLeft.SetText (m_session->GetNumberText (m_current, RosterField::HpLeft,     -1));
    m_hpMost.SetText (m_session->GetNumberText (m_current, RosterField::HpMost,     -1));
    m_age.SetText    (m_session->GetNumberText (m_current, RosterField::Age,        -1));
    m_gold.SetText   (m_session->GetNumberText (m_current, RosterField::Gold,       -1));

    for (int i = 0; i < WizardryCharacter::kAttributeCount; i++)
    {
        m_attrs[i].SetText (m_session->GetNumberText (m_current, RosterField::Attribute, i));
    }

    m_awards.SetText      (m_session->GetAwardsLine (m_current));
    m_equipped.SetText    (WizardryItemLists::Join (lists.equipped));
    m_carried.SetText     (WizardryItemLists::Join (lists.carried));
    m_allItems.SetEnabled (!lists.IsEmpty());

    m_loading = false;

    LoadSpells();
    UpdateState();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::OnNumberChanged
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::OnNumberChanged (RosterField field, int attribute, const std::wstring & text)
{
    if (m_loading)
    {
        return;
    }

    m_session->SetNumber (m_current, field, attribute, text);
    UpdateState();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::UpdateState
//
//  The label of each invalid field in red, the identity line, the note
//  with the fields' messages and the warnings, the location's action, and
//  OK.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::UpdateState()
{
    const CharacterEdit                  & edit     = m_session->GetEdit (m_current);
    const WizardryCharacter              & c        = edit.edited;
    std::vector<CharacterEdit::Problem>    problems = m_session->GetProblems (m_current);
    std::wstring                           note;
    std::pair<RosterField, DxuiLabel *>    labels[] = { { RosterField::Name, &m_nameLabel }, { RosterField::Password, &m_passwordLabel }, { RosterField::Alignment, &m_alignLabel }, { RosterField::HpLeft, &m_hpLabel },
                                                        { RosterField::HpMost, &m_hpLabel }, { RosterField::Age, &m_ageLabel }, { RosterField::Gold, &m_goldLabel },
                                                        { RosterField::Attribute, &m_attrLabel } };
    bool                                   isLost   = c.status == WizardryCharacter::kStatusLost;
    bool                                   inMaze   = m_session->CanReturnToTown (m_current);
    std::wstring                           reason;



    for (auto & [field, label] : labels)
    {
        label->SetTextRole (DxuiTextRole::Muted);
    }

    for (const CharacterEdit::Problem & problem : problems)
    {
        for (auto & [field, label] : labels)
        {
            if (field == problem.field)
            {
                label->SetTextRole (DxuiTextRole::Error);
            }
        }

        note += (note.empty() ? L"" : L"\n") + problem.message;
    }

    for (const std::wstring & warning : m_session->GetWarnings (m_current))
    {
        note += (note.empty() ? L"" : L"\n") + warning;
    }

    if (!m_joinNote.empty())
    {
        note += (note.empty() ? L"" : L"\n") + m_joinNote;
    }

    m_identity.SetText (WizardryCharacterText::GetIdentityLine (m_session->GetAlignmentName (c.alignment), m_session->GetRaceName (c.race), m_session->GetClassName (c.kind)));
    m_name.SetText     (c.name);
    m_note.SetText     (note);
    m_note.SetTextRole (problems.empty() ? DxuiTextRole::Muted : DxuiTextRole::Error);
    m_location.SetText (m_session->DescribeLocation (m_current));
    m_statusHint.SetText (WizardryCharacterText::GetStatusHint (c.status));

    //  Only the action that applies to where the character is.
    m_location.SetVisible     (!isLost);
    m_returnToTown.SetVisible (!isLost && inMaze);
    m_joinParty.SetVisible    (!isLost && !inMaze);
    m_restore.SetVisible      (isLost);
    m_hpLeft.SetEnabled       (!c.IsDead());
    m_joinParty.SetEnabled    (m_session->CanJoinAnyParty (m_current));
    m_levelButton.SetEnabled  (m_session->CanChangeLevel (reason));
    m_levelReason = reason;

    if (m_undo != nullptr)
    {
        m_undo->SetEnabled (edit.IsChanged());
    }

    if (m_ok != nullptr)
    {
        m_ok->SetEnabled (m_session->CanCommit());
    }

    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::Relayout
//
//  Sections and rows that appear or go away move the ones below them.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::Relayout()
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
//  WizardryCharacterDialog::ShowJoinDialog
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::ShowJoinDialog()
{
    size_t  member = 0;



    if (!WizardryJoinDialog::Show (GetHwnd(), m_theme, *m_session, m_current, member))
    {
        return;
    }

    m_session->JoinParty (m_current, member);
    m_joinNote = m_session->GetJoinNote();
    RefreshList();
    LoadFields();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::ShowTip
//
//  With the pointer over a disabled Level up... button, the tip has the reason.
//  Over the location, it has what the location means, if it has a tip. Over
//  text that is cut off, it has all of it.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::ShowTip (const DxuiMouseEvent & ev)
{
    int64_t       now         = (int64_t) GetTickCount64();
    RECT          rect        = m_levelButton.GetBounds();
    RECT          location    = m_location.GetBounds();
    POINT         pt          = { ev.positionDip.x, ev.positionDip.y };
    std::wstring  locationTip = m_location.IsVisible() ? m_session->GetLocationTip (m_current) : std::wstring();
    DxuiLabel   * cut         = nullptr;



    if (ev.kind != DxuiMouseEventKind::Move)
    {
        return;
    }

    for (DxuiLabel * label : { &m_awards, &m_statusHint, &m_abilities, &m_equipped, &m_carried, &m_note })
    {
        RECT  bounds = label->GetBounds();

        if (label->IsVisible() && PtInRect (&bounds, pt) && label->IsHeightCutOff())
        {
            cut = label;
        }
    }

    if (!m_levelReason.empty() && PtInRect (&rect, pt))
    {
        m_tip.RequestShow (rect, m_levelReason, now);
    }
    else if (!locationTip.empty() && PtInRect (&location, pt))
    {
        m_tip.RequestShow (location, locationTip, now);
    }
    else if (cut != nullptr)
    {
        m_tip.RequestShow (cut->GetBounds(), cut->GetText(), now);
    }
    else
    {
        m_tip.RequestHide (now);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::FitRows
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryCharacterDialog::FitRows()
{
    WizardrySheetLayout::Heights  rows = WizardrySheetLayout::Fit ({ .abilities = CharacterPanel::GetTextHeightDip (m_abilities),
                                                                     .equipped  = CharacterPanel::GetTextHeightDip (m_equipped),
                                                                     .carried   = CharacterPanel::GetTextHeightDip (m_carried),
                                                                     .note      = CharacterPanel::GetTextHeightDip (m_note) }, m_limits);



    if (rows == m_heights)
    {
        return false;
    }

    m_heights = rows;

    m_abilitiesPart.SetRowHeightDip (s_kAbilitiesRow, rows.abilities);
    m_locationPart.SetRowHeightDip  (s_kEquippedRow,  rows.equipped);
    m_locationPart.SetRowHeightDip  (s_kCarriedRow,   rows.carried);
    m_locationPart.SetRowHeightDip  (s_kNoteRow,      rows.note);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::OnDialogTick
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::OnDialogTick()
{
    m_tip.Tick ((int64_t) GetTickCount64());
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::Paint
//
//  The margins around the card in a shade apart from the card's fill.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT  bounds = GetBounds();



    painter.FillRect ((float) bounds.left, (float) bounds.top, (float) (bounds.right - bounds.left), (float) (bounds.bottom - bounds.top), theme.Background());

    DxuiDialogWindow::Paint (painter, text, theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::ShowLevelDialog
//
//  The list and the fields are then filled again for the new level.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::ShowLevelDialog()
{
    if (!WizardryLevelDialog::Show (GetHwnd(), m_theme, *m_session, m_current, m_random))
    {
        return;
    }

    FillList();
    SelectEdit (m_current);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::LoadSpells
//
//  The spell grid, the spells known, and the abilities, with the swings per
//  round and the to-hit bonus on the first line.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::LoadSpells()
{
    const WizardryCharacter                                   & c       = m_session->GetEdit (m_current).edited;
    RosterEditSession::Game                                     game    = m_session->GetGame();
    WizardryLevelRules::SpellPoints                             mage    = {};
    WizardryLevelRules::SpellPoints                             priest  = {};
    std::array<std::wstring, WizardryCharacter::kSpellLevels>   cells[2];
    std::vector<std::wstring>                                   all;
    std::wstring                                                abilities = std::format (L"Swings per round: {}", m_session->GetSwings (m_current));
    std::wstring                                                separator = std::format (L" {} ", s_kpszMiddleDot);



    m_mageNames   = {};
    m_priestNames = {};

    WizardryLevelRules::GetSpellPoints (game, c.kind, c.level, c.spellsKnown, mage, priest);

    for (int index : m_session->GetKnownSpells (m_current))
    {
        const WizardrySpell  * spell = WizardrySpells::FindSpell (game, index);

        if (spell == nullptr || spell->level < 1 || spell->level > WizardryCharacter::kSpellLevels)
        {
            continue;
        }

        (spell->isMage ? m_mageNames : m_priestNames)[(size_t) spell->level - 1].push_back (spell->name);
        all.push_back (spell->name);
    }

    for (int i = 0; i < WizardryCharacter::kSpellLevels; i++)
    {
        cells[0][(size_t) i] = WizardryCharacterText::GetSpellCell (c.mageSp[i],   mage[(size_t) i]);
        cells[1][(size_t) i] = WizardryCharacterText::GetSpellCell (c.priestSp[i], priest[(size_t) i]);
    }

    for (const std::wstring & line : m_session->GetAbilities (m_current))
    {
        abilities += separator + line;
        separator  = L"\n";
    }

    m_spellSummary = WizardryCharacterText::GetKnownSpellsLine (all);

    m_grid.SetRow       (true,  cells[0]);
    m_grid.SetRow       (false, cells[1]);
    m_spellLine.SetText (m_spellSummary);
    m_abilities.SetText (abilities);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::OnSpellCell
//
//  The line under the grid lists the spells of the active cell's kind and
//  level and the casts left, or with no active cell, all of the character's
//  known spells.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::OnSpellCell (const WizardrySpellGrid::Cell & cell)
{
    if (!cell.isValid)
    {
        m_spellLine.SetText (m_spellSummary);
    }
    else
    {
        const WizardryCharacter &        c     = m_session->GetEdit (m_current).edited;
        size_t                           level = (size_t) cell.level;
        WizardryLevelRules::SpellPoints  mage;
        WizardryLevelRules::SpellPoints  priest;

        WizardryLevelRules::GetSpellPoints (m_session->GetGame(), c.kind, c.level, c.spellsKnown, mage, priest);

        m_spellLine.SetText (WizardryCharacterText::GetLevelSpellsLine (cell.isMage, cell.level + 1, (cell.isMage ? c.mageSp : c.priestSp)[level], (cell.isMage ? mage : priest)[level], (cell.isMage ? m_mageNames : m_priestNames)[level]));
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::ShowSpellBook
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::ShowSpellBook()
{
    WizardrySpellBook  book (*m_session, m_current);



    if (!WizardrySpellBookDialog::Show (GetHwnd(), m_theme, book) || !book.ApplyTo (*m_session, m_current))
    {
        return;
    }

    LoadSpells();
    UpdateState();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::ListItems
//
//  Every item, one on each line, since a row of items has room for two lines.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::ListItems()
{
    std::wstring  title = std::format (L"{}: Items", m_session->GetEdit (m_current).edited.name);
    std::wstring  text  = m_session->GetItems (m_current).GetText();



    DxuiMessageBox (GetHwnd(), m_theme, text.c_str(), title.c_str(), MB_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::Commit
//
//  False, after a message box, when nothing could be written.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryCharacterDialog::Commit()
{
    IRosterWriteTarget::Outcome  outcome;



    if (!m_session->CanCommit())
    {
        return false;
    }

    outcome = m_session->Commit (*m_target);

    if (!outcome.succeeded)
    {
        DxuiMessageBox (GetHwnd(), m_theme, outcome.message.c_str(), L"Edit characters", MB_OK | MB_ICONWARNING);
    }

    return outcome.succeeded;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::Cancel
//
//  Cancel, Esc and the close box. Unsaved changes are discarded only after
//  the message box, where Enter and Esc go back to the editor.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::Cancel()
{
    std::wstring  question = m_session->GetDiscardQuestion();
    int           choice   = IDOK;



    if (!question.empty())
    {
        choice = DxuiMessageBox (GetHwnd(), m_theme, question.c_str(), L"Edit characters", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2, { L"Discard", L"Keep editing" });
    }

    if (choice == IDOK)
    {
        EndDialog (IDCANCEL);
    }
}





