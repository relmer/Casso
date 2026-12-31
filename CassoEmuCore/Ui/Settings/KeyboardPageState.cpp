#include "Pch.h"

#include "KeyboardPageState.h"

#include "Core/TextEncoding.h"
#include "Shell/Input/EmulatorShortcuts.h"
#include "Shell/Input/IKeyboardLayoutInfo.h"
#include "Shell/Input/ShortcutText.h"
#include "Ui/Chrome/EmulatorCommands.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Start
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPageState::Start (const ShortcutSet & shortcuts, const MachineKeys & machineKeys)
{
    m_shortcuts           = shortcuts;
    m_machineKeys         = machineKeys;
    m_notice              = Notice::None;
    m_isButtonKeyRejected = false;

    m_filterText.clear();
    m_filterStroke.reset();
    SelectFirstListed();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRows
//
////////////////////////////////////////////////////////////////////////////////

std::vector<KeyboardPageRow> KeyboardPageState::GetRows() const
{
    std::vector<KeyboardPageRow>  rows;
    std::wstring                  lastTitle;



    for (const ShortcutCommand & command : EmulatorShortcuts::GetCommands())
    {
        std::wstring  title = L"Other";
        int           index = -1;
        wchar_t       key   = 0;

        if (command.isFixed || !IsListed (command.commandId, command.label, command.name))
        {
            continue;
        }

        if (command.menu.has_value())
        {
            DxuiMenuBar::ParseMnemonic (EmulatorCommands::GetMenuName (*command.menu), title, index, key);
        }

        if (title != lastTitle)
        {
            rows.push_back ({ .isTitle = true, .text = title });
            lastTitle = title;
        }

        rows.push_back ({ .commandId = command.commandId,
                          .text      = command.label,
                          .name      = TextEncoding::NarrowToWide (command.name),
                          .shortcuts = ShortcutText::FormatList (m_shortcuts.GetStrokes (command.commandId), m_layout),
                          .isChanged = m_shortcuts.IsChanged (command.commandId) });
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsListed
//
////////////////////////////////////////////////////////////////////////////////

bool KeyboardPageState::IsListed (WORD commandId, const std::wstring & label, const std::string & name) const
{
    if (m_filterStroke.has_value())
    {
        return m_shortcuts.FindCommand (*m_filterStroke) == commandId;
    }

    return ContainsText (label, m_filterText) || ContainsText (TextEncoding::NarrowToWide (name), m_filterText);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainsText
//
////////////////////////////////////////////////////////////////////////////////

bool KeyboardPageState::ContainsText (const std::wstring & text, const std::wstring & part)
{
    return part.empty() || FindStringOrdinal (FIND_FROMSTART, text.c_str(), (int) text.size(), part.c_str(), (int) part.size(), TRUE) >= 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetFilterText
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPageState::SetFilterText (const std::wstring & text)
{
    m_filterText = text;
    m_filterStroke.reset();
    m_notice     = Notice::None;
    SelectFirstListed();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetFilterStroke
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPageState::SetFilterStroke (const DxuiKeyStroke & stroke)
{
    m_filterText.clear();
    m_filterStroke = stroke;
    m_noticeStroke = stroke;
    m_notice       = m_shortcuts.FindCommand (stroke).has_value() ? Notice::None : Notice::NoMatch;

    if (EmulatorShortcuts::IsFixedStroke (stroke))
    {
        m_notice  = Notice::Rejected;
        m_verdict = ShortcutVerdict::RejectReserved;
    }

    SelectFirstListed();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetFilterStrokeText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring KeyboardPageState::GetFilterStrokeText() const
{
    return m_filterStroke.has_value() ? FormatStroke (*m_filterStroke) : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SelectFirstListed
//
//  The selected command stays selected while the filter lists it.
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPageState::SelectFirstListed()
{
    std::vector<KeyboardPageRow>  rows  = GetRows();
    auto                          found = std::ranges::find_if (rows, [this] (const KeyboardPageRow & row) { return !row.isTitle && row.commandId == m_selected; });



    if (found == rows.end())
    {
        found = std::ranges::find_if (rows, [] (const KeyboardPageRow & row) { return !row.isTitle; });

        m_selected = (found != rows.end()) ? found->commandId : (WORD) 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SelectCommand
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPageState::SelectCommand (WORD commandId)
{
    if (commandId != m_selected)
    {
        m_selected = commandId;
        m_notice   = Notice::None;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSelectedLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring KeyboardPageState::GetSelectedLabel() const
{
    return GetLabel (m_selected);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring KeyboardPageState::GetLabel (WORD commandId)
{
    const ShortcutCommand  * command = EmulatorShortcuts::Find (commandId);



    return (command != nullptr) ? command->label : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FormatStroke
//
////////////////////////////////////////////////////////////////////////////////

std::wstring KeyboardPageState::FormatStroke (const DxuiKeyStroke & stroke) const
{
    return ShortcutText::Format (stroke, m_layout);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssignStroke
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPageState::AssignStroke (const DxuiKeyStroke & stroke, bool isWindowsKeyDown)
{
    ShortcutContext      context = MakeContext();
    std::optional<WORD>  other   = m_shortcuts.FindCommand (stroke);



    context.isWindowsKeyDown = isWindowsKeyDown;

    m_notice       = Notice::None;
    m_noticeStroke = stroke;
    m_verdict      = ShortcutRules::Classify (stroke, context);

    if (m_selected == 0 || m_verdict == ShortcutVerdict::NotAShortcut || other == m_selected)
    {
        return;
    }

    if (ShortcutRules::IsRejected (m_verdict))
    {
        m_notice = Notice::Rejected;
    }
    else if (other.has_value() || m_verdict != ShortcutVerdict::Allowed)
    {
        m_notice = Notice::Assign;
    }
    else
    {
        m_shortcuts.Assign (m_selected, stroke);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RemoveStroke
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPageState::RemoveStroke (const DxuiKeyStroke & stroke)
{
    m_notice = Notice::None;
    m_shortcuts.Remove (m_selected, stroke);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RequestResetCommand
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPageState::RequestResetCommand()
{
    m_notice = m_shortcuts.GetResetConflicts (m_selected).empty() ? Notice::None : Notice::Reset;

    if (m_notice == Notice::None)
    {
        m_shortcuts.ResetCommand (m_selected);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResetAllShortcuts
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPageState::ResetAllShortcuts()
{
    m_notice = Notice::None;
    m_shortcuts.ResetAll();
}





////////////////////////////////////////////////////////////////////////////////
//
//  AnswerNotice
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPageState::AnswerNotice (bool isAccepted)
{
    Notice  notice = std::exchange (m_notice, Notice::None);



    if (isAccepted && notice == Notice::Assign)
    {
        m_shortcuts.Assign (m_selected, m_noticeStroke);
    }
    else if (isAccepted && notice == Notice::Reset)
    {
        m_shortcuts.ResetCommand (m_selected);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetNotice
//
////////////////////////////////////////////////////////////////////////////////

KeyboardPageNotice KeyboardPageState::GetNotice() const
{
    KeyboardPageNotice  notice;
    bool                hasOther = m_shortcuts.FindCommand (m_noticeStroke).has_value();



    switch (m_notice)
    {
    case Notice::Assign:
        notice.text       = MakeAssignText();
        notice.acceptText = hasOther ? L"Move to " + GetSelectedLabel() : std::wstring (L"Assign anyway");
        break;

    case Notice::Reset:
        notice.text       = MakeResetText();
        notice.acceptText = L"Reset";
        break;

    case Notice::Rejected:
        notice.text = MakeRejectedText();
        break;

    case Notice::NoMatch:
        notice.text = std::format (L"No command has {}.", FormatStroke (m_noticeStroke));
        break;

    case Notice::None:
        break;
    }

    return notice;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeAssignText
//
//  The warning, the command that has the keys now, or both.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring KeyboardPageState::MakeAssignText() const
{
    std::wstring         text  = MakeWarningText();
    std::optional<WORD>  other = m_shortcuts.FindCommand (m_noticeStroke);



    if (other.has_value() && text.empty())
    {
        text = std::format (L"{} is the shortcut for {}.", FormatStroke (m_noticeStroke), GetLabel (*other));
    }
    else if (other.has_value())
    {
        text += std::format (L" It is also the shortcut for {}.", GetLabel (*other));
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeWarningText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring KeyboardPageState::MakeWarningText() const
{
    std::wstring  keys   = FormatStroke (m_noticeStroke);
    size_t        button = ShortcutRules::FindJoystickButton (m_noticeStroke.vk, MakeContext()).value_or (0);
    std::wstring  text;



    switch (m_verdict)
    {
    case ShortcutVerdict::WarnMachineKey:
        text = std::format (L"The emulated machine will no longer receive {}.", keys);
        break;

    case ShortcutVerdict::WarnAppleKey:
        text = std::format (L"{} includes Alt, which is also an Apple key. The emulated machine will see the Apple key go down too.", keys);
        break;

    case ShortcutVerdict::WarnJoystickButton:
        text = std::format (L"{} is also joystick button {}. In joystick mode the shortcut runs and the button does not.", keys, button);
        break;

    default:
        break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeRejectedText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring KeyboardPageState::MakeRejectedText() const
{
    std::wstring  keys = FormatStroke (m_noticeStroke);



    return (m_verdict == ShortcutVerdict::RejectTypingKey) ? std::format (L"{} is a key the emulated machine uses for typing. Add Ctrl or Alt.", keys)
                                                           : std::format (L"{} is reserved by Windows or by the menus.", keys);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeResetText
//
//  A command with several defaults can take them back from several commands.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring KeyboardPageState::MakeResetText() const
{
    std::vector<DxuiKeyStroke>  conflicts = m_shortcuts.GetResetConflicts (m_selected);
    std::vector<WORD>           others;
    std::wstring                labels;



    for (const DxuiKeyStroke & stroke : conflicts)
    {
        WORD  other = m_shortcuts.FindCommand (stroke).value_or ((WORD) 0);

        if (std::ranges::find (others, other) == others.end())
        {
            others.push_back (other);
            labels += (labels.empty() ? L"" : L", ") + GetLabel (other);
        }
    }

    return std::format (L"Resetting {} takes {} back from {}.", GetSelectedLabel(), ShortcutText::FormatList (conflicts, m_layout), labels);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeContext
//
////////////////////////////////////////////////////////////////////////////////

ShortcutContext KeyboardPageState::MakeContext() const
{
    ShortcutContext  context;



    context.isAltAnAppleKey = m_machineKeys.GetAppleKeys (m_machine.family).HasAlt();
    context.joystickButtons = m_machineKeys.GetJoystickButtons();

    return context;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetMachine
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPageState::SetMachine (const MachineKeyFacts & machine)
{
    m_machine             = machine;
    m_isButtonKeyRejected = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetAppleKey
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPageState::SetAppleKey (AppleKeyId key, AppleKeyChoice choice)
{
    m_isButtonKeyRejected = false;
    m_machineKeys.SetAppleKey (m_machine.family, key, choice);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetAppleKeyLayout
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPageState::SetAppleKeyLayout (AppleKeyLayout layout)
{
    m_isButtonKeyRejected = false;
    m_machineKeys.SetAppleKeys (m_machine.family, MachineKeys::GetLayoutKeys (layout));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetJoystickButton
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPageState::SetJoystickButton (size_t button, WPARAM vk)
{
    m_isButtonKeyRejected = !m_machineKeys.TrySetJoystickButton (button, vk);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetJoystickButtonText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring KeyboardPageState::GetJoystickButtonText (size_t button) const
{
    return ShortcutText::FormatKey (m_machineKeys.GetJoystickButtonVk (button), m_layout);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResetMachineKeys
//
////////////////////////////////////////////////////////////////////////////////

void KeyboardPageState::ResetMachineKeys()
{
    m_isButtonKeyRejected = false;
    m_machineKeys.Reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetMachineKeysNotice
//
//  The reason the last key was not used, else a joystick button that is a
//  shortcut, else Right Alt on a layout where it is AltGr.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring KeyboardPageState::GetMachineKeysNotice() const
{
    const AppleKeyPair  & apple = m_machineKeys.GetAppleKeys (m_machine.family);
    std::wstring          text;



    if (m_isButtonKeyRejected)
    {
        text = L"Use one key that is not Ctrl, Alt, Shift, an arrow, Tab, Enter, Esc, F10, Menu, or a Windows key.";
    }

    for (size_t i = 0; text.empty() && m_machine.hasGamePort && i < MachineKeys::kButtonCount; i++)
    {
        std::optional<WORD>  command = m_shortcuts.FindCommand ({ m_machineKeys.GetJoystickButtonVk (i) });

        if (command.has_value())
        {
            text = std::format (L"{} is also the shortcut for {}. In joystick mode the shortcut runs and the button does not.", GetJoystickButtonText (i), GetLabel (*command));
        }
    }

    if (text.empty() && m_machine.hasAppleKeys && m_layout.HasAltGr() &&
        (apple.open == AppleKeyChoice::RightAlt || apple.closed == AppleKeyChoice::RightAlt))
    {
        text = L"On this keyboard layout, Right Alt is AltGr and also types characters.";
    }

    return text;
}
