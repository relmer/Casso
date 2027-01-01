#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/LinkProgram.h"
#include "Seams/IByteStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::GetReadyChip
//
//  The chip a Ready's shim version byte indicates by its flags.
//
////////////////////////////////////////////////////////////////////////////////

LinkChip CassoLinkHost::GetReadyChip (Byte flags)
{
    LinkChip  chip = LinkChip::Acia;



    if ((flags & LinkProgram::kNetworkReadyFlags) == LinkProgram::kNetworkReadyFlags)
    {
        chip = LinkChip::Network;
    }
    else if ((flags & LinkProgram::kW5100ReadyFlag) != 0)
    {
        chip = LinkChip::W5100;
    }
    else if ((flags & LinkProgram::kCassetteReadyFlag) != 0)
    {
        chip = LinkChip::Cassette;
    }
    else if ((flags & LinkProgram::kSosReadyFlag) != 0)
    {
        chip = LinkChip::Sos;
    }

    return chip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::UpdateStreamRules
//
//  A Ready turns the rules on or off by its version and chip, and a Virtual
//  block request, from the CassoLink ProDOS disk's driver, turns them off.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkHost::UpdateStreamRules (const CassoLinkPacket & packet)
{
    Word  version = 0;
    bool  hasThem = false;



    if (packet.command == CassoLinkCodec::kVirtualBlock)
    {
        EndStreamRules();
    }
    else if (packet.command == CassoLinkCodec::kReady && IsWholeReady (packet))
    {
        version = (Word) (packet.payload[0] | (packet.payload[1] << 8));
        hasThem = version == LinkProgram::kProgramVersion && version >= m_streamRulesVersion && GetReadyChip (packet.payload[2]) != LinkChip::Cassette;

        if (hasThem)
        {
            m_streamRules = true;
        }
        else
        {
            EndStreamRules();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::EndStreamRules
//
//  Under the send lock, so no heartbeat goes out once this returns.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkHost::EndStreamRules()
{
    std::lock_guard<std::mutex>  lock (m_sendLock);



    m_streamRules = false;
    m_pcTurn      = false;
    m_isAtMain    = false;
    m_isBusySent  = false;
    m_resyncs     = 0;
    m_unconfirmed.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::GetQuietMs
//
//  How long a command's reply can go without a byte in ordinary work, added
//  to kReplyMs before the first resync. The others send a packet at least
//  that often, or a resync does nothing to them.
//
////////////////////////////////////////////////////////////////////////////////

DWORD CassoLinkHost::GetQuietMs (Byte command)
{
    static constexpr DWORD  kFormatMs = 10000;   // the motor, the seek, a turn written, and the track read back
    static constexpr DWORD  kToneMs   = 2000;
    DWORD                   quiet     = 0;



    if (IsDriveTest (command))
    {
        return kDriveTestMs - kReplyMs;
    }

    switch (command)
    {
        case CassoLinkCodec::kFormatTrack:
        case CassoLinkCodec::kTimeDrive:
            quiet = kFormatMs;
            break;

        case CassoLinkCodec::kSessionScreen:
            quiet = kToneMs;
            break;

        default:
            break;
    }

    return quiet;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::GetLongestMs
//
//  The longest a command goes without a packet at its worst: a 5.25 drive's
//  retries and recalibrations on a damaged track, a block device's timeouts,
//  and a krunch's longest file, read, written, and read back.
//
////////////////////////////////////////////////////////////////////////////////

DWORD CassoLinkHost::GetLongestMs (Byte command)
{
    static constexpr DWORD  kDriveMs  = 15000;
    static constexpr DWORD  kBlockMs  = 30000;
    static constexpr DWORD  kKrunchMs = 60000;
    static constexpr DWORD  kOtherMs  = 3000;
    DWORD                   longest   = kOtherMs;



    if (IsDriveTest (command))
    {
        return kDriveTestMs;
    }

    switch (command)
    {
        case CassoLinkCodec::kReadSectors:
        case CassoLinkCodec::kReadCrcs:
        case CassoLinkCodec::kWriteSectors:
        case CassoLinkCodec::kWriteTrack:
        case CassoLinkCodec::kFormatTrack:
        case CassoLinkCodec::kTimeDrive:
        case CassoLinkCodec::kMeasureTrack:
        case CassoLinkCodec::kCapture:
        case CassoLinkCodec::kReadThirteenTrack:
        case CassoLinkCodec::kWriteNibbleTrack:
        case CassoLinkCodec::kWriteRawTrack:
            longest = kDriveMs;
            break;

        case CassoLinkCodec::kListBlocks:
        case CassoLinkCodec::kReadBlocks:
        case CassoLinkCodec::kWriteBlocks:
        case CassoLinkCodec::kEjectDisk:
        case CassoLinkCodec::kSiderProbe:
        case CassoLinkCodec::kWaitForDisk:
            longest = kBlockMs;
            break;

        case CassoLinkCodec::kKrunch:
            longest = kKrunchMs;
            break;

        default:
            break;
    }

    return longest;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::StartTurn
//
//  The next packet is the PC's to send, so heartbeats go out until its first
//  byte. isAtMain is clear after an Acknowledge that requests a packet, when
//  the Apple is in the middle of an operation and can't take another request.
//  The first turn on a real port or socket starts the thread that sends the
//  heartbeats while this PC works and reads nothing.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkHost::StartTurn (bool isAtMain)
{
    if (!m_streamRules)
    {
        return;
    }

    {
        std::lock_guard<std::mutex>  lock (m_sendLock);

        m_nextBeatMs = m_stream->GetTickMs() + kHeartbeatMs;
        m_isAtMain   = isAtMain;
        m_pcTurn     = true;
    }

    if (m_stream->HasRealClock() && !m_beatThread.joinable())
    {
        m_beatThread = std::jthread ([this] (std::stop_token stop) { RunHeartbeats (stop); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::RunHeartbeats
//
//  A heartbeat that fails to send is ignored here: the line is closed, and
//  the next read or packet fails with the reason.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkHost::RunHeartbeats (std::stop_token stop)
{
    static constexpr auto         kPoll = std::chrono::milliseconds (kHeartbeatMs / 5);
    std::unique_lock<std::mutex>  lock  (m_beatLock);
    HRESULT                       hr    = S_OK;



    while (!stop.stop_requested())
    {
        m_beatWake.wait_for (lock, stop, kPoll, [] () { return false; });

        if (!stop.stop_requested())
        {
            hr = SendDueHeartbeat();
            IGNORE_RETURN_VALUE (hr, S_OK);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::SendDueHeartbeat
//
//  Under the send lock with the check of whose turn it is, so none goes out
//  inside a packet or after its first byte. The next is due kHeartbeatMs after
//  this one is written: after a write that took longer than that, one sent
//  at once would be measured by the Apple as the time between two.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::SendDueHeartbeat()
{
    HRESULT                      hr   = S_OK;
    std::lock_guard<std::mutex>  lock (m_sendLock);
    uint64_t                     now  = 0;



    BAIL_OUT_IF (!m_streamRules || !m_pcTurn, S_OK);

    now = m_stream->GetTickMs();
    BAIL_OUT_IF (now < m_nextBeatMs, S_OK);

    hr           = WriteControl (CassoLinkCodec::kStreamHeartbeat);
    m_nextBeatMs = m_stream->GetTickMs() + kHeartbeatMs;
    m_beatUs     = m_stream->GetTickUs();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::GetBeatWaitMs
//
////////////////////////////////////////////////////////////////////////////////

DWORD CassoLinkHost::GetBeatWaitMs()
{
    std::lock_guard<std::mutex>  lock (m_sendLock);
    uint64_t                     now  = m_stream->GetTickMs();



    return now < m_nextBeatMs ? (DWORD) (m_nextBeatMs - now) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::WriteControl
//
//  One of the reserved bytes as it is, or as two characters for a card that
//  uses the text form. The caller has the send lock. A fault's count of the
//  PC's bytes has packets alone, so it is the same with any number of
//  heartbeats.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::WriteControl (Byte value)
{
    HRESULT     hr     = S_OK;
    const Byte  text[] = { (Byte) (kTextHigh | (value >> 4)), (Byte) (kTextLow | (value & 0x0F)) };
    size_t      count  = m_textForm ? sizeof (text) : 1;



    m_sentBytes += count;

    hr = m_stream->Write (m_textForm ? text : &value, count);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::PauseAfterBeat
//
//  A 6551 drops a byte that comes before the last one is read, and the program
//  can take longer than a byte's time to read a heartbeat. A Cancel or a
//  Resync is a single byte, which would be lost, so neither is sent directly
//  after a heartbeat. The caller has the send lock.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkHost::PauseAfterBeat()
{
    static constexpr uint64_t  kReadUs = 5'000;
    uint64_t                   since   = m_beatUs.has_value() ? m_stream->GetTickUs() - *m_beatUs : kReadUs;



    if (since < kReadUs)
    {
        m_stream->Pause (kReadUs - since);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::SendCancel
//
//  A Cancel byte, which the program reads between sectors and at a wait for
//  a packet, or a Cancel packet without the stream rules.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::SendCancel()
{
    HRESULT  hr = S_OK;



    if (!m_streamRules)
    {
        hr = SendPacket (CassoLinkCodec::kCancel, {});
        CHR (hr);
    }
    else
    {
        std::lock_guard<std::mutex>  lock (m_sendLock);

        if (m_trace)
        {
            m_trace (true, "Cancel");
        }

        PauseAfterBeat();

        hr = WriteControl (CassoLinkCodec::kStreamCancel);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::SendResync
//
//  The program drops a partial packet, or ends a write that waits for one,
//  and sends Ready; during drive work it drops the resync. The part of a
//  reply already received here stays in the buffer, as the Apple may only
//  have stopped partway through it. In the PC's turn no reply is due, so a
//  partial packet is noise, and is dropped.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::SendResync()
{
    HRESULT  hr = S_OK;



    if (m_pcTurn)
    {
        m_adtProServer.m_buffer.clear();
        m_textNibble = -1;
    }

    m_resyncs++;
    m_resyncMs = m_stream->GetTickMs();

    if (m_trace)
    {
        m_trace (true, "Resync");
    }

    {
        std::lock_guard<std::mutex>  lock (m_sendLock);

        m_pcTurn   = false;
        m_isAtMain = false;

        PauseAfterBeat();

        hr = WriteControl (CassoLinkCodec::kStreamResync);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::DropToReady
//
//  With a resync due after an earlier one, a whole Ready at the end of the
//  bytes received is that one's reply, and the bytes before it are a packet
//  the Apple sent only part of, so they are dropped. The result is false with
//  no such Ready. This waits for the line to be quiet because a disk with
//  CassoLink on it has a Ready's bytes in the middle of a block.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkHost::DropToReady()
{
    HRESULT                hr       = S_OK;
    std::span<const Byte>  received (m_adtProServer.m_buffer);
    CassoLinkPacket        packet;
    size_t                 consumed = 0;
    size_t                 ready    = 0;
    bool                   complete = false;



    for (size_t at = 1; at < received.size() && ready == 0; at++)
    {
        if (received[at] != CassoLinkCodec::kStart)
        {
            continue;
        }

        //  A damaged packet here isn't complete, so it is passed over.
        hr = CassoLinkCodec::Decode (received.subspan (at), consumed, packet, complete);
        IGNORE_RETURN_VALUE (hr, S_OK);

        if (complete && at + consumed == received.size() && packet.command == CassoLinkCodec::kReady && IsWholeReady (packet))
        {
            ready = at;
        }
    }

    Consume (ready);

    return ready > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::GetResyncDueMs
//
//  When the next resync is due: kReplyMs, and GetQuietMs for the last command,
//  after the last byte either way, and then kResyncMs after each resync or
//  byte that follows it.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t CassoLinkHost::GetResyncDueMs() const
{
    uint64_t  heard = std::max (m_requestEndMs.load(), m_lastHeardMs.load());



    return m_resyncs == 0 ? heard + kReplyMs + GetQuietMs (m_command)
                          : std::max (m_resyncMs, m_lastHeardMs.load()) + kResyncMs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::GetRecoverWaitMs
//
////////////////////////////////////////////////////////////////////////////////

DWORD CassoLinkHost::GetRecoverWaitMs() const
{
    uint64_t  now = m_stream->GetTickMs();
    uint64_t  due = GetResyncDueMs();



    return now < due ? (DWORD) (due - now) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::RecoverTurn
//
//  With a reply or a Ready due and nothing read: a resync when one is due,
//  and ERROR_TIMEOUT when kMostResyncs have had no reply and the command's
//  longest time has passed. Bytes that never make a packet, as noise on the
//  line, end the wait that started at `began` as well.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::RecoverTurn (uint64_t began)
{
    HRESULT   hr      = S_OK;
    uint64_t  now     = m_stream->GetTickMs();
    uint64_t  packet  = std::max (m_requestEndMs.load(), m_packetHeardMs);
    DWORD     limit   = GetLongestMs (m_command) + kReplyMs;
    bool      isDue   = now >= GetResyncDueMs();
    bool      isGone  = isDue && m_resyncs >= kMostResyncs && now >= packet + limit;
    bool      isNoise = now >= std::max (packet, began) + limit + kNoiseMs;
    bool      isReady = isDue && m_resyncs > 0 && DropToReady();



    BAIL_OUT_IF (isReady, S_OK);
    CBREx (!isGone && !isNoise, HRESULT_FROM_WIN32 (ERROR_TIMEOUT));

    if (isDue)
    {
        hr = SendResync();
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::TakeTurn
//
//  After a Ready with no reply due but the Ready itself. A resync sent since
//  a command that ends with a Ready alone means that the Ready is the
//  resync's, and the command may have been lost, so it is sent again.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::TakeTurn()
{
    HRESULT                     hr      = S_OK;
    std::optional<Unconfirmed>  pending = std::exchange (m_unconfirmed, std::nullopt);
    bool                        isLost  = pending.has_value() && m_resyncs > 0;



    m_resyncs           = 0;
    m_isProgramStarting = false;

    CBREx (!isLost || pending->resends < kMaxResends, kLostRequest);

    if (isLost)
    {
        ReportActivity ("Resent a request: the computer did not take it");

        hr = SendPacket (pending->command, pending->payload);
        CHR (hr);

        pending->resends++;
        m_unconfirmed = pending;
    }
    else
    {
        StartTurn (true);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::AwaitTurn
//
//  AwaitReady under the stream rules. A Ready is good until the PC sends a
//  packet, however old it is, so with the PC's turn started this only reads
//  what has arrived: keys, and a newer Ready, which is the one used. In the
//  middle of a write, a resync ends it first. A Ready from another version,
//  as after the Apple starts again, ends the stream rules, and AwaitReady
//  waits for the program loaded.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::AwaitTurn()
{
    HRESULT          hr      = S_OK;
    CassoLinkPacket  packet;
    uint64_t         began   = m_stream->GetTickMs();
    uint64_t         notice  = m_waitObserver ? began + m_waitNoticeMs : UINT64_MAX;
    uint64_t         now     = began;
    DWORD            wait    = 0;
    bool             noticed = false;
    bool             taken   = false;



    m_cancelRequested = false;

    if (m_pcTurn && !m_isAtMain)
    {
        hr = SendResync();
        CHR (hr);
    }

    while (!taken && m_streamRules)
    {
        now  = m_stream->GetTickMs();
        wait = m_pcTurn ? 0 : noticed ? GetRecoverWaitMs() : (DWORD) std::min<uint64_t> (GetRecoverWaitMs(), notice - std::min (notice, now));
        hr   = ReadPacket (wait, packet);

        if (hr == HRESULT_FROM_WIN32 (ERROR_TIMEOUT) && m_pcTurn)
        {
            hr    = S_OK;
            taken = true;
            continue;
        }

        if (hr == HRESULT_FROM_WIN32 (ERROR_TIMEOUT))
        {
            if (!noticed && m_stream->GetTickMs() >= notice)
            {
                noticed = true;
                m_waitObserver (true);
            }

            hr = RecoverTurn (began);
            CHR (hr);
            continue;
        }

        if (hr == HRESULT_FROM_WIN32 (ERROR_INVALID_DATA))
        {
            continue;
        }

        CHR (hr);

        if (IsKeyReport (packet))
        {
            NoteKey (packet);
        }

        if (packet.command == CassoLinkCodec::kReady && IsWholeReady (packet))
        {
            hr = ServeReady (packet);
            CHR (hr);
        }
    }

    if (!taken)
    {
        hr = AwaitReady();
        CHR (hr);
    }

    m_resyncs = 0;

Error:
    if (noticed)
    {
        m_waitObserver (false);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ReadStreamReply
//
//  ReadReply under the stream rules. A valid reply is used even after a
//  resync. A Ready after a resync, or after a Cancel, ends the operation; one
//  with neither was sent before the request, and is passed over. A resync
//  isn't sent for a Set speed, as the Apple may be at the new speed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::ReadStreamReply (CassoLinkPacket & outPacket)
{
    HRESULT   hr         = S_OK;
    uint64_t  began      = m_stream->GetTickMs();
    bool      isReady    = false;
    bool      isReport   = false;
    bool      isCanceled = false;
    bool      isLost     = false;



    do
    {
        isReady  = false;
        isReport = false;
        hr       = ReadPacket (GetRecoverWaitMs(), outPacket);

        if (hr == HRESULT_FROM_WIN32 (ERROR_TIMEOUT) && m_command != CassoLinkCodec::kSetSpeed)
        {
            isReady = true;

            hr = RecoverTurn (began);
            CHR (hr);
            continue;
        }

        CHR (hr);

        isReady  = outPacket.command == CassoLinkCodec::kReady;
        isReport = !m_awaitingKey && IsKeyReport (outPacket);

        if (isReport)
        {
            NoteKey (outPacket);
        }

        //  A Ready from another version is an Apple that started again.
        if (isReady)
        {
            CBREx (m_streamRules, kLostRequest);

            isCanceled = m_cancelRequested.exchange (false);
            isLost     = m_resyncs > 0;
        }

        if (isCanceled || isLost)
        {
            m_resyncs = 0;
            StartTurn (true);
        }

        CBREx (!isCanceled, HRESULT_FROM_WIN32 (ERROR_CANCELLED));
        CBREx (!isLost, kLostRequest);
    }
    while (isReady || isReport);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::SendReadyOnly
//
//  A command whose reply is the Ready after it. The next wait for a Ready
//  reads it, and sends the command again if it was lost.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::SendReadyOnly (Byte command, std::span<const Byte> payload)
{
    HRESULT  hr = S_OK;



    hr = SendPacket (command, payload);
    CHR (hr);

    if (m_streamRules)
    {
        m_unconfirmed = Unconfirmed { command, std::vector<Byte> (payload.begin(), payload.end()), 0 };
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::AnswerBusyTurn
//
//  AnswerBusy under the stream rules: one Idle with a payload byte for each
//  stretch of the PC's work, once the Ready before it arrives, and then
//  heartbeats, which the reads send.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::AnswerBusyTurn (DWORD timeoutMs)
{
    HRESULT          hr     = S_OK;
    const Byte       busy[] = { 1 };
    CassoLinkPacket  packet;



    if (m_pcTurn && m_isAtMain && !m_isBusySent)
    {
        hr = SendReadyOnly (CassoLinkCodec::kIdle, busy);
        CHR (hr);
    }

    hr = ReadPacket (timeoutMs, packet);

    if (hr == HRESULT_FROM_WIN32 (ERROR_TIMEOUT) && !m_pcTurn)
    {
        hr = RecoverTurn (m_stream->GetTickMs());
        CHR (hr);
    }

    BAIL_OUT_IF (hr == HRESULT_FROM_WIN32 (ERROR_TIMEOUT) || hr == HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), S_OK);
    CHR (hr);

    if (IsKeyReport (packet))
    {
        NoteKey (packet);
    }

    if (packet.command == CassoLinkCodec::kReady && IsWholeReady (packet))
    {
        hr = ServeReady (packet);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::FinishOperation
//
//  An Idle without a payload, which clears the program's label and starts
//  the motor's run-on. Without the stream rules an Idle follows each Ready
//  instead, so nothing is sent.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::FinishOperation()
{
    HRESULT  hr = S_OK;



    BAIL_OUT_IF (!m_streamRules, S_OK);

    hr = AwaitReady();
    CHR (hr);

    hr = SendReadyOnly (CassoLinkCodec::kIdle, {});
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::CheckIdleLink
//
//  A quiet Apple is sent a resync kReplyMs after its last packet, and each
//  kResyncMs after that; outLost is set once kMostResyncs have had no Ready.
//  A heartbeat sent isn't counted, or an Apple gone would never be detected.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::CheckIdleLink (bool & outLost)
{
    HRESULT   hr      = S_OK;
    uint64_t  now     = m_stream->GetTickMs();
    uint64_t  due     = m_resyncs == 0 ? std::max (m_packetHeardMs, m_requestEndMs.load()) + kReplyMs : m_resyncMs + kResyncMs;
    bool      isDue   = now >= due;
    bool      isReady = isDue && m_resyncs > 0 && DropToReady();



    outLost = false;
    BAIL_OUT_IF (isReady, S_OK);

    outLost = m_streamRules && isDue && m_resyncs >= kMostResyncs;

    if (m_streamRules && isDue && !outLost)
    {
        hr = SendResync();
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::PromptReady
//
//  A shim, an older program, and the current one all send Ready after a
//  Hello, and its bytes are the same with and without the stream rules. A
//  cassette link has no prompt, as each one is a burst of sound.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::PromptReady()
{
    HRESULT  hr = S_OK;



    BAIL_OUT_IF (m_programChip == LinkChip::Cassette, S_OK);

    hr = SendPacket (CassoLinkCodec::kHello, {});
    CHR (hr);

    m_promptedMs = m_stream->GetTickMs();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::IsPromptDue
//
//  Whether a program just loaded has sent no Ready for kResyncMs. One with
//  the stream rules sends it once, when it starts, so a Hello follows
//  if that one was lost.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkHost::IsPromptDue()
{
    return m_isProgramStarting && m_stream->GetTickMs() - m_promptedMs >= kResyncMs;
}
