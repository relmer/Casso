#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Ui/Debugger/PascalLabelDialog.h"
#include "Ui/Debugger/Cc65NoticeInfobar.h"
#include "Ui/Debugger/IDebuggerWalkthroughPrefs.h"
#include "Ui/Debugger/RunActions.h"
#include "Ui/Debugger/SessionActions.h"
#include "Ui/Debugger/SymbolActions.h"
#include "Core/UnicodeSymbols.h"
#include "Debugger/SymbolTable.h"
#include "Debugger/Source/SourcePathList.h"
#include "Ui/Debugger/DebuggerThemes.h"
#include "Ui/Debugger/DebuggerMenuCommand.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerWindow.h"
#include "Ui/Debugger/DebuggerFilePicker.h"
#include "Ui/Debugger/Panes/BasicProgramController.h"
#include "resource.h"
#include "Ui/Debugger/BreakpointBarCommands.h"
#include "Ui/Debugger/ToolbarLabelEntry.h"
#include "Ui/Debugger/ToolbarCheckEntry.h"
#include "Ui/Debugger/DebuggerCommands.h"
#include "Ui/Debugger/Panes/BreakpointsPane.h"
#include "Ui/Debugger/Panes/DisassemblyViews.h"
#include "Ui/Debugger/Panes/MemoryPane.h"
#include "Ui/Debugger/Panes/SourceDocumentPanes.h"
#include "Ui/Debugger/Panes/ToolPanes.h"
#include "Ui/Debugger/Panes/TracePaneController.h"
#include "Ui/Debugger/TraceColumnsDialog.h"
#include "Ui/Debugger/ViewMenuRows.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::Detach
//
//  Closes the debugger and leaves the machine running untouched: the host
//  takes the debugger's CPU hook off and resumes a stopped machine, and
//  keeps the breakpoints for when the debugger is opened again.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::Detach()
{
    HWND  hwnd = GetHwnd();



    if (m_host != nullptr)
    {
        m_host->DetachDebugger();
    }

    if (hwnd != nullptr)
    {
        PostMessageW (hwnd, WM_CLOSE, 0, 0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ConfigureMenuBar
//
//  The window's menu bar, under the caption as Visual Studio's is. Its rows
//  are built by SetWindowMenus, which the command bar's setup calls.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ConfigureMenuBar()
{
    m_menuBar->SetPopupHost              (GetPopupHost());
    m_menuBar->SetTextRendererForMeasure (GetTextRenderer());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::MakeKeyedMenuCommand
//
//  A menu row for a command the key schemes and the command bar share: it
//  shows the key the scheme in force gives it, and runs and dims as the
//  command bar's entry does.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<DxuiCommand> DebuggerWindow::MakeKeyedMenuCommand (int id, const std::wstring & label)
{
    std::shared_ptr<DxuiCommand>  command = std::make_shared<DxuiCommand>();



    command->id          = id;
    command->label       = label;
    command->accelerator = DebuggerKeySchemes::GetMap (m_keyScheme).GetChordText ((id == DebuggerCommands::kShowNext)  ? (int) DebuggerKeySchemes::Action::ShowNextStatement
                                                                                : (id == DebuggerCommands::kProcessor) ? (int) DebuggerKeySchemes::Action::SwitchProcessor
                                                                                                                       : id);
    command->dispatch    = [this, id] { RunCommandBarEntry (id); };
    command->isEnabled   = [this, id] { return IsCommandBarEntryEnabled (id); };

    return command;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::MakeEditMenuCommand
//
//  A row of the Edit menu, acting on the control with the focus as its own
//  context menu does, and dimmed when that control has nothing to act on.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<DxuiCommand> DebuggerWindow::MakeEditMenuCommand (DxuiStandardCommand command, const std::wstring & label, const std::wstring & accelerator)
{
    std::shared_ptr<DxuiCommand>  row = std::make_shared<DxuiCommand>();



    row->label       = label;
    row->accelerator = accelerator;

    row->dispatch = [this, command]
    {
        IDxuiControl  * focused = GetFocused();



        if (focused != nullptr)
        {
            (void) DxuiCommandRouter::Invoke (focused, command);
            Invalidate();
        }
    };

    row->isEnabled = [this, command]
    {
        IDxuiControl  * focused = GetFocused();
        bool            enabled = false;



        return focused != nullptr && DxuiCommandRouter::Query (focused, command, enabled) && enabled;
    };

    return row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::SetWindowMenus
//
//  File, Edit, Machine, View, Debug and Tools. View has a row for every
//  debug window, the machine's device panels and the layout reset, and
//  Tools the key schemes. What a pane's colors mean is behind the info button on the
//  pane's toolbar, so there is no Help menu. Rebuilt whenever what they list
//  changes, since the rows carry the state they were built with; a menu that
//  is open keeps its rows until it closes.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::SetWindowMenus()
{
    std::vector<DxuiPopupMenuItem>               file;
    std::vector<DxuiPopupMenuItem>               edit;
    std::vector<DxuiPopupMenuItem>               machine;
    std::vector<DxuiPopupMenuItem>               view;
    std::vector<DxuiPopupMenuItem>               debug;
    std::vector<DxuiPopupMenuItem>               tools;
    std::vector<DxuiPopupMenuItem>               schemes;
    std::vector<DxuiPopupMenuItem>               stepUnits;
    std::vector<DxuiPopupMenuItem>               themes;
    std::vector<DxuiPopupMenuItem>               help;
    std::vector<DxuiPopupMenuItem>               walkthroughs;
    std::shared_ptr<DxuiCommand>                 row;
    auto  add = [this] (std::vector<DxuiPopupMenuItem> & menu, std::shared_ptr<DxuiCommand> command)
    {
        m_menuCommands.push_back (command);
        menu.push_back (DxuiPopupMenuItem::ForCommand (std::move (command)));
    };
    auto  emulator = [this] (const std::wstring & label, int commandId)
    {
        return DebuggerMenuCommand::Make (label, [this, commandId]
        {
            if (m_host != nullptr)
            {
                m_host->RunEmulatorCommand (commandId);
            }
        });
    };



    m_menuCommands.clear();

    //  File: what the window reads and writes.
    add (file, DebuggerMenuCommand::Make (L"Open source file...", [this] { OpenSourceFile(); }));
    add (file, DebuggerMenuCommand::Make (s_kpszOpenSymbolsLabel, [this] { m_sources->OpenSymbolFile(); }));
    AddUnloadSymbolsRow (file);
    file.push_back (DxuiPopupMenuItem::ForSeparator());
    add (file, DebuggerMenuCommand::Make (L"Load breakpoints...", [this] { m_breakpointsPane->Import(); }));
    row            = DebuggerMenuCommand::Make (L"Save breakpoints...", [this] { m_breakpointsPane->Export(); });
    row->isEnabled = [this] { return m_breakpointsPane->IsBarEntryEnabled (BreakpointBarCommands::kExport); };
    add (file, row);
    row            = DebuggerMenuCommand::Make (L"Save trace...", [this] { m_tracePane->Save(); });
    row->isEnabled = [this] { return m_tracePane->IsSaveEnabled(); };
    add (file, row);
    file.push_back (DxuiPopupMenuItem::ForSeparator());
    row            = DebuggerMenuCommand::Make (L"Load file into memory...", [this] { LoadFileIntoMemory(); });
    row->isEnabled = [this] { return IsCommandBarEntryEnabled (DebuggerCommands::kLoadFile); };
    add (file, row);
    add (file, DebuggerMenuCommand::Make (L"Save memory to file...", [this] { SaveMemoryToFile(); }));
    add (file, DebuggerMenuCommand::Make (L"Load BASIC program...", [this] { m_basicProgram->LoadPicked(); }));
    add (file, DebuggerMenuCommand::Make (L"Save BASIC program...", [this] { m_basicProgram->Save(); }));
    add (file, DebuggerMenuCommand::Make (L"Clear BASIC program...", [this] { m_basicProgram->Clear(); }));
    file.push_back (DxuiPopupMenuItem::ForSeparator());
    add (file, DebuggerMenuCommand::Make (L"Open project...", [this] { OpenProject(); }));
    add (file, DebuggerMenuCommand::Make (s_kpszSaveProjectLabel, [this] { SaveProjectAs(); }));
    add (file, DebuggerMenuCommand::Make (L"Project settings...", [this] { EditProjectSettings(); }));

    if (!m_projects.levels.empty())
    {
        row = DebuggerMenuCommand::Make (L"Debug projects", [] {});
        m_menuCommands.push_back (row);
        file.push_back (DxuiPopupMenuItem::ForSubmenu (row, MakeProjectMenuRows()));
    }

    file.push_back (DxuiPopupMenuItem::ForSeparator());
    add (file, DebuggerMenuCommand::Make (L"Close", [this] { PostMessageW (GetHwnd(), WM_CLOSE, 0, 0); }));

    //  Edit: the focused control's own commands, then find in the console.
    add (edit, MakeEditMenuCommand (DxuiStandardCommand::Copy,      L"Copy",       L"Ctrl+C"));
    add (edit, MakeEditMenuCommand (DxuiStandardCommand::SelectAll, L"Select all", L"Ctrl+A"));
    edit.push_back (DxuiPopupMenuItem::ForSeparator());
    add (edit, MakeKeyedMenuCommand ((int) DebuggerKeySchemes::Action::Find,         L"Find"));
    add (edit, MakeKeyedMenuCommand ((int) DebuggerKeySchemes::Action::FindNext,     L"Find next"));
    add (edit, MakeKeyedMenuCommand ((int) DebuggerKeySchemes::Action::FindPrevious, L"Find previous"));

    //  View: every debug window, the shown ones checked.
    view = ViewMenuRows::Build (m_panes, m_latest.Get(),
                                [this] (const std::wstring & pane)
                                {
                                    std::optional<DebuggerKeySchemes::Action>  action = DebuggerKeySchemes::GetActionOfPane (pane);

                                    return action.has_value() ? DebuggerKeySchemes::GetMap (m_keyScheme).GetChordText ((int) *action) : std::wstring();
                                },
                                [this] (const std::wstring & pane) { ShowPane (pane); },
                                [this] (const std::wstring & pane) { return IsPaneShown (pane); },
                                m_menuCommands);

    //  View ends with the arrangement put back as it first was.
    view.push_back (DxuiPopupMenuItem::ForSeparator());
    add (view, DebuggerMenuCommand::Make (L"Reset window layout", [this] { ResetPaneLayout(); }));

    //  Debug: running and stopping, the steps and how they step. The
    //  machine's own restarts are in Machine.
    add (debug, MakeKeyedMenuCommand (DebuggerCommands::kRun,   L"Run"));
    add (debug, MakeKeyedMenuCommand (DebuggerCommands::kPause, L"Break"));
    add (debug, DebuggerMenuCommand::Make (L"Detach", [this] { Detach(); }));
    debug.push_back (DxuiPopupMenuItem::ForSeparator());
    add (debug, MakeKeyedMenuCommand (DebuggerCommands::kStepInto,    L"Step into"));
    add (debug, MakeKeyedMenuCommand (DebuggerCommands::kStepOver,    L"Step over"));
    add (debug, MakeKeyedMenuCommand (DebuggerCommands::kStepOut,     L"Step out"));
    add (debug, MakeKeyedMenuCommand (DebuggerCommands::kRunToCursor, L"Run to cursor"));
    add (debug, MakeKeyedMenuCommand (DebuggerCommands::kRunFrame,    L"Run one frame"));

    row = DebuggerMenuCommand::Make (L"Show beam on screen", [this]
    {
        if (m_host != nullptr)
        {
            m_host->SetBeamOverlayOn (!m_host->IsBeamOverlayOn());
        }
    });
    row->isChecked = [this] { return m_host != nullptr && m_host->IsBeamOverlayOn(); };
    add (debug, row);

    add (debug, MakeKeyedMenuCommand (DebuggerCommands::kShowNext,    L"Show next statement"));
    debug.push_back (DxuiPopupMenuItem::ForSeparator());
    add (debug, MakeKeyedMenuCommand (DebuggerCommands::kStepBackInto,    L"Step back into"));
    add (debug, MakeKeyedMenuCommand (DebuggerCommands::kStepBackOver,    L"Step back over"));
    add (debug, MakeKeyedMenuCommand (DebuggerCommands::kStepBackOut,     L"Step back out"));
    add (debug, MakeKeyedMenuCommand (DebuggerCommands::kReverseContinue, L"Reverse continue"));
    add (debug, MakeKeyedMenuCommand (DebuggerCommands::kGoLive,          L"Go live"));
    debug.push_back (DxuiPopupMenuItem::ForSeparator());

    for (StepUnit unit : { StepUnit::Instruction, StepUnit::PCode, StepUnit::SourceLine })
    {
        row            = DebuggerMenuCommand::Make (DebuggerStatusText::GetStepUnitName (unit), [this, unit] { StepBy (RunActions::GetStepBy (m_latest.Get(), unit)); });
        row->isEnabled = [this, unit] { return RunActions::CanStepBy (m_latest.Get(), unit); };
        row->isChecked = [this, unit] { return m_latest.Get() != nullptr && m_latest.Get()->GetStepUnit() == unit; };
        add (stepUnits, row);
    }

    row = DebuggerMenuCommand::Make (L"Step by", [] {});
    m_menuCommands.push_back (row);
    debug.push_back (DxuiPopupMenuItem::ForSubmenu (row, std::move (stepUnits)));

    row            = MakeKeyedMenuCommand (DebuggerCommands::kTrace, L"Trace");
    row->isChecked = [this] { return m_latest.Get() != nullptr && m_latest.Get()->trace.isOn; };
    add (debug, row);
    add (debug, DebuggerMenuCommand::Make (L"Step filters", [this] { ShowPane (DebuggerLayout::kStepFilters); }));

    if (m_latest.Get() != nullptr && m_latest.Get()->hasZ80)
    {
        std::string  other = m_latest.Get()->GetProcessorName (DebugProcessorText::GetOther (m_latest.Get()->processor));

        debug.push_back (DxuiPopupMenuItem::ForSeparator());
        add (debug, MakeKeyedMenuCommand (DebuggerCommands::kProcessor, L"Switch to " + TextEncoding::NarrowToWide (other)));
    }

    //  Machine: the machine's own restarts. The main window's Restart under
    //  debugger is not here: with the debugger open, it is Power cycle.
    row              = emulator (L"Reset", IDM_MACHINE_RESET);
    row->accelerator = DebuggerKeySchemes::GetMap (m_keyScheme).GetChordText ((int) DebuggerKeySchemes::Action::Reset);
    add (machine, row);

    add (machine, emulator (L"Power cycle", IDM_MACHINE_POWERCYCLE));

    row              = emulator (L"Reboot", IDM_MACHINE_REBOOT);
    row->accelerator = DebuggerKeySchemes::GetMap (m_keyScheme).GetChordText ((int) DebuggerKeySchemes::Action::Reboot);
    add (machine, row);

    //  Tools: which editor's keys the window takes.
    for (DebuggerKeyScheme scheme : { DebuggerKeyScheme::VisualStudio, DebuggerKeyScheme::AppleWin, DebuggerKeyScheme::GSSquared })
    {
        //  Applying the scheme rebuilds these rows, this one among them, so
        //  it is the last thing the row does.
        add (schemes, DebuggerMenuCommand::Make (DebuggerKeySchemes::GetMap (scheme).GetName(), scheme == m_keyScheme, [this, scheme]
        {
            if (m_host != nullptr)
            {
                m_host->SetDebuggerKeyScheme (DebuggerKeySchemes::GetName (scheme));
            }

            ApplyKeyScheme (scheme);
        }));
    }

    row = DebuggerMenuCommand::Make (L"Keyboard scheme", [] {});
    m_menuCommands.push_back (row);
    tools.push_back (DxuiPopupMenuItem::ForSubmenu (row, std::move (schemes)));

    //  Tools: the window's own colors, or Casso's.
    for (const DebuggerThemes::Choice & choice : DebuggerThemes::GetChoices())
    {
        std::string  name    = choice.name;
        bool         current = DebuggerThemes::IsKnown (m_themeName) ? name == m_themeName : name.empty();

        //  Applying the theme rebuilds these rows, so it is the last thing
        //  the row does. A choice ends the preview without undoing it.
        row = DebuggerMenuCommand::Make (choice.label, current, [this, name]
        {
            m_themeBeforePreview.reset();
            UnpinMenuFont();

            if (m_host != nullptr)
            {
                m_host->SetDebuggerTheme (name);
            }

            ApplyTheme (name);
        });

        row->preview = [this, name] { PreviewTheme (name); };
        add (themes, row);
    }

    row = DebuggerMenuCommand::Make (L"Theme", [] {});
    m_menuCommands.push_back (row);
    tools.push_back (DxuiPopupMenuItem::ForSubmenu (row, std::move (themes)));

    //  Tools: the settings that have no place in a menu of their own.
    tools.push_back (DxuiPopupMenuItem::ForSeparator());
    add (tools, DebuggerMenuCommand::Make (L"Options...", [this] { OpenOptions(); }));

    //  Help: every walkthrough, each from its first step, the intro set off
    //  from the topics. A walkthrough opens only while the machine is paused,
    //  so choosing one pauses it (FR-434).
    for (const DebuggerWalkthroughTopics::Topic & topic : DebuggerWalkthroughTopics::GetTopics())
    {
        DebuggerTopic  id = topic.id;

        add (walkthroughs, DebuggerMenuCommand::Make (topic.menuLabel, [this, id] { RequestWalkthrough (id); }));

        if (id == DebuggerTopic::General)
        {
            walkthroughs.push_back (DxuiPopupMenuItem::ForSeparator());
        }
    }

    row = DebuggerMenuCommand::Make (L"Walkthroughs", [] {});
    m_menuCommands.push_back (row);
    help.push_back (DxuiPopupMenuItem::ForSubmenu (row, std::move (walkthroughs)));

    m_menuBarItems =
    {
        { L"&File",    0, std::move (file)    },
        { L"&Edit",    0, std::move (edit)    },
        { L"&Machine", 0, std::move (machine) },
        { L"&View",    0, std::move (view)    },
        { L"&Debug",   0, std::move (debug)   },
        { L"&Tools",   0, std::move (tools)   },
        { L"&Help",    0, std::move (help)    },
    };

    if (m_menuBar != nullptr && !m_menuBar->IsOpen())
    {
        m_menuBar->SetItems (m_menuBarItems);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::AddUnloadSymbolsRow
//
//  File's Unload symbol or debug file: a row for each file loaded, which
//  clears its table as SYM<table> CLEAR does, or for the debug file unloads
//  it and its symbols as SRC CLEAR does; disabled with none loaded.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::AddUnloadSymbolsRow (std::vector<DxuiPopupMenuItem> & file)
{
    std::vector<DxuiPopupMenuItem>  files;
    std::shared_ptr<DxuiCommand>    row;
    std::wstring                    debugFile;



    if (m_latest.Get() != nullptr && m_latest.Get()->source.has_value())
    {
        debugFile = std::filesystem::path (m_latest.Get()->source->debugFilePath).filename().wstring();
    }

    for (const DebuggerViewSnapshot::SymbolTableRow & table : GetLoadedSymbolTables())
    {
        bool  isDebugFile = !debugFile.empty() && table.processor == DebugProcessor::M6502 && std::filesystem::path (TextEncoding::NarrowToWide (table.origins.back())).filename().wstring() == debugFile;

        row = DebuggerMenuCommand::Make (TextEncoding::NarrowToWide (table.origins.back()), [this, name = table.name, processor = table.processor, isDebugFile]
        {
            RunAction (isDebugFile ? SymbolActions::GetUnloadDebugFile (GetMode()) : SymbolActions::GetClearSymbols (SymbolTable::ToUpper (name), GetMode(), processor));
        });

        m_menuCommands.push_back (row);
        files.push_back (DxuiPopupMenuItem::ForCommand (row));
    }

    row = DebuggerMenuCommand::Make (L"Unload symbol or debug file", [] {});
    m_menuCommands.push_back (row);

    if (files.empty())
    {
        row->isEnabled = [] { return false; };
        file.push_back (DxuiPopupMenuItem::ForCommand (row));
        return;
    }

    file.push_back (DxuiPopupMenuItem::ForSubmenu (row, std::move (files)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetLoadedSymbolTables
//
//  Both processors' user symbol tables loaded from a file. A load replaces its table, so
//  each has one file, its last origin.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DebuggerViewSnapshot::SymbolTableRow> DebuggerWindow::GetLoadedSymbolTables() const
{
    std::vector<DebuggerViewSnapshot::SymbolTableRow>  loaded;



    for (DebugProcessor processor : { DebugProcessor::M6502, DebugProcessor::Z80 })
    {
        if (m_latest.Get() == nullptr || m_latest.Get()->GetSymbols (processor) == nullptr)
        {
            continue;
        }

        for (const DebuggerViewSnapshot::SymbolTableRow & table : m_latest.Get()->GetSymbols (processor)->tables)
        {
            if (SymbolsPane::IsUserTable (table.id) && !table.origins.empty())
            {
                loaded.push_back (table);
            }
        }
    }

    return loaded;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::OpenOptions
//
//  Tools > Options: reverse execution's settings, the disassembly views'
//  options and whether the cc65 notice shows, all saved by the host. The views are redrawn with the options
//  chosen, as a toolbar check box redraws them.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::OpenOptions()
{
    DebuggerOptions                 current;
    std::optional<DebuggerOptions>  chosen;
    ICc65NoticePrefs              * noticePrefs = nullptr;
    IDebuggerWalkthroughPrefs     * tourPrefs   = nullptr;
    int                             view        = 0;



    if (m_host == nullptr)
    {
        return;
    }

    noticePrefs = m_host->GetCc65NoticePrefs();
    tourPrefs   = m_host->GetWalkthroughPrefs();

    current.reverse     = m_host->GetReverseOptions();
    current.disassembly = m_code->GetOptions();

    if (noticePrefs != nullptr)
    {
        current.isCc65NoticeShown = !noticePrefs->IsCc65NoticeHidden();
    }

    if (tourPrefs != nullptr)
    {
        current.autoWalkthroughs = tourPrefs->IsAutoWalkthroughs();
    }

    chosen = DebuggerOptionsSheet::Ask (GetHwnd(), m_look.GetTheme(), current, (m_latest.Get() != nullptr) ? m_latest.Get()->history : HistoryStatus());

    if (!chosen.has_value())
    {
        return;
    }

    m_host->SetReverseOptions (chosen->reverse);

    if (noticePrefs != nullptr)
    {
        Cc65NoticeInfobar::SetNoticeShown (*noticePrefs, chosen->isCc65NoticeShown);
    }

    if (tourPrefs != nullptr)
    {
        tourPrefs->SetAutoWalkthroughs (chosen->autoWalkthroughs);
    }

    if (chosen->resetWalkthroughs)
    {
        m_walkthroughs->ResetTopics();
    }

    m_code->SetOptions (chosen->disassembly);
    m_host->SetDebuggerDisassemblyOptions (m_code->GetOptions().ToText());

    for (view = 0; view < DebuggerViewState::kMaxCodeViews && m_latest.Get() != nullptr; view++)
    {
        ApplyCodeView (view);
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::PreviewTheme
//
//  The theme under the Theme menu's highlight, in force until the menu
//  closes. The first preview of an opening keeps the theme to go back to.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::PreviewTheme (const std::string & name)
{
    if (!m_themeBeforePreview.has_value())
    {
        m_themeBeforePreview = m_themeName;
        m_menuTypography     = GetTypography();
    }

    PinMenuFont();

    if (name != m_themeName)
    {
        ApplyTheme (name);
    }

    if (GetPopupHost() != nullptr)
    {
        GetPopupHost()->MarkPopupsDirty();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::PinMenuFont
//
//  The menus open when the preview began, and those opened during it, are
//  measured and drawn in a copy of the typography the menus opened with, so
//  the preview's face doesn't change the menus' text.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::PinMenuFont()
{
    if (GetPopupHost() != nullptr && !m_isMenuFontPinned)
    {
        GetPopupHost()->PinPopupTypography (&m_menuTypography);
        m_isMenuFontPinned = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::UnpinMenuFont
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::UnpinMenuFont()
{
    if (GetPopupHost() != nullptr && m_isMenuFontPinned)
    {
        GetPopupHost()->PinPopupTypography (nullptr);
    }

    m_isMenuFontPinned = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::EndThemePreview
//
//  Once the menu bar has closed, a preview no row was chosen for gives way
//  to the theme that was in force when the menu opened.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::EndThemePreview()
{
    std::string  restore;



    if (!m_themeBeforePreview.has_value() || (m_menuBar != nullptr && m_menuBar->IsOpen()))
    {
        return;
    }

    UnpinMenuFont();
    restore = *m_themeBeforePreview;
    m_themeBeforePreview.reset();

    if (restore != m_themeName)
    {
        ApplyTheme (restore);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RouteMenuBarMouse
//
//  The strip takes the pointer over itself, and the bar takes it everywhere
//  while one of its menus is open. A press builds the rows afresh before a
//  menu opens, so they are current, and a press off the strip clears a
//  title's keyboard focus.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::RouteMenuBarMouse (const DxuiMouseEvent & ev)
{
    RECT  strip   = m_menuBar->GetBounds();
    bool  over    = m_menuBar->IsVisible() && DxuiDockSite::Contains (strip, ev.positionDip);
    bool  open    = m_menuBar->IsOpen();
    bool  handled = false;



    if (!over && !open)
    {
        //  A press anywhere else moves the keyboard off a focused title.
        if (ev.kind == DxuiMouseEventKind::Down && m_menuBar->HasFocus())
        {
            m_menuBar->ClearFocus();
            Invalidate();
        }

        m_menuBar->ClearHover();
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Down && !open)
    {
        GetRoutedTooltip().HideImmediate();
        SetWindowMenus();
    }

    handled = m_menuBar->OnMouse (ev);
    EndThemePreview();
    Invalidate();

    return handled || over;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RouteMenuBarKey
//
//  While a menu is open, or a menu title has the focus, the bar takes every
//  key; otherwise Alt with a letter opens the menu that letter marks, with
//  its rows built afresh. Ctrl+Tab on a toolbar moves to the next toolbar.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::RouteMenuBarKey (const DxuiKeyEvent & ev, bool & handled)
{
    bool                  owns = m_menuBar->IsOpen() || m_menuBar->HasFocus();
    const DxuiToolbar   * bar  = dynamic_cast<const DxuiToolbar *> (GetFocused());



    //  Every press starts or ends a tap of Alt; OnWindowKeyUp handles the release.
    (void) m_menuBar->TrackAltTap (ev.kind, ev.vk);

    if (owns)
    {
        handled = (ev.kind != DxuiKeyEventKind::Down) || RouteFocusedMenuKey (ev);
        EndThemePreview();
        Invalidate();
        return true;
    }

    if (ev.kind == DxuiKeyEventKind::Down && ev.vk == VK_TAB && ev.ctrl && !ev.alt && bar != nullptr && bar->HasKeyboardStops() && !bar->OwnsKeyboard())
    {
        handled = StepToolbarFocus (!ev.shift);
        Invalidate();
        return true;
    }

    if (ev.kind != DxuiKeyEventKind::Down || !ev.alt || ev.ctrl || ev.vk < 'A' || ev.vk > 'Z')
    {
        return false;
    }

    SetWindowMenus();

    handled = m_menuBar->HandleAltKey ((wchar_t) ev.vk);

    if (handled)
    {
        Invalidate();
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RouteFocusedMenuKey
//
//  A key while a menu is open or a menu title has the focus. Escape or F10
//  closes an open menu, and its title has the focus; on a title, they
//  return the focus to the window. Left and Right move between the titles,
//  Down, Enter or Space opens the focused title's menu, and Ctrl+Tab moves
//  to the first toolbar, or Ctrl+Shift+Tab to the last.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::RouteFocusedMenuKey (const DxuiKeyEvent & ev)
{
    int   open    = m_menuBar->OpenIndex();
    int   at      = m_menuBar->GetFocusedMenu();
    int   count   = m_menuBar->GetMenuCount();
    bool  handled = true;



    if (ev.vk == VK_TAB && ev.ctrl && !ev.alt)
    {
        m_menuBar->Close();
        m_menuBar->ClearFocus();
        return StepToolbarFocus (!ev.shift);
    }

    if (open >= 0)
    {
        handled = m_menuBar->OnKey (ev);

        if (m_menuBar->IsOpen())
        {
            m_menuBar->SetFocusedMenu (m_menuBar->OpenIndex());
        }
        else if (ev.vk == VK_ESCAPE || ev.vk == VK_F10)
        {
            m_menuBar->SetFocusedMenu (open);
        }
        else
        {
            m_menuBar->ClearFocus();
        }

        return handled;
    }

    switch (ev.vk)
    {
    case VK_ESCAPE:
    case VK_F10:
        m_menuBar->ClearFocus();
        break;

    case VK_LEFT:
    case VK_RIGHT:
        if (count > 0)
        {
            m_menuBar->SetFocusedMenu ((at + ((ev.vk == VK_RIGHT) ? 1 : count - 1)) % count);
        }

        break;

    case VK_DOWN:
    case VK_RETURN:
    case VK_SPACE:
        SetWindowMenus();
        m_menuBar->Open (at, true);
        m_menuBar->SetFocusedMenu (at);
        break;

    default:
        if (ev.vk >= 'A' && ev.vk <= 'Z' && !ev.ctrl)
        {
            SetWindowMenus();
            (void) m_menuBar->HandleAltKey ((wchar_t) ev.vk);
        }

        break;
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::StepToolbarFocus
//
//  Ctrl+Tab from the menu bar or a toolbar: the next toolbar in reading
//  order, top to bottom and then left to right, or the previous one for
//  Ctrl+Shift+Tab. Past either end the focus goes back to the menu bar's
//  first title.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::StepToolbarFocus (bool forward)
{
    std::vector<DxuiToolbar *>  bars;
    DxuiToolbar               * from  = m_menuBar->HasFocus() ? nullptr : dynamic_cast<DxuiToolbar *> (GetFocused());
    auto                        at    = bars.end();
    int                         index = 0;



    m_focusMgr.Rebuild();

    for (size_t i = 0; i < m_focusMgr.GetTabOrderCount(); i++)
    {
        DxuiToolbar  * bar = dynamic_cast<DxuiToolbar *> (m_focusMgr.GetTabOrderAt (i));

        if (bar != nullptr && bar->HasKeyboardStops() && std::ranges::find (bars, bar) == bars.end())
        {
            bars.push_back (bar);
        }
    }

    std::ranges::stable_sort (bars, [] (const DxuiToolbar * lhs, const DxuiToolbar * rhs)
    {
        RECT  a = lhs->GetBounds();
        RECT  b = rhs->GetBounds();

        return (a.top != b.top) ? a.top < b.top : a.left < b.left;
    });

    at    = std::ranges::find (bars, from);
    index = (from == nullptr || at == bars.end()) ? (forward ? 0 : (int) bars.size() - 1)
                                                  : (int) (at - bars.begin()) + (forward ? 1 : -1);

    if (index < 0 || index >= (int) bars.size())
    {
        if (from != nullptr)
        {
            from->SetFocusIndex (-1);
        }

        SetWindowMenus();
        m_menuBar->SetFocusedMenu (0);
        return true;
    }

    m_menuBar->ClearFocus();
    m_focusMgr.SetFocused (bars[(size_t) index]);
    bars[(size_t) index]->OnFocusEntered (true);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::OnWindowKeyUp
//
//  The release that ends a tap of Alt toggles the menu bar's access-key
//  underlines. Claiming it keeps it from DefWindowProc, which would enter
//  the window menu's modal loop. Every other release goes on as before.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DebuggerWindow::OnWindowKeyUp (WPARAM vk, LPARAM lParam)
{
    DxuiMessageResult  result = DxuiMessageResult::NotHandled;



    UNREFERENCED_PARAMETER (lParam);

    if (m_menuBar != nullptr && m_menuBar->TrackAltTap (DxuiKeyEventKind::Up, vk))
    {
        //  A tap of Alt puts the focus on the first menu title, as in
        //  Windows, and a second tap moves it back to the window.
        if (m_menuBar->HasFocus())
        {
            m_menuBar->ClearFocus();
        }
        else if (!m_menuBar->IsOpen())
        {
            SetWindowMenus();
            m_menuBar->SetFocusedMenu (0);
        }

        Invalidate();
        result = DxuiMessageResult::Handled;
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ResetPaneLayout
//
//  Puts every pane back where the window first had it, opens and closes the
//  panes to match, returns the columns to fitting their text, and saves that.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ResetPaneLayout()
{
    DxuiPaneLayout  layout  = DebuggerLayout::MakeDefault (GetOrientation());
    std::wstring    focused = GetPaneOfFocus();



    layout.PlaceOnMonitors (GetMonitors());
    ResetOpenPanes();
    m_dockSite->SetPaneLayout (layout);
    m_floating->MarkSyncNeeded();
    m_dockSite->Relayout();
    SaveLayout();

    m_columnWidths.clear();

    for (DxuiListView * list : GetLists())
    {
        if (!HasOwnColumnWidths (list))
        {
            for (size_t c = 0; c < list->GetColumnCount(); c++)
            {
                list->SetColumnOverrideWidthPx (c, -1);
            }

            list->ResetAutoFit();
        }
    }

    SaveColumnWidths();

    //  The command bar and the history timeline go back to their default
    //  places too: the top band under the menu bar, the bar at its start
    //  and the timeline after it.
    m_barHost.ResetDock      (DebuggerLayout::GetCommandBarDock (L""));
    m_timelineHost.ResetDock (DebuggerLayout::GetTimelineDock   (L""));
    LayoutWidgets();

    //  The focus doesn't stay on a pane the reset closed.
    if (DebuggerLayout::StartsClosed (focused))
    {
        FocusPane (DebuggerLayout::kCode);
    }

    SetWindowMenus();
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ResetOpenPanes
//
//  Opens the panes a new window has open, and closes the ones that start
//  closed. The machine closes a device panel or an extra memory or disassembly
//  view, so its pane goes at the next snapshot. A log or the heat map's ranges
//  are only hidden, and their settings are not changed.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ResetOpenPanes()
{
    DebuggerAction  close;
    std::string     panel;



    m_closedPanes.clear();
    m_basicOpened.clear();

    for (const std::unique_ptr<IDebuggerPane> & each : m_panes)
    {
        const std::wstring  & pane = each->GetId();

        if (!DebuggerLayout::StartsClosed (pane) || !IsPaneShown (pane))
        {
            continue;
        }

        if (each->IsFixed())
        {
            m_closedPanes.insert (pane);
        }
        else if (DebuggerLayout::TryGetDiagnosticsId (pane, panel))
        {
            //  The user did not type this, so it has no console line.
            close       = SessionActions::GetPanel (panel, false, GetMode());
            close.quiet = true;
            RunAction (close);
        }
        else
        {
            (void) each->RequestClose();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::OpenSourceFile
//
//  A source file the user picks, opened as a dropped source is: matched
//  against the loaded debug file's records, or shown on its own.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::OpenSourceFile()
{
    HRESULT                hr     = S_OK;
    FileDialogSpec         spec;
    std::filesystem::path  chosen;
    bool                   picked = false;



    BAIL_OUT_IF (m_host == nullptr, S_OK);

    spec.filters = { { L"Source files", L"*.s;*.asm;*.a65;*.inc;*.a;*.src;*.mac;*.65s;*.s65" }, { L"All files", L"*.*" } };

    hr = DebuggerFilePicker::PickToOpen (m_host, GetHwnd(), "source", spec, chosen, picked);
    CHR (hr);

    BAIL_OUT_IF (!picked, S_OK);

    m_sources->OpenSourcePath (chosen.wstring());

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::LoadFileIntoMemory
//
//  BLOAD of a file the user picks, in the format, at the address and for the
//  length typed in the dialog after the picker, run directly. The dialog
//  opens with the fields typed last.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::LoadFileIntoMemory()
{
    HRESULT                                  hr     = S_OK;
    FileDialogSpec                           spec;
    std::filesystem::path                    chosen;
    bool                                     picked = false;
    std::optional<MemoryFileDialog::Fields>  fields;
    DebuggerAction                           action;
    std::wstring                             error;



    BAIL_OUT_IF (m_host == nullptr || !IsCommandBarEntryEnabled (DebuggerCommands::kLoadFile), S_OK);

    spec.filters = { { L"Binary and hex files", L"*.bin;*.b;*.obj;*.hex;*.ihx;*.s19;*.srec;*.as" }, { L"All files", L"*.*" } };

    hr = DebuggerFilePicker::PickToOpen (m_host, GetHwnd(), "load", spec, chosen, picked);
    CHR (hr);

    BAIL_OUT_IF (!picked, S_OK);

    fields = RunMemoryFileDialog (chosen.wstring(), false, m_loadFileFields);
    BAIL_OUT_IF (!fields.has_value(), S_OK);

    m_loadFileFields = *fields;

    if (MemoryFileDialog::TryMakeLoad (TextEncoding::WideToNarrow (chosen.wstring()), *fields, GetMode(), action, error))
    {
        RunAction (action);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::SaveMemoryToFile
//
//  BSAVE of a range to a file the user picks, run directly.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::SaveMemoryToFile()
{
    HRESULT                                  hr     = S_OK;
    FileDialogSpec                           spec;
    std::filesystem::path                    chosen;
    bool                                     picked = false;
    std::optional<MemoryFileDialog::Fields>  fields;
    DebuggerAction                           action;
    std::wstring                             error;



    BAIL_OUT_IF (m_host == nullptr, S_OK);

    spec.filters          = { { L"Binary files", L"*.bin" }, { L"All files", L"*.*" } };
    spec.defaultExtension = L"bin";
    spec.defaultFileName  = L"memory.bin";

    hr = m_host->GetHostDialogs().PickFileToSave (GetHwnd(), spec, chosen, picked);
    CHR (hr);

    BAIL_OUT_IF (!picked, S_OK);

    fields = RunMemoryFileDialog (chosen.wstring(), true, m_saveFileFields);
    BAIL_OUT_IF (!fields.has_value(), S_OK);

    m_saveFileFields = *fields;

    if (MemoryFileDialog::TryMakeSave (TextEncoding::WideToNarrow (chosen.wstring()), *fields, GetMode(), action, error))
    {
        RunAction (action);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RunTextDialog
//
////////////////////////////////////////////////////////////////////////////////

std::optional<std::wstring> DebuggerWindow::RunTextDialog (const std::wstring & title, const std::wstring & label, const std::wstring & placeholder,
                                                           TextDialog::CheckFn check)
{
    return TextDialog::RunModal (GetRoutingHwnd(), m_look.GetTheme(), title, label, placeholder, std::move (check));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RunPascalLabelDialog
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> DebuggerWindow::RunPascalLabelDialog (const PascalLabelChoices & choices)
{
    return PascalLabelDialog::RunModal (GetRoutingHwnd(), m_look.GetTheme(), choices);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RunByteDialog
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Byte> DebuggerWindow::RunByteDialog (const std::wstring & title, const std::wstring & label, const std::wstring & description)
{
    return ByteDialog::RunModal (GetRoutingHwnd(), m_look.GetTheme(), title, label, description);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RunMemoryFileDialog
//
////////////////////////////////////////////////////////////////////////////////

std::optional<MemoryFileDialog::Fields> DebuggerWindow::RunMemoryFileDialog (const std::wstring & path, bool isSave, const MemoryFileDialog::Fields & initial)
{
    return MemoryFileDialog::RunModal (GetRoutingHwnd(), m_look.GetTheme(), path, isSave, initial);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RunTraceSaveDialog
//
////////////////////////////////////////////////////////////////////////////////

std::optional<TraceSaveDialog::Fields> DebuggerWindow::RunTraceSaveDialog (const TraceSaveDialog::Fields & initial, const TraceSaveDialog::Marks & marks, TraceSaveDialog::BrowseFn browse)
{
    return TraceSaveDialog::RunModal (GetRoutingHwnd(), m_look.GetTheme(), initial, marks, std::move (browse));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RunTraceColumnsDialog
//
////////////////////////////////////////////////////////////////////////////////

std::optional<TraceColumns> DebuggerWindow::RunTraceColumnsDialog (const TraceColumns & initial, bool hasZ80)
{
    return TraceColumnsDialog::Run (GetRoutingHwnd(), m_look.GetTheme(), L"Select the columns to display in the Trace pane.", initial, hasZ80);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::MakeFindEntry
//
//  The search button on a pane's toolbar, which opens that pane's find bar
//  as Ctrl+F does.
//
////////////////////////////////////////////////////////////////////////////////

DxuiToolbar::Entry DebuggerWindow::MakeFindEntry (const std::wstring & pane)
{
    auto                command = std::make_shared<DxuiCommand>();
    DxuiToolbar::Entry  entry;



    command->id       = kFindEntry;
    command->label    = L"Find";
    command->glyph    = s_kpszMdl2Search;
    command->tip      = L"Find (Ctrl+F)\nFind text in this pane";
    command->dispatch = [this, pane] { m_finds->Open (pane); };

    entry.command = command;
    entry.kind    = DxuiToolbar::Kind::Command;

    return entry;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RouteSourceBarMouse
//
//  As the console's: the strip takes the left button, and the right button
//  over it opens the pane's own menu.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::RouteSourceBarMouse (DxuiToolbar * bar, const DxuiMouseEvent & ev)
{
    int   x     = ev.positionDip.x;
    int   y     = ev.positionDip.y;
    RECT  strip = bar->GetBounds();
    bool  open  = bar->IsMenuOpen();
    bool  over  = bar->IsVisible() && DxuiDockSite::Contains (strip, POINT { x, y });



    if (!over && !open)
    {
        bar->OnToolbarMouseLeave();
        return false;
    }

    if ((ev.kind == DxuiMouseEventKind::Down || ev.kind == DxuiMouseEventKind::Up) && ev.button != DxuiMouseButton::Left && !open)
    {
        return false;
    }

    switch (ev.kind)
    {
    case DxuiMouseEventKind::Move:
        if (m_floating->GetRoutingPane().empty())
        {
            UpdateTooltip (ev.positionDip);
        }

        return bar->OnToolbarMouseMove (x, y);

    case DxuiMouseEventKind::Down:
        return bar->OnToolbarLButtonDown (x, y);

    case DxuiMouseEventKind::Up:
        return bar->OnToolbarLButtonUp (x, y);

    default:
        return open;
    }
}





