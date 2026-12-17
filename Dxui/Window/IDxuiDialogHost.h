#pragma once

#include "Pch.h"

class IDxuiControl;





////////////////////////////////////////////////////////////////////////////////
//
//  IDxuiDialogHost
//
//  What a DxuiDialogController calls on the window it works for: ending the
//  dialog, repainting, copying the dialog's text, and the two hooks a tabbed
//  or scrolling window overrides.
//
////////////////////////////////////////////////////////////////////////////////

class IDxuiDialogHost
{
public:
    virtual ~IDxuiDialogHost() = default;

    virtual void  EndDialog          (int result)                 = 0;
    virtual void  Invalidate         ()                           = 0;
    virtual bool  OnDialogTabSwitch  (bool backward)              = 0;
    virtual void  OnDialogKeyHandled (IDxuiControl * focused)     = 0;

    //  The dialog's title, for the text Ctrl+C copies.
    virtual std::wstring  GetDialogTitle () const = 0;

    //  Puts the dialog's text on the clipboard and flashes the window.
    virtual void  CopyDialogText (const std::wstring & text)      = 0;
};