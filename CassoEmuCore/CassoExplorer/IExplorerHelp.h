#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/ExplorerHelpTopics.h"

class IDxuiTheme;





////////////////////////////////////////////////////////////////////////////////
//
//  IExplorerHelp
//
//  Opens a help page in the help window, which every Casso Explorer window
//  shares.
//
////////////////////////////////////////////////////////////////////////////////

class IExplorerHelp
{
public:
    virtual ~IExplorerHelp() = default;

    virtual void  ShowHelp (ExplorerHelpTopic topic, HWND owner, const IDxuiTheme * theme) = 0;
};
