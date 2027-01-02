#include "Pch.h"

#include "Window/DxuiDialogController.h"

#include "Core/DxuiEvents.h"
#include "Core/DxuiInputState.h"
#include "Core/DxuiPanel.h"
#include "Widgets/DxuiButton.h"
#include "Widgets/DxuiCheckbox.h"
#include "Widgets/DxuiInfoTip.h"
#include "Window/IDxuiDialogHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogController::DxuiDialogController
//
////////////////////////////////////////////////////////////////////////////////

DxuiDialogController::DxuiDialogController (IDxuiDialogHost & host, DxuiFocusManager & focus, DxuiPanel & root)
    : m_host  (host),
      m_focus (focus),
      m_root  (root)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogController::Begin
//
//  Shared setup for modal and modeless dialogs: record the default button,
//  clear any stale modal result, wire the buttons, and attach / rebuild the
//  focus manager so Tab traversal, Enter, and Escape all run through the
//  dialog contract.
//
//  The order it builds is a SNAPSHOT; a window that later hides or reveals
//  part of the tree rebuilds it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiDialogController::Begin (const IDxuiTheme * theme, int defaultButtonId, bool modal, IDxuiControl * initialFocus)
{
    DxuiButton  * defaultButton = nullptr;



    m_defaultButtonId = defaultButtonId;
    m_modalResult     = IDCANCEL;
    m_isModalDone     = false;
    m_isModal         = modal;
    m_isActive        = true;

    WireButtons();

    m_focus.SetTheme (theme);
    m_focus.Attach   (&m_root);
    m_focus.Rebuild();

    //  A dialog of buttons alone, such as a message box, starts on its default
    //  button, as Windows' message box does, so Tab moves on from it.
    if (initialFocus == nullptr && dynamic_cast<DxuiButton *> (m_focus.GetTabOrderAt (0)) != nullptr)
    {
        defaultButton = FindButtonById (&m_root, defaultButtonId);
        initialFocus  = defaultButton;
    }

    m_focus.FocusInitial (initialFocus);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogController::End
//
//  Resolves an open dialog. A modal dialog stores the result once, and the
//  return value is ExitModalLoop that once, so the window ends its private
//  loop. A modeless dialog is deactivated, and the return value is
//  CloseModeless, so the window hides itself and reports the result. With no
//  dialog open, or a modal dialog already ended, nothing is left to do and
//  the value is DxuiDialogEndAction::None.
//
////////////////////////////////////////////////////////////////////////////////

DxuiDialogEndAction DxuiDialogController::End (int result)
{
    DxuiDialogEndAction  action = DxuiDialogEndAction::None;



    if (m_isActive)
    {
        if (m_isModal)
        {
            if (!m_isModalDone)
            {
                m_modalResult = result;
                m_isModalDone = true;
                action        = DxuiDialogEndAction::ExitModalLoop;
            }
        }
        else
        {
            m_isActive = false;
            action     = DxuiDialogEndAction::CloseModeless;
        }
    }

    return action;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogController::Deactivate
//
////////////////////////////////////////////////////////////////////////////////

void DxuiDialogController::Deactivate()
{
    m_isActive = false;
    m_isModal  = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogController::HandleKey
//
//  Dialog key routing (modal or modeless): Tab / Shift+Tab move focus;
//  Escape fires the IDCANCEL button (or resolves IDCANCEL directly);
//  Enter lets the focused control claim it first, else fires the default
//  button; Alt and a key set by SetAccessKeys presses its control; any other
//  key routes to the focused control, then to the button it is the letter of.
//  AltGr is Ctrl and Alt, and types a character, so it is never an access
//  key. A Ctrl+C the focused control doesn't use copies the dialog's text.
//  Returns true when the key was consumed.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiDialogController::HandleKey (WPARAM vk, bool shift, bool ctrl, bool alt)
{
    bool  isHandled = false;



    switch (vk)
    {
        case VK_TAB:
            // Ctrl(+Shift)+Tab cycles a tabbed window's pages (e.g.
            // DxuiPropertySheet); plain Tab traverses focus within the page.
            if (ctrl && m_host.OnDialogTabSwitch (shift))
            {
                isHandled = true;
                break;
            }

            // The focused control receives Tab FIRST, as it already receives
            // Enter. A control with internal stops, such as a hex view's two
            // columns, returns true while it has another stop and false after
            // the last, and the focus manager then moves focus to the next
            // control.
            isHandled = RouteKeyToFocused (vk, shift) || MoveFocusByTab (shift);
            break;

        case VK_ESCAPE:
            // The focused control gets Escape first, so an open drop-down
            // closes rather than the dialog, and then an open info tip does.
            // Escape cancels the dialog only when neither of those consumes it.
            if (RouteKeyToFocused (vk, shift) || DxuiInfoTip::CloseOpen())
            {
                isHandled = true;
                m_host.Invalidate();
                break;
            }

            if (!TryClickButton (IDCANCEL))
            {
                m_host.EndDialog (IDCANCEL);
            }

            isHandled = true;
            break;

        case VK_RETURN:
            isHandled = RouteKeyToFocused (vk, shift) || TryClickButton (m_defaultButtonId);
            break;

        default:
            // An arrow key is the keyboard in use, so a control focused by a
            // click shows its focus rectangle from here on.
            if ((vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN) && m_focus.GetFocusedControl() != nullptr)
            {
                m_focus.GetFocusedControl()->SetFocusCueVisible (true);
            }

            isHandled = (alt && !ctrl && PressAccessKey (vk)) || RouteKeyToFocused (vk, shift) || (!ctrl && TryClickAccessKey (vk));

            if (!isHandled && ctrl && !shift && vk == 'C')
            {
                m_host.CopyDialogText (BuildCopyText (m_host.GetDialogTitle(), &m_root));
                isHandled = true;
            }

            break;
    }

    // Any consumed dialog key (Tab focus move, arrow-key slider nudge, etc.)
    // repaints so the change shows at once rather than on the next tick.
    if (isHandled)
    {
        m_host.OnDialogKeyHandled (m_focus.GetFocusedControl());
        m_host.Invalidate();
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogController::BuildCopyText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiDialogController::BuildCopyText (const std::wstring & title, IDxuiControl * root)
{
    static constexpr const wchar_t  * kRule = L"---------------------------\r\n";



    std::wstring  body;
    std::wstring  buttons;



    ForEachShownControl (root, [&] (IDxuiControl * control)
    {
        DxuiAccessibleRole  role = control->GetAccessibleRole();
        std::wstring        name = control->GetAccessibleName();



        if (name.empty())
        {
            return;
        }

        if (role == DxuiAccessibleRole::Button)
        {
            buttons += (buttons.empty() ? L"" : L"   ") + name;
        }
        else if (role == DxuiAccessibleRole::Label || role == DxuiAccessibleRole::Checkbox)
        {
            body += name + L"\r\n";
        }
    });

    std::erase (buttons, L'&');

    return std::format (L"{0}{1}\r\n{0}{2}{0}{3}\r\n{0}", kRule, title, body, buttons);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogController::PressAccessKey
//
//  The tab order is rebuilt first, since the control can have been enabled
//  after the last rebuild. A button and a check box act on Space, as they do
//  with the focus.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiDialogController::PressAccessKey (WPARAM vk)
{
    auto            find   = [vk] (const std::vector<std::pair<WPARAM, IDxuiControl *>> & keys)
                             {
                                 auto  found = std::ranges::find_if (keys, [vk] (const auto & entry) { return entry.first == vk && entry.second != nullptr && entry.second->IsVisible() && entry.second->IsEnabled(); });

                                 return found == keys.end() ? nullptr : found->second;
                             };
    IDxuiControl  * target = find (m_accessKeys);
    IDxuiControl  * group  = target == nullptr ? find (m_groupKeys) : nullptr;
    DxuiKeyEvent    press;



    if (group != nullptr)
    {
        m_focus.Rebuild();
        m_focus.SetFocused (group);
    }

    if (target != nullptr)
    {
        m_root.SetFocusCueVisible (true);
        m_focus.Rebuild();
        m_focus.SetFocused (target);

        if (dynamic_cast<DxuiButton *> (target) != nullptr || dynamic_cast<DxuiCheckbox *> (target) != nullptr)
        {
            press.kind = DxuiKeyEventKind::Down;
            press.vk   = VK_SPACE;

            target->OnKey (press);
        }
    }

    return target != nullptr || group != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogController::TryClickButton
//
//  Finds and clicks the enabled / visible button with the given command
//  id. Returns true iff such a button exists and was fired.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiDialogController::TryClickButton (int commandId)
{
    bool          fired  = false;
    DxuiButton *  button = FindButtonById (&m_root, commandId);



    if (button != nullptr && button->IsEnabled() && button->IsVisible())
    {
        button->Click();
        fired = true;
    }

    return fired;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogController::TryClickAccessKey
//
//  A letter or digit clicks the visible, enabled button it is the access key
//  of: the letter after the `&` in its label, or, for a label with no `&`,
//  its first letter when no other button's label starts with it and no
//  button's `&` letter is that key. A link or a toolbar button has no first
//  letter key. Alt is not needed unless a text box, a list or a tree is
//  visible, where the letter is typed or moves the selection.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiDialogController::TryClickAccessKey (WPARAM vk)
{
    bool          isLetter  = (vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9');
    bool          hasText   = false;
    wchar_t       key       = (wchar_t) towlower ((wint_t) vk);
    DxuiButton  * marked    = nullptr;
    DxuiButton  * byFirst   = nullptr;
    int           firstHits = 0;



    if (!isLetter)
    {
        return false;
    }

    ForEachShownControl (&m_root, [&] (IDxuiControl * control)
    {
        DxuiButton    * button = dynamic_cast<DxuiButton *> (control);
        std::wstring    label;
        auto            first  = label.end();



        hasText = hasText || (control->IsEnabled() && (control->GetAccessibleRole() == DxuiAccessibleRole::TextInput ||
                                                       control->GetAccessibleRole() == DxuiAccessibleRole::ListView  ||
                                                       control->GetAccessibleRole() == DxuiAccessibleRole::TreeView));

        if (button == nullptr || !button->IsEnabled())
        {
            return;
        }

        if (button->GetAccelerator() != 0)
        {
            marked = (marked == nullptr && button->GetAccelerator() == key) ? button : marked;
            return;
        }

        if (button->GetVariant() == DxuiButton::Variant::Link || button->GetVariant() == DxuiButton::Variant::Toolbar)
        {
            return;
        }

        label = button->GetAccessibleName();
        first = std::ranges::find_if (label, [] (wchar_t ch) { return iswalnum (ch) != 0; });

        if (first != label.end() && (wchar_t) towlower (*first) == key)
        {
            byFirst = button;
            firstHits++;
        }
    });

    if (hasText && !DxuiInputState::IsKeyDown (VK_MENU))
    {
        return false;
    }

    if (marked == nullptr && firstHits == 1)
    {
        marked = byFirst;
    }

    if (marked == nullptr)
    {
        return false;
    }

    marked->Click();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogController::ForEachShownControl
//
//  Every control in the tree under node, skipping a hidden control and
//  everything under it, such as a property sheet's other pages.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiDialogController::ForEachShownControl (IDxuiControl * node, const std::function<void (IDxuiControl *)> & fn)
{
    if (node == nullptr || !node->IsVisible())
    {
        return;
    }

    fn (node);

    for (size_t i = 0; i < node->GetChildCount(); ++i)
    {
        ForEachShownControl (node->GetChild (i), fn);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogController::WireButtons
//
//  Walks the panel tree: emphasizes the default-id command button and,
//  for every command button (nonzero id) lacking a custom click handler,
//  installs a click that calls EndDialog(its id). Buttons that must stay
//  open (Download, Apply) carry their own SetOnClick and are left alone.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiDialogController::WireButtons()
{
    int  defaultId = m_defaultButtonId;



    ForEachButton (&m_root, [this, defaultId] (DxuiButton * button)
    {
        int  id = button->GetCommandId();


        button->SetEmphasis (id != 0 && id == defaultId);

        if (id != 0 && !button->HasClickHandler())
        {
            button->SetOnClick ([this, id] () { m_host.EndDialog (id); });
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogController::MoveFocusByTab
//
//  Rebuilds the tab order before each move. A dialog enables, disables,
//  shows and hides controls while it is open, and an order built earlier
//  skips a control enabled since then and lists one hidden since then. When
//  the rebuild moves focus off a control that left the order, focus is
//  already on the next control, so Tab moves no further.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiDialogController::MoveFocusByTab (bool shift)
{
    IDxuiControl *  before    = m_focus.GetFocusedControl();
    bool            isHandled = false;



    m_focus.Rebuild();

    if (!shift && before != nullptr && m_focus.GetFocusedControl() != before)
    {
        isHandled = true;
    }
    else
    {
        isHandled = m_focus.HandleKey (shift ? DxuiFocusKey::ShiftTab : DxuiFocusKey::Tab);
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogController::RouteKeyToFocused
//
//  Forwards a key-down to the focused control as a DxuiKeyEvent, with the
//  Ctrl and Alt keys as they are now, then to each of its ancestors until
//  one uses it. Returns true iff a control has focus and the key was used.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiDialogController::RouteKeyToFocused (WPARAM vk, bool shift)
{
    HRESULT         hr        = S_OK;
    bool            isHandled = false;
    IDxuiControl *  focused   = m_focus.GetFocusedControl();
    DxuiKeyEvent    ke        = DxuiInputState::MakeKeyEvent (DxuiKeyEventKind::Down, vk);



    BAIL_OUT_IF (focused == nullptr, S_OK);

    ke.shift = shift;

    isHandled = focused->OnKey (ke);

    // A key the control didn't use goes to its ancestors, nearest first.
    for (IDxuiControl * node = focused->GetParent(); !isHandled && node != nullptr; node = node->GetParent())
    {
        isHandled = node->OnDescendantKey (ke);
    }

Error:
    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogController::FindButtonById
//
//  Recursively returns the first button in the tree whose command id
//  matches, or null. A zero commandId never matches (0 = not a command
//  button).
//
////////////////////////////////////////////////////////////////////////////////

DxuiButton * DxuiDialogController::FindButtonById (IDxuiControl * node, int commandId)
{
    HRESULT       hr    = S_OK;
    DxuiButton *  found = nullptr;
    DxuiButton *  self  = nullptr;
    size_t        count = 0;
    size_t        i     = 0;



    BAIL_OUT_IF (node == nullptr || commandId == 0, S_OK);

    self = dynamic_cast<DxuiButton *> (node);

    if (self != nullptr && self->GetCommandId() == commandId)
    {
        found = self;
        BAIL_OUT_IF (true, S_OK);
    }

    count = node->GetChildCount();

    for (i = 0; i < count; ++i)
    {
        found = FindButtonById (node->GetChild (i), commandId);

        if (found != nullptr)
        {
            break;
        }
    }

Error:
    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogController::ForEachButton
//
//  Recursively invokes fn for every DxuiButton in the tree rooted at node.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiDialogController::ForEachButton (IDxuiControl * node, const std::function<void (DxuiButton *)> & fn)
{
    HRESULT       hr    = S_OK;
    DxuiButton *  self  = nullptr;
    size_t        count = 0;
    size_t        i     = 0;



    BAIL_OUT_IF (node == nullptr, S_OK);

    self = dynamic_cast<DxuiButton *> (node);

    if (self != nullptr)
    {
        fn (self);
    }

    count = node->GetChildCount();

    for (i = 0; i < count; ++i)
    {
        ForEachButton (node->GetChild (i), fn);
    }

Error:
    return;
}





