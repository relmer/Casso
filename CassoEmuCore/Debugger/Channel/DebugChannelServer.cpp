#include "Pch.h"

#include "Debugger/Channel/DebugChannelServer.h"

#include "Debugger/ReplyJson.h"
#include "Ui/Debugger/ConsoleLinks.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebugChannelServer::DebugChannelServer
//
////////////////////////////////////////////////////////////////////////////////

DebugChannelServer::DebugChannelServer (IPipeTransport & transport, IDebugCommandRunner & runner) :
    m_transport (transport),
    m_runner    (runner)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugChannelServer::Open
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DebugChannelServer::Open()
{
    HRESULT  hr = m_transport.Listen();



    m_isOpen = SUCCEEDED (hr);
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugChannelServer::Pump
//
//  Accept, then one line at a time, then whatever those lines raised.
//
//  THE LINE IS CARRIED OUT BEFORE THE NEXT IS READ. That is what makes
//  arrival order a promise rather than a hope, and it is why two clients
//  cannot interleave halfway through a command.
//
////////////////////////////////////////////////////////////////////////////////

void DebugChannelServer::Pump()
{
    ChannelConnectionId  connection = 0;
    std::string          line;



    if (!m_isOpen)
    {
        return;
    }

    while (m_transport.TryAccept (connection))
    {
        //  Nothing is sent on accept. A client that wants to know what it
        //  reached says hello, and one that does not may go straight to
        //  commands.
    }

    ForgetClosedClients();

    //  A stop raised since the last pump goes out before anything new is
    //  taken on, so a client sees its run end before the answer to whatever
    //  it sent next.
    FlushNotifications();

    //  At most kMaxLinesPerPump lines, so the pump returns to the machine
    //  however fast a client writes; the rest run on the next pump.
    for (size_t handled = 0; handled < kMaxLinesPerPump && m_transport.TryReadLine (connection, line); handled++)
    {
        HandleLine (connection, line);
        FlushNotifications();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugChannelServer::Close
//
//  `closing` is the last record a client receives, so a client can tell the
//  debugger being closed from the pipe breaking under it.
//
////////////////////////////////////////////////////////////////////////////////

void DebugChannelServer::Close()
{
    if (!m_isOpen)
    {
        return;
    }

    FlushNotifications();
    Broadcast (ReplyJson::WriteClosing());

    {
        std::lock_guard<std::mutex>  held (m_lock);

        m_isOpen = false;
        m_pending.clear();
        m_causeId.reset();
    }

    m_clients.clear();
    m_transport.Close();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugChannelServer::HandleLine
//
//  A line that never became a request is answered to whoever sent it, and the
//  connection stays open: one client's malformed line is not everyone's
//  problem, and is not even that client's session.
//
////////////////////////////////////////////////////////////////////////////////

void DebugChannelServer::HandleLine (ChannelConnectionId connection, const std::string & line)
{
    ChannelRequest  request;
    ReplyError      error;



    if (!ChannelProtocol::TryParseRequest (line, request, error))
    {
        m_transport.WriteLine (connection, ChannelProtocol::WriteError (error.label, error.detail));
        return;
    }

    //  The console marks a link with the bytes 1 to 3. A client's text is
    //  written to the console, so those bytes are taken out of it: a link
    //  there is one Casso made.
    for (std::string * text : { &request.line, &request.tool, &request.arguments, &request.client })
    {
        std::erase_if (*text, [] (char ch) { return ch == ConsoleLinks::kOpen || ch == ConsoleLinks::kSplit || ch == ConsoleLinks::kClose; });
    }

    HandleRequest (connection, request);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugChannelServer::HandleRequest
//
////////////////////////////////////////////////////////////////////////////////

void DebugChannelServer::HandleRequest (ChannelConnectionId connection, const ChannelRequest & request)
{
    ChannelHello    hello;
    ChannelClient   client;
    Reply           reply;
    bool            wasRunning = false;
    bool            isRunning  = false;
    Reply           tooLong;
    std::string     json;



    switch (request.type)
    {
    case ChannelRequestType::Hello:
        m_clients[connection] = ChannelClient { request.client, request.allowPaths, request.logs };

        hello    = m_runner.GetInstance();
        hello.id = request.id;
        m_transport.WriteLine (connection, ChannelProtocol::WriteHello (hello));
        return;

    case ChannelRequestType::Pause:
        //  Answered at once rather than when the machine stops. The stop is a
        //  notification, and a client that waited for this reply to mean
        //  "stopped" would wait through the whole of whatever was running.
        m_runner.RequestPause();
        reply.command = "pause";
        m_transport.WriteLine (connection, ReplyJson::WriteReply (reply, request.id));
        return;

    case ChannelRequestType::McpCall:
        //  The client's calls and the lines they run are logged from here on.
        m_clients[connection].isMcp = true;
        client                      = m_clients[connection];

        m_runner.WriteConsole (m_mcpLog.AddCall (client.name.empty() ? std::string (kMcpClientName) : client.name, request.tool, request.arguments));
        reply.command = "mcpCall";
        m_transport.WriteLine (connection, ReplyJson::WriteReply (reply, request.id));
        return;

    default:
        break;
    }

    //  A line can start a run only when none is in progress; the session
    //  answers "already running" otherwise. So a run going before the line is
    //  someone else's -- the window's, another client's -- and this line
    //  neither causes its stop nor has a stop to wait for. Treating it as the
    //  cause made an `R` sent during another's run wait out its timeout and
    //  then pause the machine.
    wasRunning = m_runner.IsRunInProgress();

    //  Named before the line runs, because a synchronous machine can deliver
    //  the stop before RunLine returns.
    if (!wasRunning)
    {
        std::lock_guard<std::mutex>  held (m_lock);

        m_causeId = request.id;
    }

    if (m_clients.contains (connection))
    {
        client = m_clients[connection];
    }

    reply = m_runner.RunLine (request.line, request.mode, request.budget, client, request.overwrite);

    if (client.isMcp && request.isLogged)
    {
        m_runner.WriteConsole (m_mcpLog.AddLine (request.line, reply.text));
    }

    //  A line that started no run, or whose run has already ended, leaves
    //  nothing for a later stop to be caused by. Without this a pause long
    //  after an ordinary `R` would be reported as that `R`'s outcome.
    isRunning = !wasRunning && m_runner.IsRunInProgress();

    if (!wasRunning && !isRunning)
    {
        std::lock_guard<std::mutex>  held (m_lock);

        m_causeId.reset();
    }

    json = ReplyJson::WriteReply (reply, request.id, isRunning);

    //  A client reads lines up to kMaxLineBytes and closes at a longer one.
    //  The command ran; its output is replaced with an error the client
    //  can read.
    if (json.size() >= ChannelProtocol::kMaxLineBytes)
    {
        tooLong.command = reply.command;
        tooLong.mode    = reply.mode;
        tooLong.SetError (CommandStatus::Error, "reply too long", "The output is longer than one reply holds. Ask for a smaller range or fewer lines.");
        tooLong.text = { "Error: " + tooLong.error.label, std::string (7, ' ') + tooLong.error.detail };
        json         = ReplyJson::WriteReply (tooLong, request.id, isRunning);
    }

    m_transport.WriteLine (connection, json);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugChannelServer::OnStopped
//
//  The one notification that names a cause: whichever command's run this
//  ended, if a command started it.
//
////////////////////////////////////////////////////////////////////////////////

void DebugChannelServer::OnStopped (const StopEvent & stop)
{
    std::optional<int64_t>  causeId;



    {
        std::lock_guard<std::mutex>  held (m_lock);

        causeId = m_causeId;
        m_causeId.reset();
    }

    Queue (ReplyJson::WriteStopped (stop, causeId));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugChannelServer::OnResumed
//
////////////////////////////////////////////////////////////////////////////////

void DebugChannelServer::OnResumed()
{
    Queue (ReplyJson::WriteResumed());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugChannelServer::OnReset
//
////////////////////////////////////////////////////////////////////////////////

void DebugChannelServer::OnReset (bool isPowerCycle)
{
    Queue (ReplyJson::WriteReset (isPowerCycle));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugChannelServer::OnMachineChanged
//
////////////////////////////////////////////////////////////////////////////////

void DebugChannelServer::OnMachineChanged (const std::string & machineName)
{
    Queue (ReplyJson::WriteMachineChanged (machineName));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugChannelServer::SendHitLogs
//
////////////////////////////////////////////////////////////////////////////////

void DebugChannelServer::SendHitLogs (const std::vector<std::string> & logs)
{
    std::lock_guard<std::mutex>  locked (m_lock);



    for (const std::string & log : logs)
    {
        if (m_pendingLogs.size() < kMaxLogsPerPump)
        {
            m_pendingLogs.push_back (ReplyJson::WriteHitLog (log));
        }
        else
        {
            m_droppedLogs++;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugChannelServer::OnModeChanged
//
////////////////////////////////////////////////////////////////////////////////

void DebugChannelServer::OnModeChanged (CommandMode mode)
{
    Queue (ReplyJson::WriteModeChanged (mode));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugChannelServer::Queue
//
//  Built on the raising thread and written from the pump, so the transport is
//  only ever touched by one of them.
//
////////////////////////////////////////////////////////////////////////////////

void DebugChannelServer::Queue (std::string && record)
{
    std::lock_guard<std::mutex>  held (m_lock);



    //  A closed channel has nobody to tell, and a record kept until it
    //  opens again would reach its next client as news that is stale.
    if (!m_isOpen)
    {
        return;
    }

    m_pending.push_back (std::move (record));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugChannelServer::FlushNotifications
//
////////////////////////////////////////////////////////////////////////////////

void DebugChannelServer::FlushNotifications()
{
    std::vector<std::string>  records;
    std::vector<std::string>  logs;
    size_t                    dropped = 0;



    {
        std::lock_guard<std::mutex>  locked (m_lock);

        records.swap (m_pending);
        logs.swap (m_pendingLogs);
        dropped       = m_droppedLogs;
        m_droppedLogs = 0;
    }

    if (dropped > 0)
    {
        logs.push_back (ReplyJson::WriteHitLog (std::format ("{} more breakpoint messages were not sent.", dropped)));
    }

    //  The messages go first, only to the clients whose hello set logs, so a
    //  stop a logging breakpoint made follows the message it wrote.
    for (const auto & [connection, client] : m_clients)
    {
        for (const std::string & log : logs)
        {
            if (client.wantsLogs)
            {
                m_transport.WriteLine (connection, log);
            }
        }
    }

    for (const std::string & record : records)
    {
        Broadcast (record);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugChannelServer::Broadcast
//
//  Every client, because a notification answers nobody in particular: a
//  breakpoint one client set stops the machine every client is watching.
//
////////////////////////////////////////////////////////////////////////////////

void DebugChannelServer::Broadcast (const std::string & record)
{
    for (ChannelConnectionId connection : m_transport.GetConnections())
    {
        m_transport.WriteLine (connection, record);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugChannelServer::ForgetClosedClients
//
//  A connection id is never reused, so a hello is dropped only to free it.
//
////////////////////////////////////////////////////////////////////////////////

void DebugChannelServer::ForgetClosedClients()
{
    std::vector<ChannelConnectionId>  open = m_transport.GetConnections();



    std::erase_if (m_clients, [&open] (const auto & entry)
    {
        return std::ranges::find (open, entry.first) == open.end();
    });
}
