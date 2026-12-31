#pragma once

#include "Pch.h"

#include "CassoExplorer/IExplorerHelp.h"

class MarkdownPane;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerHelpWindow
//
//  A separate window beside Casso Explorer for help pages. Clicking a link to
//  another page switches the window to that page, and a web link opens in
//  the browser.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerHelpWindow : public DxuiDialogWindow
{
public:
    static std::unique_ptr<ExplorerHelpWindow>  Open (HWND owner, const IDxuiTheme * theme, ExplorerHelpTopic topic, const std::string & section);

    //  An empty section is the top of the page.
    void  ShowTopic (ExplorerHelpTopic topic, const std::string & section);

protected:
    void  OnCreate     () override;
    void  OnDialogTick () override;

private:
    static constexpr int  kWidthDip     = 720;
    static constexpr int  kHeightDip    = 640;
    static constexpr int  kMinWidthDip  = 420;
    static constexpr int  kMinHeightDip = 320;

    static std::wstring  GetTitle (ExplorerHelpTopic topic);
    void                 OpenLink (const std::string & url);

    MarkdownPane       * m_pane  = nullptr;
    ExplorerHelpTopic    m_topic = ExplorerHelpTopic::Search;
    std::string          m_section;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerHelp
//
//  The process's one help window. The first ShowHelp call opens it, and later
//  calls switch it to their page until the user closes it.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerHelp : public IExplorerHelp
{
public:
    void  ShowHelp (ExplorerHelpTopic topic, const std::string & section, HWND owner, const IDxuiTheme * theme) override;

private:
    std::unique_ptr<ExplorerHelpWindow>  m_window;
};
