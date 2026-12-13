#pragma once

#include "Pch.h"

class IDxuiTheme;





////////////////////////////////////////////////////////////////////////////////
//
//  IMessageBoxes
//
//  A modal message box over `owner`, with the arguments of DxuiMessageBox.
//  The return value is the ID of the button pressed (IDOK, IDCANCEL, and so
//  on). In the app a DxuiMessageBox comes up; in a test the answer returns
//  at once.
//
////////////////////////////////////////////////////////////////////////////////

class IMessageBoxes
{
public:

    virtual ~IMessageBoxes () = default;

    virtual int  Show (HWND                                 owner,
                       const IDxuiTheme                   * theme,
                       const std::wstring                 & text,
                       const std::wstring                 & caption,
                       UINT                                 type,
                       const std::vector<const wchar_t *> & buttonLabels,
                       int                                  dangerButton) = 0;
};
