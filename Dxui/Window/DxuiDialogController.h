#pragma once

#include "Pch.h"

#include "Core/DxuiFocusManager.h"

class DxuiButton;
class DxuiPanel;
class IDxuiControl;
class IDxuiDialogHost;
class IDxuiTheme;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogEndAction
//
//  What the window does after DxuiDialogController::End.
//
////////////////////////////////////////////////////////////////////////////////

enum class DxuiDialogEndAction
{
    None,
    ExitModalLoop,
    CloseModeless,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogController
//
//  Dialog mode for a window: button wiring and default-button emphasis, Tab,
//  Enter and Escape routing, and the modal or modeless end state. It has no
//  window.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiDialogController
{
public:
    DxuiDialogController (IDxuiDialogHost & host, DxuiFocusManager & focus, DxuiPanel & root);

    void                 Begin          (const IDxuiTheme * theme, int defaultButtonId, bool modal, IDxuiControl * initialFocus);
    DxuiDialogEndAction  End            (int result);
    void                 Deactivate     ();
    bool                 HandleKey      (WPARAM vk, bool shift, bool ctrl, bool alt = false);
    bool                 TryClickButton (int commandId);

    //  The dialog's text as Windows' message box copies it: the title, the
    //  text of every shown label, then the buttons' labels, between lines of
    //  dashes.
    static std::wstring  BuildCopyText  (const std::wstring & title, IDxuiControl * root);

    //  Alt and one of these keys focuses the control beside it, and clicks a
    //  button or a check box.
    void                 SetAccessKeys  (std::vector<std::pair<WPARAM, IDxuiControl *>> keys) { m_accessKeys = std::move (keys); }

    //  Alt and one of these keys focuses the first control of a group, and
    //  doesn't click it.
    void                 SetGroupKeys   (std::vector<std::pair<WPARAM, IDxuiControl *>> keys) { m_groupKeys = std::move (keys); }

    bool  IsActive       () const { return m_isActive; }
    bool  IsModalDone    () const { return m_isModalDone; }
    int   GetModalResult () const { return m_modalResult; }

private:
    bool  MoveFocusByTab    (bool shift);
    bool  RouteKeyToFocused (WPARAM vk, bool shift);
    bool  TryClickAccessKey (WPARAM vk);
    bool  PressAccessKey    (WPARAM vk);
    void  WireButtons       ();

    static DxuiButton  * FindButtonById      (IDxuiControl * node, int commandId);
    static void          ForEachButton       (IDxuiControl * node, const std::function<void (DxuiButton *)> & fn);
    static void          ForEachShownControl (IDxuiControl * node, const std::function<void (IDxuiControl *)> & fn);

    IDxuiDialogHost   & m_host;
    DxuiFocusManager  & m_focus;
    DxuiPanel         & m_root;
    bool                m_isActive        = false;   // dialog behaviors on (modal or modeless)
    bool                m_isModal         = false;   // blocking-modal (owner disabled + private loop)
    bool                m_isModalDone     = false;
    int                 m_modalResult     = 0;
    int                 m_defaultButtonId = 0;

    std::vector<std::pair<WPARAM, IDxuiControl *>>    m_accessKeys;
    std::vector<std::pair<WPARAM, IDxuiControl *>>    m_groupKeys;
};