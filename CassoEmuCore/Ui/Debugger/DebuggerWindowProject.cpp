#include "Pch.h"

#include "Ui/Debugger/DebuggerWindow.h"
#include "Ui/Debugger/SessionActions.h"
#include "Ui/Debugger/Panes/ConsolePanes.h"
#include "Ui/Debugger/Panes/DisassemblyViews.h"
#include "Ui/Debugger/Panes/FindWidgets.h"
#include "Ui/Debugger/Panes/MemoryWindows.h"
#include "Ui/Debugger/Panes/UndoListPanes.h"
#include "Ui/Debugger/Panes/WatchesPane.h"

#include "Core/TextEncoding.h"
#include "Debugger/Source/SourcePathList.h"
#include "Ui/Debugger/Panes/MemoryPane.h"
#include "Ui/Debugger/UndoText.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/ProjectSettingsDialog.h"
#include "Ui/Debugger/DebuggerMenuCommand.h"
#include "Ui/Debugger/ProjectLevelText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  GetProjectFileSpec
//
//  The file picker's filter for debug projects.
//
////////////////////////////////////////////////////////////////////////////////

static FileDialogSpec GetProjectFileSpec()
{
    return { { { L"Casso debug projects", L"*.cassoproj" }, { L"All files", L"*.*" } }, L"cassoproj" };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::SaveProjectAs
//
//  A copy of a level's project, the innermost's with none given, in a file the
//  user picks, which becomes the project's file (FR-170).
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::SaveProjectAs (std::optional<ProjectLevel> level)
{
    HRESULT                hr     = S_OK;
    std::filesystem::path  chosen;
    bool                   picked = false;



    BAIL_OUT_IF (m_host == nullptr, S_OK);

    hr = m_host->GetHostDialogs().PickFileToSave (GetHwnd(), GetProjectFileSpec(), chosen, picked);
    CHR (hr);

    BAIL_OUT_IF (!picked, S_OK);

    RunAction (SessionActions::GetProject (level.has_value() ? std::string ("SAVEAS ") + ProjectLevelNames::GetName (*level) : "SAVEAS", TextEncoding::WideToNarrow (chosen.wstring()), GetMode()));

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::OpenProject
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::OpenProject (std::optional<ProjectLevel> level)
{
    HRESULT                hr     = S_OK;
    std::filesystem::path  chosen;
    bool                   picked = false;



    BAIL_OUT_IF (m_host == nullptr, S_OK);

    hr = m_host->GetHostDialogs().PickFileToOpen (GetHwnd(), GetProjectFileSpec(), chosen, picked);
    CHR (hr);

    BAIL_OUT_IF (!picked, S_OK);

    RunAction (SessionActions::GetProject (level.has_value() ? std::string ("OPEN ") + ProjectLevelNames::GetName (*level) : "OPEN", TextEncoding::WideToNarrow (chosen.wstring()), GetMode()));

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::EditProjectSettings
//
//  The open project's startup commands (FR-171), on a dialog of rows until
//  the editable grid exists.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::EditProjectSettings()
{
    DebugProject                                           project;
    std::optional<ProjectSettingsDialog::StartupCommands>  commands;



    if (m_host == nullptr || !m_host->TryGetDebuggerProject (project))
    {
        return;
    }

    commands = ProjectSettingsDialog::RunModal (GetHwnd(), m_look.GetTheme(), project);

    if (commands.has_value())
    {
        m_host->SetDebuggerStartupCommands (*commands);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::MakeProjectMenuRows
//
//  A level's file has no folder to open until its first save.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPopupMenuItem> DebuggerWindow::MakeProjectMenuRows()
{
    std::vector<DxuiPopupMenuItem>  rows;
    std::vector<DxuiPopupMenuItem>  choices;
    std::shared_ptr<DxuiCommand>    command;
    auto  add = [] (std::vector<DxuiPopupMenuItem> & menu, std::shared_ptr<DxuiCommand> each)
    {
        menu.push_back (DxuiPopupMenuItem::ForCommand (std::move (each)));
    };
    auto  addSubmenu = [&rows] (const std::wstring & label, std::vector<DxuiPopupMenuItem> children)
    {
        rows.push_back (DxuiPopupMenuItem::ForSubmenu (DebuggerMenuCommand::Make (label, [] {}), std::move (children)));
    };



    for (const ProjectData::Entry & entry : m_projects.levels)
    {
        std::vector<DxuiPopupMenuItem>  children;
        std::wstring                    file     = TextEncoding::NarrowToWide (entry.file);
        ProjectLevel                    level    = entry.level;

        command            = DebuggerMenuCommand::Make (L"Show in folder", [this, file] { m_host->OpenDebuggerFile (file); });
        command->isEnabled = [this, file] { return m_host != nullptr && m_host->DoesDebuggerFileExist (file); };
        add (children, command);
        add (children, DebuggerMenuCommand::Make (L"Open...",    [this, level] { OpenProject   (level); }));
        add (children, DebuggerMenuCommand::Make (L"Save as...", [this, level] { SaveProjectAs (level); }));
        children.push_back (DxuiPopupMenuItem::ForSeparator());

        command            = DebuggerMenuCommand::Make (L"Delete all items...", [this, entry] { ClearProjectItems (entry); });
        command->isEnabled = [hasItems = entry.items > 0] { return hasItems; };
        add (children, command);

        addSubmenu (ProjectLevelText::GetMenuLabel (entry), std::move (children));

        add (choices, DebuggerMenuCommand::Make (ProjectLevelText::GetChoiceText (level), level == m_projects.newItems, [this, level]
        {
            RunAction (SessionActions::GetProject (std::string ("NEW ") + ProjectLevelNames::GetName (level), {}, GetMode()));
        }));
    }

    rows.push_back (DxuiPopupMenuItem::ForSeparator());
    addSubmenu (ProjectLevelText::s_kpszNewItems, std::move (choices));
    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::OpenProjectMenu
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::OpenProjectMenu (const RECT & field)
{
    if (m_host != nullptr && GetMenuHost() != nullptr && !m_projects.levels.empty())
    {
        DxuiContextMenu::ShowUnder (*GetMenuHost(), field, MakeProjectMenuRows());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ClearProjectItems
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ClearProjectItems (const ProjectData::Entry & entry)
{
    int  answer = ShowMessageBox (GetHwnd(), ProjectLevelText::GetClearQuestion (entry), L"Delete debug project items", MB_ICONWARNING,
                                  { { L"&Delete", IDYES }, { L"&Cancel", IDCANCEL } }, IDCANCEL);



    if (answer == IDYES)
    {
        RunAction (SessionActions::GetProject (std::string ("CLEAR ") + ProjectLevelNames::GetName (entry.level), {}, GetMode()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ReloadProjectState
//
//  Another project opened and its strings are the host's now: its
//  disassembly options, its heat map ranges and its panes' states. The
//  panes stay where they are, and the focus stays in its pane.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ReloadProjectState()
{
    m_code->SetOptions (DisassemblyOptions::FromText (m_host->GetDebuggerDisassemblyOptions()));

    for (int view = 0; view < DebuggerViewState::kMaxCodeViews && m_latest.Get() != nullptr; view++)
    {
        ApplyCodeView (view);
    }

    RestoreWindowState (true);

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RestoreWindowState
//
//  The console history a line each; each pane's find state a line of its
//  pane, its options as letters (C for match case, W for whole word, R for
//  regular expression) and its history, apart at the unit separator; and
//  each sized list's columns as "pane=120,80,64;". A project's switch also
//  brings back the heat map's and the event logs' options.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::RestoreWindowState (bool isProjectSwitch)
{
    std::vector<std::wstring>  lines;
    std::wistringstream        console;
    std::wistringstream        finds;
    std::istringstream         columns;
    std::wstring               line;
    std::string                entry;



    if (m_host == nullptr)
    {
        return;
    }

    console.str (SourcePathList::Utf8ToWide (m_host->GetDebuggerWindowState ("console")));

    while (std::getline (console, line))
    {
        lines.push_back (line);
    }

    m_consolePane->GetCommandLine().GetHistory().SetLines (std::move (lines));

    //  The console's text comes back with its history: on a project's
    //  switch in place of the last project's, on opening ahead of what the
    //  opening has written, with a rule ahead of this run's lines.
    m_consolePane->GetOutput().RestoreSaved (m_host->GetDebuggerWindowState ("consoleText"), !isProjectSwitch);

    m_finds->LoadSaved (SourcePathList::Utf8ToWide (m_host->GetDebuggerWindowState ("find")));

    m_columnWidths.clear();
    columns.str (m_host->GetDebuggerWindowState ("columns"));

    while (std::getline (columns, entry, ';'))
    {
        size_t              equals = entry.find ('=');
        std::istringstream  widths;
        std::string         width;
        std::vector<int>    dips;

        if (equals == std::string::npos)
        {
            continue;
        }

        widths.str (entry.substr (equals + 1));

        while (std::getline (widths, width, ','))
        {
            dips.push_back (std::max (0, std::atoi (width.c_str())));
        }

        m_columnWidths[SourcePathList::Utf8ToWide (entry.substr (0, equals))] = std::move (dips);
    }

    ApplyColumnWidths();

    //  The registers', the stack's, the watches' and each memory window's
    //  undo, a line each, its name before its history. A history the text
    //  lacks is empty, and the next machine change clears none of them,
    //  since they are the new machine's.
    m_registersPane->GetHistory().FromText (std::string());
    m_stackPane->GetHistory().FromText     (std::string());
    m_watchesPane->GetHistory().Clear();

    m_memoryGroup->ClearHistories();

    m_isHistoryRestored = true;

    for (const std::string & each : UndoText::Split (m_host->GetDebuggerWindowState ("undo"), '\n'))
    {
        size_t       equals = each.find ('=');
        std::string  name   = each.substr (0, equals);
        std::string  text   = (equals == std::string::npos) ? std::string() : each.substr (equals + 1);

        if (name == "registers")
        {
            m_registersPane->GetHistory().FromText (text);
        }
        else if (name == "stack")
        {
            m_stackPane->GetHistory().FromText (text);
        }
        else if (name == "watches")
        {
            m_watchesPane->GetHistory().FromText (text);
        }
        else if (name.starts_with ("memory") && name.size() == 7 && name[6] >= '1' && name[6] < '1' + DebuggerViewState::kMaxMemoryWindows)
        {
            m_memoryGroup->GetWindow (name[6] - '0')->GetModel().SetHistoryText (text);
        }
    }

    if (!isProjectSwitch)
    {
        return;
    }

    for (const std::unique_ptr<IDebuggerPane> & pane : m_panes)
    {
        pane->OnProjectSwitched();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetUndoHistoriesText
//
////////////////////////////////////////////////////////////////////////////////

std::string DebuggerWindow::GetUndoHistoriesText() const
{
    std::string  text = "registers=" + m_registersPane->GetHistory().ToText() + "\nstack=" + m_stackPane->GetHistory().ToText() + "\nwatches=" + m_watchesPane->GetHistory().ToText() + "\n";



    for (int id = 1; id <= DebuggerViewState::kMaxMemoryWindows; id++)
    {
        text += std::format ("memory{}={}\n", id, m_memoryGroup->GetWindow (id)->GetModel().GetHistoryText());
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::SaveUndoHistories
//
//  Once a second at most, and to the host only when they changed.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::SaveUndoHistories()
{
    constexpr uint64_t  kIntervalMs = 1000;
    uint64_t            now         = GetTickCount64();



    if (m_host == nullptr || now - m_undoSavedMs < kIntervalMs)
    {
        return;
    }

    m_undoSavedMs = now;
    m_host->SetDebuggerWindowState ("undo", GetUndoHistoriesText());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::SaveColumnWidths
//
//  A list the user sized, or one a project brought widths back for, is saved
//  with the width of each column that was sized, in dips, and zero for the
//  others, which go on fitting their text.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::SaveColumnWidths()
{
    std::string             text;
    std::set<std::wstring>  saved;
    std::set<std::wstring>  panes;



    for (DxuiListView * list : GetLists())
    {
        std::wstring  pane = GetColumnWidthsKey (list);

        panes.insert (GetPaneOfControl (list));

        if (pane.empty() || !m_columnWidths.contains (pane))
        {
            continue;
        }

        m_columnWidths[pane].clear();
        saved.insert (pane);
        text += SourcePathList::WideToUtf8 (pane) + "=";

        for (size_t c = 0; c < list->GetColumnCount(); c++)
        {
            int  sizedPx = list->GetColumnOverrideWidthPx (c);
            int  dip     = (sizedPx > 0) ? MulDiv (sizedPx, DxuiDpiScaler::kBaseDpi, (int) m_scaler.GetDpi()) : 0;

            m_columnWidths[pane].push_back (dip);
            text += std::format ("{}{}", (c == 0) ? "" : ",", dip);
        }

        text += ";";
    }

    //  The widths of a set of columns a pane's list does not have now are
    //  saved as they were.
    for (const auto & [key, dips] : m_columnWidths)
    {
        if (saved.contains (key) || !panes.contains (key.substr (0, key.find (L'.'))))
        {
            continue;
        }

        text += SourcePathList::WideToUtf8 (key) + "=";

        for (size_t c = 0; c < dips.size(); c++)
        {
            text += std::format ("{}{}", (c == 0) ? "" : ",", dips[c]);
        }

        text += ";";
    }

    if (m_host != nullptr)
    {
        m_host->SetDebuggerWindowState ("columns", text);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::IsCodeList
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::IsCodeList (const DxuiListView * list) const
{
    bool  isCode = false;



    for (int view = 0; view < DebuggerViewState::kMaxCodeViews; view++)
    {
        isCode = isCode || m_code->GetCodeList (view) == list;
    }

    return isCode;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ApplyColumnWidths
//
//  A width of zero, a hidden column's, is left to the list. The widths are
//  dips, so Layout applies them again when the window's DPI is a different
//  one, the first layout's included: the controls are built at the default.
//  A disassembly view's Label column is fitted to its labels instead; its
//  glyph margin and heat strip are as wide as a source document's,
//  and its operand and result fill the rest of the pane, so a width saved
//  for any of them is not applied.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ApplyColumnWidths()
{
    std::vector<int>  saved;



    m_columnWidthsDpi = m_scaler.GetDpi();

    for (DxuiListView * list : GetLists())
    {
        auto  widths = m_columnWidths.find (GetColumnWidthsKey (list));

        if (widths == m_columnWidths.end())
        {
            continue;
        }

        //  The list scales a width it has when its DPI changes, so it is laid
        //  out at the window's DPI first, and takes the widths in pixels at
        //  that DPI.
        list->Layout (list->GetBounds(), m_scaler);

        saved = widths->second;

        //  Widths saved before the disassembly had a Bank column.
        if (IsCodeList (list) && saved.size() == DisassemblyCells::kColumnCount - 1)
        {
            saved.insert (saved.begin() + DisassemblyCells::kBankColumn, 0);
        }

        for (size_t c = 0; c < saved.size() && c < list->GetColumnCount(); c++)
        {
            bool  isFitted = c == DisassemblyCells::kLabelColumn || c == DisassemblyCells::kGutterColumn || c == DisassemblyCells::kHeatColumn ||
                             c == DisassemblyCells::kOperandColumn || c == DisassemblyCells::kBankColumn;

            if (saved[c] > 0 && !(isFitted && IsCodeList (list)))
            {
                list->SetColumnOverrideWidthPx (c, m_scaler.ToPx (saved[c]));
            }
        }
    }
}
