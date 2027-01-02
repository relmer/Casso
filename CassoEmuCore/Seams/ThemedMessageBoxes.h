#pragma once

#include "Pch.h"

#include "Seams/IMessageBoxes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ThemedMessageBoxes
//
//  IMessageBoxes over DxuiMessageBox.
//
////////////////////////////////////////////////////////////////////////////////

class ThemedMessageBoxes : public IMessageBoxes
{
public:

    int  Show (HWND                                 owner,
               const IDxuiTheme                   * theme,
               const std::wstring                 & text,
               const std::wstring                 & caption,
               UINT                                 type,
               const std::vector<const wchar_t *> & buttonLabels,
               int                                  dangerButton) override
    {
        return DxuiMessageBox (owner, theme, text.c_str(), caption.c_str(), type, buttonLabels, dangerButton);
    }
};
