#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IDriveTestPane
//
//  A page of the drive test window's page host: laid out in the host's
//  rectangle, hidden when another page is visible, and walked by the keyboard.
//  Tab moves focus through the page's controls and returns false past the
//  first or last one, so the window moves on to its next part.
//
////////////////////////////////////////////////////////////////////////////////

class IDriveTestPane
{
public:
    virtual ~IDriveTestPane() = default;

    virtual void            Layout             (const RECT & content)         = 0;
    virtual void            Hide               ()                             = 0;
    virtual bool            IsShowing          () const                       = 0;
    virtual void            HandleFocusEntered (bool forward)                 = 0;
    virtual bool            HandleTabKey       (const DxuiKeyEvent & ev)      = 0;
    virtual bool            HandleKey          (const DxuiKeyEvent & ev)      = 0;
    virtual IDxuiControl  * GetFocusedControl  () const                       = 0;
    virtual void            ClearFocus         ()                             = 0;
    virtual void            FocusAtPoint       (POINT point)                  = 0;

    //  Focuses the control to start with, when the page opens.
    virtual void            FocusOnOpen        ()                             { HandleFocusEntered (true); }

    //  Applies a change requested while one of the page's controls was
    //  handling input, since the change would destroy that control inside its
    //  handler.
    virtual void            ApplyPending       ()                             = 0;

    //  Starts renaming the page's label in place, with the keyboard in the
    //  text box. False for a page that has no label to rename.
    virtual bool            BeginRename        ()                             { return false; }

    //  Moves the animations of the page's controls to `nowMs`.
    virtual void            Tick               (int64_t nowMs)                { (void) nowMs; }

    //  Whether a rename is under way or a drop-down's list is open, so Escape
    //  cancels it instead of closing the window.
    virtual bool            IsEditing          () const                       { return false; }

    //  True with something on the page that moves without input, so the page has
    //  to be painted again and again.
    virtual bool            HasMotion          () const                       { return false; }
};
