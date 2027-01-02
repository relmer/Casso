#pragma once

#include "Ui/Debugger/PaneBarSlot.h"
#include "Ui/Debugger/Panes/IDebuggerPane.h"

class ToolbarLabelEntry;





////////////////////////////////////////////////////////////////////////////////
//
//  CommandModeBar
//
//  A pane's toolbar, in the breakpoints pane's style: a static "Mode:"
//  label, then the command mode as a drop-down with the mode in force, and
//  Find. The console and the trace pane each have one; the mode sets how
//  the console reads, how the memory Address box reads, and the trace
//  pane's columns.
//
////////////////////////////////////////////////////////////////////////////////

class CommandModeBar
{
public:
    using ModeChoice = std::pair<CommandMode, const wchar_t *>;

    static constexpr int  kDialectEntry = 1;

    CommandModeBar (const DebuggerPaneParts & parts, std::wstring pane, std::wstring accessibleName, std::wstring tip);
    ~CommandModeBar();

    CommandModeBar (const CommandModeBar &)             = delete;
    CommandModeBar & operator= (const CommandModeBar &) = delete;

    PaneBarSlot        & GetSlot        () { return m_bar; }
    const PaneBarSlot  & GetSlot        () const { return m_bar; }
    std::wstring         GetModeText    () const { return m_dialect->label; }

    void                 Create         () { m_bar.Create(); }
    void                 Configure      ();

    //  The modes, the one in force checked. Built again before the drop-down
    //  opens and when the mode changes, since the rows have the check they
    //  were built with.
    void                 SetMenus       ();

    //  A second label and drop-down ahead of Find, or none with no entries.
    //  setMenus is called when the rows of the first are built.
    void                 SetSecondList  (std::vector<DxuiToolbar::Entry> entries, std::function<void()> setMenus);

    //  The modes in the drop-down's order, alphabetical by label; a mode's
    //  label; the command box's prompt in a mode; and a mode's help
    //  command.
    static const std::vector<ModeChoice>  & GetModeChoices ();
    static std::wstring                     GetModeLabel   (const wchar_t * mode);
    static std::wstring                     GetPromptText  (CommandMode mode);
    static std::wstring                     GetHelpCommand (CommandMode mode);

private:
    IPaneBars                           & m_paneBars;
    IPaneCommands                       & m_paneCommands;
    const LatestSnapshot                & m_latest;
    std::wstring                          m_pane;
    std::wstring                          m_tip;
    PaneBarSlot                           m_bar;
    std::unique_ptr<ToolbarLabelEntry>    m_label;
    std::shared_ptr<DxuiCommand>          m_dialect;
    std::vector<DxuiToolbar::Entry>       m_entries;             // the first label and drop-down
    std::function<void()>                 m_setSecondMenus;
};
