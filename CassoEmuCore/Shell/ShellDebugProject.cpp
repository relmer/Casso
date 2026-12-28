#include "Pch.h"

#include "Shell/ShellDebugProject.h"
#include "Config/DebuggerSettings.h"
#include "Config/Win32FileSystem.h"
#include "Core/PathResolver.h"
#include "Core/TextEncoding.h"
#include "Debugger/AppleWinText.h"
#include "Debugger/Channel/HostAccessPolicy.h"
#include "Debugger/DebuggerController.h"
#include "Debugger/DebugSession.h"
#include "Debugger/Project/ProgramStartMonitor.h"
#include "Shell/DebugViewModel.h"
#include "Shell/IDebuggerHost.h"
#include "Shell/IShellDebugContext.h"
#include "Shell/MachineHost.h"
#include "Ui/Debugger/ConsoleLinks.h"
#include "Utils.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::ShellDebugProject
//
////////////////////////////////////////////////////////////////////////////////

ShellDebugProject::ShellDebugProject (
    IDebuggerHost        & host,
    MachineHost          & machine,
    DebuggerSettings     & settings,
    Win32FileSystem      & debugFiles,
    IShellDebugContext   & context,
    DebugViewModel       & viewModel) :
    m_host       (host),
    m_machine    (machine),
    m_settings   (settings),
    m_debugFiles (debugFiles),
    m_context    (context),
    m_viewModel  (viewModel)
{
    //  The levels are changed at the end of the slice, which ends ahead of
    //  the program's first instruction.
    m_machine.GetStartMonitor().SetListener ([this]
    {
        if (m_projectStore != nullptr && m_context.GetDebugController() != nullptr)
        {
            m_isStartPending = true;
            m_machine.GetRunner().EndSlice();
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::Close
//
//  The levels are saved and closed; the next debugger opens them again. With
//  `isRemoving` their items are removed from the session, as when the machine is
//  replaced.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::Close (bool isRemoving)
{
    Save();

    if (isRemoving && m_context.GetDebugController() != nullptr)
    {
        std::vector<std::string>  failures;

        RemoveFrom (0, failures);
    }

    m_levels.clear();
    m_ended.clear();
    m_toOpen.reset();
    m_toClear.reset();
    m_isMergeOwed = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::OpenStore
//
//  CPU thread, as the debug channel opens. The store's folder is
//  DebugProjects in the data folder, made if it is not there. A debugger
//  attached without the channel, as a test attaches one, has no projects
//  unless a test calls SetProjectStore.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::OpenStore()
{
    constexpr const wchar_t  * kpszFolder = L"DebugProjects";
    fs::path                   folder     = PathResolver::GetDataFolder();
    std::error_code            error;



    if (m_projectStore != nullptr || folder.empty())
    {
        return;
    }

    folder /= kpszFolder;
    fs::create_directories (folder, error);

    m_projectStore = std::make_unique<DebugProjectStore> (m_debugFiles, folder.native());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::ServiceStart
//
//  CPU thread, at the end of each slice: the levels for a disk just booted or
//  a program just started, ahead of its first instruction, so a saved
//  breakpoint there stops.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::ServiceStart()
{
    if (m_isStartPending)
    {
        Sync();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::Service
//
//  CPU thread, each service tick while the debugger is open, outside any
//  command: a change of levels, a PROJECT OPEN, CLEAR or MERGE waiting, and a
//  save when a level differs from its file.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::Service()
{
    //  How often the open levels are compared with what the debugger has now,
    //  and written when they differ.
    constexpr ULONGLONG  kCheckMs = DebugProjectStore::kSaveDelayMs;
    ULONGLONG            now      = GetTickCount64();



    Sync();

    if (m_toOpen.has_value())
    {
        OpenRequested();
    }

    if (m_toClear.has_value())
    {
        ClearRequested();
    }

    if (std::exchange (m_isMergeOwed, false))
    {
        Merge();
    }

    {
        std::lock_guard<std::mutex>  lock (m_projectMutex);

        if (m_startupPending.has_value() && !m_levels.empty())
        {
            m_levels.back().project.startupCommands = std::move (*m_startupPending);
            m_projectCopy = m_levels.back().project;
        }

        m_startupPending.reset();
    }

    if (!m_levels.empty() && now - m_projectCheckedAt >= kCheckMs)
    {
        m_projectCheckedAt = now;
        Save();
        Publish();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::Sync
//
//  The levels in effect are the machine's, the disk's last booted and the
//  program's last started. From the first level that changed inward, the open
//  ones are saved and their items removed, and the new ones opened. Two projects
//  whose startup commands each load the other's program are paused by
//  m_switchGuard. A program's level with no file starts with the items the last
//  program's had.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::Sync()
{
    ProgramStarts                starts;
    std::vector<ProjectScope>    scopes;
    std::vector<DebugProject>    ended;
    std::vector<std::string>     lines;
    std::optional<DebugProject>  earlier;
    size_t                       first = 0;



    m_isStartPending = false;

    if (m_projectStore == nullptr || m_context.GetDebugController() == nullptr)
    {
        return;
    }

    starts = m_machine.GetStartMonitor().GetStarts();
    scopes = ProjectScope::GetLevels (m_machine.GetConfig().name, starts);

    while (first < std::min (scopes.size(), m_levels.size()) && scopes[first] == m_levels[first].project.scope)
    {
        first++;
    }

    if (first == scopes.size() && first == m_levels.size())
    {
        //  The same program loaded again: the symbol file loaded with it is
        //  its level's now.
        GetSession().GetFiles().SettleCompanions();
        return;
    }

    //  A machine that starts one program after another may switch often. Only
    //  startup commands can switch without end.
    if (m_startupStarts == starts && !TryAllowSwitch (scopes.back()))
    {
        return;
    }

    Save();

    for (size_t i = first; i < m_levels.size(); i++)
    {
        ended.push_back (m_levels[i].project);

        if (m_levels[i].project.GetLevel() == ProjectLevel::Program)
        {
            earlier = m_levels[i].project;
        }
    }

    if (!ended.empty())
    {
        m_ended = ended;
    }

    RemoveFrom (first, lines);
    m_levels.resize (first);
    GetSession().GetFiles().SettleCompanions();

    for (const DebugProject & project : ended)
    {
        if (std::ranges::none_of (scopes, [&project] (const ProjectScope & scope) { return scope.GetLevel() == project.GetLevel(); }))
        {
            lines.push_back (GetLevelLine ("Closed", project));
        }
    }

    m_context.AddConsoleLines (lines);

    for (size_t i = first; i < scopes.size(); i++)
    {
        OpenLevel (scopes[i], (scopes[i].GetLevel() == ProjectLevel::Program) ? earlier : std::nullopt);
    }

    ApplyInnermostSettings();
    RunStartupCommands (first);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::OpenLevel
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::OpenLevel (const ProjectScope & scope, const std::optional<DebugProject> & earlier)
{
    Level                     level;
    std::vector<std::string>  notices;
    std::vector<std::string>  failures;
    HRESULT                   hr = S_OK;



    hr = m_projectStore->Open (scope, level.project, notices);
    IGNORE_RETURN_VALUE (hr, S_OK);

    ConsoleLinks::LinkFiles (notices, { TextEncoding::WideToNarrow (level.project.filePath) });

    if (level.project.isNew && earlier.has_value())
    {
        CopyItems (*earlier, level.project);
    }

    if (!level.project.isNew)
    {
        level.saved = GetText (level.project);
    }

    {
        std::lock_guard<std::mutex>  viewLock (m_viewModel.GetLock());

        level.project.ApplyItems (GetSession(), failures);
    }

    for (const std::string & failure : failures)
    {
        notices.push_back ("Not restored: " + failure);
    }

    notices.insert (notices.begin(), GetLevelLine (level.project.isNew ? "Started" : "Opened", level.project));
    m_levels.push_back (std::move (level));
    m_context.AddConsoleLines (notices);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::CopyItems
//
//  The program's items for another one with no file. A symbol table with the
//  file loaded with the new program is passed over.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::CopyItems (const DebugProject & from, DebugProject & to)
{
    DebugProject  copy = from;



    copy.scope           = to.scope;
    copy.filePath        = to.filePath;
    copy.isAutomatic     = to.isAutomatic;
    copy.isNew           = to.isNew;
    copy.isUnreadable    = to.isUnreadable;
    copy.startupCommands = {};
    copy.settings        = {};
    copy.windowStrings   = {};
    copy.rangeSets.clear();
    copy.disassemblyOptions.clear();
    copy.breakpointUndo.clear();

    std::erase_if (copy.symbolFiles, [this] (const DebugProject::SymbolFile & file)
    {
        return GetSession().GetFiles().GetTableLevel (file.table) == ProjectLevel::Program;
    });

    to = std::move (copy);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::RemoveFrom
//
//  The items of the open levels from one inward, the innermost first.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::RemoveFrom (size_t first, std::vector<std::string> & failures)
{
    std::lock_guard<std::mutex>  viewLock (m_viewModel.GetLock());



    for (size_t i = m_levels.size(); i > first; i--)
    {
        DebugProject::RemoveItems (GetSession(), m_levels[i - 1].project.GetLevel(), failures);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::ApplyInnermostSettings
//
//  Its settings and the window's strings, which pass to the UI thread. A new
//  level gets the ones in effect at its next save.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::ApplyInnermostSettings()
{
    const DebugProject        & project = m_levels.back().project;
    std::vector<std::string>    failures;



    GetSession().GetLevels().SetInnermost (project.GetLevel());

    if (!project.settings.empty())
    {
        {
            std::lock_guard<std::mutex>  viewLock (m_viewModel.GetLock());

            project.ApplySettings (GetSession(), failures);
            m_viewModel.GetState().GetCommands().SetBreakpointUndoText (GetSession(), project.breakpointUndo);
        }

        std::lock_guard<std::mutex>  lock (m_projectMutex);

        m_projectWindowPending = project;
    }

    for (std::string & failure : failures)
    {
        failure = "Not restored: " + failure;
    }

    m_context.AddConsoleLines (failures);
    m_viewModel.MarkDirty();
    Publish();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::RunStartupCommands
//
//  The commands of each level from one inward, through the console, so their
//  lines appear as if typed. What a level's commands add is that level's.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::RunStartupCommands (size_t first)
{
    ProgramStarts             before = m_machine.GetStartMonitor().GetStarts();
    std::vector<std::string>  lines;



    for (size_t i = first; i < m_levels.size(); i++)
    {
        GetSession().GetLevels().SetInnermost (m_levels[i].project.GetLevel());

        for (const DebugProject::StartupCommand & command : m_levels[i].project.startupCommands)
        {
            std::vector<std::string>  echoed;

            {
                std::lock_guard<std::mutex>  viewLock (m_viewModel.GetLock());

                echoed = m_viewModel.GetState().GetCommands().ExecuteConsoleLine (GetSession(), command.text, command.mode);
            }

            DebuggerViewCommands::AddCommandGap (echoed);
            lines.insert (lines.end(), echoed.begin(), echoed.end());
        }
    }

    if (m_machine.GetStartMonitor().GetStarts() != before)
    {
        m_startupStarts = m_machine.GetStartMonitor().GetStarts();
    }

    GetSession().GetLevels().SetInnermost (m_levels.back().project.GetLevel());
    m_context.AddConsoleLines (lines);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::TryAllowSwitch
//
//  One console line is added when switching is paused.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDebugProject::TryAllowSwitch (const ProjectScope & scope)
{
    bool         wasHeld = m_switchGuard.IsHeld();
    std::string  open    = m_levels.back().project.scope.label;



    if (m_switchGuard.TryAllow (scope, GetTickCount64()))
    {
        return true;
    }

    if (!wasHeld)
    {
        m_context.AddConsoleLines ({ std::format ("The debug projects for {} and {} each start the other's program. Switching stopped at {} "
                                                  "until another disk or program starts.", open, scope.label, open) });
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::GetLevelLine
//
//  The console's line when a level changes: the word "project" linked to its
//  file, and what it is for linked to that file.
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDebugProject::GetLevelLine (const std::string & verb, const DebugProject & project)
{
    return std::format ("{} the {} {} for {}: {} {}",
                        verb,
                        ProjectLevelNames::GetName (project.GetLevel()),
                        ConsoleLinks::MakeLink ("project", TextEncoding::WideToNarrow (project.filePath)),
                        ConsoleLinks::LinkFileName (project.scope.label, project.scope.path),
                        project.breakpoints.size(),
                        Utils::GetSingularOrPluralForm ((long long) project.breakpoints.size(), "breakpoint", "breakpoints"));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::FindLevel
//
////////////////////////////////////////////////////////////////////////////////

ShellDebugProject::Level * ShellDebugProject::FindLevel (ProjectLevel level)
{
    auto  found = std::ranges::find_if (m_levels, [level] (const Level & each) { return each.project.GetLevel() == level; });



    return (found != m_levels.end()) ? &*found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::GetSession
//
////////////////////////////////////////////////////////////////////////////////

DebugSession & ShellDebugProject::GetSession()
{
    return m_context.GetDebugController()->GetSession();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::GetText
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDebugProject::GetText (const DebugProject & project)
{
    return project.ToJson (fs::path (project.filePath).parent_path().native());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::TakeWord
//
//  The first word of a request, in upper case, taken off its front.
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDebugProject::TakeWord (std::string & text)
{
    size_t       end  = 0;
    std::string  word;



    text.erase (0, std::min (text.size(), text.find_first_not_of (" \t")));
    end  = std::min (text.size(), text.find_first_of (" \t"));
    word = text.substr (0, end);

    text.erase (0, end);
    text.erase (0, std::min (text.size(), text.find_first_not_of (" \t")));
    text.erase (text.find_last_not_of (" \t") + 1);

    std::ranges::transform (word, word.begin(), [] (char ch) { return (char) std::toupper ((unsigned char) ch); });
    return word;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::RunRequest
//
//  PROJECT and its forms, run inside the command. An OPEN, a CLEAR or a MERGE
//  changes the session, so it is made on the next service tick. SAVEAS and OPEN
//  are for the innermost level unless one is specified.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::RunRequest (const std::string & text, Reply & reply)
{
    std::string                  rest  = text;
    std::string                  verb  = TakeWord (rest);
    std::string                  after = rest;
    std::optional<ProjectLevel>  level = ProjectLevelNames::TryParse (TakeWord (after));
    Level                      * open  = nullptr;



    if (m_levels.empty())
    {
        reply.SetError (CommandStatus::Error, "no debug projects", "The folder for debug projects could not be made.");
        return;
    }

    open = level.has_value() ? FindLevel (*level) : &m_levels.back();

    if (level.has_value() && open == nullptr)
    {
        reply.SetError (CommandStatus::Error, "level not in effect", std::format ("There is no {} project in effect.", ProjectLevelNames::GetName (*level)));
        return;
    }

    //  A file with no level before it.
    if (verb == "SAVEAS" || verb == "OPEN")
    {
        rest = (level.has_value() && !after.empty()) ? after : rest;
        open = (level.has_value() && !after.empty()) ? open  : &m_levels.back();
    }

    if ((verb == "SAVEAS" || verb == "OPEN") && !rest.empty())
    {
        RunFileRequest (verb, rest, *open, reply);
    }
    else if (verb == "MERGE" && rest.empty())
    {
        m_isMergeOwed = true;
    }
    else if (verb == "NEW" && level.has_value() && after.empty())
    {
        GetSession().GetLevels().SetNewItemLevel (*level);
    }
    else if (verb == "CLEAR" && level.has_value() && after.empty())
    {
        m_toClear = *level;
    }
    else if (verb == "KEEP" && level.has_value() && !after.empty())
    {
        RunKeep (after, *level, reply);
    }
    else if (!verb.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments",
                        "PROJECT takes SAVEAS [level] file, OPEN [level] file, KEEP level item, NEW level, CLEAR level, MERGE, or nothing.");
    }

    if (reply.status == CommandStatus::Ok)
    {
        ReportLevels (reply);
        Publish();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::RunFileRequest
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::RunFileRequest (const std::string & verb, std::string path, Level & level, Reply & reply)
{
    std::vector<std::string>  notices;
    DebugProject              opened;
    HRESULT                   hr      = S_OK;
    DebugHostFiles          & files   = GetSession().GetHostFiles();
    bool                      isWrite = verb == "SAVEAS";



    if (path.size() >= 2 && path.front() == '"' && path.back() == '"')
    {
        path = path.substr (1, path.size() - 2);
    }

    if (!files.CheckHostAccess (files.ResolvePath (path), isWrite ? HostAccess::Write : HostAccess::Read, reply))
    {
        return;
    }

    if (isWrite)
    {
        Capture (level.project);
        hr = m_projectStore->SaveAs (level.project, files.ResolvePath (path));

        if (FAILED (hr))
        {
            reply.SetError (CommandStatus::Error, "file not written", std::format ("{} could not be written.", path));
            return;
        }

        level.saved = GetText (level.project);
        Publish();
        return;
    }

    hr = m_projectStore->OpenFile (files.ResolvePath (path), opened, notices);

    if (FAILED (hr) || !notices.empty())
    {
        reply.SetError (CommandStatus::Error, "not a debug project", notices.empty() ? std::format ("{} could not be read.", path) : notices.front());
        return;
    }

    opened.scope = level.project.scope;
    m_toOpen     = opened;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::RunKeep
//
//  Items by kind and number moved to a level: BP, W, BM or ZP with one number
//  or more, SKIP with a range or a routine, DATA with an address, or SYM with a
//  table.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::RunKeep (std::string text, ProjectLevel level, Reply & reply)
{
    DebugSession              & session = GetSession();
    std::string                 kind    = TakeWord (text);
    std::vector<std::string>    missing;
    std::string                 word;



    if (text.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "After the level, type the item to move, such as BP 5. Items: BP, W, BM, ZP, SKIP, DATA, and SYM.");
        return;
    }

    while (!text.empty())
    {
        word = TakeWord (text);

        if (!TryKeep (session, kind, word, level))
        {
            missing.push_back (word);
        }
    }

    if (!missing.empty())
    {
        reply.SetError (CommandStatus::Error, "item not found", std::format ("There is no {} {}.", kind, missing.front()));
    }

    session.OnStopConditionsChanged();
    m_viewModel.MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::TryKeep
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDebugProject::TryKeep (DebugSession & session, const std::string & kind, const std::string & word, ProjectLevel level)
{
    std::map<std::string, WatchTable *>  tables  = { { "W", &session.GetWatches() }, { "BM", &session.GetBookmarks() }, { "ZP", &session.GetZeroPage() } };
    SymbolTableId                        table   = SymbolTableId::User;
    Word                                 address = 0;
    const char                         * hex     = word.c_str() + (word.starts_with ('$') ? 1 : 0);
    int                                  id      = -1;
    const char                         * end     = word.data() + word.size();
    bool                                 isId    = std::from_chars (word.data(), end, id).ptr == end;



    if (kind == "BP")
    {
        return isId && (session.GetBreakpoints().TrySetLevel (id, level) || session.GetWatchpoints().TrySetLevel (id, level));
    }

    if (tables.contains (kind))
    {
        return isId && tables[kind]->TrySetLevel (id, level);
    }

    if (kind == "SYM")
    {
        return SymbolTable::TryGetTableId (word, table) && session.GetFiles().TrySetLoadLevel (table, level);
    }

    if (kind == "SKIP")
    {
        for (const StepFilterEntry & entry : session.GetStepFilter().GetEntries())
        {
            std::string  range = std::format ("{}.{}", AppleWinText::FormatAddress (entry.first), AppleWinText::FormatAddress (entry.last));



            if (_stricmp (entry.name.c_str(), word.c_str()) == 0 || _stricmp (range.c_str(), word.c_str()) == 0)
            {
                return session.GetStepFilter().TrySetLevel (entry.first, entry.last, level);
            }
        }
    }

    return kind == "DATA" && std::from_chars (hex, end, address, 16).ptr == end && session.GetDataBlocks().TrySetLevel (address, level);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::GetProjects
//
//  The levels in effect, with the count of each one's items now.
//
////////////////////////////////////////////////////////////////////////////////

ProjectData ShellDebugProject::GetProjects()
{
    ProjectData  data;



    for (const Level & level : m_levels)
    {
        const DebugProject  & project = level.project;
        ProjectData::Entry    entry;



        entry.level       = project.GetLevel();
        entry.scope       = ProjectScope::GetKindName (project.scope.kind);
        entry.key         = project.scope.key;
        entry.label       = project.scope.label;
        entry.file        = TextEncoding::WideToNarrow ((m_toOpen.has_value() && m_toOpen->scope == project.scope) ? m_toOpen->filePath : project.filePath);
        entry.isAutomatic = (m_toOpen.has_value() && m_toOpen->scope == project.scope) ? m_toOpen->isAutomatic : project.isAutomatic;
        entry.items       = DebugProject::CountItems (GetSession(), entry.level);

        data.levels.push_back (std::move (entry));
    }

    data.newItems = GetSession().GetLevels().GetNewItemLevel();
    return data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::ReportLevels
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::ReportLevels (Reply & reply)
{
    ProjectData  data = GetProjects();



    for (const ProjectData::Entry & entry : data.levels)
    {
        reply.files.push_back (entry.file);
    }

    reply.data = std::move (data);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::OpenRequested
//
//  A PROJECT OPEN: the level's items are the file's. The levels inside it are
//  put back over it.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::OpenRequested()
{
    DebugProject              opened = std::move (*m_toOpen);
    std::vector<std::string>  lines;
    Level                   * level  = FindLevel (opened.GetLevel());
    size_t                    index  = 0;
    bool                      isLast = false;



    m_toOpen.reset();

    //  The disk or program changed first.
    if (level == nullptr || level->project.scope != opened.scope)
    {
        return;
    }

    Save();
    index  = (size_t) (level - m_levels.data());
    isLast = index + 1 == m_levels.size();
    RemoveFrom (index, lines);

    level->project = std::move (opened);
    level->saved   = GetText (level->project);

    {
        std::lock_guard<std::mutex>  viewLock (m_viewModel.GetLock());

        for (size_t i = index; i < m_levels.size(); i++)
        {
            m_levels[i].project.ApplyItems (GetSession(), lines);
        }
    }

    for (std::string & line : lines)
    {
        line = "Not restored: " + line;
    }

    lines.insert (lines.begin(), GetLevelLine ("Opened", level->project));
    m_context.AddConsoleLines (lines);

    if (isLast)
    {
        ApplyInnermostSettings();
        RunStartupCommands (index);
    }

    m_viewModel.MarkDirty();
    Publish();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::ClearRequested
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::ClearRequested()
{
    ProjectLevel              level = *std::exchange (m_toClear, std::nullopt);
    std::vector<std::string>  failures;



    {
        std::lock_guard<std::mutex>  viewLock (m_viewModel.GetLock());

        DebugProject::RemoveItems (GetSession(), level, failures);
    }

    if (Level * open = FindLevel (level))
    {
        //  A file that could not be loaded goes too.
        open->project.symbolFiles.clear();
    }

    m_context.AddConsoleLines (failures);
    m_viewModel.MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::Merge
//
//  The items of the levels that ended at the last change, which the session
//  doesn't have, added to the same level, or to the innermost when that level
//  is not in effect.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::Merge()
{
    std::vector<std::string>  lines;
    int                       added = 0;



    if (m_levels.empty())
    {
        return;
    }

    {
        std::lock_guard<std::mutex>  viewLock (m_viewModel.GetLock());

        for (const DebugProject & project : m_ended)
        {
            ProjectLevel  level = std::min (project.GetLevel(), m_levels.back().project.GetLevel());



            added += project.AddMissingItems (GetSession(), (FindLevel (level) != nullptr) ? level : ProjectLevel::Machine, lines);
        }
    }

    for (std::string & line : lines)
    {
        line = "Not added: " + line;
    }

    lines.insert (lines.begin(), std::format ("Added {} {} from the last debug project", added, Utils::GetSingularOrPluralForm (added, "item", "items")));
    m_context.AddConsoleLines (lines);
    m_viewModel.MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::Capture
//
//  The session's items at the project's level, and for the innermost the
//  settings and the window's strings, apart from the layout, which is the
//  window's. Strings a switch passed to the UI thread, not yet applied to the
//  window, are the project's.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::Capture (DebugProject & project)
{
    std::lock_guard<std::mutex>  lock (m_projectMutex);



    project.CaptureItems (GetSession());

    if (project.scope != m_levels.back().project.scope)
    {
        return;
    }

    //  The breakpoint undo history changes only on the CPU thread, which this
    //  runs on, so reading it takes no view lock; a PROJECT command arrives
    //  here with that lock already taken.
    project.breakpointUndo = m_viewModel.GetState().GetCommands().GetBreakpointUndoText();
    project.CaptureSettings (GetSession(), &m_context.GetDebugController()->GetHandlers().GetExecution());

    if (m_projectWindowPending.has_value())
    {
        project.rangeSets          = m_projectWindowPending->rangeSets;
        project.disassemblyOptions = m_projectWindowPending->disassemblyOptions;
        project.windowStrings      = m_projectWindowPending->windowStrings;
        return;
    }

    project.rangeSets          = m_settings.heatMapRanges;
    project.disassemblyOptions = m_settings.disassemblyOptions;
    project.windowStrings      = GetWindowStrings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::GetWindowStrings
//
//  The window's settings a project saves beyond its two, by name, without
//  the layout's; the caller has the project lock.
//
////////////////////////////////////////////////////////////////////////////////

std::map<std::string, std::string> ShellDebugProject::GetWindowStrings() const
{
    std::map<std::string, std::string>  strings;



    for (const auto & [name, text] : m_settings.windowState)
    {
        if (!DebugProject::IsLayoutString (name))
        {
            strings[name] = text;
        }
    }

    strings["heatMapOptions"]  = m_settings.heatMapOptions;
    strings["diskLogOptions"]  = m_settings.diskLogOptions;
    strings["inputLogOptions"] = m_settings.inputLogOptions;
    strings["videoLogOptions"] = m_settings.videoLogOptions;
    strings["soundLogOptions"] = m_settings.soundLogOptions;
    strings["serialLogOptions"]  = m_settings.serialLogOptions;
    strings["networkLogOptions"] = m_settings.networkLogOptions;
    strings["driveLogOptions"] = m_settings.driveLogOptions;
    strings["dosLogOptions"] = m_settings.dosLogOptions;
    strings["memoryLogOptions"] = m_settings.memoryLogOptions;
    strings["interruptLogOptions"] = m_settings.interruptLogOptions;
    strings["deviceLogOptions"] = m_settings.deviceLogOptions;
    return strings;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::SetWindowStrings
//
//  As the two, a setting is replaced only by a string the project has; the
//  caller has the project lock. The layout's strings are the window's, so an
//  older project's are left out.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::SetWindowStrings (const std::map<std::string, std::string> & strings)
{
    std::pair<const char *, std::string *>  settings[] =
    {
        { "heatMapOptions",  &m_settings.heatMapOptions  },
        { "diskLogOptions",  &m_settings.diskLogOptions  },
        { "inputLogOptions", &m_settings.inputLogOptions },
        { "videoLogOptions", &m_settings.videoLogOptions },
        { "soundLogOptions", &m_settings.soundLogOptions },
        { "serialLogOptions",  &m_settings.serialLogOptions },
        { "networkLogOptions", &m_settings.networkLogOptions },
        { "driveLogOptions", &m_settings.driveLogOptions },
        { "dosLogOptions", &m_settings.dosLogOptions },
        { "memoryLogOptions", &m_settings.memoryLogOptions },
        { "interruptLogOptions", &m_settings.interruptLogOptions },
        { "deviceLogOptions", &m_settings.deviceLogOptions },
    };



    for (const auto & [name, text] : strings)
    {
        auto  setting = std::ranges::find_if (settings, [&name] (const auto & each) { return name == each.first; });

        if (text.empty() || DebugProject::IsLayoutString (name))
        {
            continue;
        }

        if (setting != std::end (settings))
        {
            *setting->second = text;
        }
        else
        {
            m_settings.windowState[name] = text;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::Save
//
//  CPU thread. Each level is written only when its file's text would change.
//  The automatic projects are the saved machine's, so a temporary machine
//  doesn't write them. A project file the user opened or saved is written.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::Save()
{
    std::string  text;
    HRESULT      hr = S_OK;



    if (m_context.GetDebugController() == nullptr || m_projectStore == nullptr)
    {
        return;
    }

    for (Level & level : m_levels)
    {
        if (m_machine.GetConfig().isTemporary && level.project.isAutomatic)
        {
            //  Captured for PROJECT MERGE, and not written.
            Capture (level.project);
            continue;
        }

        Capture (level.project);
        text = GetText (level.project);

        if (text == level.saved)
        {
            continue;
        }

        hr = m_projectStore->Save (level.project);

        if (SUCCEEDED (hr))
        {
            level.saved = text;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::TakeWindowState
//
//  UI thread: the window strings of a project just opened, made the
//  window's settings; false when no project opened since the last call.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDebugProject::TakeWindowState()
{
    std::optional<DebugProject>  pending;



    {
        std::lock_guard<std::mutex>  lock (m_projectMutex);



        pending.swap (m_projectWindowPending);

        if (!pending.has_value())
        {
            return false;
        }

        //  The window's string is replaced only by a string the project has.
        m_settings.heatMapRanges      = pending->rangeSets.empty()          ? m_settings.heatMapRanges      : pending->rangeSets;
        m_settings.disassemblyOptions = pending->disassemblyOptions.empty() ? m_settings.disassemblyOptions : pending->disassemblyOptions;

        SetWindowStrings (pending->windowStrings);
    }

    m_host.SaveSettings();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::Publish
//
//  CPU thread: a copy of the innermost project for the window's dialogs, and
//  the levels for its status bar and title.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::Publish()
{
    ProjectItemLevels                  & levels   = GetSession().GetLevels();
    std::shared_ptr<const ProjectData>   projects = m_levels.empty() ? nullptr : std::make_shared<const ProjectData> (GetProjects());



    {
        std::lock_guard<std::mutex>  lock (m_projectMutex);

        m_projectCopy = m_levels.empty() ? std::nullopt : std::optional<DebugProject> (m_levels.back().project);
    }

    if (projects == nullptr || levels.GetProjects() == nullptr || *projects != *levels.GetProjects())
    {
        levels.SetProjects (std::move (projects));
        m_viewModel.MarkDirty();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::TryGetCopy
//
//  UI thread.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDebugProject::TryGetCopy (DebugProject & project)
{
    std::lock_guard<std::mutex>  lock (m_projectMutex);



    if (!m_projectCopy.has_value())
    {
        return false;
    }

    project = *m_projectCopy;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject::SetStartupCommands
//
//  UI thread: the CPU thread takes them on its next service tick, and the
//  project is saved with them.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebugProject::SetStartupCommands (const std::vector<DebugProject::StartupCommand> & commands)
{
    std::lock_guard<std::mutex>  lock (m_projectMutex);



    m_startupPending = commands;
}
