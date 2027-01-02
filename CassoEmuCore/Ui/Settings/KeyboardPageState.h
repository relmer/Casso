#pragma once

#include "Pch.h"

#include "Shell/Input/MachineKeys.h"
#include "Shell/Input/ShortcutRules.h"
#include "Shell/Input/ShortcutSet.h"



class IKeyboardLayoutInfo;





////////////////////////////////////////////////////////////////////////////////
//
//  KeyboardPageRow
//
//  A row of the command list: a menu's title, or a command.
//
////////////////////////////////////////////////////////////////////////////////

struct KeyboardPageRow
{
    bool          isTitle   = false;
    WORD          commandId = 0;
    std::wstring  text;
    std::wstring  name;
    std::wstring  shortcuts;
    bool          isChanged = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  KeyboardPageNotice
//
//  The text of the page's infobar. With an acceptText it is a question, and the
//  infobar has a button with that text and a Cancel button.
//
////////////////////////////////////////////////////////////////////////////////

struct KeyboardPageNotice
{
    std::wstring  text;
    std::wstring  acceptText;

    bool  IsShown    () const { return !text.empty(); }
    bool  IsQuestion () const { return !acceptText.empty(); }
};





////////////////////////////////////////////////////////////////////////////////
//
//  KeyboardPageState
//
//  Settings > Keyboard without its controls: the staged shortcuts and machine
//  keys, the filter, the selected command, and the question or message for the
//  last keys pressed. Nothing here changes the running emulator; the Settings
//  window's OK reads GetShortcuts and GetMachineKeys.
//
////////////////////////////////////////////////////////////////////////////////

class KeyboardPageState
{
public:
    explicit KeyboardPageState (const IKeyboardLayoutInfo & layout) : m_layout (layout) {}

    void  Start (const ShortcutSet & shortcuts, const MachineKeys & machineKeys = MachineKeys());

    const ShortcutSet  & GetShortcuts () const { return m_shortcuts; }
    ShortcutContext      MakeContext  () const;

    //  The titles and commands that match the filter. A menu with no matching
    //  command has no title row, and a fixed command has no row.
    std::vector<KeyboardPageRow>  GetRows () const;

    //  A command matches text that is in its label or its name, in any case.
    //  A stroke matches the command that has it. Each filter replaces the
    //  other, and an empty text matches every command.
    void                  SetFilterText       (const std::wstring & text);
    void                  SetFilterStroke     (const DxuiKeyStroke & stroke);
    const std::wstring  & GetFilterText       () const { return m_filterText; }
    std::wstring          GetFilterStrokeText () const;
    bool                  HasFilterStroke     () const { return m_filterStroke.has_value(); }
    bool                  IsFiltered          () const { return HasFilterStroke() || !m_filterText.empty(); }

    //  The command whose shortcuts are listed under the list, or 0.
    void                                SelectCommand       (WORD commandId);
    WORD                                GetSelectedCommand  () const { return m_selected; }
    std::wstring                        GetSelectedLabel    () const;
    const std::vector<DxuiKeyStroke>  & GetSelectedStrokes  () const { return m_shortcuts.GetStrokes (m_selected); }
    std::wstring                        FormatStroke        (const DxuiKeyStroke & stroke) const;

    //  Adds the keys to the selected command, or sets the question or message
    //  about them.
    void  AssignStroke        (const DxuiKeyStroke & stroke, bool isWindowsKeyDown = false);
    void  RemoveStroke        (const DxuiKeyStroke & stroke);
    void  RequestResetCommand ();
    void  ResetAllShortcuts   ();

    KeyboardPageNotice  GetNotice    () const;
    void                AnswerNotice (bool isAccepted);

    bool  CanResetCommand     () const { return m_shortcuts.IsChanged (m_selected); }
    bool  HasChangedShortcuts () const { return m_shortcuts.HasChanges(); }

    //  The running machine. A switch to another one doesn't change the staged
    //  keys.
    void                        SetMachine           (const MachineKeyFacts & machine);
    const MachineKeyFacts     & GetMachine           () const { return m_machine; }

    //  Each change is to the running machine's family.
    const MachineKeys  & GetMachineKeys        () const { return m_machineKeys; }
    AppleKeyChoice       GetAppleKey           (AppleKeyId key) const { return m_machineKeys.GetAppleKey (m_machine.family, key); }
    void                 SetAppleKey           (AppleKeyId key, AppleKeyChoice choice);
    void                 SetJoystickButton     (size_t button, WPARAM vk);

    //  An Apple ///'s choice of layout sets both Apple keys. There is no layout
    //  for any other two keys.
    bool                           HasAppleKeyLayouts () const { return m_machine.hasAppleKeys && m_machine.family == AppleKeyFamily::Apple3; }
    std::optional<AppleKeyLayout>  GetAppleKeyLayout  () const { return MachineKeys::FindLayout (m_machineKeys.GetAppleKeys (m_machine.family)); }
    void                           SetAppleKeyLayout  (AppleKeyLayout layout);

    std::wstring         GetJoystickButtonText (size_t button) const;
    void                 ResetMachineKeys      ();

    //  The message about the machine keys, or empty.
    std::wstring                GetMachineKeysNotice () const;

private:
    enum class Notice
    {
        None,
        Assign,         // a question
        Reset,          // a question
        Rejected,
        NoMatch,
    };

    static bool          ContainsText (const std::wstring & text, const std::wstring & part);
    static std::wstring  GetLabel     (WORD commandId);

    bool          IsListed          (WORD commandId, const std::wstring & label, const std::string & name) const;
    void          SelectFirstListed ();
    std::wstring  MakeWarningText   () const;
    std::wstring  MakeAssignText    () const;
    std::wstring  MakeResetText     () const;
    std::wstring  MakeRejectedText  () const;

    const IKeyboardLayoutInfo     & m_layout;
    ShortcutSet                     m_shortcuts;
    MachineKeys                     m_machineKeys;
    MachineKeyFacts                 m_machine;

    //  The last key pressed for a joystick button can't be one.
    bool                          m_isButtonKeyRejected = false;
    std::wstring                  m_filterText;
    std::optional<DxuiKeyStroke>  m_filterStroke;
    WORD                          m_selected            = 0;

    //  The last message, the keys it is about, and their verdict.
    Notice                          m_notice       = Notice::None;
    DxuiKeyStroke                   m_noticeStroke;
    ShortcutVerdict                 m_verdict      = ShortcutVerdict::Allowed;
};
