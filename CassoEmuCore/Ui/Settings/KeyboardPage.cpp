#include "Pch.h"

#include "KeyboardPage.h"

#include "Core/UnicodeSymbols.h"
#include "MachineKeyRows.h"




// Layout metrics (DIP).
static constexpr int    s_kPagePadDp       = 16;
static constexpr int    s_kRowDp           = 28;
static constexpr int    s_kGapDp           = 8;
static constexpr int    s_kListRowDp       = 26;
static constexpr int    s_kListRows        = 9;
static constexpr int    s_kCommandColumnDp = 270;
static constexpr int    s_kNameColumnDp    = 200;
static constexpr int    s_kCaptureDp       = 240;
static constexpr int    s_kSectionGapDp    = 20;
static constexpr int    s_kKeyLabelDp      = 130;
static constexpr int    s_kKeyFieldDp      = 170;
static constexpr int    s_kPcKeyColumnDp   = 160;
static constexpr int    s_kButtonPadDp     = 14;
static constexpr float  s_kListRadiusDp    = 4.0f;
static constexpr float  s_kTextDip         = 13.0f;





////////////////////////////////////////////////////////////////////////////////
//
//  KeyboardPage
//
////////////////////////////////////////////////////////////////////////////////

KeyboardPage::KeyboardPage (std::wstring title)
    : DxuiPropertyPage (std::move (title))
{
    std::vector<DxuiListView::Column>  columns (3);



    for (IDxuiControl * control : std::initializer_list<IDxuiControl *> {
             &m_heading, &m_search, &m_searchKeys, &m_list, &m_selectedLabel, &m_noShortcut,
             &m_addLabel, &m_capture, &m_resetCommand, &m_resetAll, &m_notice })
    {
        Adopt (*control);
    }

    m_heading.SetText     (L"Shortcuts");
    m_heading.SetTextRole (DxuiTextRole::Heading);
    m_heading.SetFontWeight (DxuiFontWeight::SemiBold);

    m_search.SetPlaceholder     (L"Search by command or name");
    m_searchKeys.SetPlaceholder (L"Press a shortcut to find it");

    columns[kCommandColumn].title     = L"Command";
    columns[kCommandColumn].widthDip  = s_kCommandColumnDp;
    columns[kNameColumn].title        = L"Name";
    columns[kNameColumn].widthDip     = s_kNameColumnDp;
    columns[kShortcutColumn].title    = L"Shortcut";
    columns[kShortcutColumn].stretch  = true;

    m_list.SetColumns              (std::move (columns));
    m_list.SetShowHeader           (true);
    m_list.SetRowHeightDip         (s_kListRowDp);
    m_list.SetAlwaysShowSelection  (true);
    m_list.SetKeyboardColumnNav    (true);
    m_list.SetHeaderTabStop        (false);
    m_list.SetKeyboardMoveNotify   (true);
    m_list.SetTypeAheadInCollapsed (true);
    m_list.SetTipFn                ([this] (POINT clientPx, DxuiTip & tip) { return TryGetListTip (clientPx, tip); });

    m_noShortcut.SetText     (L"None");
    m_noShortcut.SetTextRole (DxuiTextRole::Muted);
    m_addLabel.SetText       (L"Add:");
    m_capture.SetPlaceholder (L"Press the new shortcut");
    m_resetCommand.SetLabel  (L"Reset this command");
    m_resetAll.SetLabel      (L"Reset all shortcuts");
    m_notice.SetVisible      (false);

    ConfigureMachineKeys();
    WireCallbacks();
    WireMachineKeys();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigureMachineKeys
//
//  The fixed keys are read, not chosen, so their list has no focus or selection.
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::ConfigureMachineKeys()
{
    std::vector<DxuiListView::Column>  columns (2);
    std::vector<std::wstring>          choices;



    for (AppleKeyChoice choice : MachineKeys::GetChoices())
    {
        choices.push_back (MachineKeys::GetLabel (choice));
    }

    Adopt (m_machineHeading);
    m_machineHeading.SetTextRole   (DxuiTextRole::Heading);
    m_machineHeading.SetFontWeight (DxuiFontWeight::SemiBold);

    Adopt (m_layoutLabel);
    Adopt (m_layouts);
    m_layoutLabel.SetText (L"Apple keys:");
    m_layouts.SetOptions  ({ { .label = L"Same as Apple II" }, { .label = L"Apple /// positions" } });

    for (size_t i = 0; i < kAppleKeyCount; i++)
    {
        Adopt (m_appleLabels[i]);
        Adopt (m_appleKeys[i]);
        m_appleLabels[i].SetText (i == (size_t) AppleKeyId::Open ? L"Open Apple:" : L"Closed Apple:");
        m_appleKeys[i].SetItems  (choices);
    }

    for (size_t i = 0; i < m_joystickKeys.size(); i++)
    {
        Adopt (m_joystickLabels[i]);
        Adopt (m_joystickKeys[i]);
        m_joystickLabels[i].SetText (std::format (L"Joystick button {}:", i));
        m_joystickKeys[i].SetOneKey (true);
    }

    Adopt (m_fixedKeys);
    Adopt (m_resetMachine);
    Adopt (m_machineNotice);

    columns[0].title    = L"PC key";
    columns[0].widthDip = s_kPcKeyColumnDp;
    columns[1].title    = L"Apple key";
    columns[1].stretch  = true;

    m_fixedKeys.SetColumns          (std::move (columns));
    m_fixedKeys.SetShowHeader       (true);
    m_fixedKeys.SetRowHeightDip     (s_kListRowDp);
    m_fixedKeys.SetHeaderTabStop    (false);
    m_fixedKeys.SetSelectionPainted (false);
    m_fixedKeys.SetFocusable        (false);

    m_resetMachine.SetLabel    (L"Reset machine keys");
    m_machineNotice.SetVisible (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeRect
//
////////////////////////////////////////////////////////////////////////////////

RECT KeyboardPage::MakeRect (int left, int top, int width, int height)
{
    return { left, top, left + width, top + height };
}





////////////////////////////////////////////////////////////////////////////////
//
//  MeasureTextPx
//
////////////////////////////////////////////////////////////////////////////////

int KeyboardPage::MeasureTextPx (const std::wstring & text, const DxuiDpiScaler & scaler)
{
    float    widthDip = 0.0f;
    HRESULT  hr       = DxuiTextRenderer::MeasureLineDip (text.c_str(), s_kTextDip, DxuiTheme::GetUiFace(), DxuiFontWeight::Normal, widthDip);



    IGNORE_RETURN_VALUE (hr, S_OK);

    return (int) std::ceil (scaler.ToPxf (widthDip));
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetButtonPx
//
////////////////////////////////////////////////////////////////////////////////

int KeyboardPage::GetButtonPx (const DxuiButton & button, const DxuiDpiScaler & scaler)
{
    return MeasureTextPx (button.GetAccessibleName(), scaler) + scaler.ToPx (s_kButtonPadDp) * 2;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireCallbacks
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::WireCallbacks()
{
    m_search.SetOnChange ([this] (const std::wstring & text)
    {
        if (m_state != nullptr)
        {
            m_state->SetFilterText (text);
            Rebuild();
        }
    });

    m_list.SetOnSelectionChanged ([this] (int row) { OnRowSelected (row); });
    m_searchKeys.SetOnStroke  ([this] (const DxuiKeyStroke & stroke, bool)                  { OnSearchStroke (stroke); });
    m_capture.SetOnStroke     ([this] (const DxuiKeyStroke & stroke, bool isWindowsKeyDown) { OnNewStroke (stroke, isWindowsKeyDown); });
    m_resetCommand.SetOnClick ([this] ()                                                    { OnReset (false); });
    m_resetAll.SetOnClick     ([this] ()                                                    { OnReset (true); });
    m_notice.SetOnAction      ([this] (size_t index)                                        { OnNoticeAnswer (index == 0); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireMachineKeys
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::WireMachineKeys()
{
    m_layouts.SetOnChange ([this] (int index)
    {
        if (m_state != nullptr)
        {
            m_state->SetAppleKeyLayout ((AppleKeyLayout) index);
            OnMachineKeysChanged();
        }
    });

    for (size_t i = 0; i < kAppleKeyCount; i++)
    {
        m_appleKeys[i].SetSelect ([this, i] (int index)
        {
            std::vector<AppleKeyChoice>  choices = MachineKeys::GetChoices();

            if (m_state != nullptr && index >= 0 && index < (int) choices.size())
            {
                m_state->SetAppleKey ((AppleKeyId) i, choices[(size_t) index]);
                OnMachineKeysChanged();
            }
        });
    }

    for (size_t i = 0; i < m_joystickKeys.size(); i++)
    {
        m_joystickKeys[i].SetOnStroke ([this, i] (const DxuiKeyStroke & stroke, bool)
        {
            if (m_state != nullptr)
            {
                m_state->SetJoystickButton (i, stroke.vk);
                OnMachineKeysChanged();
            }
        });
    }

    m_resetMachine.SetOnClick ([this] ()
    {
        if (m_state != nullptr)
        {
            //  Before the button is disabled: the focus manager doesn't notify a
            //  control that is no longer in the Tab order, and the button would
            //  be drawn with a focus border.
            RequestFocus (m_appleKeys[0].IsVisible() ? static_cast<IDxuiControl &> (m_appleKeys[0]) : m_joystickKeys[0]);

            m_state->ResetMachineKeys();
            OnMachineKeysChanged();
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetState
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::SetState (KeyboardPageState * state)
{
    m_state = state;
    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetPopupHost
//
//  The search box opens its context menu and reads the clipboard on this window,
//  and the Apple key lists drop down from it.
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::SetPopupHost (DxuiHwndSource * host)
{
    m_search.SetHwnd (host != nullptr ? host->GetHwnd() : nullptr);

    for (DxuiComboBox & box : m_appleKeys)
    {
        box.SetPopupHost (host);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Rebuild
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::Rebuild()
{
    if (m_state != nullptr)
    {
        SyncList();
        OnCommandChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncList
//
//  Fills the list with the commands that match the search, in a group for each
//  menu. Every group is open during a search. After it, a group is collapsed
//  again if it was before, except the selected command's.
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::SyncList()
{
    std::vector<std::vector<DxuiListView::Cell>>  rows;
    std::vector<DxuiListView::Group>              groups;
    bool                                          isFiltered = m_state->IsFiltered();
    int                                           selected   = -1;



    if (isFiltered && !m_wasFiltered)
    {
        m_collapsedTitles.clear();

        for (const DxuiListView::Group & group : m_list.GetGroups())
        {
            if (group.collapsed)
            {
                m_collapsedTitles.insert (group.label);
            }
        }
    }

    m_rowCommands.clear();

    for (const KeyboardPageRow & row : m_state->GetRows())
    {
        std::vector<DxuiListView::Cell>  cells (3);

        if (row.isTitle)
        {
            groups.push_back ({ row.text, (int) rows.size(), !isFiltered && m_collapsedTitles.contains (row.text) });
            continue;
        }

        if (row.commandId == m_state->GetSelectedCommand())
        {
            selected = (int) rows.size();
        }

        cells[kCommandColumn].text      = (row.isChanged ? std::wstring (s_kpszBlackCircle) + L" " : std::wstring()) + row.text;
        cells[kCommandColumn].treeDepth = 0;
        cells[kNameColumn].text         = row.name;
        cells[kNameColumn].dim          = true;
        cells[kShortcutColumn].text     = row.shortcuts;

        rows.push_back (std::move (cells));
        m_rowCommands.push_back ({ row.commandId, row.isChanged });
    }

    m_list.SetRows (std::move (rows));

    //  A group set again has the state it had, so the groups are removed first
    //  when the search changes which are open.
    if (isFiltered != m_wasFiltered)
    {
        m_list.SetGroups ({});
    }

    m_list.SetGroups (std::move (groups));
    m_wasFiltered = isFiltered;
    SelectRow (selected);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SelectRow
//
//  Selects a command's row in the list and scrolls it into view.
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::SelectRow (int row)
{
    OpenGroupOf (row);
    m_list.SetSelectedRow (row);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OpenGroupOf
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::OpenGroupOf (int row)
{
    const std::vector<DxuiListView::Group>  & groups = m_list.GetGroups();
    int                                       found  = -1;



    for (size_t i = 0; row >= 0 && i < groups.size() && groups[i].firstRow <= row; i++)
    {
        found = (int) i;
    }

    if (m_list.IsGroupCollapsed (found))
    {
        m_list.SetGroupCollapsed (found, false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnRowSelected
//
//  The row is -1 when a menu's title is selected, and then no command is. Typing
//  in the list can select a command in a collapsed group.
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::OnRowSelected (int row)
{
    if (m_state == nullptr || row >= (int) m_rowCommands.size())
    {
        return;
    }

    if (row >= 0)
    {
        SelectRow (row);
    }

    m_state->SelectCommand (row >= 0 ? m_rowCommands[(size_t) row].first : (WORD) 0);
    OnCommandChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncSelection
//
//  Fills the part of the page about the selected command.
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::SyncSelection()
{
    const std::vector<DxuiKeyStroke>  & strokes    = m_state->GetSelectedStrokes();
    bool                                hasCommand = m_state->GetSelectedCommand() != 0;



    while (m_strokes.size() < strokes.size())
    {
        size_t                      index = m_strokes.size();
        std::unique_ptr<StrokeRow>  row   = std::make_unique<StrokeRow>();

        row->remove.SetLabel   (L"Remove");
        row->remove.SetOnClick ([this, index] () { OnRemove (index); });
        Adopt (row->keys);
        Adopt (row->remove);
        m_strokes.push_back (std::move (row));
    }

    m_shownStrokes = strokes.size();

    for (size_t i = 0; i < m_strokes.size(); i++)
    {
        m_strokes[i]->keys.SetVisible   (i < m_shownStrokes);
        m_strokes[i]->remove.SetVisible (i < m_shownStrokes);

        if (i < m_shownStrokes)
        {
            m_strokes[i]->keys.SetText (m_state->FormatStroke (strokes[i]));
        }
    }

    m_selectedLabel.SetText    (hasCommand ? std::format (L"Shortcuts for {}:", m_state->GetSelectedLabel()) : std::wstring());
    m_noShortcut.SetVisible    (hasCommand && strokes.empty());
    m_capture.SetEnabled       (hasCommand);
    m_resetCommand.SetEnabled  (m_state->CanResetCommand());
    m_resetAll.SetEnabled      (m_state->HasChangedShortcuts());
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncNotice
//
//  The buttons are not replaced while the infobar goes away, since that can be
//  in the click of one of them.
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::SyncNotice()
{
    KeyboardPageNotice         notice  = m_state->GetNotice();
    std::vector<std::wstring>  actions;



    if (notice.IsShown())
    {
        if (notice.IsQuestion())
        {
            actions = { notice.acceptText, L"Cancel" };
        }

        m_notice.SetText     (notice.text);
        m_notice.SetSeverity (notice.IsQuestion() ? DxuiInfoBar::Severity::Warning : DxuiInfoBar::Severity::Info);
        m_notice.SetActions  (actions);
    }

    m_notice.SetVisible (notice.IsShown());
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnCommandChanged
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::OnCommandChanged()
{
    SyncSelection();
    SyncNotice();
    SyncMachineKeys();
    Relayout();

    if (m_hasLayout && m_notice.IsVisible())
    {
        RequestReveal (m_notice.GetBounds());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EndKeySearch
//
//  Lists every command again, with the one that was found selected. Its keys are
//  in the field only while it has the focus.
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::EndKeySearch()
{
    m_searchKeys.SetText   (L"");
    m_state->SetFilterText (L"");
    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnSearchStroke
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::OnSearchStroke (const DxuiKeyStroke & stroke)
{
    if (m_state != nullptr)
    {
        m_search.SetText         (L"");
        m_state->SetFilterStroke (stroke);
        m_searchKeys.SetText     (m_state->GetFilterStrokeText());
        Rebuild();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnNewStroke
//
//  With a question, the focus moves to its first button, so that Enter
//  presses it rather than OK.
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::OnNewStroke (const DxuiKeyStroke & stroke, bool isWindowsKeyDown)
{
    if (m_state != nullptr)
    {
        m_state->AssignStroke (stroke, isWindowsKeyDown);
        Rebuild();

        if (m_state->GetNotice().IsQuestion())
        {
            RequestFocus (m_notice);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnRemove
//
//  The focus moves to the next Remove button, or to the capture field after the
//  last one.
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::OnRemove (size_t index)
{
    if (m_state != nullptr && index < m_state->GetSelectedStrokes().size())
    {
        m_state->RemoveStroke (m_state->GetSelectedStrokes()[index]);
        Rebuild();
        RequestFocus (index < m_shownStrokes ? static_cast<IDxuiControl &> (m_strokes[index]->remove) : m_capture);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnReset
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::OnReset (bool isAll)
{
    if (m_state == nullptr)
    {
        return;
    }

    //  Before the button pressed is disabled, as for the machine keys.
    RequestFocus (m_capture);

    if (isAll)
    {
        m_state->ResetAllShortcuts();
    }
    else
    {
        m_state->RequestResetCommand();
    }

    Rebuild();

    if (m_state->GetNotice().IsQuestion())
    {
        RequestFocus (m_notice);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnNoticeAnswer
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::OnNoticeAnswer (bool isAccepted)
{
    if (m_state != nullptr)
    {
        m_state->AnswerNotice (isAccepted);
        Rebuild();
        RequestFocus (m_capture);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryGetListTip
//
//  The tip of a changed command.
//
////////////////////////////////////////////////////////////////////////////////

bool KeyboardPage::TryGetListTip (POINT clientPx, DxuiTip & tip) const
{
    RECT  list = m_list.GetBounds();
    RECT  cell = {};
    int   row  = m_list.HitTestRow (clientPx.x - list.left, clientPx.y - list.top);



    if (row < 0 || row >= (int) m_rowCommands.size() || !m_rowCommands[(size_t) row].second || !m_list.GetCellRectPx (row, kCommandColumn, cell))
    {
        return false;
    }

    OffsetRect (&cell, list.left, list.top);

    if (!PtInRect (&cell, clientPx))
    {
        return false;
    }

    tip.text   = L"Changed from the default";
    tip.anchor = cell;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnDescendantKey
//
//  Delete on a Remove button removes its shortcut, and Esc is Cancel
//  for a question rather than for the window.
//
////////////////////////////////////////////////////////////////////////////////

bool KeyboardPage::OnDescendantKey (const DxuiKeyEvent & ev)
{
    if (ev.kind != DxuiKeyEventKind::Down || m_state == nullptr)
    {
        return false;
    }

    if (ev.vk == VK_ESCAPE && m_state->GetNotice().IsQuestion())
    {
        OnNoticeAnswer (false);

        return true;
    }

    for (size_t i = 0; ev.vk == VK_DELETE && i < m_shownStrokes; i++)
    {
        if (m_strokes[i]->remove.IsFocused())
        {
            OnRemove (i);

            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Tick
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::Tick (int64_t nowMs)
{
    DxuiPropertyPage::Tick (nowMs);

    if (m_state != nullptr && m_state->HasFilterStroke() && !m_searchKeys.IsFocused())
    {
        EndKeySearch();
    }

    //  A group that opens or closes slides over several frames.
    if (m_list.IsGroupSliding())
    {
        DxuiFrameRequest::NoteNow();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RequestFocus
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::RequestFocus (IDxuiControl & control)
{
    if (m_onFocusRequest)
    {
        m_onFocusRequest (&control);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Relayout
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::Relayout()
{
    if (m_hasLayout)
    {
        Layout (m_lastRect, m_lastScaler);
    }

    if (m_onLayoutChanged)
    {
        m_onLayoutChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncMachineKeys
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::SyncMachineKeys()
{
    const MachineKeyFacts                         & machine    = m_state->GetMachine();
    std::vector<AppleKeyChoice>                     choices    = MachineKeys::GetChoices();
    std::wstring                                    notice     = m_state->GetMachineKeysNotice();
    bool                                            hasLayouts = m_state->HasAppleKeyLayouts();
    std::optional<AppleKeyLayout>                   layout     = m_state->GetAppleKeyLayout();
    std::vector<std::vector<DxuiListView::Cell>>    rows;



    m_machineHeading.SetText (std::format (L"Keys for the {}", machine.displayName));

    //  Before the choices are hidden, as for the reset button.
    if (m_layouts.IsFocused() && !hasLayouts)
    {
        RequestFocus (machine.hasAppleKeys ? static_cast<IDxuiControl &> (m_appleKeys[0]) : m_joystickKeys[0]);
    }

    m_layouts.SetSelected    (layout.has_value() ? (int) *layout : -1);
    m_layoutLabel.SetVisible (hasLayouts);
    m_layouts.SetVisible     (hasLayouts);

    for (size_t i = 0; i < kAppleKeyCount; i++)
    {
        //  Before the box is hidden, as for the reset button.
        if (m_appleKeys[i].IsFocused() && !machine.hasAppleKeys)
        {
            RequestFocus (m_joystickKeys[0]);
        }

        auto  choice = std::ranges::find (choices, m_state->GetAppleKey ((AppleKeyId) i));

        m_appleKeys[i].SetSelected  (choice != choices.end() ? (int) (choice - choices.begin()) : -1);
        m_appleLabels[i].SetVisible (machine.hasAppleKeys);
        m_appleKeys[i].SetVisible   (machine.hasAppleKeys);
    }

    for (size_t i = 0; i < m_joystickKeys.size(); i++)
    {
        m_joystickKeys[i].SetText      (m_state->GetJoystickButtonText (i));
        m_joystickLabels[i].SetVisible (machine.hasGamePort);
        m_joystickKeys[i].SetVisible   (machine.hasGamePort);
    }

    for (const MachineKeyRow & row : MachineKeyRows::Build (machine, m_state->GetMachineKeys()))
    {
        rows.push_back ({ { row.pcKey }, { row.appleKey } });
    }

    m_fixedKeys.SetRows (std::move (rows));

    m_resetMachine.SetEnabled  (!m_state->GetMachineKeys().IsDefault());
    m_machineNotice.SetText    (notice);
    m_machineNotice.SetVisible (!notice.empty());
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnMachineKeysChanged
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::OnMachineKeysChanged()
{
    SyncMachineKeys();
    Relayout();

    if (m_hasLayout && m_machineNotice.IsVisible())
    {
        RequestReveal (m_machineNotice.GetBounds());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShowMachineKeys
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::ShowMachineKeys()
{
    RECT                                   rect     = m_machineHeading.GetBounds();
    std::initializer_list<IDxuiControl *>  controls = { &m_layouts, &m_appleKeys[0], &m_joystickKeys[0] };
    auto                               first    = std::ranges::find_if (controls, [] (const IDxuiControl * control) { return control->IsVisible(); });



    //  A rectangle taller than the view is scrolled to its top edge.
    rect.bottom = rect.top + (m_lastRect.bottom - m_lastRect.top);
    RequestReveal (rect);

    if (first != controls.end())
    {
        RequestFocus (**first);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Layout
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::Layout (const RECT & rect, const DxuiDpiScaler & scaler)
{
    int  pad   = scaler.ToPx (s_kPagePadDp);
    int  x     = rect.left + pad;
    int  y     = rect.top + pad;
    int  width = (rect.right - rect.left) - pad * 2;



    m_lastRect   = rect;
    m_lastScaler = scaler;
    m_hasLayout  = true;

    m_heading.Layout (MakeRect (x, y, width, scaler.ToPx (s_kRowDp)), scaler);
    y += scaler.ToPx (s_kRowDp);

    y = LayoutSearch  (x, y, width);
    y = LayoutStrokes (x, y, width);
    y = LayoutCapture (x, y, width);
    y = LayoutMachineKeys (x, y + scaler.ToPx (s_kSectionGapDp), width);

    DxuiPanel::SetBounds (rect);
    SetContentHeightPx (y + pad - rect.top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LayoutSearch
//
//  The search box, the field for keys at its right, and the list. Returns the y
//  under them.
//
////////////////////////////////////////////////////////////////////////////////

int KeyboardPage::LayoutSearch (int x, int y, int width)
{
    int  row    = m_lastScaler.ToPx (s_kRowDp);
    int  gap    = m_lastScaler.ToPx (s_kGapDp);
    int  keysW  = m_lastScaler.ToPx (s_kCaptureDp);
    int  height = 0;



    m_search.Layout     (MakeRect (x, y, width - keysW - gap, row), m_lastScaler);
    m_searchKeys.Layout (MakeRect (x + width - keysW, y, keysW, row), m_lastScaler);
    y += row + gap;

    //  The header's height depends on the scale the list was laid out at.
    m_list.Layout (MakeRect (x, y, width, row), m_lastScaler);
    height = m_list.GetHeightForRowsPx (s_kListRows);
    m_list.Layout (MakeRect (x, y, width, height), m_lastScaler);

    return y + height + gap;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LayoutStrokes
//
//  The selected command's shortcuts from left to right, onto more rows as
//  needed. Returns the y under them.
//
////////////////////////////////////////////////////////////////////////////////

int KeyboardPage::LayoutStrokes (int x, int y, int width)
{
    int  row     = m_lastScaler.ToPx (s_kRowDp);
    int  gap     = m_lastScaler.ToPx (s_kGapDp);
    int  right   = x + width;
    int  left    = x;
    int  keysW   = 0;
    int  removeW = 0;



    m_selectedLabel.Layout (MakeRect (x, y, width, row), m_lastScaler);
    y += row;
    m_noShortcut.Layout    (MakeRect (x, y, width, row), m_lastScaler);

    for (size_t i = 0; i < m_shownStrokes; i++)
    {
        keysW   = MeasureTextPx (m_strokes[i]->keys.GetText(), m_lastScaler) + 1;
        removeW = GetButtonPx (m_strokes[i]->remove, m_lastScaler);

        if (left > x && left + keysW + gap + removeW > right)
        {
            left  = x;
            y    += row + gap;
        }

        m_strokes[i]->keys.Layout   (MakeRect (left, y, keysW, row), m_lastScaler);
        m_strokes[i]->remove.Layout (MakeRect (left + keysW + gap, y, removeW, row), m_lastScaler);
        left += keysW + gap + removeW + gap * 3;
    }

    return y + row + gap;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LayoutCapture
//
//  The capture field with the reset buttons at the right, and the infobar.
//  Returns the y under them.
//
////////////////////////////////////////////////////////////////////////////////

int KeyboardPage::LayoutCapture (int x, int y, int width)
{
    int  row     = m_lastScaler.ToPx (s_kRowDp);
    int  gap     = m_lastScaler.ToPx (s_kGapDp);
    int  labelW  = MeasureTextPx (m_addLabel.GetText(), m_lastScaler) + gap;
    int  allW    = GetButtonPx (m_resetAll, m_lastScaler);
    int  oneW    = GetButtonPx (m_resetCommand, m_lastScaler);
    int  noticeH = 0;



    m_addLabel.Layout     (MakeRect (x, y, labelW, row), m_lastScaler);
    m_capture.Layout      (MakeRect (x + labelW, y, m_lastScaler.ToPx (s_kCaptureDp), row), m_lastScaler);
    m_resetAll.Layout     (MakeRect (x + width - allW, y, allW, row), m_lastScaler);
    m_resetCommand.Layout (MakeRect (x + width - allW - gap - oneW, y, oneW, row), m_lastScaler);
    y += row;

    if (m_notice.IsVisible())
    {
        noticeH = (int) std::ceil (m_notice.GetPreferredHeightPx ((float) width, m_lastScaler));
        m_notice.Layout (MakeRect (x, y + gap, width, noticeH), m_lastScaler);
        y += gap + noticeH;
    }

    return y;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LayoutMachineRow
//
//  Returns the y under the row, or the same y for a hidden control.
//
////////////////////////////////////////////////////////////////////////////////

int KeyboardPage::LayoutMachineRow (DxuiLabel & label, IDxuiControl & control, int x, int y)
{
    int  row    = m_lastScaler.ToPx (s_kRowDp);
    int  labelW = m_lastScaler.ToPx (s_kKeyLabelDp);



    if (control.IsVisible())
    {
        label.Layout   (MakeRect (x, y, labelW, row), m_lastScaler);
        control.Layout (MakeRect (x + labelW, y, m_lastScaler.ToPx (s_kKeyFieldDp), row), m_lastScaler);
        y += row + m_lastScaler.ToPx (s_kGapDp);
    }

    return y;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LayoutKeyLayouts
//
//  One choice under the other.
//
////////////////////////////////////////////////////////////////////////////////

int KeyboardPage::LayoutKeyLayouts (int x, int y)
{
    std::vector<DxuiRadioOption>  options = m_layouts.GetOptions();
    int                           row     = m_lastScaler.ToPx (s_kRowDp);
    int                           labelW  = m_lastScaler.ToPx (s_kKeyLabelDp);
    int                           fieldW  = m_lastScaler.ToPx (s_kKeyFieldDp);
    int                           count   = (int) options.size();



    if (m_layouts.IsVisible())
    {
        for (int i = 0; i < count; i++)
        {
            options[(size_t) i].rect = MakeRect (x + labelW, y + row * i, fieldW, row);
        }

        m_layoutLabel.Layout (MakeRect (x, y, labelW, row), m_lastScaler);
        m_layouts.SetOptions (std::move (options));
        m_layouts.Layout     (MakeRect (x + labelW, y, fieldW, row * count), m_lastScaler);
        y += row * count + m_lastScaler.ToPx (s_kGapDp);
    }

    return y;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LayoutMachineKeys
//
//  The keys that can be changed at the left, the fixed keys at the right, and
//  the infobar under both. Returns the y under them.
//
////////////////////////////////////////////////////////////////////////////////

int KeyboardPage::LayoutMachineKeys (int x, int y, int width)
{
    int  row     = m_lastScaler.ToPx (s_kRowDp);
    int  gap     = m_lastScaler.ToPx (s_kGapDp);
    int  leftW   = m_lastScaler.ToPx (s_kKeyLabelDp + s_kKeyFieldDp) + gap * 3;
    int  listH   = 0;
    int  noticeH = 0;
    int  left    = y + row + gap;
    int  top     = left;



    m_machineHeading.Layout (MakeRect (x, y, width, row), m_lastScaler);

    left = LayoutKeyLayouts (x, left);

    for (size_t i = 0; i < kAppleKeyCount; i++)
    {
        left = LayoutMachineRow (m_appleLabels[i], m_appleKeys[i], x, left);
    }

    for (size_t i = 0; i < m_joystickKeys.size(); i++)
    {
        left = LayoutMachineRow (m_joystickLabels[i], m_joystickKeys[i], x, left);
    }

    m_resetMachine.Layout (MakeRect (x, left, GetButtonPx (m_resetMachine, m_lastScaler), row), m_lastScaler);
    left += row;

    //  The header's height depends on the scale the list was laid out at.
    m_fixedKeys.Layout (MakeRect (x + leftW, top, width - leftW, row), m_lastScaler);
    listH = m_fixedKeys.GetHeightForRowsPx (m_fixedKeys.GetRowCount());
    m_fixedKeys.Layout (MakeRect (x + leftW, top, width - leftW, listH), m_lastScaler);

    y = std::max (left, top + listH);

    if (m_machineNotice.IsVisible())
    {
        noticeH = (int) std::ceil (m_machineNotice.GetPreferredHeightPx ((float) width, m_lastScaler));
        m_machineNotice.Layout (MakeRect (x, y + gap, width, noticeH), m_lastScaler);
        y += gap + noticeH;
    }

    return y;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintListFrame
//
//  A field's surface inside a border, which is the focus color while the list has
//  the focus.
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::PaintListFrame (const DxuiListView & list, IDxuiPainter & painter, const IDxuiTheme & theme) const
{
    RECT   bounds = list.GetBounds();
    float  left   = (float) bounds.left;
    float  top    = (float) bounds.top;
    float  width  = (float) (bounds.right - bounds.left);
    float  height = (float) (bounds.bottom - bounds.top);
    float  edge   = m_lastScaler.ToPxf (1.0f);
    float  radius = m_lastScaler.ToPxf (s_kListRadiusDp);



    if (width > 0.0f)
    {
        painter.FillRoundedRect (left - edge, top - edge, width + edge * 2.0f, height + edge * 2.0f, radius, list.IsListFocused() ? theme.FocusRing() : theme.Border());
        painter.FillRoundedRect (left, top, width, height, radius, theme.BackgroundElevated());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Paint
//
//  Each list in a frame, with a rule under its column headings.
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPage::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    float  edge = m_lastScaler.ToPxf (1.0f);



    PaintListFrame (m_list,      painter, theme);
    PaintListFrame (m_fixedKeys, painter, theme);

    DxuiPropertyPage::Paint (painter, text, theme);

    for (const DxuiListView * list : { &m_list, &m_fixedKeys })
    {
        RECT  bounds = list->GetBounds();

        painter.FillRect ((float) bounds.left, (float) (bounds.top + list->GetHeaderHeightPx()), (float) (bounds.right - bounds.left), edge, theme.Border());
    }
}
