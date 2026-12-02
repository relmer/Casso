#pragma once

#include "Pch.h"

struct InspectorCommands;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockToolbarRow
//
//  The toolbar across the top of block mode's panel, from the window's
//  commands: the Back and Forward arrows, the Go to box and Compare with...
//  at the left, and while comparing, the previous and next difference
//  buttons around the count of differences, and End comparison, starting
//  over the right column. DxuiToolbar is driven through its press, release
//  and move calls, not OnMouse, so OnMouse makes those calls. The toolbars
//  are children of the panel that creates the row.
//
//  The Go to box is drawn by the toolbar, and the host passes it the keys.
//  A press in it, or FocusGoTo, focuses it. The window then passes the keys
//  to OnGoToKey until Enter goes to the block, Escape or Tab unfocuses the
//  box, or a press lands elsewhere.
//
////////////////////////////////////////////////////////////////////////////////

class BlockToolbarRow
{
public:
    //  The typed text; true when it was a block, gone to.
    using GoToFn = std::function<bool (const std::wstring & text)>;

    static constexpr int  kGoToWidthDip = 170;

    //  No toolbar for commands without Go to, as in a test.
    void  Create (DxuiPanel & parent, const InspectorCommands * commands, IDxuiTextRenderer * text, HWND hwnd);

    void  SetOnGoTo (GoToFn fn) { m_onGoTo = std::move (fn); }

    //  The comparison's buttons on or off.
    void  SetComparing (bool isComparing);

    //  The row's height; 0 with no toolbar.
    int   GetHeightPx (const DxuiDpiScaler & scaler, int leastPx) const;

    //  The comparison's buttons start at `splitX`, over the right column.
    void  Layout      (const RECT & row, int splitX, const DxuiDpiScaler & scaler);

    //  A press on a toolbar and its release run the button under them, and
    //  a move over one hovers its buttons. A press anywhere else unfocuses
    //  the Go to box. True for an event the row took.
    bool  OnMouse (const DxuiMouseEvent & ev);

    //  Focus the Go to box, and pass it the keys while it is focused. False
    //  for a key the box doesn't use, which goes to the window.
    void  FocusGoTo     ();
    bool  IsGoToFocused () const { return m_goToBox.IsFocused(); }
    bool  OnGoToKey     (const DxuiKeyEvent & ev);

    //  A block or item selected anywhere clears the error mark of an empty
    //  Go to box.
    void  OnSelectionChanged ();

    DxuiToolbar         * GetToolbar        () const { return m_tools; }
    DxuiToolbar         * GetCompareToolbar () const { return m_compareTools; }
    DxuiToolbarEditBox  & GetGoToBox        ()       { return m_goToBox; }

private:
    void          SetEntries  ();
    std::wstring  GetLabels   () const;
    bool          RouteMouse  (DxuiToolbar * tools, const DxuiMouseEvent & ev);
    void          SubmitGoTo  ();
    void          LeaveGoTo   ();
    void          UnfocusGoTo ();

    DxuiToolbar              * m_tools        = nullptr;
    DxuiToolbar              * m_compareTools = nullptr;
    DxuiToolbar              * m_pressed      = nullptr;   // the toolbar a press went to, which has its release to come
    const InspectorCommands  * m_commands     = nullptr;
    DxuiToolbarEditBox         m_goToBox;
    GoToFn                     m_onGoTo;
    bool                       m_isComparing  = false;

    //  The last layout's halves, DPI and labels, so one that would place every
    //  button where it is now is skipped.
    bool                       m_isLaidOut    = false;
    RECT                       m_laidLeft     = {};
    RECT                       m_laidRight    = {};
    UINT                       m_laidDpi      = 0;
    std::wstring               m_laidLabels;
};
