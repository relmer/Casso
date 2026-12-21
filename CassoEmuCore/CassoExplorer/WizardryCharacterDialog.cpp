#include "Pch.h"

#include "CassoExplorer/WizardryCharacterDialog.h"
#include "CassoExplorer/Model/IRosterWriteTarget.h"
#include "CassoExplorer/WizardryLevelDialog.h"
#include "CassoExplorer/WizardrySpellBookDialog.h"
#include "FileTypes/WizardrySpells.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"
#include "Core/UnicodeSymbols.h"





//  The attributes' labels, in the record's order.
static constexpr const wchar_t *  s_kAttributeNames[WizardryCharacter::kAttributeCount] =
{
    L"Strength", L"I.Q.", L"Piety", L"Vitality", L"Agility", L"Luck",
};





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterPanel::Init
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterPanel::Init (DxuiListView & list, AppleFilePropertiesPanel & rows, AppleFilePropertiesPanel & extra)
{
    m_list  = &list;
    m_rows  = &rows;
    m_extra = &extra;

    Adopt (list);
    Adopt (rows);
    Adopt (extra);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterPanel::Layout
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterPanel::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    int  listRight = boundsPx.left + scaler.ToPx (kListWidthDip);
    int  rowsLeft  = listRight + scaler.ToPx (kGapDip);
    int  rowsRight = (std::min) ((int) boundsPx.right, rowsLeft + scaler.ToPx (kRowsWidthDip));



    SetBounds (boundsPx);

    m_list->Layout  (RECT { boundsPx.left, boundsPx.top, listRight, boundsPx.bottom }, scaler);
    m_rows->Layout  (RECT { rowsLeft, boundsPx.top, rowsRight, boundsPx.bottom }, scaler);
    m_extra->Layout (RECT { rowsRight + scaler.ToPx (kGapDip), boundsPx.top, boundsPx.right, boundsPx.bottom }, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterPanel::OnMouse
//
//  The list has the pointer while it drags, wherever the pointer goes.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryCharacterPanel::OnMouse (const DxuiMouseEvent & ev)
{
    RECT  bounds = m_list->GetBounds();
    POINT point  = { ev.positionDip.x, ev.positionDip.y };
    bool  taken  = false;



    if (m_list->IsInteracting() || PtInRect (&bounds, point))
    {
        taken = m_list->AsControl().OnMouse (ev);

        if (taken && ev.kind == DxuiMouseEventKind::Down && m_onPressed)
        {
            m_onPressed (m_list);
        }

        return taken;
    }

    return m_rows->OnMouse (ev) || m_extra->OnMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterPanel::OnKey
//
//  Alt and a field's access key focus the field.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryCharacterPanel::OnKey (const DxuiKeyEvent & ev)
{
    bool  isAccess = ev.kind == DxuiKeyEventKind::Down && ev.alt && !ev.ctrl;



    for (const auto & [key, control] : m_keys)
    {
        if (isAccess && ev.vk == key && control->IsVisible() && control->IsEnabled() && m_onPressed)
        {
            m_onPressed (control);
            return true;
        }
    }

    return DxuiPanel::OnKey (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterPanel::GetCursorForPoint
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR WizardryCharacterPanel::GetCursorForPoint (POINT clientPx) const
{
    RECT  bounds = m_list->GetBounds();



    if (PtInRect (&bounds, clientPx))
    {
        return m_list->AsControl().GetCursorForPoint (clientPx);
    }

    return DxuiPanel::GetCursorForPoint (clientPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::Show
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryCharacterDialog::Show (HWND owner, const IDxuiTheme * theme, const std::wstring & title, RosterEditSession & session, IRosterWriteTarget & target)
{
    HRESULT                                    hr     = S_OK;
    std::unique_ptr<WizardryCharacterDialog>   dialog = std::make_unique<WizardryCharacterDialog>();
    DxuiWindow::CreateParams                   params;



    if (session.GetEditCount() == 0)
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
//  WizardryCharacterDialog::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::OnCreate()
{
    CreateFields();
    CreateRows();

    m_body = CreateDialogContent<WizardryCharacterPanel>();
    m_body->Init (m_list, m_rows, m_extra);
    m_body->SetOnChildPressed ([this] (IDxuiControl * child) { FocusControl (child); });
    m_rows.SetOnChildPressed  ([this] (IDxuiControl * child) { FocusControl (child); });
    m_extra.SetOnChildPressed ([this] (IDxuiControl * child) { FocusControl (child); });

    //  Alt and the first letter of each label, or of its control when the
    //  letter is taken.
    m_body->SetAccessKeys ({ { 'P', &m_password }, { 'H', &m_show }, { 'C', &m_clear }, { 'S', &m_status }, { 'A', &m_align },
                             { 'L', &m_levelButton }, { 'I', &m_hpLeft }, { 'G', &m_age }, { 'D', &m_gold },
                             { 'T', &m_attrs[0] }, { 'R', &m_returnToTown }, { 'J', &m_joinParty }, { 'E', &m_restore }, { 'U', &m_undo },
                             { 'N', &m_list }, { 'K', &m_spells }, { 'B', &m_spellBook } });

    m_ok = AddDialogButton (L"OK", IDOK);
    m_ok->SetOnClick ([this]() { if (Commit()) { EndDialog (IDOK); } });
    AddDialogButton (L"Cancel", IDCANCEL);

    FillList();
    SelectEdit (m_rowEdits.empty() ? 0 : m_rowEdits[0]);
    SetInitialFocus (&m_list);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::CreateFields
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::CreateFields()
{
    std::vector<DxuiTextInput *>  inputs   = { &m_password, &m_hpLeft, &m_hpMost, &m_age, &m_gold };
    std::vector<DxuiLabel *>      labels   = { &m_raceLabel, &m_race, &m_passwordLabel, &m_statusLabel, &m_alignLabel, &m_levelLabel, &m_level, &m_levelNote, &m_hpLabel,
                                               &m_hpOf, &m_ageLabel, &m_ageYears, &m_goldLabel, &m_expLabel, &m_exp, &m_attrLabel, &m_locationLabel, &m_location,
                                               &m_mageLabel, &m_mage, &m_priestLabel, &m_priest, &m_spellsLabel, &m_swingsLabel, &m_swings, &m_abilitiesLabel };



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

    for (DxuiTextInput * input : inputs)
    {
        input->SetTheme        (m_theme);
        input->SetHwnd         (GetHwnd());
        input->SetTextRenderer (GetTextRenderer());
    }

    ExplorerTextStyles::Apply (m_note, ExplorerTextStyles::kFormNote);
    m_note.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    ExplorerTextStyles::Apply (m_abilities, ExplorerTextStyles::kFormLabel);
    m_abilities.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    m_abilitiesLabel.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);

    m_raceLabel.SetText     (L"Race and class:");
    m_passwordLabel.SetText (L"Password:");
    m_statusLabel.SetText   (L"Status:");
    m_alignLabel.SetText    (L"Alignment:");
    m_levelLabel.SetText    (L"Level:");
    m_hpLabel.SetText       (L"Hit points:");
    m_hpOf.SetText          (L"of");
    m_ageLabel.SetText      (L"Age:");
    m_ageYears.SetText      (L"years");
    m_goldLabel.SetText     (L"Gold:");
    m_expLabel.SetText      (L"Experience:");
    m_attrLabel.SetText     (L"Attributes:");
    m_locationLabel.SetText (L"Location:");
    m_mageLabel.SetText      (L"Mage spells:");
    m_priestLabel.SetText    (L"Priest spells:");
    m_spellsLabel.SetText    (L"Spells known:");
    m_swingsLabel.SetText    (L"Swings:");
    m_abilitiesLabel.SetText (L"Abilities:");

    for (int i = 0; i < WizardryCharacter::kAttributeCount; i++)
    {
        int  attribute = i;

        m_attrNames[i].SetText (s_kAttributeNames[i]);
        m_attrs[i].SetMaxLength (2);
        m_attrs[i].SetSpinRange (WizardryCharacter::kAttributeMin, WizardryCharacter::kAttributeMax);
        m_attrs[i].SetOnChange ([this, attribute] (const std::wstring & text) { OnNumberChanged (RosterField::Attribute, attribute, text); });
    }

    m_password.SetMaxLength (WizardryCharacter::kPasswordMax);
    m_password.SetOnChange  ([this] (const std::wstring & text) { if (!m_loading && m_show.IsChecked()) { m_session->SetPassword (m_current, text); UpdateState(); } });
    m_show.SetSingleLineLabel (true);
    m_show.SetOnChange  ([this] (bool) { LoadPassword(); Invalidate(); });
    m_clear.SetOnClick  ([this]() { m_session->SetPassword (m_current, L""); LoadPassword(); UpdateState(); });

    m_age.SetSpinRange   (WizardryCharacter::kAgeYearsMin, WizardryCharacter::kAgeYearsMax);

    m_hpLeft.SetOnChange ([this] (const std::wstring & text) { OnNumberChanged (RosterField::HpLeft,     -1, text); });
    m_hpMost.SetOnChange ([this] (const std::wstring & text) { OnNumberChanged (RosterField::HpMost,     -1, text); });
    m_age.SetOnChange    ([this] (const std::wstring & text) { OnNumberChanged (RosterField::Age,        -1, text); });
    m_gold.SetOnChange   ([this] (const std::wstring & text) { OnNumberChanged (RosterField::Gold,       -1, text); });

    for (DxuiComboBox * combo : { &m_status, &m_align })
    {
        combo->SetPopupHost (GetPopupHost());
    }

    m_status.SetSelect ([this] (int index) { if (!m_loading && index >= 0 && index < (int) m_statusShown.size()) { m_session->SetStatus    (m_current, m_statusShown[(size_t) index]); UpdateState(); } });
    m_align.SetSelect  ([this] (int index) { if (!m_loading && index >= 0 && index < (int) m_alignShown.size())  { m_session->SetAlignment (m_current, m_alignShown[(size_t) index]);  UpdateState(); } });

    m_returnToTown.SetOnClick ([this]() { m_session->ReturnToTown (m_current); m_joinNote.clear(); LoadFields(); });
    m_joinParty.SetOnClick    ([this]() { ShowJoinMenu(); });
    m_restore.SetOnClick      ([this]() { m_session->Restore (m_current); LoadFields(); });
    m_levelButton.SetOnClick  ([this]() { ShowLevelDialog(); });
    m_spellBook.SetOnClick    ([this]() { ShowSpellBook(); });
    m_undo.SetOnClick         ([this]() { m_session->UndoChanges (m_current); m_joinNote.clear(); FillList(); SelectEdit (m_current); });

    m_list.SetTheme               (m_theme);
    m_list.SetOwnerWindow         (GetHwnd());
    m_list.SetColumns             ({ DxuiListView::Column { L"Name", 0 }, DxuiListView::Column { L"Level", 0 }, DxuiListView::Column { L"Class", 0, true } });
    m_list.SetPreciseAutoFit      (true);
    m_list.SetKeyboardColumnNav   (true);
    m_list.SetAlwaysShowSelection (true);
    m_list.SetOnSelectionChanged  ([this] (int row) { if (row >= 0 && (size_t) row < m_rowEdits.size()) { SelectEdit (m_rowEdits[(size_t) row]); } });

    m_spells.SetTheme               (m_theme);
    m_spells.SetOwnerWindow         (GetHwnd());
    m_spells.SetColumns             ({ DxuiListView::Column { L"Spell", 0 }, DxuiListView::Column { L"Meaning", 0 }, DxuiListView::Column { L"Kind", 0 },
                                       DxuiListView::Column { L"Level", 0 }, DxuiListView::Column { L"Roll", 0 }, DxuiListView::Column { L"Effect", 0, true } });
    m_spells.SetKeyboardColumnNav   (true);
    m_spells.SetAlwaysShowSelection (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::CreateRows
//
//  The rows in Tab order, top to bottom. A Lost character has Restore in
//  place of the location row.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::CreateRows()
{
    std::vector<AppleFilePropertiesPanel::Row>    rows;
    std::vector<AppleFilePropertiesPanel::Field>  first;
    std::vector<AppleFilePropertiesPanel::Field>  second;



    for (int i = 0; i < WizardryCharacter::kAttributeCount; i++)
    {
        std::vector<AppleFilePropertiesPanel::Field> & half = (i < WizardryCharacter::kAttributeCount / 2) ? first : second;

        half.push_back ({ &m_attrNames[i], s_kAttrLabelDip });
        half.push_back ({ &m_attrs[i],     s_kAttrInputDip });
    }

    rows.push_back ({ &m_raceLabel,     { { &m_race } } });
    rows.push_back ({ &m_passwordLabel, { { &m_password, s_kLongDip }, { &m_show, s_kShortDip }, { &m_clear, s_kShortDip } }, true });
    rows.push_back ({ &m_statusLabel,   { { &m_status, s_kLongDip } }, true });
    rows.push_back ({ &m_alignLabel,    { { &m_align,  s_kLongDip } } });
    rows.push_back ({ &m_levelLabel,    { { &m_level,  s_kShortDip }, { &m_levelButton, s_kMediumDip }, { &m_levelNote } }, true });
    rows.push_back ({ &m_hpLabel,       { { &m_hpLeft, s_kShortDip }, { &m_hpOf, 20 }, { &m_hpMost, s_kShortDip } } });
    rows.push_back ({ &m_ageLabel,      { { &m_age,    s_kShortDip }, { &m_ageYears, s_kShortDip } } });
    rows.push_back ({ &m_goldLabel,     { { &m_gold,   s_kLongDip } } });
    rows.push_back ({ &m_expLabel,      { { &m_exp } } });
    rows.push_back ({ &m_attrLabel,     std::move (first), true });
    rows.push_back ({ nullptr,          std::move (second) });
    rows.push_back ({ &m_locationLabel, { { &m_location, s_kMediumDip }, { &m_returnToTown, s_kButtonDip }, { &m_joinParty, s_kMediumDip }, { &m_restore, s_kMediumDip } }, true });
    rows.push_back ({ nullptr,          { { &m_undo, s_kButtonDip } }, true });
    rows.push_back ({ &m_note,          {}, true, s_kNoteDip });

    m_rows.Init (std::move (rows));

    m_extra.Init ({ { &m_mageLabel,      { { &m_mage } } },
                    { &m_priestLabel,    { { &m_priest } } },
                    { &m_spellsLabel,    { { &m_spells } }, true, s_kSpellsDip },
                    { nullptr,           { { &m_spellBook, s_kButtonDip } } },
                    { &m_swingsLabel,    { { &m_swings } }, true },
                    { &m_abilitiesLabel, { { &m_abilities } }, false, s_kAbilitiesDip } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::FillList
//
//  The characters, then the Lost characters, each in disk order, under a
//  group's heading.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::FillList()
{
    std::vector<std::vector<DxuiListView::Cell>>  rows;
    std::vector<DxuiListView::Group>              groups;
    std::vector<size_t>                           active = m_session->GetActive();
    std::vector<size_t>                           lost   = m_session->GetLost();



    m_rowEdits.clear();

    for (const std::vector<size_t> * part : { &active, &lost })
    {
        if (part->empty())
        {
            continue;
        }

        groups.push_back ({ (part == &active) ? L"Characters" : L"Lost characters", (int) m_rowEdits.size() });

        for (size_t edit : *part)
        {
            const WizardryCharacter  & c = m_session->GetEdit (edit).edited;

            rows.push_back ({ DxuiListView::Cell { c.name }, DxuiListView::Cell { std::format (L"{}", c.level) }, DxuiListView::Cell { m_session->GetClassName (c.kind) } });
            m_rowEdits.push_back (edit);
        }
    }

    m_list.SetRows   (std::move (rows));
    m_list.SetGroups (std::move (groups));
    m_list.FitAllColumnsToContent();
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
    m_list.SetSelectedRow ((int) (row - m_rowEdits.begin()));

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
//  WizardryCharacterDialog::LoadFields
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::LoadFields()
{
    const CharacterEdit      & edit  = m_session->GetEdit (m_current);
    const WizardryCharacter  & c     = edit.edited;
    std::vector<std::wstring>  items;
    auto                       index = [] (const std::vector<int> & shown, int value) { auto found = std::find (shown.begin(), shown.end(), value); return (found == shown.end()) ? -1 : (int) (found - shown.begin()); };



    m_loading = true;

    m_race.SetText (m_session->GetRaceName (c.race) + L" " + m_session->GetClassName (c.kind));
    LoadPassword();
    m_loading = true;

    //  The statuses offered, and the alignments the class allows, with the
    //  saved one added when the class doesn't allow it.
    m_statusShown = m_session->GetStatusChoices (m_current);
    m_alignShown  = m_session->GetAlignmentChoices (m_current);

    if (std::find (m_alignShown.begin(), m_alignShown.end(), c.alignment) == m_alignShown.end())
    {
        m_alignShown.push_back (c.alignment);
    }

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

    m_level.SetText  (m_session->GetNumberText (m_current, RosterField::Level,      -1));
    m_exp.SetText    (m_session->GetNumberText (m_current, RosterField::Experience, -1));
    m_hpLeft.SetText (m_session->GetNumberText (m_current, RosterField::HpLeft,     -1));
    m_hpMost.SetText (m_session->GetNumberText (m_current, RosterField::HpMost,     -1));
    m_age.SetText    (m_session->GetNumberText (m_current, RosterField::Age,        -1));
    m_gold.SetText   (m_session->GetNumberText (m_current, RosterField::Gold,       -1));

    for (int i = 0; i < WizardryCharacter::kAttributeCount; i++)
    {
        m_attrs[i].SetText (m_session->GetNumberText (m_current, RosterField::Attribute, i));
    }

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
//  The label of each invalid field in red, the note with the fields'
//  messages and the warnings, the maze actions, and OK.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::UpdateState()
{
    const CharacterEdit                  & edit     = m_session->GetEdit (m_current);
    std::vector<CharacterEdit::Problem>    problems = edit.Validate();
    std::wstring                           note;
    std::pair<RosterField, DxuiLabel *>    labels[] = { { RosterField::Password, &m_passwordLabel }, { RosterField::Status, &m_statusLabel }, { RosterField::Alignment, &m_alignLabel },
                                                        { RosterField::Level, &m_levelLabel }, { RosterField::HpLeft, &m_hpLabel }, { RosterField::HpMost, &m_hpLabel },
                                                        { RosterField::Age, &m_ageLabel }, { RosterField::Gold, &m_goldLabel }, { RosterField::Experience, &m_expLabel },
                                                        { RosterField::Attribute, &m_attrLabel } };
    bool                                   isLost   = edit.edited.status == WizardryCharacter::kStatusLost;
    std::wstring                           reason;



    for (auto & [field, label] : labels)
    {
        label->SetTextRole (DxuiTextRole::Body);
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

    m_note.SetText       (note);
    m_note.SetTextRole   (problems.empty() ? DxuiTextRole::Muted : DxuiTextRole::Error);
    m_location.SetText   (m_session->DescribeLocation (m_current));

    m_location.SetVisible     (!edit.lost);
    m_returnToTown.SetVisible (!edit.lost);
    m_joinParty.SetVisible    (!edit.lost);
    m_restore.SetVisible      (edit.lost);
    m_restore.SetEnabled      (isLost);
    m_undo.SetEnabled         (edit.IsChanged());
    m_returnToTown.SetEnabled (m_session->CanReturnToTown (m_current));
    m_joinParty.SetEnabled    (m_session->CanJoinAnyParty (m_current));
    m_levelButton.SetEnabled  (m_session->CanChangeLevel (reason));
    m_levelNote.SetText       (reason);

    if (m_ok != nullptr)
    {
        m_ok->SetEnabled (m_session->CanCommit());
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::ShowJoinMenu
//
//  The members out in the maze under a heading for each square. A member
//  the character can't join is listed disabled, with the reason.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::ShowJoinMenu()
{
    std::vector<DxuiPopupMenuItem>  items;
    std::vector<size_t>             members = m_session->GetOutMembers();
    std::wstring                    square;



    if (GetPopupHost() == nullptr)
    {
        return;
    }

    m_menuCommands.clear();

    std::stable_sort (members.begin(), members.end(), [this] (size_t a, size_t b)
    {
        const int  * la = m_session->GetEdit (a).edited.location;
        const int  * lb = m_session->GetEdit (b).edited.location;

        return std::lexicographical_compare (la, la + 3, lb, lb + 3);
    });

    for (size_t member : members)
    {
        const WizardryCharacter        & m       = m_session->GetEdit (member).edited;
        std::wstring                     reason;
        bool                             allowed = m_session->CanJoinParty (m_current, member, reason);
        std::wstring                     heading = std::format (L"Level {}, {} east, {} north", m.location[2], m.location[0], m.location[1]);
        std::shared_ptr<DxuiCommand>     command = std::make_shared<DxuiCommand>();

        if (member == m_current)
        {
            continue;
        }

        if (heading != square)
        {
            square = heading;
            items.push_back (DxuiPopupMenuItem::ForHeader (heading));
        }

        command->label     = reason.empty() ? m.name : std::format (L"{} ({})", m.name, reason);
        command->isEnabled = [allowed]() { return allowed; };
        command->dispatch  = [this, member]()
        {
            m_session->JoinParty (m_current, member);
            m_joinNote = m_session->GetJoinNote();
            LoadFields();
        };

        items.push_back (DxuiPopupMenuItem::ForCommand (command));
        m_menuCommands.push_back (std::move (command));
    }

    DxuiContextMenu::ShowUnder (*GetPopupHost(), m_joinParty.GetBounds(), std::move (items));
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
//  The spell points, the spells known, swings per round, and the
//  abilities, for a game whose rules are known.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::LoadSpells()
{
    std::vector<std::vector<DxuiListView::Cell>>  rows;
    std::wstring                                  abilities;
    RosterEditSession::Game                       game = m_session->GetGame();
    bool                                          has  = WizardryCharacter::HasSpellFields (game);



    for (int index : m_session->GetKnownSpells (m_current))
    {
        const WizardrySpell  * spell = WizardrySpells::FindSpell (game, index);

        if (spell != nullptr)
        {
            rows.push_back ({ DxuiListView::Cell { spell->name }, DxuiListView::Cell { spell->meaning }, DxuiListView::Cell { WizardrySpells::GetKindName (spell->isMage) },
                              DxuiListView::Cell { std::format (L"{}", spell->level) }, DxuiListView::Cell { spell->roll }, DxuiListView::Cell { spell->effect } });
        }
    }

    for (const std::wstring & line : m_session->GetAbilities (m_current))
    {
        abilities += (abilities.empty() ? L"" : L"\n") + line;
    }

    m_mage.SetText      (m_session->GetSpellPointText (m_current, true));
    m_priest.SetText    (m_session->GetSpellPointText (m_current, false));
    m_swings.SetText    (has ? std::format (L"{}", m_session->GetSwings (m_current)) : std::wstring());
    m_abilities.SetText (abilities);
    m_spellBook.SetEnabled (has);

    m_spells.SetRows (std::move (rows));
    m_spells.FitAllColumnsToContent();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterDialog::ShowSpellBook
//
////////////////////////////////////////////////////////////////////////////////

void WizardryCharacterDialog::ShowSpellBook()
{
    if (!WizardrySpellBookDialog::Show (GetHwnd(), m_theme, *m_session, m_current))
    {
        return;
    }

    LoadSpells();
    UpdateState();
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





