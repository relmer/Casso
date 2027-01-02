#include "Pch.h"

#include "Devices/Serial/AciaComPortEndpoint.h"
#include "Devices/ISerialChannel.h"
#include "Devices/Serial/SerialLinkReports.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AciaComPortEndpoint::AciaComPortEndpoint
//
////////////////////////////////////////////////////////////////////////////////

AciaComPortEndpoint::AciaComPortEndpoint (
    ISerialChannel     & channel,
    IHostSerialPorts   * ports,
    SerialLinkReports  & reports,
    std::string          portTitle,
    std::string          portName,
    uint32_t             fixedBaud)
    : m_channel   (channel),
      m_ports     (ports),
      m_reports   (reports),
      m_portTitle (std::move (portTitle)),
      m_portName  (std::move (portName)),
      m_fixedBaud (fixedBaud)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  AciaComPortEndpoint::OnAttached
//
//  DCD and DSR are off until the port's lines are read on the first poll.
//
////////////////////////////////////////////////////////////////////////////////

void AciaComPortEndpoint::OnAttached()
{
    HRESULT  hr      = S_OK;
    bool     hasName = !m_portName.empty();



    m_opening.reset();
    m_port.reset();
    DiscardOutput();
    m_isSet         = false;
    m_reopenAt      = 0;
    m_pendingErrors = 0;

    m_channel.ApplyHostLinesNow (true, false, false);

    CBRF (m_ports != nullptr, Report ("The PC's serial ports are not available."));
    CBRF (hasName,            Report ("No COM port is selected."));

    Open();

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AciaComPortEndpoint::OnByteTransmitted
//
//  Written on the next poll; dropped while the port is closed, and once
//  kOutgoingLimit bytes are waiting, which happens only when the guest sends
//  faster than the port, as at more than normal speed.
//
////////////////////////////////////////////////////////////////////////////////

void AciaComPortEndpoint::OnByteTransmitted (Byte value)
{
    if (m_port == nullptr)
    {
        return;
    }

    QueueLine (m_channel.GetElapsedCycles());

    if (m_outgoingBytes >= kOutgoingLimit)
    {
        if (!m_isOverflowReported)
        {
            m_isOverflowReported = true;
            Report (std::format ("{} is slower than the emulated computer's output, so some of the output was dropped.", m_portName));
        }

        return;
    }

    if (m_outgoing.empty())
    {
        m_outgoing.push_back ({ m_line, m_lineCycle, {} });
    }

    m_outgoing.back().bytes.push_back (value);
    m_outgoingBytes++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AciaComPortEndpoint::Poll
//
////////////////////////////////////////////////////////////////////////////////

bool AciaComPortEndpoint::Poll (uint64_t cycles)
{
    HRESULT  hr       = S_OK;
    bool     isBusy   = false;
    bool     isReopen = m_port == nullptr && m_opening == nullptr && m_reopenAt != 0 && cycles >= m_reopenAt;



    if (isReopen)
    {
        m_reopenAt = 0;
        Open();
    }
    else if (m_opening != nullptr)
    {
        CollectOpen();
    }

    BAIL_OUT_IF (m_port == nullptr, S_OK);

    QueueLine (cycles);

    hr = WriteOutgoing (cycles, isBusy);
    CHRF (hr, Close (std::format ("{} was disconnected.", m_portName)));

    hr = Transfer (isBusy);
    CHRF (hr, Close (std::format ("{} was disconnected.", m_portName)));

Error:
    return isBusy;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AciaComPortEndpoint::Open
//
//  Starts opening the port. One that opened or failed at once is collected
//  now, and any other on a later poll.
//
////////////////////////////////////////////////////////////////////////////////

void AciaComPortEndpoint::Open()
{
    m_opening = m_ports->StartOpen (m_portName);

    CollectOpen();
}





////////////////////////////////////////////////////////////////////////////////
//
//  AciaComPortEndpoint::CollectOpen
//
//  A port that cannot be opened is opened again kReopenSeconds later, so one
//  plugged in, or closed by another program, is used once it is free.
//
////////////////////////////////////////////////////////////////////////////////

void AciaComPortEndpoint::CollectOpen()
{
    HRESULT                           hr     = S_OK;
    HRESULT                           result = S_OK;
    std::unique_ptr<IHostSerialPort>  port;
    bool                              isGone = false;
    bool                              isBusy = false;
    bool                              isDone = m_opening->TryGetResult (result, port);



    BAIL_OUT_IF (!isDone, S_OK);

    m_opening.reset();

    hr     = result;
    isGone = hr == HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
    isBusy = hr == HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED);

    CBRF (!isGone, Report (std::format ("{} is not on this PC.", m_portName)));
    CBRF (!isBusy, Report (std::format ("{} is in use by another program.", m_portName)));
    CHRF (hr,      Report (std::format ("Cannot open {}.", m_portName)));

    hr = port->GetBaudRates (m_rates, m_isAnyRate);
    CHRF (hr, Report (std::format ("Cannot open {}.", m_portName)));

    m_port               = std::move (port);
    m_isSet              = false;
    m_isOverflowReported = false;
    m_isFormatRejected   = false;
    Report ("");

Error:
    if (FAILED (hr))
    {
        m_reopenAt = m_channel.GetElapsedCycles() + (uint64_t) kReopenSeconds * m_channel.GetCpuClockHz();
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AciaComPortEndpoint::Close
//
//  The port failed: it is closed, DCD and DSR drop, and it is opened again
//  later.
//
////////////////////////////////////////////////////////////////////////////////

void AciaComPortEndpoint::Close (const std::string & problem)
{
    m_port.reset();
    DiscardOutput();
    m_isSet    = false;
    m_reopenAt = m_channel.GetElapsedCycles() + (uint64_t) kReopenSeconds * m_channel.GetCpuClockHz();

    Report (problem);
    m_channel.SetHostLines (true, false, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AciaComPortEndpoint::GetChipLine
//
////////////////////////////////////////////////////////////////////////////////

AciaComPortEndpoint::LineSettings AciaComPortEndpoint::GetChipLine() const
{
    LineSettings  line;



    line.format  = m_channel.GetLineFormat();
    line.dtr     = m_channel.IsDtrOn();
    line.rts     = m_channel.IsRtsOn();
    line.isBreak = m_channel.IsBreakOn();

    return line;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AciaComPortEndpoint::QueueLine
//
//  Starts a run when the chip's settings differ from the last run's, or from
//  the port's when nothing is queued. The settings are read from the chip
//  each time, so the port matches it after a seek through history as well as
//  after a register write.
//
////////////////////////////////////////////////////////////////////////////////

void AciaComPortEndpoint::QueueLine (uint64_t cycles)
{
    LineSettings  line      = GetChipLine();
    bool          isChanged = m_outgoing.empty() ? (!m_isSet || !(line == m_line)) : !(line == m_outgoing.back().line);



    if (isChanged)
    {
        m_outgoing.push_back ({ line, cycles, {} });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AciaComPortEndpoint::DiscardOutput
//
////////////////////////////////////////////////////////////////////////////////

void AciaComPortEndpoint::DiscardOutput()
{
    m_outgoing.clear();
    m_outgoingBytes = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AciaComPortEndpoint::WriteOutgoing
//
//  Each run in turn: its settings, then its bytes, for as long as the port
//  takes them. Bytes sent in a format the port does not support are dropped.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AciaComPortEndpoint::WriteOutgoing (
    uint64_t    cycles,
    bool      & outIsBusy)
{
    HRESULT  hr       = S_OK;
    size_t   written  = 0;
    bool     canApply = false;



    while (!m_outgoing.empty())
    {
        OutgoingRun  & run = m_outgoing.front();

        if (!m_isSet || !(run.line == m_line))
        {
            outIsBusy = true;

            hr = CanApply (run, cycles, canApply);
            CHR (hr);
            BAIL_OUT_IF (!canApply, S_OK);

            hr = ApplyLine (run, cycles);
            CHR (hr);
        }

        written = run.bytes.size();

        if (!m_isFormatRejected && written != 0)
        {
            hr = m_port->Write (run.bytes, written);
            CHR (hr);

            outIsBusy = true;
        }

        m_outgoingBytes -= written;
        run.bytes.erase (run.bytes.begin(), run.bytes.begin() + written);

        if (!run.bytes.empty())
        {
            break;
        }

        m_outgoing.pop_front();
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AciaComPortEndpoint::CanApply
//
//  Once the port has sent everything it was given, and once its settings
//  have been in effect as long as they were in the chip, up to
//  kLongestCatchUpSeconds, so a delayed break is not cut short. The port
//  sends nothing during a break, so IsSendDone is not checked at the end of
//  one. A difference of one poll is ignored.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AciaComPortEndpoint::CanApply (
    const OutgoingRun  & run,
    uint64_t             cycles,
    bool               & outCanApply)
{
    HRESULT   hr           = S_OK;
    uint64_t  longest      = (uint64_t) kLongestCatchUpSeconds * m_channel.GetCpuClockHz();
    uint64_t  inChip       = std::min (run.cycle - m_lineCycle, longest);
    uint64_t  inPort       = cycles - m_lineAppliedAt;
    bool      isSendDone   = true;
    bool      isLongEnough = !m_isSet || inPort + ISerialChannel::kIdlePollCycles >= inChip;



    if (m_isSet && !m_line.isBreak)
    {
        hr = m_port->IsSendDone (isSendDone);
        CHR (hr);
    }

    outCanApply = isSendDone && isLongEnough;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AciaComPortEndpoint::ApplyLine
//
//  A run's format, DTR, RTS and break, each set on the port when it differs
//  from what the port has.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AciaComPortEndpoint::ApplyLine (
    const OutgoingRun  & run,
    uint64_t             cycles)
{
    HRESULT               hr   = S_OK;
    const LineSettings  & line = run.line;



    if (!m_isSet || !(line.format == m_line.format))
    {
        hr = ApplyFormat (line.format);
        CHR (hr);
    }

    if (!m_isSet || line.dtr != m_line.dtr || line.rts != m_line.rts)
    {
        hr = m_port->SetControl (line.dtr, line.rts);
        CHR (hr);
    }

    if (!m_isSet || line.isBreak != m_line.isBreak)
    {
        hr = m_port->SetBreak (line.isBreak);
        CHR (hr);
    }

    m_line          = line;
    m_lineCycle     = run.cycle;
    m_lineAppliedAt = cycles;
    m_isSet         = true;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AciaComPortEndpoint::ApplyFormat
//
//  The port runs at the fixed rate when there is one. Otherwise it runs at
//  the nearest rate it has to the one the guest chose; one off the chip's
//  rate by more than kRateTolerance is reported the first time the guest
//  sets that rate. A format the port does not support, as 5 data bits on
//  many USB adapters, is reported until the guest sets one it does.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AciaComPortEndpoint::ApplyFormat (const SerialLineFormat & format)
{
    constexpr double  kHundredths = 100.0;
    HRESULT           hr          = S_OK;
    SerialLineFormat  applied     = format;
    bool              isFixed     = m_fixedBaud != 0;
    double            nominal     = GetNominalBaud (format.baud);
    uint32_t          rate        = isFixed ? m_fixedBaud : ChooseRate (nominal, m_rates, m_isAnyRate);
    uint32_t          key         = (uint32_t) llround (nominal * kHundredths);
    bool              isOff       = !isFixed && std::abs (rate - format.baud) > format.baud * kRateTolerance;
    bool              isRejected  = false;



    applied.baud = rate;

    hr         = m_port->Configure (applied);
    isRejected = hr == HRESULT_FROM_WIN32 (ERROR_INVALID_PARAMETER);

    if (isRejected)
    {
        m_isFormatRejected = true;
        Report (std::format ("{} does not support the emulated computer's serial settings: {}.", m_portName, applied.GetDescription()));
    }

    BAIL_OUT_IF (isRejected, S_OK);
    CHR (hr);

    if (m_isFormatRejected)
    {
        m_isFormatRejected = false;
        Report ("");
    }

    if (isOff && !m_reportedRates.contains (key))
    {
        m_reportedRates.insert (key);
        Report (std::format ("{:g} baud is not available on {}. It runs at {} baud.", nominal, m_portName, rate));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AciaComPortEndpoint::Transfer
//
//  Reads what fits in the chip's receive queue, and passes the port's status
//  lines to the chip. While the port does not support the guest's format,
//  what arrives is read and dropped.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AciaComPortEndpoint::Transfer (bool & outIsBusy)
{
    HRESULT                                 hr      = S_OK;
    std::array<Byte, kReceiveQueueLimit>    buffer  = {};
    size_t                                  queued  = m_channel.GetQueuedReceiveCount();
    size_t                                  room    = (queued < kReceiveQueueLimit) ? kReceiveQueueLimit - queued : 0;
    size_t                                  read    = 0;
    SerialPortErrors                        errors;
    SerialPortLines                         lines;



    hr = m_port->Read (std::span<Byte> (buffer.data(), room), read, errors);
    CHR (hr);

    if (!m_isFormatRejected)
    {
        PassReceived (buffer.data(), read, errors);
    }

    hr = m_port->GetLines (lines);
    CHR (hr);

    m_channel.SetHostLines (lines.cts, lines.dsr, lines.dcd);

    outIsBusy = outIsBusy || read != 0;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AciaComPortEndpoint::PassReceived
//
//  The driver does not report the position of a byte in error, so its errors
//  go with the last byte read, the one arriving when they were latched. A
//  break arrives as $00 with a framing error, as the 6551 receives one,
//  after the bytes read with it. Errors latched with no byte wait for the
//  next.
//
////////////////////////////////////////////////////////////////////////////////

void AciaComPortEndpoint::PassReceived (
    const Byte               * bytes,
    size_t                     count,
    const SerialPortErrors   & errors)
{
    Byte    errorBits = m_pendingErrors;
    size_t  i         = 0;



    errorBits |= errors.isFraming ? ISerialChannel::kRxErrorFraming : 0;
    errorBits |= errors.isParity  ? ISerialChannel::kRxErrorParity  : 0;
    errorBits |= errors.isOverrun ? ISerialChannel::kRxErrorOverrun : 0;

    m_pendingErrors = 0;

    if (count == 0 && !errors.isBreak)
    {
        m_pendingErrors = errorBits;
        return;
    }

    for (i = 0; i < count; i++)
    {
        m_channel.ReceiveFromHost (bytes[i], (i + 1 == count) ? errorBits : 0);
    }

    if (errors.isBreak)
    {
        m_channel.ReceiveFromHost (0, ((count == 0) ? errorBits : 0) | ISerialChannel::kRxErrorFraming);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AciaComPortEndpoint::ChooseRate
//
////////////////////////////////////////////////////////////////////////////////

uint32_t AciaComPortEndpoint::ChooseRate (
    double                          baud,
    const std::vector<uint32_t>   & rates,
    bool                            isAnyRate)
{
    uint32_t  chosen = (uint32_t) std::max (1LL, llround (baud));



    if (isAnyRate || rates.empty())
    {
        return chosen;
    }

    chosen = rates.front();

    for (uint32_t rate : rates)
    {
        double  distance = std::abs (rate - baud);
        double  best     = std::abs (chosen - baud);

        if (distance < best || (distance == best && rate > chosen))
        {
            chosen = rate;
        }
    }

    return chosen;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AciaComPortEndpoint::GetNominalBaud
//
////////////////////////////////////////////////////////////////////////////////

double AciaComPortEndpoint::GetNominalBaud (double baud)
{
    static constexpr std::pair<double, double>  kNominal[] =
    {
        { 109.92, 110.0 },
        { 134.58, 134.5 },
    };



    for (const auto & [actual, nominal] : kNominal)
    {
        if (baud == actual)
        {
            return nominal;
        }
    }

    return baud;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AciaComPortEndpoint::Report
//
////////////////////////////////////////////////////////////////////////////////

void AciaComPortEndpoint::Report (const std::string & text)
{
    m_reports.Post (m_portTitle, text);
}
