#pragma once

#include "Pch.h"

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
//  Settings > Keyboard without its controls: the staged shortcuts, the filter,
//  the selected command, and the question or message for the last keys pressed.
//  Nothing here changes the running emulator; the Settings window's OK reads
//  GetShortcuts.
//
////////////////////////////////////////////////////////////////////////////////

class KeyboardPageState
{
public:
    explicit KeyboardPageState (const IKeyboardLayoutInfo & layout) : m_layout (layout) {}

    void  Start (const ShortcutSet & shortcuts);

    const ShortcutSet      & GetShortcuts () const { return m_shortcuts; }
    const ShortcutContext  & GetContext   () const { return m_context; }

    //  The titles and commands that match the filter. A menu with no matching
    //  command has no title row.
    std::vector<KeyboardPageRow>  GetRows () const;

    //  A command matches text that is in its label or its name, in any case.
    //  A stroke matches the command that has it. Each filter replaces the
    //  other, and an empty text matches every command.
    void                  SetFilterText       (const std::wstring & text);
    void                  SetFilterStroke     (const DxuiKeyStroke & stroke);
    const std::wstring  & GetFilterText       () const { return m_filterText; }
    std::wstring          GetFilterStrokeText () const;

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
    ShortcutContext                 m_context;
    std::wstring                    m_filterText;
    std::optional<DxuiKeyStroke>    m_filterStroke;
    WORD                            m_selected     = 0;

    //  The last message, the keys it is about, and their verdict.
    Notice                          m_notice       = Notice::None;
    DxuiKeyStroke                   m_noticeStroke;
    ShortcutVerdict                 m_verdict      = ShortcutVerdict::Allowed;
};
