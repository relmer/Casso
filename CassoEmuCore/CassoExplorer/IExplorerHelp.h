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

    //  With a section, the page opens at that heading. ReleaseNotesView::
    //  GetHeadingKey has the form of one.
    virtual void  ShowHelp (ExplorerHelpTopic topic, const std::string & section, HWND owner, const IDxuiTheme * theme) = 0;
};
