#include "Pch.h"

#include "Debugger/DebuggerController.h"

#include "Core/TextEncoding.h"
#include "Debugger/Channel/GuardedFileSystem.h"
#include "Debugger/Channel/HostAccessGuard.h"
#include "Debugger/Channel/HostAccessPolicy.h"
#include "Debugger/Handlers/ConfigHandlers.h"
#include "Shell/CpuManager.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerController::DebuggerController
//
//  The session starts in whatever state the machine is in. A debugger opened
//  on a game already playing must not stop it, which is why `--debugger` opens
//  at machine start without pausing.
//
////////////////////////////////////////////////////////////////////////////////

DebuggerController::DebuggerController (MachineHost & host, CpuManager & cpuManager, IPipeTransport & transport,
                                        IFileSystem & files, InstanceDescriber describe, uint32_t processId) :
    m_host       (host),
    m_cpuManager (cpuManager),
    m_describe   (std::move (describe)),
    m_processId  (processId),
    m_files      (files),
    m_target     (host),
    m_driver     (host, cpuManager, m_target.GetRunHook()),
    m_server     (transport, *this),
    m_session    (m_target, m_stopConsole, cpuManager.IsPaused() ? RunState::Paused : RunState::FreeRunning)
{
    m_target.SetRunDriver (&m_driver);
    m_session.GetHostFiles().SetFileSystem (&files);
    m_handlers.Attach (m_session);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerController::~DebuggerController
//
////////////////////////////////////////////////////////////////////////////////

DebuggerController::~DebuggerController()
{
    Close();
    m_target.SetRunDriver (nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerController::Open
//
//  The call stack is recorded from here on: the debugger is attached.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DebuggerController::Open()
{
    HRESULT  hr = S_OK;



    hr = m_server.Open();
    CHR (hr);

    m_session.GetCallRecords().SetRecording (true);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerController::Close
//
//  Closes the channel only. See the class comment for why the session, its
//  breakpoints and the machine's pause state are left alone. The call-stack
//  record goes on while history is on (ShellHistory::ServiceCalls).
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerController::Close()
{
    m_server.Close();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerController::Pump
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerController::Pump()
{
    m_server.Pump();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerController::RunLine
//
//  One request's line. A budget the request carried applies to a run this
//  line starts and to nothing after it, so the session's own budget is put
//  back once the line is done; a mode it named likewise applies to this line
//  only and never switches the mode other clients are using.
//
//  The line's host file access goes through the client's policy: the
//  session's file system is wrapped for the line, and the session has the
//  guard, so a command that accesses a host file another way checks it too.
//  The console lines for the access are sent once the line is done.
//
////////////////////////////////////////////////////////////////////////////////

Reply DebuggerController::RunLine (const std::string          & line,
                                   std::optional<CommandMode>   mode,
                                   std::optional<uint64_t>      budget,
                                   const ChannelClient        & client,
                                   bool                         overwrite)
{
    HostAccessPolicy           policy (*m_resolver, GetAllowedFolders (client));
    HostAccessGuard            guard  (policy, client.name, overwrite);
    GuardedFileSystem          guarded (m_files, guard);
    std::vector<std::string>   lines;
    Reply                      reply;
    uint64_t                   owner  = m_nextScriptOwner++;



    NoteDiskFolders();

    m_session.GetHostFiles().SetFileSystem (&guarded);
    m_session.GetHostFiles().SetHostAccessGuard (&guard);
    m_session.SetScriptOwner (owner);

    reply = RunGuardedLine (line, mode, budget);

    m_session.SetScriptOwner (0);
    m_session.GetHostFiles().SetHostAccessGuard (nullptr);
    m_session.GetHostFiles().SetFileSystem (&m_files);

    NotePendingScript (owner, client, overwrite);

    lines = guard.TakeConsoleLines();

    if (!lines.empty() && m_consoleSink)
    {
        m_consoleSink (lines);
    }

    return reply;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerController::NotePendingScript
//
//  Stores the client of a script a line set aside, and removes the clients
//  of scripts that are no longer waiting.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerController::NotePendingScript (uint64_t owner, const ChannelClient & client, bool overwrite)
{
    std::erase_if (m_scriptOwners, [this] (const auto & each) { return !m_session.IsScriptPendingFor (each.first); });

    if (m_session.IsScriptPendingFor (owner))
    {
        m_scriptOwners[owner] = { client, overwrite };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerController::TryRunPendingClientScript
//
//  A script with an owner this controller has no client for is dropped: its
//  lines never run without a policy.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerController::TryRunPendingClientScript()
{
    uint64_t                    owner = m_session.GetPendingScriptOwner();
    auto                        found = m_scriptOwners.find (owner);
    DebugSession::PendingScript script;
    std::vector<std::string>    lines;
    ScriptOwner                 who;
    Reply                       reply;



    if (owner == 0)
    {
        return false;
    }

    m_session.TakePendingScript (script);

    if (found == m_scriptOwners.end())
    {
        return true;
    }

    who = found->second;

    {
        HostAccessPolicy   policy  (*m_resolver, GetAllowedFolders (who.client));
        HostAccessGuard    guard   (policy, who.client.name, who.overwrite);
        GuardedFileSystem  guarded (m_files, guard);

        m_session.GetHostFiles().SetFileSystem (&guarded);
        m_session.GetHostFiles().SetHostAccessGuard (&guard);
        m_session.SetScriptOwner (owner);

        ConfigHandlers::RunScript (m_session, script.content, script.mode, reply);

        m_session.SetScriptOwner (0);
        m_session.GetHostFiles().SetHostAccessGuard (nullptr);
        m_session.GetHostFiles().SetFileSystem (&m_files);

        lines = guard.TakeConsoleLines();
    }

    NotePendingScript (owner, who.client, who.overwrite);

    lines.insert (lines.end(), reply.text.begin(), reply.text.end());

    if (!lines.empty() && m_consoleSink)
    {
        m_consoleSink (lines);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerController::RunGuardedLine
//
////////////////////////////////////////////////////////////////////////////////

Reply DebuggerController::RunGuardedLine (const std::string          & line,
                                          std::optional<CommandMode>   mode,
                                          std::optional<uint64_t>      budget)
{
    std::optional<uint64_t>  previousBudget = m_session.GetBudget();
    CommandMode              lineMode       = mode.value_or (m_session.GetMode());
    Reply                    reply;



    m_linesRun++;

    //  A blank line matters only inside an A block, where it ends the block.
    //  Elsewhere it is nothing, as it is in a batch script.
    if (line.find_first_not_of (" \t\r") == std::string::npos && !m_session.GetInterpreter().IsAssembling())
    {
        reply.command = line;
        return reply;
    }

    if (budget.has_value())
    {
        m_session.SetBudget (*budget == 0 ? std::optional<uint64_t>() : budget);
    }

    reply = m_session.ExecuteLine (line, lineMode);
    m_session.FormatReply (reply, lineMode);

    //  The request's budget is for this line alone, unless the line set a
    //  budget of its own, which then stands.
    if (budget.has_value() && m_session.GetBudget() == (*budget == 0 ? std::optional<uint64_t>() : budget))
    {
        m_session.SetBudget (previousBudget);
    }

    return reply;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerController::RequestPause
//
//  A running machine, in a debugger run or free running, is stopped by the
//  driver at the point in the frame that matches when the pause was asked for,
//  and the driver announces the stop. A machine already paused is stopped where
//  it is, and the session announces that like any other stop.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerController::RequestPause()
{
    if (m_driver.IsRunning() || !m_cpuManager.IsPaused())
    {
        m_driver.Pause();
        return;
    }

    m_cpuManager.SetPaused (true);
    m_session.OnUserPaused();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerController::GetInstance
//
////////////////////////////////////////////////////////////////////////////////

ChannelHello DebuggerController::GetInstance() const
{
    ChannelHello      hello;
    DebugMachineInfo  info = m_target.GetMachineInfo();
    auto              add  = [&hello] (int slot, int drive, const std::string & path)
    {
        //  An empty drive's path is reported as null rather than as an empty
        //  string, so "no disk" differs from a disk with no path.
        hello.disks.push_back ({ slot, drive + 1, path.empty() ? std::optional<std::string>() : std::optional<std::string> (path) });
    };



    for (size_t drive = 0; drive < info.disks.size(); drive++)
    {
        add (DebugMachineInfo::kMainDiskSlot, (int) drive, info.disks[drive]);
    }

    for (const DebugSecondCardDisk & disk : info.secondCardDisks)
    {
        add (disk.slot, disk.drive, disk.path);
    }

    hello.protocol = ChannelProtocol::kProtocolVersion;
    hello.pid      = m_processId;
    hello.mode     = m_session.GetMode();
    hello.isPaused = m_cpuManager.IsPaused();

    if (m_describe)
    {
        m_describe (hello);
    }

    return hello;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerController::WriteConsole
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerController::WriteConsole (const std::vector<std::string> & lines)
{
    if (!lines.empty() && m_consoleSink)
    {
        m_consoleSink (lines);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerController::GetAllowedFolders
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> DebuggerController::GetAllowedFolders (const ChannelClient & client) const
{
    std::vector<std::wstring>  folders = client.allowPaths;
    std::vector<std::wstring>  mounted = GetMountedDiskFolders();
    const DebugSession       & session = m_session;



    folders.insert (folders.end(), mounted.begin(),       mounted.end());
    folders.insert (folders.end(), m_diskFolders.begin(), m_diskFolders.end());

    if (session.GetFiles().HasDebugFile())
    {
        folders.push_back (GetFolder (session.GetFiles().GetDebugFilePath()));
    }

    for (DebugProcessor processor : { DebugProcessor::M6502, DebugProcessor::Z80 })
    {
        for (const DebugSession::SymbolLoad & load : session.GetFiles (processor).GetSymbolLoads())
        {
            folders.push_back (GetFolder (load.path));
        }
    }

    std::erase_if (folders, [] (const std::wstring & folder) { return folder.empty(); });
    return folders;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerController::GetMountedDiskFolders
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> DebuggerController::GetMountedDiskFolders() const
{
    DebugMachineInfo           info    = m_target.GetMachineInfo();
    std::vector<std::wstring>  folders;



    for (const std::string & disk : info.disks)
    {
        if (!disk.empty())
        {
            folders.push_back (GetFolder (TextEncoding::NarrowToWide (disk)));
        }
    }

    for (const DebugSecondCardDisk & disk : info.secondCardDisks)
    {
        if (!disk.path.empty())
        {
            folders.push_back (GetFolder (TextEncoding::NarrowToWide (disk.path)));
        }
    }

    return folders;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerController::NoteDiskFolders
//
//  Before each client line. Without this, a client that ejects the only
//  mounted disk can't insert it again, or any other disk in its folder.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerController::NoteDiskFolders()
{
    for (const std::wstring & folder : GetMountedDiskFolders())
    {
        if (std::ranges::find (m_diskFolders, folder) == m_diskFolders.end())
        {
            m_diskFolders.push_back (folder);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerController::GetFolder
//
//  The folder a file is in; empty for a name with no folder.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DebuggerController::GetFolder (const std::wstring & path)
{
    size_t  slash = path.find_last_of (L"\\/");



    return (slash == std::wstring::npos) ? std::wstring() : path.substr (0, slash);
}
