#include "Pch.h"

#include "CassoLink/Audio/CassetteByteStream.h"
#include "CassoLink/LinkAudioBootstrap.h"
#include "CassoLink/Session/CassoLinkConnector.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/CassoLinkSearch.h"
#include "Core/TextEncoding.h"
#include "CassoLink/LinkFault.h"
#include "Net/ListenGate.h"
#include "Seams/FaultInjectingByteStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnector::CassoLinkConnector
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkConnector::CassoLinkConnector (CassoLinkSession & session)
    : m_session (session)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnector::StartWithBootstrap
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkConnector::StartWithBootstrap (const CassoLinkSettings & settings, std::shared_ptr<LinkOperation> & outOperation)
{
    HRESULT  hr   = S_OK;
    bool     idle = !m_thread.joinable();



    CBRAEx (idle, E_UNEXPECTED);

    m_bootstrap        = std::make_shared<LinkOperation>();
    m_bootstrap->id    = m_nextId++;
    m_bootstrap->kind  = LinkOperationKind::Bootstrap;
    outOperation       = m_bootstrap;

    hr = m_session.Start (settings);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnector::RunBootstrap
//
//  The loader is typed at the bootstrap speed and sent the shim, and the
//  session then waits on the same line for the shim's Ready. No Apple on any port replies before
//  the loader runs, so a serial link with no port set cannot search: the
//  loader goes to the PC's only COM port, and with none or several the user
//  enters the port.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkConnector::RunBootstrap (std::stop_token stop, LinkOperation & operation)
{
    HRESULT                                      hr         = S_OK;
    std::vector<std::string>                     lines;
    std::vector<Byte>                            transfer;
    std::vector<std::wstring>                    ports;
    bool                                         hasPort    = m_session.m_settings.transport != LinkTransport::Serial || !m_port.empty();
    bool                                         typable    = m_session.m_settings.transport != LinkTransport::Uthernet && m_session.m_settings.transport != LinkTransport::Udp;
    LinkFault                                    fault;
    std::unique_ptr<FaultInjectingByteStream>    faulty;
    IByteStream                                * target     = nullptr;
    std::vector<Byte>                            seen;
    std::string                                  seenText;
    bool                                         isShimSent = false;



    operation.state = LinkOperationState::Running;

    //  The loader is typed into a serial port; an Uthernet II has none.
    if (!typable)
    {
        operation.message = "An Uthernet II link cannot be bootstrapped. Boot the link disk on the computer instead.";
    }

    CBREx (typable, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));

    if (!hasPort)
    {
        hr = m_session.m_factory.ListComPorts (ports);
        IGNORE_RETURN_VALUE (hr, S_OK);
        hr = S_OK;

        if (ports.size() == 1)
        {
            m_port  = ports[0];
            hasPort = true;
        }
        else if (ports.empty())
        {
            operation.message = "No COM port was found to bootstrap the computer on. Connect the serial adapter, then choose Bootstrap again.";
        }
        else
        {
            operation.message = "Enter the COM port the cable is on: choose Edit connection and type it in COM port, such as "
                              + TextEncoding::WideToNarrow (ports[0]) + ".";
        }
    }

    CBREx (hasPort, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    hr = LinkBootstrap::BuildLines (m_session.m_settings.bootstrapScc, lines);
    CHR (hr);

    hr = LinkBootstrap::BuildShimTransfer (m_session.m_settings.bootstrapBaud, transfer);
    CHR (hr);

    m_session.SetState (LinkState::Bootstrapping);

    hr = OpenStream (m_session.m_settings.bootstrapBaud, stop);

    if (FAILED (hr))
    {
        std::lock_guard<std::mutex>  lock (m_lock);

        operation.message = m_openFailure;
    }

    CHR (hr);

    //  A Debug build's next bootstrap fault, counted from the loader's first
    //  byte.
    target = m_stream.get();

    if (LinkFaults::TryTake ({ LinkFault::Source::Bootstrap }, fault))
    {
        faulty = std::make_unique<FaultInjectingByteStream> (*m_stream, fault, [this] (const std::string & text) { m_session.m_sink.OnActivity (text); });
        target = faulty.get();
    }

    hr = LinkBootstrap::Send (*target, lines, m_bootstrapPauseMs, [&stop]() { return stop.stop_requested(); }, m_charPauseUs);
    CHR (hr);

    hr = LinkBootstrap::SendShim (*target, transfer, &seen);

    if (FAILED (hr))
    {
        for (size_t i = 0; i < seen.size() && i < LinkBootstrap::kSeenBytesListed; i++)
        {
            seenText += std::format (" {:02X}", seen[i]);
        }

        m_session.m_sink.OnActivity (seen.empty() ? "No byte arrived from the computer after the loader was typed."
                                                  : std::format ("{} bytes arrived after the loader was typed, none of them the ready byte:{}", seen.size(), seenText));
        operation.message = "The loader was typed, but the computer didn't send its ready byte.";
    }

    CHR (hr);

    m_bootstrapped = true;
    isShimSent     = true;

    //  The shim starts on the open line and sends Ready unprompted. With a
    //  Hello as well, the shim sends a second Ready in reply to the Hello while
    //  the host's reply to the first arrives, and the 6551's one-byte buffer
    //  overruns.
    m_prompted = true;

    hr = Connect (stop, m_session.m_settings.bootstrapBaud);
    CHR (hr);

Error:
    operation.result = hr;
    operation.state  = SUCCEEDED (hr) ? LinkOperationState::Done : LinkOperationState::Failed;

    if (FAILED (hr) && operation.message.empty() && isShimSent)
    {
        operation.message = "The computer's loader started, but the computer didn't answer after CassoLink's first part was sent.";
    }

    if (FAILED (hr) && operation.message.empty())
    {
        operation.message = "The computer did not answer after the bootstrap. Check that IN# with the port or the card's slot, and Ctrl+A 14B, were typed on it.";
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnector::RunCassetteBootstrap
//
//  The program's tape is sent through the cassette link's output, the
//  user having typed the monitor's read command first, and the session then
//  waits for the program's Ready on the same cables. The wait starts once
//  the tape ends, as the stream's reads count from then.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkConnector::RunCassetteBootstrap (std::stop_token stop, LinkOperation & operation)
{
    HRESULT               hr       = S_OK;
    std::vector<double>   halves;
    std::string           command;
    CassetteByteStream  * cassette = nullptr;



    operation.state = LinkOperationState::Running;

    hr = LinkAudioBootstrap::BuildCassetteLinkRecord (halves, command);
    CHR (hr);

    m_session.SetState (LinkState::Bootstrapping);

    hr = OpenStream (m_session.m_settings.baud, stop);
    CHR (hr);

    cassette = dynamic_cast<CassetteByteStream *> (m_stream.get());
    CBREx (cassette != nullptr, E_UNEXPECTED);

    hr = cassette->PlayHalves (halves);
    CHR (hr);

    m_bootstrapped = true;
    m_prompted     = true;

    hr = Connect (stop, m_session.m_settings.baud, (DWORD) cassette->GetPlayingMs());
    CHR (hr);

Error:
    operation.result = hr;
    operation.state  = SUCCEEDED (hr) ? LinkOperationState::Done : LinkOperationState::Failed;

    if (FAILED (hr) && operation.message.empty())
    {
        operation.message = "The computer did not answer after the program was sent. Check that the monitor's read command was typed before the audio started, and that the volume is up.";
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnector::Connect
//
//  A serial line is opened at the bootstrap speed, where a typed-in shim
//  starts, and then at the link's speed, where a shim from a boot disk or a
//  program already loaded runs. A TCP line has no speed of its own; it is
//  opened once, as the Apple end starts at the link's speed. The
//  program is then set to the link's speed, and a serial port opened again
//  at it. A IIgs's port is then set to 230,400 baud.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkConnector::Connect (std::stop_token stop, DWORD openAt, DWORD tapeMs)
{
    HRESULT             hr        = S_OK;
    std::vector<DWORD>  speeds    = { m_session.m_settings.baud };
    ComSettings         search;
    DWORD               opened    = 0;
    size_t              next      = 0;
    uint64_t            deadline  = 0;
    Byte                control   = 0;
    Byte                driveMap  = 0;
    bool                ready     = false;
    bool                hasRules  = false;
    bool                isLost    = false;
    bool                isSettled = false;
    std::wstring        model;
    HRESULT             logged    = S_OK;
    HRESULT             columns   = S_OK;
    HRESULT             left      = S_OK;
    DWORD               linkBaud  = m_session.m_settings.baud;



    //  After a bootstrap the line is open already, at the bootstrap speed.
    //  A line that read the Apple's Ready between attempts stays at its
    //  speed. The bootstrap speed is added only on a line just opened, for
    //  a shim typed in that is waiting at it; on a line open already, and
    //  once ADTPro's client has made a request, an attempt at the bootstrap
    //  speed would garble ADTPro's requests at the link's speed. The port opens
    //  at it after the link's speed, since an Apple that ran the link before
    //  waits at that speed, and a shim typed in at the keyboard is rarer.
    if (openAt != 0)
    {
        speeds = { openAt };
    }
    else if (m_session.m_host && (m_session.m_host->HasClient() || m_session.m_host->HasAdtProClient()))
    {
        speeds = { m_openBaud };
    }
    else if (m_session.m_settings.transport == LinkTransport::Serial && m_session.m_settings.baud != m_session.m_settings.bootstrapBaud && !m_adtPro && !IsLineOpen())
    {
        speeds.push_back (m_session.m_settings.bootstrapBaud);
    }

    //  At 230,400 baud, an interface other than a IIgs's port runs the link
    //  at 115,200, and an Apple that ran the link before waits there.
    if (openAt == 0 && m_session.m_settings.baud == LinkProgram::kIIgsBaud && std::ranges::find (speeds, LinkProgram::kFallbackBaud) == speeds.end())
    {
        speeds.push_back (LinkProgram::kFallbackBaud);
    }

    //  A line kept open between attempts is prompted again on each one. A
    //  boot disk that started after the last prompt -- a universal disk asks
    //  for an address first, and an Apple can be turned off and on with the
    //  line open -- sends no Ready of its own, and was never asked again.
    if (openAt == 0 && IsLineOpen() && m_session.m_host && !m_session.m_host->HasClient() && !m_session.m_host->HasAdtProClient())
    {
        m_prompted = false;
    }

    //  A serial link with no port set finds one, once; the port found is
    //  used again when the line drops.
    if (openAt == 0 && m_session.m_settings.transport == LinkTransport::Serial && m_port.empty())
    {
        m_session.SetState (LinkState::Searching);

        search.hardwareHandshake = m_session.m_settings.hardwareHandshake;

        hr = CassoLinkSearch::Find (m_session.m_factory, search, speeds, CassoLinkSearch::kReplyTimeoutMs, m_port, stop);
        CHR (hr);
    }

    //  With two speeds, the line takes them in turn in slices, so a shim that
    //  starts at either, and sends its Ready about once a second, is read
    //  within a slice or two rather than after half the attempt. Once a shim
    //  is read the line stays at its speed, as the program loads at it. A
    //  tape queued ahead of the attempt plays out before the wait starts.
    deadline = m_session.m_factory.GetTickMs() + tapeMs + m_connectTimeoutMs;

    while (!ready && !stop.stop_requested() && m_session.m_factory.GetTickMs() < deadline)
    {
        DWORD  speed   = speeds[next % speeds.size()];
        DWORD  left    = (DWORD) (deadline - (std::min) (deadline, m_session.m_factory.GetTickMs()));
        DWORD  sliceMs = (speeds.size() > 1) ? (std::min) ({ kSpeedSliceMs, m_connectTimeoutMs / (DWORD) speeds.size(), left }) : left;



        next++;

        if (openAt == 0)
        {
            m_session.SetState (LinkState::Opening);

            hr = OpenStream (speed, stop);
            CHR (hr);
        }

        opened = speed;

        hr = AwaitProgram (stop, sliceMs, ready);
        CHR (hr);

        if (!ready && m_session.m_host->HasClient())
        {
            speeds = { speed };
        }
    }

    CBREx (ready, HRESULT_FROM_WIN32 (ERROR_TIMEOUT));

    //  An Uthernet II, the network cards and the cassette ports have no
    //  speed to set. A Ready read at the link's speed is from a program
    //  running at it, so no speed is set: a Ready sent before the Apple
    //  rebooted would otherwise get a speed change with no reply.
    hasRules = m_session.m_host->HasStreamRules();

    if (m_session.m_settings.transport != LinkTransport::Uthernet && m_session.m_settings.transport != LinkTransport::Udp
        && m_session.m_settings.transport != LinkTransport::Cassette && opened != m_session.m_settings.baud)
    {
        LinkProgram::GetSpeedControl (linkBaud, control);

        hr = m_session.m_host->SetSpeed (control);

        //  An interface other than a IIgs's port sends a NAK for 230,400
        //  baud, and the link runs at 115,200.
        if (hr == S_FALSE)
        {
            linkBaud = LinkProgram::kFallbackBaud;
            LinkProgram::GetSpeedControl (linkBaud, control);

            hr = m_session.m_host->SetSpeed (control);
        }

        //  With the Acknowledge lost, the Apple can be at either speed.
        isLost = hasRules && (hr == HRESULT_FROM_WIN32 (ERROR_TIMEOUT) || hr == HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
        hr     = isLost ? S_OK : hr;
        CHR (hr);
    }

    if (m_session.m_settings.transport == LinkTransport::Serial && opened != linkBaud)
    {
        hr = OpenAtLinkSpeed (stop, hasRules, isLost, opened, linkBaud);
        CHR (hr);
    }

    for (int attempt = 0; attempt < kFastTries && !isSettled; attempt++)
    {
        hr = TryFastSpeed (stop, linkBaud, isSettled);
        CHR (hr);
    }

    driveMap = m_session.m_host->GetClient().driveMap;
    model    = m_session.m_host->GetClient().GetModelName();

    //  What was read before is read again: the line may have dropped in the
    //  middle of a write, or the disks may have been changed while it was
    //  down.
    for (int i = 0; i < CassoLinkSessionTypes::kDriveCount; i++)
    {
        m_session.m_disks[(size_t) i]->Clear();
        m_session.m_listings[(size_t) i].reset();
    }

    m_driveMap = driveMap;
    m_linkBaud = linkBaud;

    {
        std::lock_guard<std::mutex>  lock (m_lock);

        m_modelName = model;
        m_client    = m_session.m_host->GetClient();
    }

    m_session.SetState (LinkState::Ready);

    columns = m_session.m_host->SetColumns (!m_session.m_settings.use40);
    IGNORE_RETURN_VALUE (columns, S_OK);

    //  After a Full Send that ended with CE closed or the line down, the
    //  Apple is on the session's screen; the standard screen is drawn again
    //  either way.
    left = m_session.m_host->ClearSessionScreen();
    IGNORE_RETURN_VALUE (left, S_OK);

    logged = LogOnApple ("PC connected");
    IGNORE_RETURN_VALUE (logged, S_OK);

Error:
    //  With no Apple on it, the line stays open, and the wait before the
    //  next attempt serves it. After a load that stopped partway, the
    //  Apple's shim can be at another speed, so the line is closed, and the
    //  next attempt opens it at each speed again.
    if (hr == HRESULT_FROM_WIN32 (ERROR_TIMEOUT) && IsLineOpen() && m_state != LinkState::LoadingProgram)
    {
        m_session.SetState (LinkState::Disconnected);
    }
    else if (FAILED (hr))
    {
        m_session.Disconnect();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnector::OpenAtLinkSpeed
//
//  The port opened again at the link's speed, after a Set speed. It has a new
//  host, and the link is ready once the program's Ready arrives on it. An
//  older program sends Ready again after each second with no reply. One with
//  the stream rules sends it once, maybe before the port is open, so a Hello
//  is sent for another. With the Set speed's Acknowledge lost, the Apple can
//  be at either speed: the port opens at the new one and then at `opened`,
//  the old one, and the link goes on at the speed with a Ready.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkConnector::OpenAtLinkSpeed (std::stop_token stop, bool hasRules, bool isLost, DWORD opened, DWORD & ioLinkBaud)
{
    static constexpr DWORD  kSpeedTryMs = 3000;
    HRESULT                 hr          = S_OK;
    bool                    ready       = false;



    hr = OpenStream (ioLinkBaud, stop);
    CHR (hr);

    m_prompted = !hasRules;

    hr = AwaitProgram (stop, isLost ? kSpeedTryMs : m_connectTimeoutMs, ready);
    CHR (hr);

    if (!ready && isLost)
    {
        hr = OpenStream (opened, stop);
        CHR (hr);

        hr = AwaitProgram (stop, m_connectTimeoutMs, ready);
        CHR (hr);

        ioLinkBaud = opened;
    }

    CBREx (ready, HRESULT_FROM_WIN32 (ERROR_TIMEOUT));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnector::TryFastSpeed
//
//  A link at 115,200 baud, the fastest speed in the settings, set to 230,400
//  on a IIgs's port, whose 8530 is the one chip with the rate. An Apple with
//  another serial card in that slot sends a NAK, and the link goes on at
//  115,200.
//
//  A PC's port may not open at the rate, or its cable or adapter may be too
//  slow for it, and then no Ready arrives. The link goes back to 115,200, and
//  so does the program, once it receives a few bytes that aren't a packet. The
//  rate is then off for the session. When the Apple's reply to the Set speed
//  was lost, the rate stays on, and outIsSettled is false.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkConnector::TryFastSpeed (std::stop_token stop, DWORD & ioLinkBaud, bool & outIsSettled)
{
    static constexpr DWORD  kFastTryMs = 3000;
    HRESULT                 hr         = S_OK;
    HRESULT                 tried      = S_OK;
    LinkTransport           transport  = m_session.m_settings.transport;
    bool                    hasSpeed   = transport == LinkTransport::Serial || transport == LinkTransport::Emulated;
    bool                    isTried    = hasSpeed && ioLinkBaud == LinkProgram::kFallbackBaud && !m_isFastSpeedOff && m_session.m_host->HasStreamRules() && m_session.m_host->GetClient().IsIIgs();
    bool                    isLost     = false;
    bool                    ready      = false;
    Byte                    control    = 0;



    outIsSettled = true;
    BAIL_OUT_IF (!isTried, S_OK);

    LinkProgram::GetSpeedControl (LinkProgram::kIIgsBaud, control);

    hr = m_session.m_host->SetSpeed (control);
    BAIL_OUT_IF (hr == S_FALSE, S_OK);

    //  With the Acknowledge lost, the Apple can be at either speed.
    isLost = hr == HRESULT_FROM_WIN32 (ERROR_TIMEOUT) || hr == HRESULT_FROM_WIN32 (ERROR_INVALID_DATA);
    hr     = isLost ? S_OK : hr;
    CHR (hr);

    tried = OpenStream (LinkProgram::kIIgsBaud, stop);

    if (SUCCEEDED (tried))
    {
        m_prompted = false;
        tried      = AwaitProgram (stop, kFastTryMs, ready);
    }

    if (SUCCEEDED (tried) && ready)
    {
        ioLinkBaud = LinkProgram::kIIgsBaud;
    }
    else
    {
        m_isFastSpeedOff = !isLost;
        outIsSettled     = !isLost;

        hr = OpenStream (LinkProgram::kFallbackBaud, stop);
        CHR (hr);

        m_prompted = false;

        hr = AwaitProgram (stop, m_connectTimeoutMs, ready);
        CHR (hr);

        CBREx (ready, HRESULT_FROM_WIN32 (ERROR_TIMEOUT));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnector::NoteOperation
//
//  At 230,400 baud, a line lost before the session's first transfer ends
//  turns the rate off for the session, as a cable can pass a short packet and
//  not a long one. After a transfer that works, a lost line has another cause.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnector::NoteOperation (bool isLineLost, bool isTransfer)
{
    if (m_linkBaud != LinkProgram::kIIgsBaud)
    {
        return;
    }

    m_isFastSpeedOff    = m_isFastSpeedOff || (isLineLost && !m_isFastSpeedProven);
    m_isFastSpeedProven = m_isFastSpeedProven || (isTransfer && !isLineLost);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnector::IsProbed
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnector::IsProbed (LinkTransport transport, bool adtPro, bool stopRequested)
{
    bool  typable = transport == LinkTransport::Serial || transport == LinkTransport::Emulated;



    return typable && !adtPro && !stopRequested;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnector::ConnectOrBootstrap
//
//  A serial or emulated line with no Apple answering is probed for one
//  waiting at a prompt, which is then bootstrapped as if Bootstrap had been
//  chosen.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkConnector::ConnectOrBootstrap (std::stop_token stop)
{
    HRESULT  hr       = S_OK;
    HRESULT  probed   = S_OK;
    HRESULT  reopened = S_OK;
    bool     waiting  = false;



    hr = Connect (stop);
    BAIL_OUT_IF (SUCCEEDED (hr) || !IsProbed (m_session.m_settings.transport, m_adtPro, stop.stop_requested()), hr);

    probed = ProbeForPrompt (stop, waiting);

    //  The probe left the line at the bootstrap speed. A boot disk's shim
    //  sends its Ready at the link's speed every second or so, and the line
    //  goes back to that speed for the wait before the next attempt, so a
    //  Ready sent during the wait is read rather than lost.
    if (SUCCEEDED (probed) && !waiting && m_session.m_settings.transport == LinkTransport::Serial && m_session.m_settings.baud != m_session.m_settings.bootstrapBaud)
    {
        reopened = OpenStream (m_session.m_settings.baud, stop);
        IGNORE_RETURN_VALUE (reopened, S_OK);
    }

    BAIL_OUT_IF (FAILED (probed) || !waiting, hr);

    m_bootstrap       = std::make_shared<LinkOperation>();
    m_bootstrap->id   = m_nextId++;
    m_bootstrap->kind = LinkOperationKind::Bootstrap;

    hr = RunBootstrap (stop, *m_bootstrap);
    m_session.m_sink.OnDone (m_bootstrap);
    m_bootstrap.reset();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnector::ProbeForPrompt
//
//  On a COM port, the probe goes to the port the search found, or to the
//  PC's only COM port. Ctrl-X first discards what earlier attempts typed into the input
//  line. Nothing else on the line sends $A5 unprompted: the shim and the
//  program send packets, which start with a command byte.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkConnector::ProbeForPrompt (std::stop_token stop, bool & outWaiting)
{
    HRESULT                    hr       = S_OK;
    std::vector<std::wstring>  ports;
    std::vector<std::string>   lines;
    Byte                       got[64]  = {};
    size_t                     read     = 0;
    uint64_t                   deadline = 0;



    outWaiting = false;

    if (m_session.m_settings.IsComPort() && m_port.empty())
    {
        hr = m_session.m_factory.ListComPorts (ports);
        CHR (hr);
        BAIL_OUT_IF (ports.size() != 1, S_OK);

        m_port = ports[0];
    }

    hr = OpenStream (m_session.m_settings.bootstrapBaud, stop);
    CHR (hr);

    lines.assign (std::begin (kPromptProbe), std::end (kPromptProbe));
    lines.insert (lines.begin(), LinkBootstrap::kCancelLine);

    hr = LinkBootstrap::Send (*m_stream, lines, m_bootstrapPauseMs,
                              [&stop]() { return stop.stop_requested(); }, m_charPauseUs);
    CHR (hr);

    deadline = m_stream->GetTickMs() + kPromptProbeWaitMs;

    while (!outWaiting && !stop.stop_requested() && m_stream->GetTickMs() < deadline)
    {
        hr = m_stream->Read (got, sizeof (got), 100, read);
        CHR (hr);

        outWaiting = std::find (got, got + read, LinkBootstrap::kLoaderReady) != got + read;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnector::LogOnApple
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkConnector::LogOnApple (const std::string & text)
{
    HRESULT     hr  = S_OK;
    SYSTEMTIME  now = {};



    GetLocalTime (&now);

    hr = m_session.m_host->SendLog (now.wHour, now.wMinute, text);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnector::IsLineOpen
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnector::IsLineOpen() const
{
    return m_session.m_host && m_stream && !m_stream->IsClosed();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnector::ServeUntilRetry
//
//  The line, while it is open, is served until the next attempt is due, a
//  request is queued or the Apple's Ready arrives; with no line open, the
//  wait is only for the next attempt or a request.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnector::ServeUntilRetry (std::stop_token stop)
{
    uint64_t deadline = m_session.m_factory.GetTickMs() + m_retryMs;
    bool     queued   = false;
    bool     ready    = false;
    HRESULT  hr       = S_OK;



    while (!stop.stop_requested() && !queued && !ready && m_session.m_factory.GetTickMs() < deadline)
    {
        if (!m_session.m_host)
        {
            std::unique_lock<std::mutex>  lock (m_lock);

            m_session.m_factory.WaitIdle (m_wake, lock, stop, m_retryMs, [this] () { return !m_queue.empty(); });
            break;
        }

        hr = m_session.m_host->ServeOne (CassoLinkSession::kIdlePollMs);

        if (FAILED (hr))
        {
            m_session.Disconnect();
            continue;
        }

        ready = m_session.m_host->HasClient();

        {
            std::lock_guard<std::mutex>  lock (m_lock);

            queued = !m_queue.empty();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnector::ServeAdtPro
//
//  Casso's operations have no client here, so any queued fails at once.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnector::ServeAdtPro (std::stop_token stop)
{
    HRESULT  hr = S_OK;



    while (!stop.stop_requested())
    {
        {
            std::lock_guard<std::mutex>  lock (m_lock);

            for (const std::shared_ptr<LinkOperation> & queued : m_queue)
            {
                queued->result  = HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED);
                queued->message = "An ADTPro-compatible server serves only ADTPro's client.";
                queued->state   = LinkOperationState::Failed;
                m_session.m_sink.OnDone (queued);
            }

            m_queue.clear();
        }

        if (!IsLineOpen())
        {
            m_session.SetState (LinkState::Opening);

            hr = OpenStream (m_session.m_settings.baud, stop);

            if (FAILED (hr))
            {
                m_lostReason = CassoLinkSession::DescribeLineFailure (hr);
                m_session.SetState (LinkState::Disconnected);

                {
                    std::unique_lock<std::mutex>  lock (m_lock);

                    m_session.m_factory.WaitIdle (m_wake, lock, stop, m_retryMs, [] () { return false; });
                }

                continue;
            }

            m_session.SetState (LinkState::WaitingForReady);
        }

        hr = m_session.m_host->ServeOne (CassoLinkSession::kIdlePollMs);

        if (FAILED (hr))
        {
            m_lostReason = CassoLinkSession::DescribeLineFailure (hr);
            m_session.Disconnect();
            continue;
        }

        if (m_session.m_host->HasAdtProClient() && m_state != LinkState::Ready)
        {
            m_session.SetState (LinkState::Ready);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnector::OpenStream
//
//  A serial port at the given speed; the TCP transports connect, or, for a
//  Wi-Fi modem, wait for it to connect. An ADTPro server over Ethernet binds
//  UDP port kAdtProUdpPort once the firewall gate admits it. A host engine is made for each new
//  stream.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkConnector::OpenStream (DWORD baud, std::stop_token stop)
{
    HRESULT                       hr        = S_OK;
    std::unique_ptr<IByteStream>  stream;
    ComSettings                   com;
    std::string                   host;
    uint16_t                      port      = 0;
    size_t                        colon     = m_session.m_settings.address.rfind (':');
    unsigned                      parsed    = 0;
    std::from_chars_result        digits    = {};
    bool                          addressed = false;
    bool                          reusable  = IsLineOpen() && (!m_session.m_settings.IsComPort() || m_openBaud == baud);
    bool                          admitted  = false;
    HostSocketKind                kind      = HostSocketKind::Tcp;



    //  A line open already at the speed is used as it is, so no byte from
    //  the Apple is dropped while the line is closed and opened again.
    BAIL_OUT_IF (reusable, S_OK);

    {
        std::lock_guard<std::mutex>  lock (m_lock);

        if (m_stream)
        {
            m_stream->Close();
        }

        m_session.m_host.reset();
        m_stream.reset();
    }

    if (m_session.m_settings.transport == LinkTransport::Cassette)
    {
        hr = m_session.m_factory.OpenCassette (m_session.m_settings.cassetteAudio.output, m_session.m_settings.cassetteAudio.input, stream);
        CHR (hr);
    }
    else if (m_session.m_settings.transport == LinkTransport::AdtProUdp)
    {
        kind = HostSocketKind::Udp;
        port = CassoLinkSettings::kAdtProUdpPort;

        admitted = m_session.m_gate == nullptr || m_session.m_gate->Admits (kind, port);
        CBREx (admitted, kDeferredByFirewall);

        hr = m_session.m_factory.OpenUdpServer (port, stream);
        CHR (hr);
    }
    else if (m_session.m_settings.IsComPort())
    {
        com.baud              = baud;
        com.hardwareHandshake = m_session.m_settings.hardwareHandshake;

        hr = m_session.m_factory.OpenComPort (m_port, com, stream);
        CHR (hr);
    }
    else
    {
        //  The address comes from the saved settings, so a damaged one fails
        //  the connection rather than throwing.
        if (colon != std::string::npos)
        {
            digits = std::from_chars (m_session.m_settings.address.data() + colon + 1, m_session.m_settings.address.data() + m_session.m_settings.address.size(), parsed);
        }

        addressed = colon != std::string::npos && digits.ec == std::errc() && digits.ptr == m_session.m_settings.address.data() + m_session.m_settings.address.size()
                 && parsed >= 1 && parsed <= 65535;
        CBREx (addressed, E_INVALIDARG);

        host = m_session.m_settings.address.substr (0, colon);
        port = (uint16_t) parsed;

        if (m_session.m_settings.transport == LinkTransport::WifiModem)
        {
            admitted = m_session.m_gate == nullptr || m_session.m_gate->Admits (HostSocketKind::Tcp, port);
            CBREx (admitted, kDeferredByFirewall);

            hr = m_session.m_factory.ListenTcp (port, m_session.m_settings.transport, stream);
        }
        else if (m_session.m_settings.transport == LinkTransport::Udp)
        {
            hr = m_session.m_factory.OpenUdp (host, port, stream);
        }
        else
        {
            hr = m_session.m_factory.ConnectTcp (host, port, stop, stream);
        }

        CHR (hr);
    }

    {
        std::lock_guard<std::mutex>  lock (m_lock);

        m_stream         = std::shared_ptr<IByteStream> (std::move (stream));
        m_session.m_host = std::make_unique<CassoLinkHost> (m_stream, m_session.m_folder, [] ()
        {
            SYSTEMTIME  now = {};

            GetLocalTime (&now);
            return CassoLinkAdtProServer::GetProDosDateTime (now);
        });

        m_session.m_host->SetActivitySink ([this] (const std::string & text) { m_session.m_sink.OnActivity (text); });
        m_session.m_host->SetTraceSink    ([this] (bool sent, const std::string & text) { m_session.m_sink.OnTrace (sent, text); });
        m_session.m_host->SetSendProgressSink ([this] (const std::string & fileName, int blocksSent, int totalBlocks, bool isComplete) { m_session.m_sink.OnAdtProSend (fileName, blocksSent, totalBlocks, isComplete); });
        m_session.m_host->SetReceiveSink      ([this] (size_t bytes, size_t requests) { m_session.m_sink.OnReceived (bytes, requests); });
        m_session.m_host->SetVirtualSink  ([this] (const std::wstring & model) { m_session.OnVirtualServed (model); });
        m_session.m_host->SetProgramChip (CassoLinkSession::GetLinkChip (m_session.m_settings.transport));
        m_session.m_host->SetFaultProgram (LinkFaults::IsEnabled());
        m_session.m_host->SetFreeCardIgnored (LinkFaults::IsFreeCardIgnored());
        m_session.m_host->SetBlockCrc     (!m_session.m_settings.IsEthernet());
        m_session.m_host->SetClients (CassoLinkSession::GetServedClients (m_session.m_settings.transport));
        m_session.m_host->SetDatagramReplies (m_session.m_settings.transport == LinkTransport::AdtProUdp);
        m_session.m_host->SetVirtualDrives (&m_session.m_virtualDrives);
        m_session.m_host->SetStreamRulesVersion (m_streamRulesVersion);
        m_openBaud = baud;
        m_prompted = false;

        //  DSR is judged on each line from its own first on: a USB serial
        //  adapter just opened reports DSR off until its driver polls it,
        //  which on a line opened again would read as the Apple gone.
        m_peerSeen       = false;
        m_peerOffSinceMs = 0;
    }

Error:
    {
        std::lock_guard<std::mutex>  lock (m_lock);

        m_openFailure = FAILED (hr) ? DescribeOpenFailure (hr, kind, port, m_session.m_settings.IsComPort() ? m_port : std::wstring()) : std::string();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnector::GetLineBaud
//
////////////////////////////////////////////////////////////////////////////////

DWORD CassoLinkConnector::GetLineBaud() const
{
    if (m_session.m_settings.IsEthernet() || m_session.m_settings.transport == LinkTransport::Cassette)
    {
        return 0;
    }

    return m_linkBaud;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnector::DescribeOpenFailure
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkConnector::DescribeOpenFailure (HRESULT hr, HostSocketKind kind, uint16_t port, const std::wstring & comPort)
{
    const char  * protocol = (kind == HostSocketKind::Udp) ? "UDP" : "TCP";
    std::string   text;



    if (hr == HRESULT_FROM_WIN32 (WSAEADDRINUSE))
    {
        text = std::format ("{} port {} is in use by another program.", protocol, port);
    }
    else if (hr == kDeferredByFirewall)
    {
        text = std::format ("{} port {} isn't open yet, because Windows Firewall would block it. Allow it in Windows Firewall to open it.", protocol, port);
    }
    else if (hr == HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED) && !comPort.empty())
    {
        text = std::format ("{} is in use by another program.", TextEncoding::WideToNarrow (comPort));
    }
    else
    {
        text = "The connection could not be opened: " + CassoLinkSession::DescribeLineFailure (hr) + ".";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnector::AwaitProgram
//
//  Serves the line until the current program sends Ready, the shim's Ready
//  having the program loaded on the way.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkConnector::AwaitProgram (std::stop_token stop, DWORD timeoutMs, bool & outReady)
{
    static constexpr uint64_t  kPromptIntervalMs = 1000;



    HRESULT  hr        = S_OK;
    uint64_t deadline  = m_session.m_factory.GetTickMs() + timeoutMs;
    uint64_t prompted  = 0;
    bool     repeating = false;
    bool     waiting   = false;
    bool     isDue     = false;



    outReady = false;
    m_session.SetState (LinkState::WaitingForReady);

    while (!outReady && !stop.stop_requested() && m_session.m_factory.GetTickMs() < deadline)
    {
        //  No prompt is sent on a cassette link. There, a prompt is a burst
        //  of sound from the PC's speakers each second, and the program
        //  loaded from tape sends its Ready unprompted.
        waiting = !m_session.m_host->HasClient() && !m_session.m_host->HasAdtProClient()
               && m_session.m_settings.transport != LinkTransport::Cassette;

        //  An Apple that sent its Ready before the line was open sends no
        //  other until a packet arrives, and is prompted for one, once for each
        //  line opened. A prompt is an envelope, which ADTPro's client, idle on
        //  the same line, would read as the start of its next reply.
        //
        //  The prompt is sent again each second until a Ready arrives or the
        //  attempt ends: an Apple that boots its disk after the first prompt
        //  doesn't send a Ready unprompted, and the first step of a universal
        //  disk written before it took any byte as the PC could miss the
        //  Hello's start byte at 115,200 baud. A prompt goes out only between
        //  packets, since ServeOne reads a whole one, so a Ready on its way
        //  is read before the next prompt.
        isDue = waiting && (!m_prompted || (repeating && m_session.m_factory.GetTickMs() - prompted >= kPromptIntervalMs));

        if (isDue || m_session.m_host->IsPromptDue())
        {
            hr = m_session.m_host->PromptReady();
            CHR (hr);

            m_prompted = true;
            repeating  = true;
            prompted   = m_session.m_factory.GetTickMs();
        }

        hr = m_session.m_host->ServeOne (CassoLinkSession::kIdlePollMs);
        CHR (hr);

        //  ADTPro's client is served for as long as it is there, rather
        //  than dropped when Casso's program does not answer.
        if (m_session.m_host->HasAdtProClient())
        {
            m_adtPro = true;
            deadline = m_session.m_factory.GetTickMs() + timeoutMs;
        }

        if (m_session.m_host->HasClient())
        {
            m_adtPro = false;
            outReady = m_session.m_host->GetClient().programVersion == LinkProgram::kProgramVersion;

            if (!outReady)
            {
                m_session.SetState (LinkState::LoadingProgram);
            }
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnector::IsPeerGone
//
//  A serial line whose DSR was on, as the Apple's DTR is while its 6551 is
//  set up, and has been off for kPeerOffMs: the Apple was reset or turned
//  off. A USB serial adapter can report DSR off for a millisecond at a time
//  on a line that is up, many times a second, so one reading off does not
//  count. A cable that does not wire the line has it off throughout. The
//  Apple then counts as gone only by CassoLinkHost::CheckIdleLink, or by
//  its silence when its program is older than the stream rules.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnector::IsPeerGone()
{
    bool      ready = false;
    bool      known = m_stream && m_stream->TryGetPeerReady (ready);
    uint64_t  now   = m_session.m_factory.GetTickMs();



    m_peerSeen = m_peerSeen || (known && ready);

    if (!known || ready)
    {
        m_peerOffSinceMs = 0;
    }
    else if (m_peerOffSinceMs == 0)
    {
        m_peerOffSinceMs = now;
    }

    return m_peerSeen && m_peerOffSinceMs != 0 && now - m_peerOffSinceMs >= kPeerOffMs;
}
