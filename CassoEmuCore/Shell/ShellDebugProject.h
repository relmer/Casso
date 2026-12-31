#pragma once

#include "Debugger/Project/DebugProject.h"
#include "Debugger/Project/DebugProjectStore.h"
#include "Debugger/Project/ProgramStartMonitor.h"
#include "Debugger/Project/ProjectScope.h"
#include "Debugger/Project/ProjectSwitchGuard.h"

class DebugSession;
class DebugViewModel;
class IDebuggerHost;
class IShellDebugContext;
class MachineHost;
class Win32FileSystem;
struct DebuggerSettings;
struct Reply;





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebugProject
//
//  The debug project's levels in effect (FR-490 to FR-502), on the CPU
//  thread: the store, and for each level the project open and its file's text
//  as last written, the machine's first. The disk last booted and the program
//  last started, from the machine's start monitor, choose the levels. A change
//  saves the ones that end and opens the new ones, on the service tick, or at
//  the end of the slice that started the program. The window strings of the
//  innermost level just opened, a copy of its project and the startup commands
//  the window sets are passed to and from the UI thread under the project lock.
//
////////////////////////////////////////////////////////////////////////////////

class ShellDebugProject
{
public:
    ShellDebugProject (IDebuggerHost      & host,
                       MachineHost        & machine,
                       DebuggerSettings   & settings,
                       Win32FileSystem    & debugFiles,
                       IShellDebugContext & context,
                       DebugViewModel     & viewModel);

    ShellDebugProject             (const ShellDebugProject &) = delete;
    ShellDebugProject & operator= (const ShellDebugProject &) = delete;

    //  The console's line when a level changes, such as "Opened the disk
    //  project for demo.dsk: 3 breakpoints".
    static std::string  GetLevelLine (const std::string & verb, const DebugProject & project);

    //  The store opens with the debug channel; a test sets a different one.
    void   OpenStore     ();
    void   SetStore      (std::unique_ptr<DebugProjectStore> store) { m_projectStore = std::move (store); }

    //  CPU thread: the service tick, the end of a slice, a save when a file's
    //  text would change, and the levels closed with the debugger or the
    //  machine.
    void   Service       ();
    void   ServiceStart  ();
    void   Save          ();
    void   Close         (bool isRemoving = false);

    //  PROJECT and its forms, run inside the command.
    void   RunRequest    (const std::string & text, Reply & reply);

    //  UI thread: the window strings of a level just opened, a copy of the
    //  innermost project, and the startup commands the window sets.
    bool   TakeWindowState    ();
    bool   TryGetCopy         (DebugProject & project);
    void   SetStartupCommands (const std::vector<DebugProject::StartupCommand> & commands);

    //  The window's strings a project saves beyond its two; the caller has
    //  the project lock.
    std::map<std::string, std::string>  GetWindowStrings () const;
    void                                SetWindowStrings (const std::map<std::string, std::string> & strings);

    std::mutex  & GetMutex () { return m_projectMutex; }

private:
    struct Level
    {
        DebugProject  project;
        std::string   saved;       // its file's text as last written
    };

    void            Sync                   ();
    void            OpenLevel              (const ProjectScope & scope, const std::optional<DebugProject> & earlier);
    void            CopyItems              (const DebugProject & from, DebugProject & to);
    void            RemoveFrom             (size_t first, std::vector<std::string> & failures);
    void            ApplyInnermostSettings ();
    void            RunStartupCommands     (size_t first);
    bool            TryAllowSwitch         (const ProjectScope & scope);
    void            RunFileRequest         (const std::string & verb, std::string path, Level & level, Reply & reply);
    void            RunKeep                (std::string text, ProjectLevel level, Reply & reply);
    ProjectData     GetProjects            ();
    void            ReportLevels           (Reply & reply);
    void            OpenRequested          ();
    void            ClearRequested         ();
    void            Merge                  ();
    void            Capture                (DebugProject & project);
    void            Publish                ();
    Level         * FindLevel              (ProjectLevel level);
    DebugSession  & GetSession             ();

    static bool         TryKeep   (DebugSession & session, const std::string & kind, const std::string & word, ProjectLevel level);
    static std::string  GetText   (const DebugProject & project);
    static std::string  TakeWord  (std::string & text);

    IDebuggerHost                                           & m_host;
    MachineHost                                             & m_machine;
    DebuggerSettings                                        & m_settings;   // the emulator's preferences have it; saved through the host
    Win32FileSystem                                         & m_debugFiles;
    IShellDebugContext                                      & m_context;
    DebugViewModel                                          & m_viewModel;
    std::unique_ptr<DebugProjectStore>                        m_projectStore;
    std::vector<Level>                                        m_levels;               // the machine's first
    std::vector<DebugProject>                                 m_ended;                // at the last change, for PROJECT MERGE
    std::optional<DebugProject>                               m_toOpen;
    std::optional<ProjectLevel>                               m_toClear;
    bool                                                      m_isMergeOwed          = false;
    bool                                                      m_isStartPending       = false;
    ULONGLONG                                                 m_projectCheckedAt     = 0;
    std::mutex                                                m_projectMutex;
    std::optional<DebugProject>                               m_projectWindowPending;
    std::optional<DebugProject>                               m_projectCopy;          // the innermost project, for the window
    std::optional<std::vector<DebugProject::StartupCommand>>  m_startupPending;
    std::optional<ProgramStarts>                              m_startupStarts;        // the program a startup command loaded
    ProjectSwitchGuard                                        m_switchGuard;
};
