#include "Pch.h"

#include "CassoExplorer/UltimaCharacterDialog.h"
#include "CassoExplorer/Model/IRosterWriteTarget.h"
#include "CassoExplorer/Model/UltimaCharacterText.h"
#include "CassoExplorer/Model/WizardryListKeys.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"
#include "Core/NumberFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPanel::OnMouse
//
//  The inventory has the pointer while it drags, wherever the pointer goes. A
//  heading in it is never pressed, hovered or selected.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaCharacterPanel::OnMouse (const DxuiMouseEvent & ev)
{
    RECT   bounds   = m_items->GetBounds();
    POINT  point    = { ev.positionDip.x, ev.positionDip.y };
    bool   isInside = m_items->IsInteracting() || PtInRect (&bounds, point);
    bool   isTaken  = false;



    if (!isInside)
    {
        m_items->SetHoveredRow (-1);

        return CharacterPanel::OnMouse (ev);
    }

    OnEveryMouse (ev);

    isTaken = IsHeadingPress (*m_items, ev, m_isInventoryRow) || m_items->AsControl().OnMouse (ev);

    if (m_items->GetHoveredRow() >= 0 && !m_isInventoryRow (m_items->GetHoveredRow()))
    {
        m_items->SetHoveredRow (-1);
    }

    if (isTaken && ev.kind == DxuiMouseEventKind::Down)
    {
        m_onItemListPressed();
    }

    return isTaken;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPanel::OnDescendantKey
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaCharacterPanel::OnDescendantKey (const DxuiKeyEvent & ev)
{
    bool  isMove = ev.kind == DxuiKeyEventKind::Down && !ev.alt && !ev.ctrl && WizardryListKeys::IsMoveKey (ev.vk);



    if (isMove && m_items->IsListFocused())
    {
        return m_onItemListKey (ev.vk);
    }

    return CharacterPanel::OnDescendantKey (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::Show
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaCharacterDialog::Show (HWND owner, const IDxuiTheme * theme, const std::wstring & title, UltimaEditSession & session, IRosterWriteTarget & target)
{
    HRESULT                                  hr           = S_OK;
    std::unique_ptr<UltimaCharacterDialog>   dialog       = std::make_unique<UltimaCharacterDialog>();
    DxuiWindow::CreateParams                 params;
    bool                                     hasCharacter = std::ranges::any_of (session.GetEntries(), [] (const UltimaEditSession::Entry & entry) { return entry.kind != UltimaEditSession::Entry::Kind::Party; });



    if (!hasCharacter)
    {
        return false;
    }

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

    if (FAILED (hr))
    {
        return false;
    }

    dialog->SetTheme (theme);

    return dialog->ShowModalDialog (IDOK) == IDOK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::OnCreate()
{
    std::vector<AppleFilePropertiesPanel *>  sections;



    FillList();
    m_current = *m_rowEntries[(size_t) GetItemRow (GetIsItem (m_rowEntries), 0, 0)];

    CreateFields();
    CreateLists();
    StyleLabels();
    CreateRows();

    if (!m_rowItems.empty())
    {
        sections.push_back (&m_inventoryPart);
    }

    sections.push_back (&m_flagsPart);

    m_body = CreateDialogContent<UltimaCharacterPanel>();
    m_body->Init ({ &m_list, &m_header, &m_attributes, &m_condition, sections, s_kAttrColumnDip });
    m_body->SetItemList          (&m_items);
    m_body->SetIsInventoryRow    ([this] (int row) { return row >= 0 && (size_t) row < m_rowItems.size() && m_rowItems[(size_t) row].has_value(); });
    m_body->SetOnItemListKey     ([this] (WPARAM vk) { return OnItemListKey (vk); });
    m_body->SetOnItemListPressed ([this]() { FocusControl (&m_items); });
    m_body->SetOnChildPressed    ([this] (IDxuiControl * child) { FocusControl (child); });
    m_body->SetOnMouse           ([this] (const DxuiMouseEvent & ev) { ShowTip (ev); });
    m_body->SetIsItemRow         ([this] (int row) { return row >= 0 && (size_t) row < m_rowEntries.size() && m_rowEntries[(size_t) row].has_value(); });
    m_body->SetOnListKey         ([this] (WPARAM vk) { return OnListKey (vk); });
    m_body->SetTextRenderer      (GetTextRenderer());

    m_tip.SetPopupHost (GetPopupHost());
    m_tip.SetTheme     (*m_theme);
    SetDialogTickIntervalMs (s_kTipTickMs);

    for (AppleFilePropertiesPanel * part : { &m_header, &m_attributes, &m_condition, &m_inventoryPart, &m_flagsPart })
    {
        part->SetOnChildPressed ([this] (IDxuiControl * child) { FocusControl (child); });
    }

    m_undo = AddDialogButton (L"Undo changes", 0, DxuiButtonRow::Anchor::Left);
    m_undo->SetOnClick ([this]() { m_session->UndoChanges (m_current); RefreshList(); LoadFields(); FocusControl (&m_list); });

    m_ok = AddDialogButton (L"OK", IDOK);
    m_ok->SetOnClick ([this]() { if (Commit()) { EndDialog (IDOK); } });
    AddDialogButton (L"Cancel", IDCANCEL)->SetOnClick ([this]() { Cancel(); });

    SetKeys();
    SetTabOrder();
    SelectEntry (m_current);
    SetInitialFocus (&m_list);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::HasSpin
//
//  Up and down buttons are for small numbers only.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaCharacterDialog::HasSpin (Id id)
{
    return id == Id::Attribute || id == Id::MagicPoints;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::HasLevelDialog
//
//  The games whose experience and most hit points are edited by level. In the
//  dialog itself they are read-only.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaCharacterDialog::HasLevelDialog() const
{
    using Game = UltimaSavedGame::Game;

    Game  game = m_session->GetGame();



    return game == Game::Ultima3 || game == Game::Ultima4 || game == Game::Ultima5;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::CreateFields
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::CreateFields()
{
    for (const UltimaField & field : m_session->GetFields (m_current))
    {
        CreateField (field);
    }

    for (const UltimaCharacterText::ItemGroup & group : UltimaCharacterText::GetItemGroups (m_session->GetFields (m_current)))
    {
        m_rowItems.push_back (std::nullopt);
        m_rowItems.insert    (m_rowItems.end(), group.fields.begin(), group.fields.end());
    }

    StyleInput (m_nameEdit);
    StyleInput (m_count);
    m_nameEdit.SetOnChange ([this] (const std::wstring & text) { OnName  (text); });
    m_count.SetOnChange    ([this] (const std::wstring & text) { OnCount (text); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::CreateField
//
//  The control of one field. The counts of items are in the inventory list
//  instead.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::CreateField (const UltimaField & field)
{
    size_t  digits = std::to_wstring (UltimaFields::GetMost (field.encoding)).size();



    switch (field.id)
    {
        case Id::Name:
            m_nameEdit.SetMaxLength ((size_t) field.most);
            break;

        case Id::Experience:
            if (HasLevelDialog())
            {
                break;
            }

            [[fallthrough]];

        case Id::Attribute:
        case Id::HitPointsLeft:
        case Id::HitPointsMost:
        case Id::MagicPoints:
        case Id::Food:
        case Id::Gold:
        {
            std::unique_ptr<Number>  number = std::make_unique<Number>();
            Number                 * raw    = number.get();

            raw->field = field;
            raw->label.SetText (field.label);
            StyleInput (raw->input);
            raw->input.SetMaxLength (digits);
            raw->input.SetOnChange  ([this, raw] (const std::wstring & text) { OnNumber (*raw, text); });
            m_numbers.push_back (std::move (number));
            break;
        }

        case Id::Status:
        case Id::EquippedWeapon:
        case Id::EquippedArmor:
        {
            std::unique_ptr<Choice>  choice = std::make_unique<Choice>();
            Choice                 * raw    = choice.get();

            raw->field = field;
            raw->label.SetText (field.label);
            raw->combo.SetPopupHost (GetPopupHost());
            raw->combo.SetSelect    ([this, raw] (int index) { OnChoice (*raw, index); });
            m_choices.push_back (std::move (choice));
            break;
        }

        case Id::Mark:
        case Id::Card:
        {
            std::unique_ptr<Flag>  flag = std::make_unique<Flag>();
            Flag                 * raw  = flag.get();

            raw->field = field;
            raw->box.SetLabel           (field.label);
            raw->box.SetSingleLineLabel (true);
            raw->box.SetOnChange        ([this, raw] (bool isChecked) { m_session->SetFlag (m_current, raw->field, isChecked); UpdateState(); });
            m_flags.push_back (std::move (flag));
            break;
        }

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::StyleInput
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::StyleInput (DxuiTextInput & input)
{
    input.SetTheme        (m_theme);
    input.SetHwnd         (GetHwnd());
    input.SetTextRenderer (GetTextRenderer());
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::CreateLists
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::CreateLists()
{
    for (DxuiListView * list : { &m_list, &m_items })
    {
        list->SetTheme               (m_theme);
        list->SetOwnerWindow         (GetHwnd());
        list->SetAlwaysShowSelection (true);
        list->SetOutlineFocusedRow   (true);
        list->SetRowBackground       (CharacterPanel::GetInsetColor (*m_theme));
    }

    m_list.SetColumns             ({ DxuiListView::Column { L"Character", 0, true } });
    m_list.SetShowHeader          (false);
    m_list.SetOnSelectionChanged  ([this] (int row) { OnListSelection (row); });

    m_items.SetColumns            ({ DxuiListView::Column { L"Item", 0, true }, DxuiListView::Column { L"Count", s_kCountColumnDip, false, DxuiTextHAlign::Right } });
    m_items.SetShowHeader         (true);
    m_items.SetOnSelectionChanged ([this] (int row) { SelectItem (row); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::StyleLabels
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::StyleLabels()
{
    std::vector<DxuiLabel *>  labels = { &m_nameLabel, &m_hpOf, &m_magicMost, &m_countLabel, &m_marksLabel, &m_cardsLabel };



    for (const std::unique_ptr<Number> & number : m_numbers)
    {
        labels.push_back (&number->label);
    }

    for (const std::unique_ptr<Choice> & choice : m_choices)
    {
        labels.push_back (&choice->label);
    }

    for (DxuiLabel * label : { &m_level, &m_exp, &m_identity })
    {
        ExplorerTextStyles::Apply (*label, ExplorerTextStyles::kFormLabel);
    }

    for (DxuiLabel * label : labels)
    {
        ExplorerTextStyles::Apply (*label, ExplorerTextStyles::kPropertiesLabel);
        label->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    }

    for (DxuiLabel * heading : { &m_attrLabel, &m_conditionLabel, &m_inventoryLabel })
    {
        ExplorerTextStyles::Apply (*heading, ExplorerTextStyles::kPropertiesLabel);
        heading->SetFontSizeDip (s_kHeadingFontDip);
        heading->SetTextAlign   (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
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
    m_countLabel.SetText     (L"Count");
    m_marksLabel.SetText     (L"Marks");
    m_cardsLabel.SetText     (L"Cards");
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::CreateRows
//
//  The same rows for every character, so the dialog has one size.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::CreateRows()
{
    std::vector<Row>  header = { Row { nullptr, { { &m_name, 0 }, { &m_level, s_kLevelDip, true } }, false, s_kRowDip, true },
                                 Row { nullptr, { { &m_identity, 0 }, { &m_exp, s_kExperienceDip, true } }, false, s_kLineDip, true } };
    bool              isNameEdited = m_session->GetEdit (m_current).Find (Id::Name) != nullptr;



    for (AppleFilePropertiesPanel * part : { &m_header, &m_attributes, &m_condition, &m_inventoryPart, &m_flagsPart })
    {
        part->SetRowGapDip     (s_kRowGapDip);
        part->SetLabelWidthDip (s_kFormLabelDip);
    }

    if (isNameEdited)
    {
        header.push_back ({ &m_nameLabel, { { &m_nameEdit, s_kNameDip } }, false, s_kRowDip });
    }

    m_header.Init (std::move (header));

    AddAttributes();
    AddCondition();
    AddInventory();
    AddFlags();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::AddAttributes
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::AddAttributes()
{
    std::vector<Row>  rows = { Row { &m_attrLabel, {}, false, s_kHeadingDip, true } };



    for (const std::unique_ptr<Number> & number : m_numbers)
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
//  UltimaCharacterDialog::AddCondition
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::AddCondition()
{
    std::vector<Row>  rows = { Row { &m_conditionLabel, {}, false, s_kHeadingDip, true } };
    Number          * most = FindNumber (Id::HitPointsMost);



    for (Id id : { Id::Status, Id::HitPointsLeft, Id::MagicPoints, Id::Experience, Id::Food, Id::Gold, Id::EquippedWeapon, Id::EquippedArmor })
    {
        Number  * number = FindNumber (id);
        Choice  * choice = FindChoice (id);
        Row       row;

        if (choice != nullptr)
        {
            row = { &choice->label, { { &choice->combo, s_kComboDip } } };
        }
        else if (number == nullptr)
        {
            continue;
        }
        else if (id == Id::HitPointsLeft && most != nullptr)
        {
            row = { &number->label, { { &number->input, s_kShortDip }, { &m_hpOf, s_kOfDip }, { &most->input, s_kShortDip } } };
        }
        else if (id == Id::MagicPoints)
        {
            row = { &number->label, { { &number->input, s_kShortDip }, { &m_magicMost, s_kMostDip } } };
        }
        else
        {
            row = { &number->label, { { &number->input, s_kLongDip } } };
        }

        row.heightDip = s_kRowDip;
        rows.push_back (std::move (row));
    }

    m_condition.Init (std::move (rows));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::AddInventory
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::AddInventory()
{
    m_inventoryPart.Init ({ Row { &m_inventoryLabel, {}, false, s_kHeadingDip, true },
                            Row { nullptr, { { &m_items, 0 } }, false, s_kItemListDip, true },
                            Row { &m_countLabel, { { &m_count, s_kShortDip, false, s_kRowDip } }, false, s_kCountRowDip } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::AddFlags
//
//  The check boxes, then the note.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::AddFlags()
{
    std::vector<Row>  rows;



    for (auto [id, label] : { std::pair { Id::Mark, &m_marksLabel }, std::pair { Id::Card, &m_cardsLabel } })
    {
        Row  row = { label, {}, false, s_kRowDip };

        for (const std::unique_ptr<Flag> & flag : m_flags)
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

    rows.push_back ({ &m_note, {}, false, s_kNoteDip, true });
    m_flagsPart.Init (std::move (rows));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::FindNumber
//
////////////////////////////////////////////////////////////////////////////////

UltimaCharacterDialog::Number * UltimaCharacterDialog::FindNumber (Id id, int index) const
{
    auto  found = std::ranges::find_if (m_numbers, [id, index] (const std::unique_ptr<Number> & number) { return number->field.id == id && number->field.index == index; });



    return found == m_numbers.end() ? nullptr : found->get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::FindChoice
//
////////////////////////////////////////////////////////////////////////////////

UltimaCharacterDialog::Choice * UltimaCharacterDialog::FindChoice (Id id) const
{
    auto  found = std::ranges::find_if (m_choices, [id] (const std::unique_ptr<Choice> & choice) { return choice->field.id == id; });



    return found == m_choices.end() ? nullptr : found->get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::SetTabOrder
//
//  The list, the name, down the attributes, down the condition column, then
//  the inventory and the check boxes. The dialog's buttons are next, in their
//  row's order.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::SetTabOrder()
{
    std::vector<IDxuiControl *>  order = { &m_list, &m_nameEdit };
    int                          index = 0;



    for (const std::unique_ptr<Number> & number : m_numbers)
    {
        if (number->field.id == Id::Attribute)
        {
            order.push_back (&number->input);
        }
    }

    for (Id id : { Id::Status, Id::HitPointsLeft, Id::HitPointsMost, Id::MagicPoints, Id::Experience, Id::Food, Id::Gold, Id::EquippedWeapon, Id::EquippedArmor })
    {
        Number  * number = FindNumber (id);
        Choice  * choice = FindChoice (id);

        if (number != nullptr)
        {
            order.push_back (&number->input);
        }
        else if (choice != nullptr)
        {
            order.push_back (&choice->combo);
        }
    }

    order.push_back (&m_items);
    order.push_back (&m_count);

    for (const std::unique_ptr<Flag> & flag : m_flags)
    {
        order.push_back (&flag->box);
    }

    for (IDxuiControl * control : order)
    {
        control->SetTabIndex (index++);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::SetKeys
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::SetKeys()
{
    std::vector<std::pair<WPARAM, IDxuiControl *>>  keys    = { { 'N', &m_list }, { 'A', &m_nameEdit }, { 'I', &m_items }, { 'C', &m_count }, { 'U', m_undo } };
    const std::pair<WPARAM, Id>                     byId[]  = { { 'T', Id::Attribute }, { 'S', Id::Status }, { 'H', Id::HitPointsLeft }, { 'M', Id::MagicPoints }, { 'E', Id::Experience },
                                                                { 'F', Id::Food }, { 'G', Id::Gold }, { 'W', Id::EquippedWeapon }, { 'R', Id::EquippedArmor } };



    for (const auto & [key, id] : byId)
    {
        Number  * number = FindNumber (id);
        Choice  * choice = FindChoice (id);

        if (number != nullptr)
        {
            keys.push_back ({ key, &number->input });
        }
        else if (choice != nullptr)
        {
            keys.push_back ({ key, &choice->combo });
        }
    }

    if (!m_flags.empty())
    {
        keys.push_back ({ 'K', &m_flags.front()->box });
    }

    SetAccessKeys (std::move (keys));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::FillList
//
//  The members in party order, then the other characters, under headings.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::FillList()
{
    using Kind = UltimaEditSession::Entry::Kind;

    std::vector<std::vector<DxuiListView::Cell>>  rows;
    const std::pair<const wchar_t *, Kind>        groups[] = { { L"In the party", Kind::Member }, { L"Not in the party", Kind::Other } };
    const std::vector<UltimaEditSession::Entry> & entries  = m_session->GetEntries();



    m_rowEntries.clear();

    for (const auto & [heading, kind] : groups)
    {
        DxuiListView::Cell  title { heading };

        if (std::ranges::none_of (entries, [kind] (const UltimaEditSession::Entry & entry) { return entry.kind == kind; }))
        {
            continue;
        }

        title.dim = true;
        rows.push_back ({ title });
        m_rowEntries.push_back (std::nullopt);

        for (size_t i = 0; i < entries.size(); i++)
        {
            size_t              mutedAt = 0;
            DxuiListView::Cell  cell;

            if (entries[i].kind != kind)
            {
                continue;
            }

            cell.text      = UltimaCharacterText::GetListRow (m_session->GetName (i), entries[i].className, m_session->GetLevel (i), mutedAt);
            cell.treeDepth = 0;
            cell.dimRanges = { { (int) mutedAt, (int) cell.text.size() } };
            rows.push_back ({ cell });
            m_rowEntries.push_back (i);
        }
    }

    m_list.SetRows (std::move (rows));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::RefreshList
//
//  The list filled again, as after an edit of the name.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::RefreshList()
{
    FillList();
    m_list.SetSelectedRow (m_listRow);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::GetItemRow
//
//  The item at `row`, or for a heading, the next item in the direction the
//  selection moved. With no item there, or no row, it is `previous`.
//
////////////////////////////////////////////////////////////////////////////////

int UltimaCharacterDialog::GetItemRow (const std::vector<bool> & isItem, int row, int previous)
{
    int  step = row < previous ? -1 : 1;
    int  next = row;



    while (next >= 0 && (size_t) next < isItem.size() && !isItem[(size_t) next])
    {
        next += step;
    }

    return next >= 0 && (size_t) next < isItem.size() ? next : previous;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::OnListSelection
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::OnListSelection (int row)
{
    int  next = GetItemRow (GetIsItem (m_rowEntries), row, m_listRow);



    m_list.SetSelectedRow (next);

    if (next != m_listRow)
    {
        SelectEntry (*m_rowEntries[(size_t) next]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::SelectEntry
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::SelectEntry (size_t entry)
{
    auto  row = std::ranges::find (m_rowEntries, std::optional<size_t> (entry));



    if (row == m_rowEntries.end())
    {
        return;
    }

    m_current = entry;
    m_listRow = (int) (row - m_rowEntries.begin());
    m_list.SetSelectedRow (m_listRow);

    LoadFields();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::OnListKey
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaCharacterDialog::OnListKey (WPARAM vk)
{
    int  row = WizardryListKeys::GetTargetRow (GetIsItem (m_rowEntries), m_listRow, vk, m_list.GetVisibleRowCapacity());



    if (row >= 0 && row != m_listRow)
    {
        SelectEntry (*m_rowEntries[(size_t) row]);
    }

    return row >= 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::OnItemListKey
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaCharacterDialog::OnItemListKey (WPARAM vk)
{
    int  row = WizardryListKeys::GetTargetRow (GetIsItem (m_rowItems), m_itemRow, vk, m_items.GetVisibleRowCapacity());



    if (row >= 0)
    {
        SelectItem (row);
    }

    return row >= 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::FillItems
//
//  The items under a heading for each kind, those the character doesn't have
//  muted.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::FillItems()
{
    std::vector<std::vector<DxuiListView::Cell>>  rows;
    std::vector<UltimaCharacterText::ItemGroup>   groups = UltimaCharacterText::GetItemGroups (m_session->GetFields (m_current));



    for (const UltimaCharacterText::ItemGroup & group : groups)
    {
        DxuiListView::Cell  title { group.heading };

        title.dim = true;
        rows.push_back ({ title, DxuiListView::Cell() });

        for (const UltimaField & field : group.fields)
        {
            DxuiListView::Cell  item  { field.label };
            DxuiListView::Cell  count { m_session->GetNumberText (m_current, field.id, field.index) };

            item.treeDepth = 0;
            item.dim       = count.text == L"0";
            count.dim      = item.dim;
            rows.push_back ({ item, count });
        }
    }

    m_items.SetRows (std::move (rows));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::SelectItem
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::SelectItem (int row)
{
    m_itemRow = GetItemRow (GetIsItem (m_rowItems), row, m_itemRow);
    m_items.SetSelectedRow (m_itemRow);

    LoadCount();
    UpdateState();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::LoadFields
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::LoadFields()
{
    const UltimaEditSession::Entry  & entry = m_session->GetEntries()[m_current];
    const UltimaEntryEdit           & edit  = m_session->GetEdit (m_current);



    m_loading = true;

    m_identity.SetText (UltimaCharacterText::GetIdentityLine (entry.race, entry.className, entry.sex));
    m_nameEdit.SetText (m_session->GetName (m_current));

    for (const std::unique_ptr<Number> & number : m_numbers)
    {
        LoadNumber (*number);
    }

    for (const std::unique_ptr<Choice> & choice : m_choices)
    {
        std::vector<std::wstring>  names;
        int                        value = (int) edit.Find (choice->field.id)->edited;

        choice->values.clear();

        if (choice->field.id == Id::Status)
        {
            for (wchar_t status : edit.GetStatusChoices())
            {
                choice->values.push_back (status);
                names.push_back (m_session->GetStatusName (status));
            }
        }
        else
        {
            for (auto & [item, name] : m_session->GetEquippedChoices (m_current, choice->field))
            {
                choice->values.push_back (item);
                names.push_back (name);
            }
        }

        choice->combo.SetItems    (names);
        choice->combo.SetSelected ((int) (std::ranges::find (choice->values, value) - choice->values.begin()));
    }

    for (const std::unique_ptr<Flag> & flag : m_flags)
    {
        flag->box.SetChecked (edit.Find (flag->field.id, flag->field.index)->edited != 0);
    }

    m_loading = false;

    FillItems();
    SelectItem (m_itemRow < 0 ? 0 : m_itemRow);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::LoadNumber
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::LoadNumber (Number & number)
{
    bool  wasLoading = m_loading;



    m_loading = true;

    if (HasSpin (number.field.id))
    {
        number.input.SetSpinRange ((int) number.field.least, (int) m_session->GetEdit (m_current).GetMost (number.field));
    }

    number.input.SetText (m_session->GetNumberText (m_current, number.field.id, number.field.index));
    m_loading = wasLoading;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::LoadCount
//
//  The count of the selected item.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::LoadCount()
{
    if (m_itemRow < 0 || !m_rowItems[(size_t) m_itemRow].has_value())
    {
        return;
    }

    const UltimaField  & item = *m_rowItems[(size_t) m_itemRow];

    m_loading = true;
    m_count.SetSpinRange ((int) item.least, (int) item.most);
    m_count.SetMaxLength (std::to_wstring (item.most).size());
    m_count.SetText      (m_session->GetNumberText (m_current, item.id, item.index));
    m_loading = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::OnName
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::OnName (const std::wstring & text)
{
    if (m_loading)
    {
        return;
    }

    m_session->SetName (m_current, text);
    RefreshList();
    UpdateState();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::OnNumber
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::OnNumber (const Number & number, const std::wstring & text)
{
    if (m_loading)
    {
        return;
    }

    m_session->SetNumber (m_current, number.field, text);
    UpdateState();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::OnCount
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::OnCount (const std::wstring & text)
{
    if (m_loading || m_itemRow < 0)
    {
        return;
    }

    m_session->SetNumber (m_current, *m_rowItems[(size_t) m_itemRow], text);
    FillItems();
    UpdateState();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::OnChoice
//
//  A status can change the hit points left.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::OnChoice (const Choice & choice, int index)
{
    Number  * hitPoints = FindNumber (Id::HitPointsLeft);



    if (m_loading || index < 0 || (size_t) index >= choice.values.size())
    {
        return;
    }

    if (choice.field.id == Id::Status)
    {
        m_session->SetStatus (m_current, (wchar_t) choice.values[(size_t) index]);

        if (hitPoints != nullptr)
        {
            LoadNumber (*hitPoints);
        }
    }
    else
    {
        m_session->SetEquipped (m_current, choice.field, choice.values[(size_t) index]);
    }

    UpdateState();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::FindLabel
//
//  The label of an invalid field. An item's is the heading of the inventory.
//
////////////////////////////////////////////////////////////////////////////////

DxuiLabel * UltimaCharacterDialog::FindLabel (const UltimaEntryEdit::Problem & problem)
{
    Id            id     = problem.id == Id::HitPointsMost ? Id::HitPointsLeft : problem.id;
    Number      * number = FindNumber (id, problem.index);
    Choice      * choice = FindChoice (id);
    DxuiLabel   * label  = &m_inventoryLabel;



    if (id == Id::Name)
    {
        label = &m_nameLabel;
    }
    else if (number != nullptr)
    {
        label = &number->label;
    }
    else if (choice != nullptr)
    {
        label = &choice->label;
    }

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::UpdateState
//
//  The labels of the invalid fields in red, the header, the note with the
//  fields' messages and the warnings, and the buttons.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::UpdateState()
{
    const UltimaEntryEdit                 & edit     = m_session->GetEdit (m_current);
    std::vector<UltimaEntryEdit::Problem>   problems = edit.Validate();
    const UltimaFieldEdit                 * exp      = edit.Find (Id::Experience);
    std::optional<int>                      level    = m_session->GetLevel (m_current);
    Number                                * magic    = FindNumber (Id::MagicPoints);
    std::vector<std::wstring>               lines;



    for (DxuiLabel * label : { &m_nameLabel, &m_inventoryLabel })
    {
        label->SetTextRole (DxuiTextRole::Muted);
    }

    for (const std::unique_ptr<Number> & number : m_numbers)
    {
        bool  isByLevel = number->field.id == Id::HitPointsMost && HasLevelDialog();

        number->label.SetTextRole (DxuiTextRole::Muted);
        number->input.SetEnabled  (!isByLevel && !edit.IsReadOnly (number->field));
    }

    for (const std::unique_ptr<Choice> & choice : m_choices)
    {
        choice->label.SetTextRole (DxuiTextRole::Muted);
    }

    for (const UltimaEntryEdit::Problem & problem : problems)
    {
        FindLabel (problem)->SetTextRole (DxuiTextRole::Error);
        lines.push_back (problem.message);
    }

    for (const std::wstring & warning : m_session->GetWarnings (m_current))
    {
        lines.push_back (warning);
    }

    if (magic != nullptr)
    {
        m_magicMost.SetText (std::format (L"of {}", edit.GetMost (magic->field)));
        magic->input.SetSpinRange ((int) magic->field.least, (int) edit.GetMost (magic->field));
    }

    m_name.SetText     (m_session->GetName (m_current));
    m_level.SetText    (level.has_value() ? std::format (L"Level {}", *level) : std::wstring());
    m_exp.SetText      (exp != nullptr && HasLevelDialog() ? L"Experience " + NumberFormat::FormatInteger (exp->edited) : std::wstring());
    m_note.SetText     (UltimaCharacterText::JoinLines (lines));
    m_note.SetTextRole (problems.empty() ? DxuiTextRole::Muted : DxuiTextRole::Error);
    m_undo->SetEnabled (edit.IsChanged());
    m_ok->SetEnabled   (m_session->CanCommit());

    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::Relayout
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::Relayout()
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
//  UltimaCharacterDialog::ShowTip
//
//  Over a note that is cut off, the tip has all of it.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::ShowTip (const DxuiMouseEvent & ev)
{
    int64_t  now    = (int64_t) GetTickCount64();
    RECT     bounds = m_note.GetBounds();
    POINT    point  = { ev.positionDip.x, ev.positionDip.y };



    if (ev.kind != DxuiMouseEventKind::Move)
    {
        return;
    }

    if (PtInRect (&bounds, point) && m_note.IsHeightCutOff())
    {
        m_tip.RequestShow (bounds, m_note.GetText(), now);
    }
    else
    {
        m_tip.RequestHide (now);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::OnDialogTick
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::OnDialogTick()
{
    m_tip.Tick ((int64_t) GetTickCount64());
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::Paint
//
//  The margins around the card in a shade apart from the card's fill.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT  bounds = GetBounds();



    painter.FillRect ((float) bounds.left, (float) bounds.top, (float) (bounds.right - bounds.left), (float) (bounds.bottom - bounds.top), theme.Background());

    DxuiDialogWindow::Paint (painter, text, theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::Commit
//
//  False, after a message box, when nothing could be written.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaCharacterDialog::Commit()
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
//  UltimaCharacterDialog::Cancel
//
//  Cancel, Esc and the close box. Unsaved changes are discarded only after
//  the message box, where Enter and Esc go back to the editor.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::Cancel()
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
