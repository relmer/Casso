#pragma once

#include "Pch.h"

struct InspectorCommands;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockToolbarRow
//
//  The toolbar across the top of block mode's panel, from the window's
//  commands: Back, Forward, Go to, Edit, Save and Compare with..., and while
//  comparing, the previous and next difference buttons around the count of
//  differences, and End comparison. DxuiToolbar is driven through its
//  press, release and move calls, not OnMouse, so OnMouse makes those
//  calls. The toolbar is a child of the panel that creates the row.
//
////////////////////////////////////////////////////////////////////////////////

class BlockToolbarRow
{
public:
    //  No toolbar for commands without Go to, as in a test.
    void  Create (DxuiPanel & parent, const InspectorCommands * commands, IDxuiTextRenderer * text);

    //  The comparison's buttons on or off.
    void  SetComparing (bool isComparing);

    //  The row's height; 0 with no toolbar.
    int   GetHeightPx (const DxuiDpiScaler & scaler, int leastPx) const;
    void  Layout      (const RECT & row, const DxuiDpiScaler & scaler);

    //  A press on the toolbar and its release run the button under them,
    //  and a move over it hovers its buttons. True for an event it took.
    bool  OnMouse (const DxuiMouseEvent & ev);

    DxuiToolbar  * GetToolbar () const { return m_tools; }

private:
    void  SetEntries (bool isComparing);

    DxuiToolbar              * m_tools       = nullptr;
    const InspectorCommands  * m_commands    = nullptr;
    bool                       m_isComparing = false;
    bool                       m_isPressed   = false;   // a press on the toolbar has its release to come
};
