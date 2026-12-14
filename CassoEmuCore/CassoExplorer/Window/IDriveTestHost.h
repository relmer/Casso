#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IDriveTestHost
//
//  The window a DriveTestPage is drawn in: the panel its controls are
//  created in, its HWND for the dialogs it opens, its popup host for the
//  track list, its DPI scale, and its repaint.
//
////////////////////////////////////////////////////////////////////////////////

class IDriveTestHost
{
public:
    virtual ~IDriveTestHost() = default;

    virtual HWND                    GetHwnd       () const = 0;
    virtual DxuiPanel             & GetChildPanel ()       = 0;
    virtual DxuiHwndSource        * GetPopupHost  () const = 0;
    virtual const DxuiDpiScaler   & GetScaler     () const = 0;
    virtual void                    Invalidate    ()       = 0;

    //  What a text box needs to measure and paint; none for a host with no
    //  window.
    virtual IDxuiTextRenderer     * GetTextRenderer () const { return nullptr; }
    virtual const IDxuiTheme      * GetTheme        () const { return nullptr; }
};
