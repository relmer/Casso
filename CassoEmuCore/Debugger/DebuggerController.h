#pragma once

#include "Debugger/CallStackHistory.h"
#include "Debugger/Channel/DebugChannelServer.h"
#include "Debugger/Channel/IDebugCommandRunner.h"
#include "Debugger/Channel/Win32HostPathResolver.h"
#include "Debugger/CpuManagerRunDriver.h"
#include "Debugger/DebugHandlerSet.h"
#include "Debugger/DebugSession.h"
#include "Debugger/DebugStopConsole.h"
#include "Debugger/MachineDebugTarget.h"
#include "Debugger/Reverse/ReverseStopTest.h"
#include "Debugger/TraceFinder.h"
#include "Debugger/TraceRowMap.h"

class CpuManager;
class IPipeTransport;
class MachineHost;





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerController
//
//  The debugger inside a running emulator: one session over the machine, the
//  run driver that executes its runs on the CPU thread, and the channel server
//  clients reach it through.
//
//  OPENING AND CLOSING ARE ABOUT THE CHANNEL, NOT THE SESSION. Open starts the
//  server; Close sends `closing`, drops every client and stops listening. The
//  session outlives both, so breakpoints a client set stay armed and a paused
//  machine stays paused -- a debugger closed to free the pipe is not a request
//  to forget where the user was, and reopening finds everything as it was left.
//
//  Everything here runs on the CPU thread. Pump is called once per frame, and
//  a command carried out from it runs where the machine is safe to touch, so
//  neither the session nor the driver needs a lock.
//
////////////////////////////////////////////////////////////////////////////////

class DebuggerController : public IDebugCommandRunner
{
public:
    //  Fills in what the handshake reports about this instance that the
    //  controller cannot know itself: the window title, the machine and the
    //  disks. The rest -- process id, protocol, mode, paused -- it supplies.
    using InstanceDescriber = std::function<void (ChannelHello & hello)>;

    //  `files` is what file commands (SYM LOAD, BLOAD, BSAVE, the Monitor's R
    //  and W) read and write through; it must outlive the controller.
    DebuggerController (MachineHost & host, CpuManager & cpuManager, IPipeTransport & transport,
                        IFileSystem & files, InstanceDescriber describe, uint32_t processId);
    ~DebuggerController() override;

    DebuggerController             (const DebuggerController &) = delete;
    DebuggerController & operator= (const DebuggerController &) = delete;

    HRESULT  Open    ();
    void     Close   ();
    bool     IsOpen  () const { return m_server.IsOpen(); }

    //  The messages logging breakpoints wrote, to the channel's clients.
    void     SendHitLogs (const std::vector<std::string> & logs) { m_server.SendHitLogs (logs); }

    //  Once per frame, on the CPU thread. A closed controller does nothing.
    void     Pump    ();

    //  The count of lines RunLine has run. A caller compares it across a
    //  pump to find whether the pump ran a client's command.
    uint64_t GetLinesRun () const { return m_linesRun; }

    DebugSession         & GetSession   () { return m_session; }
    MachineDebugTarget   & GetTarget    () { return m_target; }
    CpuManagerRunDriver  & GetRunDriver () { return m_driver; }

    //  Rebuilds the session's call record from history when it starts mid-run.
    CallStackHistory     & GetCallHistory () { return m_callHistory; }
    TraceFinder          & GetTraceFinder () { return m_traceFinder; }

    //  The trace pane's rows while it skips routines.
    TraceRowMap          & GetTraceRows   () { return m_traceRows; }

    //  The session's stop conditions, as reverse continue tests them.
    IReverseStopTest     & GetReverseStopTest () { return m_reverseStopTest; }

    // IDebugCommandRunner
    Reply         RunLine      (const std::string          & line,
                                std::optional<CommandMode>   mode,
                                std::optional<uint64_t>      budget,
                                const ChannelClient        & client,
                                bool                         overwrite) override;
    void          RequestPause    () override;
    bool          IsRunInProgress () const override { return m_driver.IsRunning(); }
    ChannelHello  GetInstance     () const override;
    void          WriteConsole    (const std::vector<std::string> & lines) override;

    //  The rest of a script a channel client's line set aside when it
    //  started a run, run under that client's file access policy as its
    //  first lines were. Its text goes to the console sink. False when the
    //  script waiting is not a channel client's.
    bool          TryRunPendingClientScript ();

    //  Where the console lines for a stop and for a channel client's host file
    //  access go: the debugger window's console. None by default.
    using ConsoleSink = std::function<void (const std::vector<std::string> & lines)>;

    void          SetConsoleSink      (ConsoleSink sink)               { m_consoleSink = std::move (sink); m_stopConsole.SetWriter (m_consoleSink); }

    //  The host file system the access policy resolves paths on; a test
    //  supplies a fake one.
    void          SetHostPathResolver (IHostPathResolver & resolver)   { m_resolver = &resolver; }

    //  The folders a channel client's line may read and write besides
    //  Documents\Casso: the mounted disks', those of disks that were mounted
    //  when an earlier line ran, the debug and symbol files', and the client's
    //  `allowPaths`.
    std::vector<std::wstring>  GetAllowedFolders (const ChannelClient & client) const;

private:
    Reply                RunGuardedLine (const std::string          & line,
                                         std::optional<CommandMode>   mode,
                                         std::optional<uint64_t>      budget);

    struct ScriptOwner
    {
        ChannelClient  client;
        bool           overwrite = false;
    };

    void                 NotePendingScript (uint64_t owner, const ChannelClient & client, bool overwrite);

    //  Adds the mounted disks' folders to the ones that remain allowed after
    //  an eject.
    void                       NoteDiskFolders       ();
    std::vector<std::wstring>  GetMountedDiskFolders () const;

    static std::wstring  GetFolder      (const std::wstring & path);

    MachineHost          & m_host;
    CpuManager           & m_cpuManager;
    InstanceDescriber      m_describe;
    uint32_t               m_processId = 0;
    uint64_t               m_linesRun  = 0;
    IFileSystem          & m_files;
    Win32HostPathResolver  m_win32Resolver;
    IHostPathResolver    * m_resolver  = &m_win32Resolver;
    ConsoleSink            m_consoleSink;

    std::vector<std::wstring>        m_diskFolders;

    std::map<uint64_t, ScriptOwner>  m_scriptOwners;
    uint64_t                         m_nextScriptOwner = 1;

    //  Declared in construction order: the session attaches itself to the
    //  target, and the server gets the session's notifications through
    //  m_stopConsole.
    MachineDebugTarget     m_target;
    CpuManagerRunDriver    m_driver;
    DebugChannelServer     m_server;
    DebugStopConsole       m_stopConsole { m_server };
    DebugSession           m_session;
    DebugHandlerSet        m_handlers;

public:
    const DebugHandlerSet  & GetHandlers () const { return m_handlers; }
    DebugHandlerSet        & GetHandlers ()       { return m_handlers; }

private:
    ReverseStopTest        m_reverseStopTest { m_session };
    CallStackHistory       m_callHistory     { m_host, m_session };
    TraceFinder            m_traceFinder;
    TraceRowMap            m_traceRows;
};
