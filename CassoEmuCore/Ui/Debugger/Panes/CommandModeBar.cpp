#include "Pch.h"

#include "Ui/Debugger/Panes/CommandModeBar.h"

#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerMenuCommand.h"
#include "Ui/Debugger/SessionActions.h"
#include "Ui/Debugger/ToolbarLabelEntry.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommandModeBar::CommandModeBar
//
////////////////////////////////////////////////////////////////////////////////

CommandModeBar::CommandModeBar (const DebuggerPaneParts & parts, std::wstring pane, std::wstring accessibleName, std::wstring tip) :
    m_paneBars     (parts.bars),
    m_paneCommands (parts.commands),
    m_latest       (parts.latest),
    m_pane         (pane),
    m_tip          (std::move (tip)),
    m_bar          (parts, std::move (pane), std::move (accessibleName))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandModeBar::~CommandModeBar
//
////////////////////////////////////////////////////////////////////////////////

CommandModeBar::~CommandModeBar() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  CommandModeBar::Configure
//
////////////////////////////////////////////////////////////////////////////////

void CommandModeBar::Configure()
{
    DxuiToolbar::Entry  label;
    DxuiToolbar::Entry  dialect;



    m_label = std::make_unique<ToolbarLabelEntry> (L"Mode:");

    label.command       = m_label->GetCommand();
    label.custom        = m_label.get();
    label.pinned        = true;

    m_dialect        = std::make_shared<DxuiCommand>();
    m_dialect->id    = kDialectEntry;
    m_dialect->label = GetModeLabel (L"AppleWin");
    m_dialect->tip   = m_tip;

    dialect.command       = m_dialect;
    dialect.kind          = DxuiToolbar::Kind::DropDown;
    dialect.pinned        = true;

    m_entries = { label, dialect };

    m_bar.Configure();
    m_bar.GetBar()->SetEntries ({ label, dialect, m_paneBars.GetFindEntry (m_pane) });
    m_bar.SetOnPress ([this] { SetMenus(); });

    SetMenus();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandModeBar::GetModeChoices
//
//  Only the order is the drop-down's; the mode a choice sets, and so the
//  name saved for it, is the same.
//
////////////////////////////////////////////////////////////////////////////////

const std::vector<CommandModeBar::ModeChoice> & CommandModeBar::GetModeChoices()
{
    static const std::vector<ModeChoice>  kChoices =
    {
        { CommandMode::AppleWin,  L"AppleWin"  },
        { CommandMode::Casso,     L"Casso"     },
        { CommandMode::GSSquared, L"GSSquared" },
        { CommandMode::Monitor,   L"Monitor"   },
        { CommandMode::WinDbg,    L"WinDbg"    },
    };



    return kChoices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandModeBar::SetMenus
//
//  A pick changes the mode and nothing more: the prompt has the new one, and
//  the console gains no MODE line the user never typed. The entry is as wide
//  as its text, so a new mode lays the strip out again.
//
////////////////////////////////////////////////////////////////////////////////

void CommandModeBar::SetMenus()
{
    const DebuggerViewSnapshot      * snapshot = m_latest.Get();
    std::vector<DxuiPopupMenuItem>    modes;
    std::wstring                      before   = m_dialect->label;



    for (const auto & [mode, label] : GetModeChoices())
    {
        CommandMode  target  = mode;
        bool         current = (snapshot != nullptr) && snapshot->mode == mode;

        if (current || (snapshot == nullptr && mode == CommandMode::AppleWin))
        {
            m_dialect->label = GetModeLabel (label);
        }

        modes.push_back (DxuiPopupMenuItem::ForCommand (DebuggerMenuCommand::Make (label, current, [this, target]
        {
            DebuggerAction  action = SessionActions::GetSetMode (target, m_latest.GetMode());



            action.quiet = true;
            m_paneCommands.RunAction (action);
        })));
    }

    m_bar.GetBar()->SetDropDownItems (kDialectEntry, std::move (modes));

    if (m_setSecondMenus)
    {
        m_setSecondMenus();
    }

    if (m_dialect->label != before)
    {
        m_bar.Place();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandModeBar::SetSecondList
//
////////////////////////////////////////////////////////////////////////////////

void CommandModeBar::SetSecondList (std::vector<DxuiToolbar::Entry> entries, std::function<void()> setMenus)
{
    std::vector<DxuiToolbar::Entry>  all = m_entries;



    all.insert    (all.end(), entries.begin(), entries.end());
    all.push_back (m_paneBars.GetFindEntry (m_pane));

    m_setSecondMenus = std::move (setMenus);

    m_bar.GetBar()->SetEntries (std::move (all));
    SetMenus();
    m_bar.Place();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandModeBar::GetModeLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CommandModeBar::GetModeLabel (const wchar_t * mode)
{
    return std::wstring (mode);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandModeBar::GetPromptText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CommandModeBar::GetPromptText (CommandMode mode)
{
    switch (mode)
    {
    case CommandMode::Monitor:   return L"Monitor>";
    case CommandMode::GSSquared: return L"GSSquared>";
    case CommandMode::WinDbg:    return L"WinDbg>";
    case CommandMode::Casso:     return L"Casso>";
    default:                     return L"AppleWin>";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandModeBar::GetHelpCommand
//
//  Monitor mode runs HELP through its slash, as it runs every AppleWin
//  command.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CommandModeBar::GetHelpCommand (CommandMode mode)
{
    switch (mode)
    {
    case CommandMode::Monitor:   return L"/HELP";
    case CommandMode::GSSquared: return L"help";
    case CommandMode::WinDbg:    return L".help";
    default:                     return L"HELP";
    }
}
