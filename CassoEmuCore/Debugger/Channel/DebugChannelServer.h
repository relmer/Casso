#pragma once

#include "Debugger/Channel/IDebugCommandRunner.h"
#include "Debugger/Channel/IPipeTransport.h"
#include "Debugger/Channel/McpConsoleLog.h"
#include "Debugger/IDebugNotificationSink.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebugChannelServer
//
//  The debug channel: accepts clients, carries out one request at a time in
//  the order they arrived, answers each to whoever asked, and sends every
//  notification to everyone.
//
//  ONE AT A TIME IN ARRIVAL ORDER is the whole concurrency story, and it is a
//  property of pumping rather than of locking: Pump reads one line, carries it
//  out, and only then reads the next. Several clients cannot interleave halfway
//  through a command because nothing is ever halfway through one.
//
//  NOTIFICATIONS ARRIVE FROM ANOTHER THREAD. The session raises them on the CPU
//  thread while this pumps on its own, so they are queued under a lock and
//  written out from the pump. That is the only shared state here, which is why
//  it is the only lock.
//
//  A HELLO SETS THE CLIENT'S FILE ACCESS. Its name, folders and scripts
//  setting apply to every command the connection sends after it.
//
//  A STOP CAUSED BY A COMMAND NAMES THAT COMMAND. A client that asked for a run
//  can tell its own outcome from one another client started, which it could not
//  do from a notification everybody receives.
//
////////////////////////////////////////////////////////////////////////////////

class DebugChannelServer : public IDebugNotificationSink
{
public:
    //  The most lines one pump runs.
    static constexpr size_t  kMaxLinesPerPump = 64;

    //  The name logged for an MCP client whose hello has no name.
    static constexpr const char * kMcpClientName = "MCP client";

    DebugChannelServer (IPipeTransport & transport, IDebugCommandRunner & runner);

    DebugChannelServer             (const DebugChannelServer &) = delete;
    DebugChannelServer & operator= (const DebugChannelServer &) = delete;

    HRESULT  Open   ();

    //  Accepts whoever arrived, carries out what they sent, and flushes the
    //  notifications either produced. Never blocks.
    void     Pump   ();

    //  Tells every client the channel is going before it goes.
    void     Close  ();

    bool     IsOpen () const { return m_isOpen; }

    //  IDebugNotificationSink, called from the CPU thread.
    void  OnStopped        (const StopEvent & stop) override;
    void  OnResumed        () override;
    void  OnReset          (bool isPowerCycle) override;
    void  OnMachineChanged (const std::string & machineName) override;
    void  OnModeChanged    (CommandMode mode) override;

    //  The messages logging breakpoints wrote at their hits, each a log
    //  notification to the clients whose hello set logs. A pump sends
    //  at most kMaxLogsPerPump of them, then one log record that counts the
    //  rest, so a breakpoint in a tight loop can't fill a client's pipe.
    static constexpr size_t  kMaxLogsPerPump = 256;
    void  SendHitLogs      (const std::vector<std::string> & logs);

private:
    void  HandleLine          (ChannelConnectionId connection, const std::string & line);
    void  HandleRequest       (ChannelConnectionId connection, const ChannelRequest & request);
    void  Queue               (std::string && record);
    void  FlushNotifications  ();
    void  Broadcast           (const std::string & record);
    void  ForgetClosedClients ();

    IPipeTransport            & m_transport;
    IDebugCommandRunner       & m_runner;
    std::atomic<bool>           m_isOpen  = false;

    //  What each connection's hello set; a connection without one has the
    //  defaults. Pump thread only.
    std::map<ChannelConnectionId, ChannelClient>  m_clients;

    //  The console's log of MCP clients' calls. Pump thread only.
    McpConsoleLog               m_mcpLog;

    //  The command whose run is still outstanding, so its stop can name it.
    //  Read and written under the lock, because the stop comes from the CPU
    //  thread and the command was taken on this one.
    std::optional<int64_t>      m_causeId;

    mutable std::mutex          m_lock;
    std::vector<std::string>    m_pending;
    std::vector<std::string>    m_pendingLogs;
    size_t                      m_droppedLogs = 0;
};
