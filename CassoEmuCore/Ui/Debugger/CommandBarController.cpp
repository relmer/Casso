#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Debugger/DebugProcessor.h"
#include "Ui/Debugger/CommandBarController.h"
#include "Ui/Debugger/DebuggerActions.h"
#include "Ui/Debugger/DebuggerCommands.h"
#include "Ui/Debugger/DebuggerMenuCommand.h"
#include "Ui/Debugger/DebuggerViewSnapshot.h"
#include "Ui/Debugger/RunActions.h"
#include "Ui/Debugger/SessionActions.h"
#include "Ui/Debugger/ToolbarLabelEntry.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommandBarController::CommandBarController
//
////////////////////////////////////////////////////////////////////////////////

CommandBarController::CommandBarController (ICommandBarHost & host) :
    m_host (host)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandBarController::~CommandBarController
//
////////////////////////////////////////////////////////////////////////////////

CommandBarController::~CommandBarController() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  CommandBarController::CreateEntries
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiToolbar::Entry> CommandBarController::CreateEntries()
{
    std::vector<DxuiToolbar::Entry>  entries;
    DxuiToolbar::Entry               label;
    DxuiToolbar::Entry               list;



    MakeCommands();

    entries = m_commands->BuildEntries();

    if (m_hasZ80)
    {
        label.command        = m_processorLabel->GetCommand();
        label.custom         = m_processorLabel.get();
        label.group          = kProcessorGroup;
        label.pinned         = true;
        label.horizontalOnly = true;

        list.command         = m_processorList;
        list.kind            = DxuiToolbar::Kind::DropDown;
        list.group           = kProcessorGroup;
        list.pinned          = true;
        list.isLabelFace     = true;

        entries.push_back (std::move (label));
        entries.push_back (std::move (list));
    }

    return entries;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandBarController::MakeCommands
//
//  Once, so the entries made later have the same commands, with their keys.
//
////////////////////////////////////////////////////////////////////////////////

void CommandBarController::MakeCommands()
{
    DebuggerCommands::Handlers  handlers;



    if (m_commands != nullptr)
    {
        return;
    }

    handlers.dispatch  = [this] (int id) { Run (id); };
    handlers.isEnabled = [this] (int id) { return IsEnabled (id); };
    handlers.isChecked = [this] (int id) { return id == DebuggerCommands::kTrace && m_host.GetCommandBarSnapshot() != nullptr && m_host.GetCommandBarSnapshot()->trace.isOn; };
    handlers.isDark    = [this]          { return m_host.IsDarkTheme(); };

    m_commands = std::make_unique<DebuggerCommands> (std::move (handlers));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandBarController::SyncProcessor
//
//  The entries are set again only where the list comes or goes, since that
//  closes any menu open on the bar.
//
////////////////////////////////////////////////////////////////////////////////

bool CommandBarController::SyncProcessor (DxuiToolbar & bar)
{
    const DebuggerViewSnapshot      * snapshot = m_host.GetCommandBarSnapshot();
    bool                              hasZ80   = snapshot != nullptr && snapshot->hasZ80;
    bool                              isMoved  = hasZ80 != m_hasZ80;
    std::wstring                      name;
    std::vector<DxuiPopupMenuItem>    items;



    if (hasZ80 && m_processorList == nullptr)
    {
        m_processorLabel     = std::make_unique<ToolbarLabelEntry> (L"Processor:");
        m_processorList      = std::make_shared<DxuiCommand>();
        m_processorList->id  = DebuggerCommands::kProcessor;
        m_processorList->tip = L"Choose the processor for the panes and commands";
    }

    if (isMoved)
    {
        m_hasZ80 = hasZ80;
        bar.SetEntries (CreateEntries());
    }

    if (!hasZ80)
    {
        return isMoved;
    }

    name = TextEncoding::NarrowToWide (snapshot->GetProcessorName (snapshot->processor));

    if (!isMoved && name == m_processorList->label)
    {
        return false;
    }

    for (DebugProcessor each : { DebugProcessor::M6502, DebugProcessor::Z80 })
    {
        items.push_back (DxuiPopupMenuItem::ForCommand (DebuggerMenuCommand::Make (TextEncoding::NarrowToWide (snapshot->GetProcessorName (each)), each == snapshot->processor,
                                                                                   [this, each] { m_host.RunAction (SessionActions::GetSetProcessor (each, m_host.GetMode())); })));
    }

    m_processorList->label = name;
    bar.SetDropDownItems (DebuggerCommands::kProcessor, std::move (items));
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandBarController::ApplyKeyScheme
//
////////////////////////////////////////////////////////////////////////////////

void CommandBarController::ApplyKeyScheme (DebuggerKeyScheme scheme)
{
    if (m_commands != nullptr)
    {
        m_commands->ApplyKeyScheme (scheme);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandBarController::Run
//
//  A click on the strip runs what the same key would: the key schemes'
//  actions go through the mapped-command path, and the bar's entries are
//  handled here.
//
////////////////////////////////////////////////////////////////////////////////

void CommandBarController::Run (int id)
{
    //  Pause while there is something to stop, Run otherwise.
    if (id == DebuggerCommands::kRunOrPause)
    {
        id = IsEnabled (DebuggerCommands::kPause) ? DebuggerCommands::kPause : DebuggerCommands::kRun;

        if (!IsEnabled (id))
        {
            return;
        }
    }

    if (id == DebuggerCommands::kShowNext)
    {
        m_host.ShowNextStatement();
        return;
    }

    if (id == DebuggerCommands::kTrace)
    {
        if (IsEnabled (id))
        {
            m_host.RunAction (SessionActions::GetTraceToggle (m_host.GetCommandBarSnapshot() != nullptr && m_host.GetCommandBarSnapshot()->trace.isOn, m_host.GetMode()));
        }

        return;
    }

    if (id == DebuggerCommands::kReverseContinue || id == DebuggerCommands::kGoLive)
    {
        m_host.RunAction (RunActions::GetReverse ((id == DebuggerCommands::kGoLive) ? DebugVerb::GoLive : DebugVerb::ReverseGo, m_host.GetMode()));
        return;
    }

    if (id == DebuggerCommands::kLoadFile)
    {
        m_host.LoadFileIntoMemory();
        return;
    }

    if (id == DebuggerCommands::kProcessor)
    {
        if (IsEnabled (id))
        {
            m_host.RunAction (SessionActions::GetSetProcessor (DebugProcessorText::GetOther (m_host.GetCommandBarSnapshot()->processor), m_host.GetMode()));
        }

        return;
    }

    (void) m_host.RunMappedCommand (id);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandBarController::IsEnabled
//
////////////////////////////////////////////////////////////////////////////////

bool CommandBarController::IsEnabled (int id) const
{
    const DebuggerViewSnapshot  * snapshot       = m_host.GetCommandBarSnapshot();
    bool                          isPaused       = snapshot != nullptr && snapshot->isPaused;
    bool                          hasSelectedRow = id == DebuggerCommands::kRunToCursor && isPaused && m_host.HasSelectedCodeRow();



    return IsEnabled (id, snapshot, m_host.IsReplayingHistory(), hasSelectedRow);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandBarController::IsEnabled
//
//  A running machine has no state to step through, so everything that acts
//  on a stopped one is off while it runs, and Pause is off while it is
//  already stopped. Run to Cursor needs a line to run to as well. The
//  choices that only change what the window shows stay live throughout.
//
////////////////////////////////////////////////////////////////////////////////

bool CommandBarController::IsEnabled (int id, const DebuggerViewSnapshot * snapshot, bool isReplaying, bool hasSelectedRow)
{
    bool  paused = snapshot != nullptr && snapshot->isPaused;



    //  While history recording is on, the trace is rebuilt from history, so
    //  there is nothing to turn on or off.
    if (id == DebuggerCommands::kTrace)
    {
        return snapshot == nullptr || !snapshot->history.isRecording;
    }

    if (id == DebuggerCommands::kProcessor)
    {
        return snapshot != nullptr && snapshot->hasZ80;
    }

    if (id == DebuggerCommands::kRun)
    {
        return paused;
    }

    if (id == DebuggerCommands::kRunOrPause)
    {
        return IsEnabled (DebuggerCommands::kRun, snapshot, isReplaying, hasSelectedRow) || IsEnabled (DebuggerCommands::kPause, snapshot, isReplaying, hasSelectedRow);
    }

    //  A replay runs with the machine stopped, and Pause stops it.
    if (id == DebuggerCommands::kPause)
    {
        return !paused || isReplaying;
    }

    //  A load writes memory, which BLOAD does only with the machine stopped.
    if (id == DebuggerCommands::kStepInto || id == DebuggerCommands::kStepOver ||
        id == DebuggerCommands::kStepOut  || id == DebuggerCommands::kShowNext ||
        id == DebuggerCommands::kRunFrame || id == DebuggerCommands::kLoadFile)
    {
        return paused;
    }

    if (id == DebuggerCommands::kRunToCursor)
    {
        return paused && hasSelectedRow;
    }

    //  Moving through history needs a stopped machine and a recording, and
    //  going live needs the machine to be behind live.
    if (id == DebuggerCommands::kStepBackInto || id == DebuggerCommands::kStepBackOver ||
        id == DebuggerCommands::kStepBackOut  || id == DebuggerCommands::kReverseContinue)
    {
        return paused && snapshot->history.isRecording;
    }

    if (id == DebuggerCommands::kGoLive)
    {
        return paused && snapshot->history.isBehindLive;
    }

    return true;
}
