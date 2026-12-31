#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/CassoExplorerPrefs.h"
#include "CassoExplorer/Window/Panes/ExplorerPane.h"

struct ExplorerContext;
struct FocusStop;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInput
//
//  Pointer and keyboard input: each press, move and key routed to the
//  pane, toolbar or widget under it, and keyboard focus across the panes
//  and the toolbars' buttons.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerInput
{
public:
    explicit ExplorerInput (ExplorerContext & context);

    LPCWSTR                   GetCursorForPoint  (POINT clientPx) const;
    void                      SetFocusPane       (ExplorerPane pane);
    ExplorerPane              GetFocusPane       () const { return m_focus; }
    bool                      HasCaretFocus      () const { return m_focus == ExplorerPane::Search || m_focus == ExplorerPane::GoTo || m_focus == ExplorerPane::LocationSearch || m_focus == ExplorerPane::PickerName || m_focus == ExplorerPane::PickerSearch; }
    FocusStop                 GetFocusStop       () const;
    void                      SetFocusStop       (const FocusStop & stop);
    std::vector<FocusStop>    BuildFocusStops    () const;
    bool                      RouteToolbarKey    (bool preview, const DxuiKeyEvent & ev);
    void                      StepToolbarFocus   (bool preview, bool forward);
    IDxuiControl            * GetFocusedControl  () const;
    IDxuiControl            * GetKeyboardControl () const;
    bool                      RouteCommandBarKey (const DxuiKeyEvent & ev);
    static bool               IsToolbarPane      (ExplorerPane pane);

    bool     HandleMouse       (const DxuiMouseEvent & ev);

    //  The event offered to the window's controls, front to back, through a
    //  pane's mouse handler where it set one.
    bool     RouteToControls   (const DxuiMouseEvent & ev);

    //  After a control takes a press, each move and the release that follow
    //  go to it, wherever the pointer is.
    bool     RouteToPressed    (const DxuiMouseEvent & ev);

    //  Ends the press, for a pane whose press opened a menu or began a drag,
    //  whose loop takes the release.
    void     ReleasePressed    () { m_pressed = nullptr; }

    //  The event offered first to the control whose capture condition is
    //  true, wherever the pointer is. See IExplorerWindow::SetCaptureCondition.
    bool     RouteToCapture    (const DxuiMouseEvent & ev);
    bool     HandleKey         (const DxuiKeyEvent & ev);

    //  Whether the window has had a click or a key press since it opened.
    bool  HasHadInput () const { return m_hasInput; }

private:
    void  NoteInput         ();
    bool  TryListBarKey     (const DxuiKeyEvent & ev);
    bool  TryToolbarMenuKey (const DxuiKeyEvent & ev);

    ExplorerContext  & m_context;
    bool               m_hasInput         = false;
    ExplorerPane       m_focus            = ExplorerPane::Tree;
    ExplorerPane       m_focusBeforeBar   = ExplorerPane::List;   // where Esc on a toolbar returns the keyboard
    IDxuiControl     * m_pressed          = nullptr;   // the control with the press from RouteToControls, until the release
    bool               m_overControl      = false;     // the pointer was over one of those controls at the last move
    IDxuiControl     * m_overChild        = nullptr;   // the topmost of those controls the pointer was over at the last move
    int                m_toolbarFocus     = 0;
    int                m_commandBarFocus  = 0;
    int                m_pickerButton     = 0;         // the picker bar's focused button, left to right
    int                m_listBar          = 0;         // the focused infobar above the list, top to bottom
    bool               m_dropsMenuSpace   = false;     // the next character is from a Space pressed in a toolbar's menu
    float              m_iconWheelNotches = 0.0f;   // a touchpad's part notches of Ctrl with the wheel, until they make one
    float              m_zoomWheelNotches = 0.0f;   // the same over the preview, which zooms it
};
