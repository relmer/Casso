#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "Seams/FaultInjectingByteStream.h"
#include "CassoLink/CassoLinkPacketText.h"
#include "Seams/IByteStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::CassoLinkHost
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkHost::CassoLinkHost (std::shared_ptr<IByteStream> stream, ICassoLinkFolder & folder, ClockFn clock) :
    m_stream (std::move (stream)),
    m_folder (folder),
    m_clock  (std::move (clock))
{
    m_lastHeardMs   = m_stream->GetTickMs();
    m_packetHeardMs = m_lastHeardMs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::Fill
//
//  outFilled is clear when the timeout passes first. During the PC's turn the
//  wait is in slices, with a heartbeat sent as each one is due.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::Fill (size_t count, DWORD timeoutMs, bool & outFilled)
{
    HRESULT   hr       = S_OK;
    Byte      chunk[4096];
    size_t    got      = 0;
    bool      closed   = false;
    bool      beating  = false;
    uint64_t  deadline = m_stream->GetTickMs() + timeoutMs;
    uint64_t  now      = 0;
    DWORD     wait     = timeoutMs;



    outFilled = false;

    hr = FlushReply();
    CHR (hr);

    while (m_adtProServer.m_buffer.size() < count)
    {
        beating = m_streamRules && m_pcTurn;

        if (beating)
        {
            hr = SendDueHeartbeat();
            CHR (hr);

            now  = m_stream->GetTickMs();
            wait = std::min ((DWORD) (deadline - std::min (deadline, now)), GetBeatWaitMs());
        }

        hr = m_stream->Read (chunk, sizeof (chunk), wait, got);
        CHR (hr);

        closed = got == 0 && m_stream->IsClosed();
        CBREx (!closed, HRESULT_FROM_WIN32 (ERROR_BROKEN_PIPE));

        if (got == 0 && beating && m_stream->GetTickMs() < deadline)
        {
            continue;
        }

        BAIL_OUT_IF (got == 0, S_OK);

        m_lastHeardMs = m_stream->GetTickMs();
        m_receivedBytes += got;
        m_adtProServer.ReportReceived (got, 0);
        TakeReceived (std::span<const Byte> (chunk, got));
    }

    outFilled = true;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::DiscardReceived
//
//  The bytes received and not yet read, and those the line has now, up to
//  kDiscardReads reads of it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::DiscardReceived()
{
    HRESULT  hr  = S_OK;
    Byte     chunk[4096];
    size_t   got = sizeof (chunk);



    m_adtProServer.m_buffer.clear();
    m_textNibble = -1;

    for (int read = 0; read < kDiscardReads && got > 0; read++)
    {
        hr = m_stream->Read (chunk, sizeof (chunk), 0, got);
        CHR (hr);

        m_receivedBytes += got;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::GetSilenceMs
//
////////////////////////////////////////////////////////////////////////////////

DWORD CassoLinkHost::GetSilenceMs() const
{
    return (DWORD) std::min<uint64_t> (m_stream->GetTickMs() - m_lastHeardMs, MAXDWORD);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::StartThroughput
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkHost::StartThroughput (DWORD baud)
{
    m_sentBytes      = 0;
    m_receivedBytes  = 0;
    m_countingFromMs = m_stream->GetTickMs();
    m_lineBaud       = baud;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::GetThroughput
//
////////////////////////////////////////////////////////////////////////////////

LinkThroughput CassoLinkHost::GetThroughput() const
{
    LinkThroughput  figures;



    figures.sentBytes     = m_sentBytes;
    figures.receivedBytes = m_receivedBytes;
    figures.elapsedMs     = m_stream->GetTickMs() - m_countingFromMs;
    figures.baud          = m_lineBaud;

    return figures;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::IsClockedByReads
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkHost::IsClockedByReads() const
{
    return m_stream->IsClockedByReads();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::Consume
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkHost::Consume (size_t count)
{
    m_adtProServer.m_buffer.erase (m_adtProServer.m_buffer.begin(), m_adtProServer.m_buffer.begin() + (ptrdiff_t) std::min (count, m_adtProServer.m_buffer.size()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ReadPacket
//
//  ERROR_TIMEOUT when the packet is not whole within the timeout, and
//  ERROR_INVALID_DATA for a damaged packet, whose bytes are dropped. The
//  timeout is for the whole packet, so bytes that arrive slowly and never
//  make one end the wait on time; they stay for the next read.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::ReadPacket (DWORD timeoutMs, CassoLinkPacket & outPacket)
{
    HRESULT    hr       = S_OK;
    size_t     consumed = 0;
    bool       complete = false;
    bool       filled   = false;
    ULONGLONG  deadline = 0;
    ULONGLONG  now      = 0;



    //  Another thread's read waits for a running drive test's Status, which
    //  the drive test's thread reads.
    WaitForDriveTest();

    deadline = m_stream->GetTickMs() + timeoutMs;

    for (;;)
    {
        hr = CassoLinkCodec::Decode (m_adtProServer.m_buffer, consumed, outPacket, complete);
        Consume (consumed);
        CHR (hr);

        if (complete)
        {
            m_lastPacketMs  = m_stream->GetTickMs();
            m_packetHeardMs = m_lastPacketMs;
            UpdateStreamRules (outPacket);
            TraceReceived (outPacket);
        }

        BAIL_OUT_IF (complete, S_OK);

        now = m_stream->GetTickMs();

        hr = Fill (m_adtProServer.m_buffer.size() + 1, now < deadline ? (DWORD) (deadline - now) : 0, filled);
        CHR (hr);
        CBREx (filled, HRESULT_FROM_WIN32 (ERROR_TIMEOUT));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::Send
//
//  One write for the whole of `bytes`, which are escaped under the stream
//  rules, and then put in the text form for a card that uses it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::Send (std::span<const Byte> bytes)
{
    std::lock_guard<std::mutex>  lock (m_sendLock);
    static constexpr uint64_t    kLineBitsPerByte = 10;
    static constexpr uint64_t    kMsPerSecond     = 1000;
    std::vector<Byte>            escaped;
    std::vector<Byte>            text;
    DWORD                        baud             = m_lineBaud;



    m_lastPacketMs = m_stream->GetTickMs();
    m_pcTurn       = false;
    m_isAtMain     = false;

    if (m_datagramReplies)
    {
        m_pendingReply.insert (m_pendingReply.end(), bytes.begin(), bytes.end());
        return S_OK;
    }

    if (m_streamRules)
    {
        CassoLinkCodec::EscapeStream (bytes, escaped);
        bytes = escaped;
    }

    if (m_textForm)
    {
        text.reserve (bytes.size() * 2);

        for (Byte b : bytes)
        {
            text.push_back ((Byte) (kTextHigh | (b >> 4)));
            text.push_back ((Byte) (kTextLow  | (b & 0x0F)));
        }

        bytes = text;
    }

    m_sentBytes   += bytes.size();
    m_requestEndMs = m_lastPacketMs + (baud == 0 ? 0 : bytes.size() * kLineBitsPerByte * kMsPerSecond / baud);

    if (m_pcFault.IsArmed())
    {
        return FaultInjectingByteStream::WriteWithFault (*m_stream, m_pcFault, bytes, m_adtProServer.m_activity);
    }

    return m_stream->Write (bytes.data(), bytes.size());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::FlushReply
//
//  The reply gathered since the last read, as one datagram behind the next
//  packet number. ADTPro's Ethernet client drops a datagram whose number
//  matches the one before it, so every datagram takes a new one.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::FlushReply()
{
    HRESULT            hr = S_OK;
    std::vector<Byte>  datagram;



    {
        std::lock_guard<std::mutex>  lock (m_sendLock);

        BAIL_OUT_IF (m_pendingReply.empty(), S_OK);

        m_packetNumber++;
        CassoLinkCodec::EncodeAdtProDatagram (m_packetNumber, m_pendingReply, datagram);
        m_pendingReply.clear();
    }

    m_sentBytes += datagram.size();

    hr = m_stream->Write (datagram.data(), datagram.size());
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::SendByte
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::SendByte (Byte value)
{
    return Send (std::span<const Byte> (&value, 1));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ReadSectors
//
//  Each operation is sent again when the client did not take its request,
//  up to kMaxResends times; every operation can be repeated safely.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::ReadSectors (Byte drive, Byte track, std::span<const Byte> sectors, std::vector<Byte> & outData, CassoLinkStatus & outStatus)
{
    std::vector<bool>  read;



    return ReadSectors (drive, track, sectors, outData, read, outStatus);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ReadSectors
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::ReadSectors (Byte drive, Byte track, std::span<const Byte> sectors, std::vector<Byte> & outData, std::vector<bool> & outRead, CassoLinkStatus & outStatus)
{
    return Resend ([&] () { return ReadSectorsOnce (drive, track, sectors, outData, outRead, outStatus); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ReadCrcs
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::ReadCrcs (Byte drive, Byte track, std::span<const Byte> sectors, std::vector<Word> & outCrcs, std::vector<bool> & outRead, CassoLinkStatus & outStatus)
{
    return Resend ([&] () { return ReadCrcsOnce (drive, track, sectors, outCrcs, outRead, outStatus); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ReadCrcsOnce
//
//  Three bytes a sector: its CRC, low byte first, and whether it was read.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::ReadCrcsOnce (Byte drive, Byte track, std::span<const Byte> sectors, std::vector<Word> & outCrcs, std::vector<bool> & outRead, CassoLinkStatus & outStatus)
{
    constexpr size_t   kEntryBytes = 3;
    HRESULT            hr          = S_OK;
    std::vector<Byte>  request     = { GetRequestDrive (drive), track, (Byte) sectors.size() };
    CassoLinkPacket    packet;
    bool               valid       = false;



    outCrcs.assign (sectors.size(), 0);
    outRead.assign (sectors.size(), false);
    outStatus = {};

    request.insert (request.end(), sectors.begin(), sectors.end());
    request.insert (request.end(), { m_progressStart, m_progressEnd });

    hr = AwaitRequest();
    CHR (hr);

    hr = SendPacket (CassoLinkCodec::kReadCrcs, request);
    CHR (hr);

    for (;;)
    {
        hr = ReadReply (packet);
        CHR (hr);

        if (packet.command == CassoLinkCodec::kStatus)
        {
            hr = ReadStatus (packet, outStatus);
            CHR (hr);
            break;
        }

        valid = packet.command == CassoLinkCodec::kSectorCrcs && packet.payload.size() == sectors.size() * kEntryBytes;
        CBREx (valid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        for (size_t i = 0; i < sectors.size(); i++)
        {
            outCrcs[i] = (Word) (packet.payload[i * kEntryBytes] | (packet.payload[i * kEntryBytes + 1] << 8));
            outRead[i] = packet.payload[i * kEntryBytes + 2] != 0;
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::SendSectors
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::SendSectors (Byte command, std::vector<Byte> request, Byte track, std::span<const Byte> sectors,
                                    std::span<const Byte> data, CassoLinkStatus & outStatus, std::span<const Byte> trailer)
{
    return Resend ([&] () { return SendSectorsOnce (command, request, track, sectors, data, outStatus, trailer); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::FormatTrack
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::FormatTrack (Byte drive, Byte track, Byte volume, CassoLinkStatus & outStatus, Byte gap)
{
    return Resend ([&] () { return FormatTrackOnce (drive, track, volume, outStatus, gap); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::TimeDrive
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::TimeDrive (Byte drive, Byte track, Byte revolutions, double & outRevolutionMs, CassoLinkStatus & outStatus)
{
    return Resend ([&] () { return TimeDriveOnce (drive, track, revolutions, outRevolutionMs, outStatus); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ReadSectorsOnce
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::ReadSectorsOnce (Byte drive, Byte track, std::span<const Byte> sectors, std::vector<Byte> & outData, std::vector<bool> & outRead, CassoLinkStatus & outStatus)
{
    HRESULT            hr        = S_OK;
    std::vector<Byte>  request   = { GetRequestDrive (drive), track, (Byte) sectors.size() };
    CassoLinkPacket    packet;
    std::vector<Byte>  one (kSectorSize);
    Byte               gotTrack  = 0;
    Byte               gotSector = 0;
    size_t             next      = 0;
    bool               isData    = false;
    bool               matches   = false;



    outData.assign (sectors.size() * kSectorSize, 0);
    outRead.assign (sectors.size(), false);
    outStatus = {};

    request.insert (request.end(), sectors.begin(), sectors.end());
    request.insert (request.end(), { m_progressStart, m_progressEnd });

    hr = AwaitRequest();
    CHR (hr);

    hr = SendPacket (CassoLinkCodec::kReadSectors, request);
    CHR (hr);

    for (;;)
    {
        hr = ReadReply (packet);
        CHR (hr);

        if (packet.command == CassoLinkCodec::kStatus)
        {
            hr = ReadStatus (packet, outStatus);
            CHR (hr);
            break;
        }

        isData = packet.command == CassoLinkCodec::kSectorData || packet.command == CassoLinkCodec::kSectorBlank;
        CBREx (isData, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        hr = CassoLinkCodec::ParseSectorData (packet, gotTrack, gotSector, one);
        CHR (hr);

        //  The sectors not read are skipped, so the packet is the next of the
        //  request's sectors with its number.
        while (next < sectors.size() && sectors[next] != gotSector)
        {
            next++;
        }

        matches = gotTrack == track && next < sectors.size();
        CBREx (matches, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        std::copy (one.begin(), one.end(), outData.begin() + (ptrdiff_t) (next * kSectorSize));
        outRead[next] = true;
        next++;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::WriteSectors
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::WriteSectors (Byte drive, Byte track, std::span<const Byte> sectors, std::span<const Byte> data, CassoLinkStatus & outStatus)
{
    std::vector<Byte>  request = { drive, track, (Byte) sectors.size() };



    request.insert (request.end(), sectors.begin(), sectors.end());

    return SendSectors (CassoLinkCodec::kWriteSectors, std::move (request), track, sectors, data, outStatus);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::WriteTrack
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::WriteTrack (Byte drive, Byte track, Byte volume, std::span<const Byte> data, CassoLinkStatus & outStatus, Byte gap)
{
    std::array<Byte, 16>  physicals = {};
    const Byte            trailer[] = { gap };



    for (size_t i = 0; i < physicals.size(); i++)
    {
        physicals[i] = (Byte) i;
    }

    return SendSectors (CassoLinkCodec::kWriteTrack, { drive, track, volume }, track, physicals, data, outStatus, trailer);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::Exit
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::Exit()
{
    HRESULT  hr = S_OK;



    hr = AwaitReady();
    CHR (hr);

    hr = SendPacket (CassoLinkCodec::kExit, {});
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::TimeDriveOnce
//
//  Each marker is timed as it is read. A packet in place of a marker is the
//  Status of a track with no sector 0, which ends the markers.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::TimeDriveOnce (Byte drive, Byte track, Byte revolutions, double & outRevolutionMs, CassoLinkStatus & outStatus)
{
    HRESULT          hr        = S_OK;
    const Byte       request[] = { drive, track, revolutions, m_progressStart, m_progressEnd };
    CassoLinkPacket  packet;
    uint64_t         firstUs   = 0;
    uint64_t         lastUs    = 0;
    int              marks     = 0;
    bool             filled    = false;



    outRevolutionMs = 0.0;
    outStatus       = {};

    hr = AwaitRequest();
    CHR (hr);

    hr = SendPacket (CassoLinkCodec::kTimeDrive, request);
    CHR (hr);

    while (marks < revolutions)
    {
        hr = Fill (1, m_streamRules ? kReplyMs + GetQuietMs (CassoLinkCodec::kTimeDrive) : m_adtProServer.m_operationTimeoutMs, filled);
        CHR (hr);

        //  The markers have stopped, so the wait for the Status goes on with
        //  its resyncs.
        if (!filled && m_streamRules)
        {
            break;
        }

        CBREx (filled, HRESULT_FROM_WIN32 (ERROR_TIMEOUT));

        if (m_adtProServer.m_buffer.front() != CassoLinkCodec::kTimeMark)
        {
            break;
        }

        lastUs  = m_stream->GetTickUs();
        firstUs = (marks == 0) ? lastUs : firstUs;

        Consume (1);
        marks++;
    }

    hr = ReadReply (packet);
    CHR (hr);

    hr = ReadStatus (packet, outStatus);
    CHR (hr);

    if (marks >= 2 && outStatus.error == 0)
    {
        outRevolutionMs = (double) (lastUs - firstUs) / 1000.0 / (double) (marks - 1);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::MeasureTrack
//
//  A track read overwrites the measure module on the Apple, so it is loaded
//  again when needed before each request.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::MeasureTrack (Byte drive, Byte track, TrackMeasure & outMeasure, CassoLinkStatus & outStatus)
{
    HRESULT  hr = S_OK;



    hr = EnsureMeasure();
    CHR (hr);

    hr = Resend ([&] () { return MeasureTrackOnce (drive, track, outMeasure, outStatus); });
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::EnsureMeasure
//
//  The SOS build doesn't take modules, and replies to Measure track itself.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::EnsureMeasure()
{
    HRESULT            hr     = S_OK;
    std::vector<Byte>  module;



    BAIL_OUT_IF (m_programChip == LinkChip::Sos, S_OK);

    hr = LinkProgram::BuildMeasureModule (module, m_programChip, m_faultProgram);
    CHR (hr);

    hr = EnsureModule (module);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::MeasureTrackOnce
//
//  Track measure, then the Status; a track with no sector 0 has the Status
//  alone.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::MeasureTrackOnce (Byte drive, Byte track, TrackMeasure & outMeasure, CassoLinkStatus & outStatus)
{
    constexpr size_t  kMeasureBytes = 5;
    HRESULT           hr            = S_OK;
    const Byte        request[]     = { GetRequestDrive (drive), track, m_progressStart, m_progressEnd };
    CassoLinkPacket   packet;
    bool              valid         = false;



    outMeasure = {};
    outStatus  = {};

    hr = AwaitRequest();
    CHR (hr);

    hr = SendPacket (CassoLinkCodec::kMeasureTrack, request);
    CHR (hr);

    hr = ReadReply (packet);
    CHR (hr);

    if (packet.command == CassoLinkCodec::kTrackMeasure)
    {
        valid = packet.payload.size() == kMeasureBytes;
        CBREx (valid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        outMeasure.fromStep = (Word) (packet.payload[0] | (packet.payload[1] << 8));
        outMeasure.turn     = (Word) (packet.payload[2] | (packet.payload[3] << 8));
        outMeasure.volume   = packet.payload[4];

        hr = ReadReply (packet);
        CHR (hr);
    }

    hr = ReadStatus (packet, outStatus);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::Krunch
//
//  Two Readies in a row after Krunch progress are a Status lost on the line:
//  the Apple took the request, and sending it again would run a second
//  krunch against a directory that no longer matches.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::Krunch (Byte drive, Word directoryCrc, const KrunchProgressFn & progress, CassoLinkStatus & outStatus)
{
    HRESULT  hr    = S_OK;
    bool     taken = false;
    bool     lost  = true;



    for (int sent = 0; sent <= kMaxResends && lost; sent++)
    {
        hr   = KrunchOnce (drive, directoryCrc, progress, outStatus, taken);
        lost = hr == kLostRequest && !taken;

        if (lost && m_adtProServer.m_activity)
        {
            m_adtProServer.m_activity ("Resent a request: the computer did not take it");
        }
    }

    hr = (hr == kLostRequest && taken) ? HRESULT_FROM_WIN32 (ERROR_INVALID_DATA) : hr;
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::KrunchOnce
//
//  A damaged packet is dropped and the next one read, as the Apple sends
//  nothing again. outTaken is set by the first Krunch progress, which the
//  Apple sends once it has read the directory, or by a damaged packet, which
//  may have been one.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::KrunchOnce (Byte drive, Word directoryCrc, const KrunchProgressFn & progress, CassoLinkStatus & outStatus, bool & outTaken)
{
    HRESULT          hr         = S_OK;
    const Byte       request[]  = { drive, (Byte) (directoryCrc & 0xFF), (Byte) (directoryCrc >> 8) };
    CassoLinkPacket  packet;
    bool             isProgress = false;



    outStatus = {};
    outTaken  = false;

    hr = AwaitRequest();
    CHR (hr);

    hr = SendPacket (CassoLinkCodec::kKrunch, request);
    CHR (hr);

    for (;;)
    {
        hr = ReadReply (packet);

        if (hr == HRESULT_FROM_WIN32 (ERROR_INVALID_DATA))
        {
            outTaken = true;
            continue;
        }

        CHR (hr);

        if (packet.command == CassoLinkCodec::kStatus)
        {
            hr = ReadStatus (packet, outStatus);
            CHR (hr);
            break;
        }

        isProgress = packet.command == CassoLinkCodec::kKrunchProgress && packet.payload.size() == 2;
        CBREx (isProgress, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        outTaken = true;

        if (progress)
        {
            progress (packet.payload[0], packet.payload[1]);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ComputeFormatGap
//
//  A sector without its gap is 14 address bytes and 349 data bytes, 32
//  cycles each, and 5 self-sync bytes, 40 each; each gap byte is 40. The
//  margin is about 1% of a revolution, for the drive's drift and the eight
//  cycles at each page the stream crosses.
//
////////////////////////////////////////////////////////////////////////////////

Byte CassoLinkHost::ComputeFormatGap (double revolutionMs)
{
    constexpr double  kSectorCycles = 14.0 * 32.0 + 5.0 * 40.0 + 349.0 * 32.0;
    constexpr double  kMarginCycles = 2400.0;
    double            room          = revolutionMs * kCpuCyclesPerMs - kMarginCycles - 16.0 * kSectorCycles;
    int               gap           = (int) std::floor (room / (16.0 * 40.0));



    return (Byte) std::clamp (gap, 4, 40);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::SendSectorsOnce
//
//  A write's request, then each sector the client requests by an
//  Acknowledge, until its Status.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::SendSectorsOnce (Byte command, std::vector<Byte> request, Byte track, std::span<const Byte> sectors,
                                    std::span<const Byte> data, CassoLinkStatus & outStatus, std::span<const Byte> trailer)
{
    HRESULT            hr       = S_OK;
    std::vector<Byte>  encoded;
    CassoLinkPacket    packet;
    size_t             index    = 0;
    size_t             sends    = 0;
    size_t             limit    = sectors.size() * (kMaxResends + 1);
    bool               sized    = data.size() == sectors.size() * kSectorSize;
    bool               isAck    = false;
    bool               listed   = false;



    outStatus = {};

    CBRAEx (sized, E_INVALIDARG);

    request.insert (request.end(), { m_progressStart, m_progressEnd });
    request.insert (request.end(), trailer.begin(), trailer.end());

    hr = AwaitRequest();
    CHR (hr);

    hr = SendPacket (command, request);
    CHR (hr);

    m_writing = true;

    //  Each Acknowledge from the client has the number of the sector to
    //  send, again after a damaged copy; a Status ends the operation.
    for (;;)
    {
        hr = ReadReply (packet);
        CHR (hr);

        if (packet.command == CassoLinkCodec::kStatus)
        {
            hr = ReadStatus (packet, outStatus);
            CHR (hr);
            break;
        }

        isAck = packet.command == CassoLinkCodec::kAcknowledge && packet.payload.size() == 3;
        CBREx (isAck, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        if (m_cancelRequested)
        {
            hr = SendCancel();
            CHR (hr);
            continue;
        }

        StartTurn (false);

        index = (size_t) (std::find (sectors.begin(), sectors.end(), packet.payload[1]) - sectors.begin());
        listed = index < sectors.size();
        CBREx (listed, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        ReportNak (packet, std::format ("track {}, sector {}", track, sectors[index]));

        sends++;
        CBREx (sends <= limit, HRESULT_FROM_WIN32 (ERROR_RETRY));

        encoded.clear();

        //  Write sectors takes each sector as its nibbles, written as they
        //  arrive; Write track takes the bytes, formatted with the track.
        //  A sector of one value goes to Write track as its numbers and the
        //  value.
        if (command == CassoLinkCodec::kWriteSectors)
        {
            hr = CassoLinkCodec::EncodeSectorNibbles (track, sectors[index], data.subspan (index * kSectorSize, kSectorSize), encoded);
        }
        else if (IsBlank (data.subspan (index * kSectorSize, kSectorSize)))
        {
            hr = CassoLinkCodec::EncodeSectorBlank (track, sectors[index], data[index * kSectorSize], encoded);
        }
        else
        {
            hr = CassoLinkCodec::EncodeSectorData (track, sectors[index], data.subspan (index * kSectorSize, kSectorSize), encoded);
        }

        CHR (hr);

        hr = Send (encoded);
        CHR (hr);
    }

Error:
    m_writing = false;

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::FormatTrackOnce
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::FormatTrackOnce (Byte drive, Byte track, Byte volume, CassoLinkStatus & outStatus, Byte gap)
{
    HRESULT          hr        = S_OK;
    const Byte       request[] = { drive, track, volume, m_progressStart, m_progressEnd, gap };
    CassoLinkPacket  packet;



    outStatus = {};

    hr = AwaitRequest();
    CHR (hr);

    hr = SendPacket (CassoLinkCodec::kFormatTrack, request);
    CHR (hr);

    hr = ReadReply (packet);
    CHR (hr);

    hr = ReadStatus (packet, outStatus);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::SetSpeed
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::SetSpeed (Byte control)
{
    HRESULT          hr        = S_OK;
    const Byte       request[] = { control };
    CassoLinkPacket  packet;
    bool             acked     = false;
    bool             refused   = false;



    hr = AwaitReady();
    CHR (hr);

    hr = SendPacket (CassoLinkCodec::kSetSpeed, request);
    CHR (hr);

    hr = ReadReply (packet);
    CHR (hr);

    acked   = packet.command == CassoLinkCodec::kAcknowledge && !packet.payload.empty() && packet.payload[0] == CassoLinkCodec::kAck;
    refused = packet.command == CassoLinkCodec::kAcknowledge && !packet.payload.empty() && packet.payload[0] == CassoLinkCodec::kNak;
    CBREx (acked || refused, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    //  A NAK is a speed the interface doesn't have, and the speed is as it was.
    hr = acked ? S_OK : S_FALSE;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::SendLabel
//
//  Anything outside printable ASCII is drawn as a question mark.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::SendLabel (const std::string & text)
{
    HRESULT            hr    = S_OK;
    std::vector<Byte>  label;



    for (char ch : text)
    {
        if (label.size() == CassoLinkCodec::kLabelLength)
        {
            break;
        }

        label.push_back (ToAppleChar (ch, false));
    }

    hr = AwaitReady();
    CHR (hr);

    hr = SendReadyOnly (CassoLinkCodec::kLabel, label);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::SendDriveNote
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::SendDriveNote (Byte drive, const std::string & text)
{
    HRESULT            hr   = S_OK;
    std::vector<Byte>  note = { drive };



    for (char ch : text)
    {
        if (note.size() == 1 + CassoLinkCodec::kNoteLength)
        {
            break;
        }

        note.push_back (ToAppleChar (ch, false));
    }

    hr = AwaitReady();
    CHR (hr);

    hr = SendReadyOnly (CassoLinkCodec::kDriveNote, note);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::SendLog
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::SendLog (int hour, int minute, const std::string & text)
{
    HRESULT            hr   = S_OK;
    std::vector<Byte>  line = { (Byte) hour, (Byte) minute };



    for (char ch : text)
    {
        if (line.size() == 2 + GetLogLength())
        {
            break;
        }

        line.push_back (ToAppleChar (ch, false));
    }

    hr = AwaitReady();
    CHR (hr);

    hr = SendReadyOnly (CassoLinkCodec::kLog, line);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::SetColumns
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::SetColumns (bool wide)
{
    HRESULT  hr = S_OK;



    hr = AwaitReady();
    CHR (hr);

    hr = SendReadyOnly (CassoLinkCodec::kSetColumns, std::vector<Byte> { (Byte) (wide ? 1 : 0) });
    CHR (hr);

    m_wide = wide;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::SendSessionScreen
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::SendSessionScreen (bool active, Byte tone, const std::vector<std::string> & rows)
{
    HRESULT                         hr    = S_OK;
    std::vector<std::vector<Byte>>  parts = { { (Byte) (active ? 1 : 0), 0, 0 } };



    for (size_t r = 0; r < rows.size(); r++)
    {
        std::vector<Byte>  text;

        for (size_t i = 0; i < rows[r].size() && i < CassoLinkCodec::kSessionRowLength; i++)
        {
            Byte  ch      = (Byte) rows[r][i];
            Byte  inverse = ch & 0x80;

            ch &= 0x7F;

            text.push_back ((ch >= ' ' && ch <= '~') ? (Byte) (ToAppleChar ((char) ch, inverse != 0) | inverse) : (Byte) '?');
        }

        text.push_back (0);

        //  The Apple indexes a packet's payload with one byte.
        if (parts.back().size() + text.size() > kSessionScreenBytes)
        {
            parts.push_back ({ (Byte) (active ? 1 : 0), 0, (Byte) r });
        }

        parts.back().insert (parts.back().end(), text.begin(), text.end());
    }

    //  The tone sounds once the last part is drawn.
    parts.back()[1] = tone;

    for (const std::vector<Byte> & part : parts)
    {
        hr = SendScreenPart (part);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ClearSessionScreen
//
//  Before the stream rules, a Session screen sent as the Apple sends a Ready
//  is lost with no sign of it, so the cleared screen is sent again until a
//  Ready reports the Full Send screen gone. That Ready is the next request's.
//  Under the stream rules the wait for the Ready sends a lost screen again,
//  and the turn it starts lasts until the next request.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::ClearSessionScreen()
{
    HRESULT  hr    = S_OK;
    bool     shown = true;



    for (int attempt = 0; attempt < kMaxResends && shown; attempt++)
    {
        hr = SendSessionScreen (false, 0, {});
        CHR (hr);

        hr = AwaitReady();
        CHR (hr);

        m_readyPending = !m_streamRules;
        shown          = m_client.isFullSendScreen;
    }

    CBREx (!shown, HRESULT_FROM_WIN32 (ERROR_RETRY));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::SendScreenPart
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::SendScreenPart (const std::vector<Byte> & screen)
{
    HRESULT  hr   = S_OK;
    Byte     tone = screen[1];



    hr = AwaitReady();
    CHR (hr);

    //  The client sounds a screen's tone before its Ready and doesn't read
    //  the line meanwhile, so the next request waits for that Ready. A spare
    //  Ready received earlier, as the client sends while idle, is dropped,
    //  or the next request arrives during the tone, when the line isn't read.
    //  Under the stream rules there is no spare Ready.
    if (tone != 0 && !m_streamRules)
    {
        hr = DiscardReceived();
        CHR (hr);
    }

    hr = SendReadyOnly (CassoLinkCodec::kSessionScreen, screen);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::WaitForKey
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::WaitForKey (const std::vector<std::string> & lines, Byte & outKey)
{
    Byte  unit = 0;



    return Resend ([&] () { return WaitForKeyOnce (CassoLinkCodec::kWaitForKey, { CassoLinkCodec::kWaitKeys }, lines, outKey, unit); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::WaitForAnyKey
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::WaitForAnyKey (const std::vector<std::string> & lines, Byte & outKey)
{
    Byte  unit = 0;



    return Resend ([&] () { return WaitForKeyOnce (CassoLinkCodec::kWaitForKey, { CassoLinkCodec::kWaitTyped }, lines, outKey, unit); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::WaitForKeyOnce
//
//  The program sends Key with no code once a second while no key is pressed,
//  so an Apple that was reset or unplugged times out as in any operation. Each
//  line of the prompt ends in a zero. A key pressed on the PC ends the wait
//  at one of those, with a Cancel that ends the Apple's. The block module's
//  Wait for a disk or a key replies with a unit's place, below kKeySpace.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::WaitForKeyOnce (Byte command, std::vector<Byte> prompt, const std::vector<std::string> & lines, Byte & outKey, Byte & outUnit)
{
    HRESULT          hr    = S_OK;
    CassoLinkPacket  packet;
    bool             isKey = false;



    outKey  = CassoLinkCodec::kKeyNone;
    outUnit = 0;

    for (const std::string & line : lines)
    {
        //  A character with its high bit set is drawn in inverse.
        for (size_t i = 0; i < line.size() && i < CassoLinkCodec::kSessionRowLength; i++)
        {
            Byte  ch      = (Byte) line[i];
            Byte  inverse = ch & 0x80;

            prompt.push_back ((Byte) (ToAppleChar ((char) (ch & 0x7F), inverse != 0) | inverse));
        }

        prompt.push_back (0);
    }

    hr = AwaitReady();
    CHR (hr);

    hr = SendPacket (command, prompt);
    CHR (hr);

    m_awaitingKey = true;

    while (outKey == CassoLinkCodec::kKeyNone && outUnit == 0)
    {
        hr = ReadReply (packet);
        CHR (hr);

        isKey = packet.command == CassoLinkCodec::kWaitForKey && packet.payload.size() == 1;
        CBREx (isKey, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        outKey = packet.payload[0];

        if (command == CassoLinkCodec::kWaitForDisk && outKey != CassoLinkCodec::kKeyNone && outKey < CassoLinkCodec::kKeySpace)
        {
            outUnit = outKey;
            outKey  = CassoLinkCodec::kKeyNone;
        }
        else if (outKey == CassoLinkCodec::kKeyNone)
        {
            outKey = m_hostKey.exchange (CassoLinkCodec::kKeyNone);

            if (outKey != CassoLinkCodec::kKeyNone)
            {
                hr = SendCancel();
                CHR (hr);
            }
        }
    }

Error:
    m_awaitingKey = false;

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::Cancel
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::Cancel()
{
    HRESULT  hr = S_OK;



    m_cancelRequested = true;
    m_cancelCount++;

    //  While a client writes, its 6551 has room for only the first byte of a
    //  packet; WriteSectors sends Cancel in reply to the client's next
    //  Acknowledge. Under the stream rules it is one byte, sent at once.
    BAIL_OUT_IF (m_writing && !m_streamRules, S_OK);

    hr = SendCancel();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ReadClient
//
//  A Ready's versions and drives, and the program's ROM identification and
//  CRC, then each slot's firmware bytes; the payload is 4, 9, 11 or 39
//  bytes.
//
//  The program sent is the build for the chip the Ready indicates, whatever
//  the link's transport: a link of the wrong kind at the Apple's address,
//  such as a Casso link to an emulated Uthernet II, would otherwise load a
//  program built for another chip, and the line would go silent.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkHost::ReadClient (const CassoLinkPacket & packet)
{
    Byte      flags = (Byte) (LinkProgram::kW5100ReadyFlag | LinkProgram::kCassetteReadyFlag | LinkProgram::kSosReadyFlag);
    LinkChip  chip  = GetReadyChip (packet.payload[2]);



    if (chip != m_programChip)
    {
        SetProgramChip (chip);
    }

    m_client.programVersion   = (Word) (packet.payload[0] | (packet.payload[1] << 8));
    m_client.shimVersion      = (Byte) (packet.payload[2] & ~flags);
    m_client.driveMap         = (Byte) (packet.payload[3] & ~(LinkProgram::kReadyFreeCard | LinkProgram::kReadyFullSend));
    m_client.hasFreeCard      = (packet.payload[3] & LinkProgram::kReadyFreeCard) != 0 && !m_ignoreFreeCard;
    m_client.isFullSendScreen = (packet.payload[3] & LinkProgram::kReadyFullSend) != 0;
    m_client.hasRomId         = packet.payload.size() >= 9;
    m_client.hasProgramCrc    = packet.payload.size() >= 11;
    m_client.hasSlotIds       = packet.payload.size() >= 11 + m_client.slotIds.size();
    m_client.programCrc       = m_client.hasProgramCrc ? (Word) (packet.payload[9] | (packet.payload[10] << 8)) : (Word) 0;
    m_client.isSos            = chip == LinkChip::Sos;
    m_hasClient               = true;

    if (m_client.hasRomId)
    {
        std::copy_n (packet.payload.begin() + 4, m_client.romId.size(), m_client.romId.begin());
    }

    if (m_client.hasSlotIds)
    {
        std::copy_n (packet.payload.begin() + 11, m_client.slotIds.size(), m_client.slotIds.begin());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::AwaitReady
//
//  Waits for Ready from the current program, loading it first if the Ready
//  is from another version. Other packets, and damage between them, are
//  passed over. A Ready with more bytes already received behind it is out of
//  date, so those bytes are read too and the newest Ready is used. A wait
//  that lasts the notice time is reported to the wait observer, as is its
//  end. With the stream rules in effect the wait is AwaitTurn's; this one is
//  for a shim, an older program, or a cassette link, and for the Ready that
//  starts them.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::AwaitReady()
{
    HRESULT          hr       = S_OK;
    CassoLinkPacket  packet;
    bool             current  = false;
    bool             newest   = false;
    bool             noticed  = false;
    DWORD            whole    = m_adtProServer.m_operationTimeoutMs;
    DWORD            timeout  = whole;
    bool             canWatch = m_waitObserver && whole > m_waitNoticeMs;
    uint64_t         began    = m_stream->GetTickMs();



    //  Another thread's operation starts after a running drive test's
    //  Status, so the test's Cancel and replies are left alone.
    WaitForDriveTest();

    if (m_streamRules)
    {
        return AwaitTurn();
    }

    m_cancelRequested = false;

    //  A canceled operation ended on the client's Ready, which is the reply
    //  this operation waits for.
    current        = m_readyPending;
    m_readyPending = false;

    //  After this PC has neither sent nor read a packet for longer than the
    //  client waits for a reply, its Readies have piled up here, and the
    //  client is sending another: a request sent on an old one never arrives,
    //  as the client's chip doesn't take a byte while it sends. They are
    //  dropped, and the next one, just sent, is waited for. A read's Status
    //  counts, so the Ready right after it is used.
    if (!current && m_lastPacketMs != 0 && m_stream->GetTickMs() - m_lastPacketMs > kStaleReadyMs)
    {
        hr = DiscardReceived();
        CHR (hr);
    }

    //  A client that runs faster than real time sends several Readies during a
    //  short pause here. A request sent on the oldest one is followed by the
    //  newer ones and reads as lost, so after a current Ready, whatever else
    //  has already arrived is read without waiting.
    while (!newest)
    {
        timeout = current ? 0 : !canWatch ? whole : noticed ? whole - m_waitNoticeMs : m_waitNoticeMs;
        timeout = (m_isProgramStarting && !current) ? std::min (timeout, kResyncMs) : timeout;
        hr      = ReadPacket (timeout, packet);

        if (hr == HRESULT_FROM_WIN32 (ERROR_TIMEOUT) && !current && m_isProgramStarting && m_stream->GetTickMs() - began < whole)
        {
            hr = IsPromptDue() ? PromptReady() : S_OK;
            CHR (hr);
            continue;
        }

        if (hr == HRESULT_FROM_WIN32 (ERROR_TIMEOUT) && current)
        {
            hr     = S_OK;
            newest = true;
            continue;
        }

        if (hr == HRESULT_FROM_WIN32 (ERROR_TIMEOUT) && canWatch && !noticed)
        {
            noticed = true;
            m_waitObserver (true);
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

        if (packet.command != CassoLinkCodec::kReady)
        {
            continue;
        }

        current = IsWholeReady (packet) && (Word) (packet.payload[0] | (packet.payload[1] << 8)) == LinkProgram::kProgramVersion;

        if (current)
        {
            ReadClient (packet);

            hr = CheckProgramCrc (current);
            CHR (hr);
        }

        if (current && m_streamRules)
        {
            hr = TakeTurn();
            CHR (hr);
        }

        if (!current)
        {
            hr = ServeReady (packet);
            CHR (hr);
        }
    }

Error:
    if (noticed)
    {
        m_waitObserver (false);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::AnswerBusy
//
//  No Idle is sent after a Ready from another program version: the program
//  sends Ready again each second, and the next AwaitReady loads the program. A
//  damaged packet is passed over. With the stream rules in effect it is
//  AnswerBusyTurn.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::AnswerBusy (DWORD timeoutMs)
{
    HRESULT          hr      = S_OK;
    const Byte       busy[]  = { 1 };
    CassoLinkPacket  packet;
    bool             current = false;



    if (m_streamRules)
    {
        return AnswerBusyTurn (timeoutMs);
    }

    hr = ReadPacket (timeoutMs, packet);
    BAIL_OUT_IF (hr == HRESULT_FROM_WIN32 (ERROR_TIMEOUT) || hr == HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), S_OK);
    CHR (hr);

    if (IsKeyReport (packet))
    {
        NoteKey (packet);
    }

    current = packet.command == CassoLinkCodec::kReady && IsWholeReady (packet) && (Word) (packet.payload[0] | (packet.payload[1] << 8)) == LinkProgram::kProgramVersion;

    if (current)
    {
        hr = SendPacket (CassoLinkCodec::kIdle, busy);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ReadReply
//
//  The client's next packet in an operation, past a Ready sent before the
//  operation. After Cancel, a Ready ends the operation. With the stream rules
//  in effect it is ReadStreamReply.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::ReadReply (CassoLinkPacket & outPacket)
{
    HRESULT  hr      = S_OK;
    int      readies = 0;
    bool     report  = false;



    if (m_streamRules)
    {
        return ReadStreamReply (outPacket);
    }

    do
    {
        hr = ReadPacket (m_adtProServer.m_operationTimeoutMs, outPacket);
        CHR (hr);

        if (outPacket.command == CassoLinkCodec::kReady && m_cancelRequested.exchange (false))
        {
            m_readyPending = true;
            CBREx (false, HRESULT_FROM_WIN32 (ERROR_CANCELLED));
        }

        //  One Ready can cross the request, sent as the client's wait for a
        //  reply ran out; a second is the client idle, the request lost.
        readies += (outPacket.command == CassoLinkCodec::kReady) ? 1 : 0;

        //  A key, ahead of a Ready that crossed the request.
        report = !m_awaitingKey && IsKeyReport (outPacket);

        if (report)
        {
            NoteKey (outPacket);
        }

        if (readies > 1)
        {
            m_readyPending = true;
            CBREx (false, kLostRequest);
        }
    }
    while (outPacket.command == CassoLinkCodec::kReady || report);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ReadStatus
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::ReadStatus (const CassoLinkPacket & packet, CassoLinkStatus & outStatus)
{
    HRESULT  hr     = S_OK;
    bool     status = packet.command == CassoLinkCodec::kStatus && packet.payload.size() == 5;



    CBREx (status, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outStatus.operation      = packet.payload[0];
    outStatus.drive          = (Byte) (packet.payload[1] & ~(CassoLinkCodec::kStatusWriteProtected | CassoLinkCodec::kStatusThirteenSector));
    outStatus.writeProtected = (packet.payload[1] & CassoLinkCodec::kStatusWriteProtected) != 0;
    outStatus.thirteenSector = (packet.payload[1] & CassoLinkCodec::kStatusThirteenSector) != 0;
    outStatus.track          = packet.payload[2];
    outStatus.done           = packet.payload[3];
    outStatus.error          = packet.payload[4];

    if (outStatus.drive >= 1 && outStatus.drive <= 2)
    {
        m_writeProtected[outStatus.drive - 1] = outStatus.writeProtected;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ArmFault
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::ArmFault (const LinkFault & fault)
{
    HRESULT  hr = S_OK;



    CBREx (fault.source == LinkFault::Source::Pc || fault.source == LinkFault::Source::Apple, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));

    if (fault.source == LinkFault::Source::Apple)
    {
        CBREx (m_faultProgram, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));

        m_appleFault = fault;
        m_requests   = 0;
    }
    else
    {
        std::lock_guard<std::mutex>  lock (m_sendLock);

        m_pcFault.Arm (fault);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::AwaitRequest
//
//  AwaitReady for an operation's request, with the Apple's fault sent first
//  when it is for this request. A sector's fault is sent ahead of the first,
//  and the Apple applies it when it reads the sector.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::AwaitRequest()
{
    HRESULT            hr  = S_OK;
    bool               due = false;
    std::vector<Byte>  payload;



    hr = AwaitReady();
    CHR (hr);

    due = m_appleFault.has_value() && (m_appleFault->IsSectorFault() || m_appleFault->request == m_requests);

    if (due)
    {
        payload = LinkFault::MakePayload (*m_appleFault);

        hr = SendReadyOnly (CassoLinkCodec::kFault, payload);
        CHR (hr);

        if (m_adtProServer.m_activity)
        {
            m_adtProServer.m_activity ("Sent a fault to the computer: " + LinkFault::Describe (*m_appleFault));
        }

        m_appleFault.reset();

        hr = AwaitReady();
        CHR (hr);
    }

    m_requests++;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::TraceReceived
//
//  An idle Apple sends the same Ready in reply to each Idle, so a Ready is
//  traced only when it differs from the last one traced.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkHost::TraceReceived (const CassoLinkPacket & packet)
{
    bool         noKey = packet.command == CassoLinkCodec::kWaitForKey && packet.payload.size() == 1 && packet.payload[0] == CassoLinkCodec::kKeyNone;
    std::string  text;



    if (!m_trace || noKey)
    {
        return;
    }

    text = CassoLinkPacketText::Describe (packet.command, packet.payload);

    if (packet.command == CassoLinkCodec::kReady)
    {
        if (text == m_tracedReady)
        {
            return;
        }

        m_tracedReady = text;
    }

    m_trace (false, text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::SendPacket
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::SendPacket (Byte command, std::span<const Byte> payload)
{
    HRESULT            hr = S_OK;
    std::vector<Byte>  encoded;



    //  While a drive test runs, the Apple takes nothing but Cancel; another
    //  thread's packet is sent once the test's Status arrives.
    if (command != CassoLinkCodec::kCancel)
    {
        WaitForDriveTest();
    }

    //  A piece of a write is part of its command, not a new one.
    if (command != CassoLinkCodec::kBlockData && command != CassoLinkCodec::kNibbleData)
    {
        m_command    = command;
        m_isBusySent = command == CassoLinkCodec::kIdle && !payload.empty();
        m_unconfirmed.reset();
    }

    hr = CassoLinkCodec::Encode (command, payload, encoded);
    CHR (hr);

    if (m_trace && command != CassoLinkCodec::kIdle)
    {
        m_trace (true, CassoLinkPacketText::Describe (command, payload));
    }

    hr = Send (encoded);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::DescribeAssemblyFailure
//
//  The activity line for an Apple-side program that did not assemble: its
//  first error, or, with no error text, that it does not fit below the shim.
//  A load that fails this way ends in a timeout on the Apple's side, so this
//  line is the only record of why.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkHost::DescribeAssemblyFailure (const std::string & errors)
{
    std::string  first = errors.substr (0, errors.find ('\n'));



    return first.empty() ? std::string ("Casso's Apple program does not fit below the shim")
                         : "Casso's Apple program did not assemble: " + first;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::AssembleProgram
//
//  The program for the client's chip, assembled once.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::AssembleProgram()
{
    HRESULT      hr = S_OK;
    std::string  errors;



    BAIL_OUT_IF (!m_program.empty(), S_OK);

    hr = LinkProgram::AssembleProgram (m_program, errors, m_programChip, m_faultProgram);

    if (FAILED (hr))
    {
        //  Assembled again next time, rather than a partial image sent.
        m_program.clear();
        if (m_adtProServer.m_activity)
        {
            m_adtProServer.m_activity (DescribeAssemblyFailure (errors));
        }
    }

    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ToAppleChar
//
////////////////////////////////////////////////////////////////////////////////

Byte CassoLinkHost::ToAppleChar (char ch, bool isInverse) const
{
    Byte  byte = (Byte) ch;
    bool  caps = isInverse || !m_client.HasLowercase();



    return (byte < ' ' || byte > '~') ? (Byte) '?' : caps ? (Byte) toupper (byte) : byte;
}
