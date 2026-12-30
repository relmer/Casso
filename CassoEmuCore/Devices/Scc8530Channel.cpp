#include "Pch.h"

#include "Devices/Scc8530Channel.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Debugger/Events/ICommEventSink.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Devices/IAciaEndpoint.h"
#include "Shell/HostInputGate.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::Scc8530Channel
//
////////////////////////////////////////////////////////////////////////////////

Scc8530Channel::Scc8530Channel (
    IScc8530ChannelOwner  & owner,
    const Scc8530Clocks   & clocks,
    Word                    commandAddress)
    : m_owner          (owner),
      m_clocks         (clocks),
      m_commandAddress (commandAddress)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::SetCpuClockHz
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::SetCpuClockHz (uint32_t hz)
{
    m_cpuClockHz = hz;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::SetDiagnosticsName
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::SetDiagnosticsName (std::string id, std::string title)
{
    m_diagnosticsId    = std::move (id);
    m_diagnosticsTitle = std::move (title);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::Reset
//
//  A hardware reset turns both directions off, the external/status interrupts
//  that write register 15 selects on, the receive clock to RTxC and the
//  transmit clock to TRxC. A channel reset doesn't change the word lengths,
//  parity, clock mode, clock sources, or time constant.
//
//  The queue is the wire's, not the chip's, so it isn't emptied.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::Reset (bool isHardware)
{
    constexpr Byte  kResetClocks   = 0x08;
    constexpr Byte  kKeptWr1       = 0x24;
    constexpr Byte  kKeptWr5       = 0x61;
    constexpr Byte  kKeptWr10      = 0x60;
    constexpr Byte  kKeptWr14      = 0x03;



    if (isHardware)
    {
        m_wr     = {};
        m_wr[11] = kResetClocks;
    }

    m_wr[0]  = 0;
    m_wr[1]  &= kKeptWr1;
    m_wr[3]  &= (Byte) ~kWr3RxEnable;
    m_wr[4]  |= kWr4OneStop;
    m_wr[5]  &= kKeptWr5;
    m_wr[10] &= kKeptWr10;
    m_wr[14] &= kKeptWr14;
    m_wr[15]  = kWr15ResetValue;

    m_txFull          = false;
    m_txBusy          = false;
    m_txRemaining     = 0;
    m_txPending       = false;
    m_rxActive        = false;
    m_rxRemaining     = 0;
    m_fifoCount       = 0;
    m_rxErrors        = 0;
    m_isTopRead       = false;
    m_isRxArmed       = false;
    m_isFirstRx       = false;
    m_externalPending = false;
    m_isLatched       = false;

    NotifyModemControl();
    NoteFormat();
    NoteLines();
    m_owner.OnInterruptsChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::WriteRegister
//
//  Every write register except 0, 2, 8, and 9, which Scc8530::WriteCommand
//  handles. A change of rate or format takes effect from the next character.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::WriteRegister (int index, Byte value)
{
    constexpr int  kFirstClockRegister = 11;
    constexpr int  kLastClockRegister  = 14;
    bool           isNewRxMode         = index == 1 && ((m_wr[1] ^ value) & kWr1RxIntMask) != 0;
    bool           isFormat            = (index >= 3 && index <= 5) || (index >= kFirstClockRegister && index <= kLastClockRegister);



    m_wr[(size_t) index] = value;

    switch (index)
    {
    case 1:
        m_txPending       = m_txPending && (value & kWr1TxInt) != 0;
        m_externalPending = m_externalPending && (value & kWr1ExternalInt) != 0;

        if (isNewRxMode)
        {
            ArmFirstRxInterrupt();
        }

        break;

    case 5:
        NotifyModemControl();
        break;

    default:
        break;
    }

    if (isFormat)
    {
        NoteFormat();
        EmitComm (IoEventKind::SerialSettings, 0);
    }

    TryLoadTransmitter();
    NoteLines();
    m_owner.OnInterruptsChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::RunCommand
//
//  Write register 0's commands. Point high is the chip's, and the others are for
//  the synchronous modes or for an interrupt under service.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::RunCommand (Byte command)
{
    switch (command)
    {
    case kCommandResetExternal:
        ResetExternal();
        break;

    case kCommandNextRxInt:
        ArmFirstRxInterrupt();
        break;

    case kCommandResetTxInt:
        m_txPending = false;
        break;

    case kCommandErrorReset:
        ResetErrors();
        break;

    default:
        break;
    }

    m_owner.OnInterruptsChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::WriteData
//
//  Fills the transmit buffer, which clears the transmit interrupt. The byte
//  moves into the shift register at once when that is idle.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::WriteData (Byte value)
{
    m_txBuffer  = value;
    m_txFull    = true;
    m_txPending = false;

    TryLoadTransmitter();
    m_owner.OnInterruptsChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::ReadData
//
//  The oldest byte in the FIFO, or the last one read when it is empty. While
//  IsReceiverLocked returns true the byte stays in the FIFO, so another read
//  returns it again.
//
////////////////////////////////////////////////////////////////////////////////

Byte Scc8530Channel::ReadData()
{
    m_isFirstRx = false;

    if (m_fifoCount == 0)
    {
        return m_lastRead;
    }

    m_lastRead = m_fifo[0].value;

    if (IsReceiverLocked())
    {
        m_isTopRead = true;
    }
    else
    {
        PopReceivedByte();
    }

    m_owner.OnInterruptsChanged();
    return m_lastRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::GetStatus
//
//  Read register 0. While a change is latched, DCD and CTS are the latched
//  values if write register 15 enables them, and the current ones if not. The
//  transmit underrun bit is set except in the synchronous modes.
//
////////////////////////////////////////////////////////////////////////////////

Byte Scc8530Channel::GetStatus() const
{
    Byte  status  = kRr0TxUnderrun;
    Byte  latched = m_isLatched ? m_wr[15] : 0;



    status |= (m_fifoCount != 0) ? kRr0RxAvailable : 0;
    status |= m_txFull           ? 0               : kRr0TxEmpty;
    status |= (m_latchedBits & latched) | (GetModemBits() & (Byte) ~latched);

    return status;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::GetErrors
//
//  Read register 1: the error bits of the oldest byte in the FIFO with those
//  latched since the last error reset.
//
////////////////////////////////////////////////////////////////////////////////

Byte Scc8530Channel::GetErrors() const
{
    Byte  errors = (Byte) (kRr1Residue | m_rxErrors);



    errors |= (m_fifoCount != 0)      ? m_fifo[0].errors : 0;
    errors |= (!m_txBusy && !m_txFull) ? kRr1AllSent      : 0;

    return errors;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::HasSpecialCondition
//
//  An overrun or framing error, or a parity error when write register 1 makes
//  it one.
//
////////////////////////////////////////////////////////////////////////////////

bool Scc8530Channel::HasSpecialCondition() const
{
    return (GetErrors() & GetSpecialErrors()) != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::GetSpecialErrors
//
////////////////////////////////////////////////////////////////////////////////

Byte Scc8530Channel::GetSpecialErrors() const
{
    Byte  special = kRr1Overrun | kRr1Framing;



    special |= (m_wr[1] & kWr1ParitySpecial) ? kRr1Parity : 0;

    return special;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::IsRxPending
//
//  With an interrupt on every byte, one is pending while the FIFO has a byte.
//  In the other two modes a special condition's interrupt comes after its byte
//  is read.
//
////////////////////////////////////////////////////////////////////////////////

bool Scc8530Channel::IsRxPending() const
{
    bool  isPending = false;



    switch (m_wr[1] & kWr1RxIntMask)
    {
    case kWr1RxIntFirst:
        isPending = m_isFirstRx || m_isTopRead;
        break;

    case kWr1RxIntAll:
        isPending = m_fifoCount != 0;
        break;

    case kWr1RxIntSpecial:
        isPending = m_isTopRead;
        break;

    default:
        break;
    }

    return isPending;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::ArmFirstRxInterrupt
//
//  Called when the first character mode is selected, and for the command that
//  repeats it. A byte already in the FIFO interrupts at once.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::ArmFirstRxInterrupt()
{
    bool  isFirstMode = (m_wr[1] & kWr1RxIntMask) == kWr1RxIntFirst;



    m_isFirstRx = isFirstMode && m_fifoCount != 0;
    m_isRxArmed = isFirstMode && m_fifoCount == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::IsReceiverLocked
//
//  In the two interrupt modes that don't interrupt on every byte, a byte with a
//  special condition stays at the front of the FIFO until the error reset
//  command, so its error bits can be read after the interrupt.
//
////////////////////////////////////////////////////////////////////////////////

bool Scc8530Channel::IsReceiverLocked() const
{
    Byte  mode = m_wr[1] & kWr1RxIntMask;



    return (mode == kWr1RxIntFirst || mode == kWr1RxIntSpecial) && m_fifoCount != 0 && (m_fifo[0].errors & GetSpecialErrors()) != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::ResetErrors
//
//  Removes the byte at the FIFO's exit when IsReceiverLocked is true, whether or
//  not it was read.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::ResetErrors()
{
    bool  isLocked = IsReceiverLocked();



    m_rxErrors = 0;

    if (m_fifoCount != 0)
    {
        m_fifo[0].errors = 0;
    }

    if (isLocked)
    {
        PopReceivedByte();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::PopReceivedByte
//
//  Overrun and parity errors latch as their byte is read. A framing error is
//  the byte's alone.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::PopReceivedByte()
{
    constexpr Byte  kLatchedErrors = kRr1Overrun | kRr1Parity;



    m_isTopRead = false;

    if (m_fifoCount != 0)
    {
        m_rxErrors |= m_fifo[0].errors & kLatchedErrors;
        std::move (m_fifo.begin() + 1, m_fifo.end(), m_fifo.begin());
        m_fifoCount--;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::Tick
//
//  Advances both directions by `cycles` machine cycles, after polling a host
//  link whose interval has run out. A connection closed since the last tick is
//  logged first.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::Tick (uint32_t cycles)
{
    HRESULT  hr          = S_OK;
    int64_t  fixedCycles = (int64_t) cycles << kFixedShift;
    bool     modemDirty  = false;
    size_t   queued      = 0;
    size_t   arrived     = 0;
    bool     idle        = false;



    m_elapsedCycles += cycles;

    if (m_closedPeer.has_value())
    {
        NoteClosedConnection (cycles);
    }

    if (m_isHostLink)
    {
        m_pollRemaining -= cycles;

        if (m_pollRemaining <= 0)
        {
            PollHostLink (cycles);
        }
    }

    modemDirty = m_modemInputDirty.load (std::memory_order_acquire) || m_replayedLines.has_value();
    queued     = m_rxQueue.GetCount();
    arrived    = m_rxInbox.GetCount();
    idle       = !m_txBusy && !m_txFull && queued == 0 && arrived == 0 && !m_rxActive && !modemDirty;

    BAIL_OUT_IF (idle, S_OK);

    if (modemDirty)
    {
        ApplyPendingModemInputs (cycles);
    }

    if (arrived != 0)
    {
        TakeHostBytes (cycles);
    }

    AdvanceTransmitter (fixedCycles);
    AdvanceReceiver    (fixedCycles);

    NoteLines();

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::PollHostLink
//
//  Behind live the journal supplies what a host link would bring in, so the
//  link is not polled. The gate is tested again an active interval later.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::PollHostLink (uint32_t cycles)
{
    bool  isHeld = m_inputGate != nullptr && m_inputGate->IsHeld();
    bool  isBusy = false;



    if (!isHeld)
    {
        m_tickCycles = cycles;
        isBusy       = m_endpoint->Poll (m_elapsedCycles);
        m_tickCycles = 0;
    }

    m_pollRemaining = (isBusy || isHeld) ? kActivePollCycles : kIdlePollCycles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::DropConnection
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::DropConnection()
{
    if (m_endpoint != nullptr)
    {
        m_endpoint->DropConnection();
    }

    CloseConnection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::CloseConnection
//
//  The attachment's open connection, if any, is closed outside its poll. The
//  next live tick logs it, since the journal takes input only during a tick.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::CloseConnection()
{
    if (m_connectedPeer.has_value())
    {
        m_closedPeer = std::exchange (m_connectedPeer, std::nullopt);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::NoteClosedConnection
//
//  Behind live it waits, as the input an attachment brings in does.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::NoteClosedConnection (uint32_t cycles)
{
    std::string  peer;



    if (m_inputGate != nullptr && m_inputGate->IsHeld())
    {
        return;
    }

    peer         = *std::exchange (m_closedPeer, std::nullopt);
    m_tickCycles = cycles;

    NoteHostConnection (false, peer);

    m_tickCycles = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::ReceiveFromHost
//
//  Stamped with the cycle the instruction just run began at, as a byte taken by
//  TakeHostBytes is.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::ReceiveFromHost (Byte value, Byte errors)
{
    m_rxQueue.PushEntry (value, errors);

    if (m_inputJournal != nullptr)
    {
        m_inputJournal->RecordObserved (m_inputJournal->GetCycle() - m_tickCycles, InputKind::AciaByte, value, m_portIndex, errors);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::SetHostLines
//
//  Stored as the pending modem inputs, which Tick applies and journals after the
//  poll. The chip has no DSR input.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::SetHostLines (bool cts, bool dsr, bool dcd)
{
    Byte  bits = (Byte) ((dcd ? kRr0Dcd : 0) | (cts ? kRr0Cts : 0));



    if (bits != GetPendingModemBits() || bits != GetModemBits())
    {
        SetModemInputs (cts, dsr, dcd);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::ApplyHostLinesNow
//
//  The lines change at once, and an enabled one latches as a change from a poll
//  does.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::ApplyHostLinesNow (bool cts, bool dsr, bool dcd)
{
    SetModemInputs (cts, dsr, dcd);
    m_modemInputDirty.store (false);

    ApplyModemBits (GetPendingModemBits());
    NoteLines();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::NoteHostConnection
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::NoteHostConnection (bool isOpen, std::string_view peer)
{
    std::span<const Byte>  bytes ((const Byte *) peer.data(), peer.size());



    m_connectedPeer = isOpen ? std::optional<std::string> (peer) : std::nullopt;

    if (m_inputJournal != nullptr)
    {
        m_inputJournal->RecordObserved (m_inputJournal->GetCycle() - m_tickCycles, InputKind::AciaConnection, isOpen ? 1 : 0, m_portIndex, 0, peer);
    }

    EmitComm (IoEventKind::SerialConnection, isOpen ? 1 : 0, 0, bytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::NoteFormat
//
//  Passes the format to the attachment when it differs from the one last passed.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::NoteFormat()
{
    HRESULT           hr     = S_OK;
    SerialLineFormat  format = GetLineFormat();



    BAIL_OUT_IF (m_endpoint == nullptr,   S_OK);
    BAIL_OUT_IF (m_notedFormat == format, S_OK);

    m_notedFormat = format;
    m_endpoint->OnFormatChanged (format);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::GetLineFormat
//
//  The transmitter's rate and word length, since a PC port has one of each for
//  both directions.
//
////////////////////////////////////////////////////////////////////////////////

SerialLineFormat Scc8530Channel::GetLineFormat() const
{
    constexpr Byte    kTwoStops  = 0x0C;
    SerialLineFormat  format;
    Byte              stops      = m_wr[4] & kWr4StopMask;



    format.baud     = GetTransmitBaud();
    format.wordBits = GetTransmitBits();
    format.stopBits = (stops == kTwoStops) ? SerialStopBits::Two : (stops > kWr4OneStop) ? SerialStopBits::OneAndHalf : SerialStopBits::One;

    if ((m_wr[4] & kWr4Parity) != 0)
    {
        format.parity = (m_wr[4] & kWr4EvenParity) ? SerialParity::Even : SerialParity::Odd;
    }

    return format;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::CanLoadTransmitter
//
//  With auto enables on, CTS turns the transmitter on and off, except in local
//  loopback and auto echo. No byte is sent during a break.
//
////////////////////////////////////////////////////////////////////////////////

bool Scc8530Channel::CanLoadTransmitter() const
{
    bool  isOn     = (m_wr[5] & kWr5TxEnable) != 0 && (m_wr[5] & kWr5Break) == 0;
    bool  isGated  = (m_wr[3] & kWr3AutoEnables) != 0 && !IsLoopback() && (m_wr[14] & kWr14AutoEcho) == 0;
    bool  hasClock = GetTransmitBaud() > 0.0;



    return isOn && hasClock && (!isGated || m_cts);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::TryLoadTransmitter
//
//  Moves a waiting byte into an idle shift register. The buffer is then empty,
//  which is the transmit interrupt's condition. A negative remainder from the
//  character just finished is added to the new one, so back-to-back characters
//  don't drift.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::TryLoadTransmitter()
{
    HRESULT  hr       = S_OK;
    bool     canStart = !m_txBusy && m_txFull && CanLoadTransmitter();
    int64_t  overshot = (std::min) (m_txRemaining, (int64_t) 0);



    BAIL_OUT_IF (!canStart, S_OK);

    m_txShift     = m_txBuffer;
    m_txFull      = false;
    m_txBusy      = true;
    m_txRemaining = overshot + GetCharacterFixedCycles (GetTransmitBaud(), GetTransmitBits());
    m_txPending   = (m_wr[1] & kWr1TxInt) != 0;

    EmitComm (IoEventKind::SerialSent, m_txShift);
    m_owner.OnInterruptsChanged();

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::AdvanceTransmitter
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::AdvanceTransmitter (int64_t fixedCycles)
{
    HRESULT  hr = S_OK;



    if (!m_txBusy)
    {
        TryLoadTransmitter();
    }

    BAIL_OUT_IF (!m_txBusy, S_OK);

    m_txRemaining -= fixedCycles;

    while (m_txBusy && m_txRemaining <= 0)
    {
        m_txBusy = false;
        FinishTransmit (m_txShift);
        TryLoadTransmitter();
    }

    if (!m_txBusy)
    {
        m_txRemaining = 0;
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::FinishTransmit
//
//  Passes a byte whose shift has ended to the attachment, and to the receiver
//  in local loopback. In auto echo the line repeats what is received, so the
//  transmitter's bytes aren't sent. A replay sends nothing: a byte goes back to
//  the receiver where the port had a loopback plug at the time, whatever is
//  attached now.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::FinishTransmit (Byte sent)
{
    bool  isOnLine = (m_wr[14] & kWr14AutoEcho) == 0;
    int   bits     = GetTransmitBits();
    Byte  value    = (Byte) (sent & ((1u << bits) - 1));



    if (isOnLine && m_isOutputMuted && m_hasLoopback)
    {
        EnqueueLoopedBackByte (value);
    }

    if (isOnLine && !m_isOutputMuted && m_endpoint != nullptr)
    {
        m_endpoint->OnByteTransmitted (value);
    }

    if (IsLoopback() && IsReceiverOn())
    {
        LandReceivedByte (value, 0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::SetInputJournal
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::SetInputJournal (InputJournal * journal, uint16_t portIndex)
{
    m_inputJournal = journal;
    m_portIndex    = portIndex;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::ApplyInput
//
//  A journaled byte goes back into the receive queue where the emulation thread
//  took it live, ahead of the receiver's tick, with the receive errors in the
//  record's data. Journaled lines are applied by that tick, as they were live,
//  so the instruction just before it reads the old ones. A connection is
//  logged again.
//
////////////////////////////////////////////////////////////////////////////////

bool Scc8530Channel::ApplyInput (const InputRecord & record)
{
    bool                   isMine    = record.detail == m_portIndex;
    bool                   isApplied = false;
    std::span<const Byte>  peer ((const Byte *) record.payload.data(), record.payload.size());



    if (!isMine)
    {
        return false;
    }

    switch (record.kind)
    {
    case InputKind::AciaByte:
        m_rxQueue.PushEntry (record.value, (Byte) record.data);
        isApplied = true;
        break;

    case InputKind::SerialLines:
        m_replayedLines = record.value;
        isApplied       = true;
        break;

    case InputKind::AciaConnection:
        EmitComm (IoEventKind::SerialConnection, record.value, 0, peer);
        isApplied = true;
        break;

    default:
        break;
    }

    return isApplied;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::UseCurrentAttachment
//
//  The lines the attachment has now are applied at the next live tick.
//
////////////////////////////////////////////////////////////////////////////////

bool Scc8530Channel::UseCurrentAttachment()
{
    bool  hasLoopback = m_endpoint != nullptr && m_endpoint->IsLoopback();
    bool  isChanged   = hasLoopback != m_hasLoopback;



    m_hasLoopback = hasLoopback;

    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::TakeHostBytes
//
//  Moves an attachment's bytes into the receive queue and, while the input
//  journal is attached, journals each as made during the instruction just run.
//  Behind live, when HostInputGate::IsHeld returns true, the journal supplies
//  the bytes, so none are taken.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::TakeHostBytes (uint32_t cycles)
{
    Byte  value = 0;



    if (m_inputGate != nullptr && m_inputGate->IsHeld())
    {
        return;
    }

    while (m_rxInbox.TryPop (value))
    {
        m_rxQueue.Push (&value, 1);

        if (m_inputJournal != nullptr)
        {
            m_inputJournal->RecordObserved (m_inputJournal->GetCycle() - cycles, InputKind::AciaByte, value, m_portIndex, 0);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::IsReceiverOn
//
//  With auto enables on, DCD turns the receiver on and off, except in local
//  loopback.
//
////////////////////////////////////////////////////////////////////////////////

bool Scc8530Channel::IsReceiverOn() const
{
    bool  isGated = (m_wr[3] & kWr3AutoEnables) != 0 && !IsLoopback();



    return (m_wr[3] & kWr3RxEnable) != 0 && GetReceiveBaud() > 0.0 && (!isGated || m_dcd);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::AdvanceReceiver
//
//  Lands queued bytes one character time apart while the receiver is on. For a
//  byte queued to an idle receiver, the countdown is set on the next tick and
//  runs from the tick after it, so a byte queued partway through a tick isn't
//  charged for time that passed before it was queued.
//
//  In local loopback the receiver isn't connected to the line, so no queued
//  byte arrives.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::AdvanceReceiver (int64_t fixedCycles)
{
    HRESULT  hr         = S_OK;
    Byte     value      = 0;
    Byte     errors     = 0;
    bool     isIdle     = !m_rxActive && m_rxQueue.GetCount() == 0;
    bool     isOn       = !isIdle && !IsLoopback() && IsReceiverOn();
    bool     startedNow = isOn && !m_rxActive;



    BAIL_OUT_IF (!isOn, S_OK);

    if (startedNow)
    {
        m_rxActive    = true;
        m_rxRemaining = GetCharacterFixedCycles (GetReceiveBaud(), GetReceiveBits());
    }

    BAIL_OUT_IF (startedNow, S_OK);

    m_rxRemaining -= fixedCycles;

    while (m_rxActive && m_rxRemaining <= 0)
    {
        if (m_rxQueue.TryPop (value, errors))
        {
            LandReceivedByte (value, errors);
        }

        m_rxActive    = m_rxQueue.GetCount() != 0;
        m_rxRemaining = m_rxActive ? m_rxRemaining + GetCharacterFixedCycles (GetReceiveBaud(), GetReceiveBits()) : 0;
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::LandReceivedByte
//
//  Moves a byte whose last bit has arrived into the FIFO. With the FIFO full, it
//  replaces the newest byte there and marks it as an overrun.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::LandReceivedByte (Byte value, Byte errors)
{
    ReceivedByte  received { FrameReceivedByte (value), 0 };



    received.errors |= (errors & kRxErrorParity)  ? kRr1Parity  : 0;
    received.errors |= (errors & kRxErrorFraming) ? kRr1Framing : 0;
    received.errors |= (errors & kRxErrorOverrun) ? kRr1Overrun : 0;

    if (m_fifoCount == kFifoDepth)
    {
        EmitComm (IoEventKind::SerialOverrun, m_fifo[kFifoDepth - 1].value);

        received.errors        |= kRr1Overrun;
        m_fifo[kFifoDepth - 1] = received;
    }
    else
    {
        m_fifo[m_fifoCount] = received;
        m_fifoCount++;
    }

    if (m_isRxArmed)
    {
        m_isRxArmed = false;
        m_isFirstRx = true;
    }

    if ((m_wr[14] & kWr14AutoEcho) != 0 && m_endpoint != nullptr && !m_isOutputMuted)
    {
        m_endpoint->OnByteTransmitted (value);
    }

    EmitComm (IoEventKind::SerialReceived, received.value, errors);
    m_owner.OnInterruptsChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::FrameReceivedByte
//
//  A word shorter than eight bits is read with its parity bit above it, when
//  parity is on, and ones in the bits above that. An attachment has no parity
//  bit to send, so it is the correct one for the word.
//
////////////////////////////////////////////////////////////////////////////////

Byte Scc8530Channel::FrameReceivedByte (Byte value) const
{
    constexpr int  kByteBits = 8;
    int            bits      = GetReceiveBits();
    uint32_t       word      = value & ((1u << bits) - 1);
    uint32_t       framed    = word | (0xFFu << bits);
    bool           hasParity = bits < kByteBits && (m_wr[4] & kWr4Parity) != 0;
    bool           isOdd     = (std::popcount (word) & 1) != 0;
    bool           isEven    = (m_wr[4] & kWr4EvenParity) != 0;



    if (hasParity && isOdd != isEven)
    {
        framed &= ~(1u << bits);
    }

    return (Byte) framed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::SetEndpoint
//
//  Any change of attachment empties the receive queue and turns the modem inputs
//  on, which is what a port with nothing plugged in reads on the 6551. The
//  current DTR and RTS and the format are then passed to the new attachment,
//  and a host link is polled at the next tick. The old attachment's connection
//  closes with it.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::SetEndpoint (IAciaEndpoint * endpoint)
{
    CloseConnection();

    m_rxInbox.Clear();
    m_rxQueue.Clear();
    m_rxActive    = false;
    m_rxRemaining = 0;

    m_pendingCts.store (true);
    m_pendingDcd.store (true);
    m_modemInputDirty.store (false);
    m_replayedLines.reset();
    m_cts = true;
    m_dcd = true;

    m_endpoint      = endpoint;
    m_hasLoopback   = m_endpoint != nullptr && m_endpoint->IsLoopback();
    m_isHostLink    = m_endpoint != nullptr && m_endpoint->IsHostLink();
    m_pollRemaining = 0;
    m_notedFormat.reset();

    if (m_endpoint != nullptr)
    {
        m_notifiedDtr   = IsDtrOn();
        m_notifiedRts   = IsRtsOn();
        m_notifiedBreak = false;
        m_endpoint->OnModemControlChanged (m_notifiedDtr, m_notifiedRts);
        NoteFormat();
        m_endpoint->OnAttached();
    }

    TryLoadTransmitter();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::SetModemInputs
//
//  Stored for the emulation thread, which applies them at its next tick. The
//  chip has no DSR input.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::SetModemInputs (bool cts, bool dsr, bool dcd)
{
    UNREFERENCED_PARAMETER (dsr);

    m_pendingCts.store (cts);
    m_pendingDcd.store (dcd);
    m_modemInputDirty.store (true, std::memory_order_release);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::ApplyPendingModemInputs
//
//  Applies the lines stored by SetModemInputs and, while the input journal is
//  attached, journals a change as made during the instruction just run. Behind
//  live, when HostInputGate::IsHeld returns true, the journal supplies the
//  lines, so these wait. Replayed lines that differ from the attachment's are
//  marked as changed, so the first live tick applies the attachment's.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::ApplyPendingModemInputs (uint32_t cycles)
{
    HRESULT  hr   = S_OK;
    Byte     bits = 0;



    if (m_replayedLines.has_value())
    {
        ApplyModemBits (*m_replayedLines);
        m_replayedLines.reset();

        if (GetPendingModemBits() != GetModemBits())
        {
            m_modemInputDirty.store (true);
        }
    }

    BAIL_OUT_IF (m_inputGate != nullptr && m_inputGate->IsHeld(), S_OK);

    m_modemInputDirty.store (false);
    bits = GetPendingModemBits();

    BAIL_OUT_IF (bits == GetModemBits(), S_OK);

    ApplyModemBits (bits);

    if (m_inputJournal != nullptr)
    {
        m_inputJournal->RecordObserved (m_inputJournal->GetCycle() - cycles, InputKind::SerialLines, bits, m_portIndex, 0);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::ApplyModemBits
//
//  The lines as read register 0 has them.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::ApplyModemBits (Byte bits)
{
    Byte  before = GetModemBits();



    m_cts = (bits & kRr0Cts) != 0;
    m_dcd = (bits & kRr0Dcd) != 0;

    if (((before ^ GetModemBits()) & m_wr[15]) != 0)
    {
        LatchExternal();
    }

    TryLoadTransmitter();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::LatchExternal
//
//  Read register 0's modem bits stay as they are at the first enabled change
//  until the reset external/status command.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::LatchExternal()
{
    if (!m_isLatched)
    {
        m_isLatched       = true;
        m_latchedBits     = GetModemBits();
        m_externalPending = (m_wr[1] & kWr1ExternalInt) != 0;

        m_owner.OnInterruptsChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::ResetExternal
//
//  Opens the latches. An enabled input that changed while they were closed
//  latches again, as a new change.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::ResetExternal()
{
    bool  hasChanged = m_isLatched && ((m_latchedBits ^ GetModemBits()) & m_wr[15]) != 0;



    m_isLatched       = false;
    m_externalPending = false;

    if (hasChanged)
    {
        LatchExternal();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::GetModemBits
//
////////////////////////////////////////////////////////////////////////////////

Byte Scc8530Channel::GetModemBits() const
{
    return (Byte) ((m_dcd ? kRr0Dcd : 0) | (m_cts ? kRr0Cts : 0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::GetPendingModemBits
//
////////////////////////////////////////////////////////////////////////////////

Byte Scc8530Channel::GetPendingModemBits() const
{
    return (Byte) ((m_pendingDcd.load() ? kRr0Dcd : 0) | (m_pendingCts.load() ? kRr0Cts : 0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::NotifyModemControl
//
//  Passes DTR, RTS, and break to the attachment when they differ from the values
//  last passed.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::NotifyModemControl()
{
    HRESULT  hr       = S_OK;
    bool     dtr      = IsDtrOn();
    bool     rts      = IsRtsOn();
    bool     breakNow = (m_wr[5] & kWr5Break) != 0;



    BAIL_OUT_IF (m_endpoint == nullptr, S_OK);

    if (dtr != m_notifiedDtr || rts != m_notifiedRts)
    {
        m_notifiedDtr = dtr;
        m_notifiedRts = rts;
        m_endpoint->OnModemControlChanged (dtr, rts);
    }

    if (breakNow != m_notifiedBreak)
    {
        m_notifiedBreak = breakNow;
        m_endpoint->OnBreakChanged (breakNow);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::GetRtxcHz
//
////////////////////////////////////////////////////////////////////////////////

double Scc8530Channel::GetRtxcHz() const
{
    bool  isRunning = !m_clocks.isRtxcCrystal || (m_wr[11] & kWr11Crystal) != 0;



    return isRunning ? (double) m_clocks.rtxcHz : 0.0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::GetClockHz
//
//  A clock source's rate, or 0 for one that isn't running. The baud rate
//  generator divides its input by twice the time constant plus 2. Nothing is
//  connected to TRxC, and the phase-locked loop isn't emulated.
//
////////////////////////////////////////////////////////////////////////////////

double Scc8530Channel::GetClockHz (ClockSource source) const
{
    double  hz       = 0.0;
    double  input    = (m_wr[14] & kWr14FromPclk) ? (double) m_clocks.pclkHz : GetRtxcHz();
    int     constant = m_wr[12] | (m_wr[13] << 8);



    if (source == ClockSource::Rtxc)
    {
        hz = GetRtxcHz();
    }
    else if (source == ClockSource::Generator && (m_wr[14] & kWr14Generator) != 0)
    {
        hz = input / (2.0 * (constant + 2));
    }

    return hz;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::GetBaud
//
//  A clock source's rate divided by write register 4's clock mode. With no stop
//  bits selected the channel is in a synchronous mode, which has no rate here.
//
////////////////////////////////////////////////////////////////////////////////

double Scc8530Channel::GetBaud (ClockSource source) const
{
    constexpr int     kModeShift  = 6;
    constexpr double  kDividers[] = { 1.0, 16.0, 32.0, 64.0 };
    bool              isAsync     = (m_wr[4] & kWr4StopMask) != 0;



    return isAsync ? GetClockHz (source) / kDividers[m_wr[4] >> kModeShift] : 0.0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::GetTransmitBaud
//
////////////////////////////////////////////////////////////////////////////////

double Scc8530Channel::GetTransmitBaud() const
{
    constexpr int  kShift = 3;
    constexpr int  kMask  = 0x03;



    return GetBaud ((ClockSource) ((m_wr[11] >> kShift) & kMask));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::GetReceiveBaud
//
////////////////////////////////////////////////////////////////////////////////

double Scc8530Channel::GetReceiveBaud() const
{
    constexpr int  kShift = 5;
    constexpr int  kMask  = 0x03;



    return GetBaud ((ClockSource) ((m_wr[11] >> kShift) & kMask));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::GetTransmitBits
//
//  Write register 5's word length: 5, 7, 6, or 8 bits.
//
////////////////////////////////////////////////////////////////////////////////

int Scc8530Channel::GetTransmitBits() const
{
    constexpr int  kShift  = 5;
    constexpr int  kMask   = 0x03;
    constexpr int  kBits[] = { 5, 7, 6, 8 };



    return kBits[(m_wr[5] >> kShift) & kMask];
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::GetReceiveBits
//
//  Write register 3's word length, coded as write register 5's is.
//
////////////////////////////////////////////////////////////////////////////////

int Scc8530Channel::GetReceiveBits() const
{
    constexpr int  kShift  = 6;
    constexpr int  kBits[] = { 5, 7, 6, 8 };



    return kBits[m_wr[3] >> kShift];
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::GetTransmitCharacterCycles
//
////////////////////////////////////////////////////////////////////////////////

double Scc8530Channel::GetTransmitCharacterCycles() const
{
    int64_t  fixed = GetCharacterFixedCycles (GetTransmitBaud(), GetTransmitBits());



    return (double) fixed / (double) (1LL << kFixedShift);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::GetCharacterFixedCycles
//
//  One character at `baud` in fixed-point machine cycles, or 0 with no clock: a
//  start bit, the word, a parity bit when parity is on, and 1, 1.5, or 2 stop
//  bits. Counted in half bits so the half stop bit is exact.
//
////////////////////////////////////////////////////////////////////////////////

int64_t Scc8530Channel::GetCharacterFixedCycles (double baud, int wordBits) const
{
    constexpr int  kStopShift = 2;
    int            stopHalves = 1 + ((m_wr[4] & kWr4StopMask) >> kStopShift);
    int            parityBits = (m_wr[4] & kWr4Parity) ? 1 : 0;
    int            halfBits   = 2 * (1 + wordBits + parityBits) + stopHalves;
    double         cycles     = 0.0;



    if (baud > 0.0)
    {
        cycles = (double) m_cpuClockHz * (double) halfBits / (2.0 * baud);
    }

    return (int64_t) std::llround (cycles * (double) (1LL << kFixedShift));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::SetCommEventSink
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::SetCommEventSink (ICommEventSink * sink)
{
    m_commSink   = sink;
    m_notedLines = GetLineBits();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::GetLineBits
//
//  The lines on, as IoEventLog's kLine bits.
//
////////////////////////////////////////////////////////////////////////////////

Byte Scc8530Channel::GetLineBits() const
{
    bool  isPending = IsRxPending() || IsTxPending() || IsExternalPending();
    Byte  bits      = 0;



    bits |= IsDtrOn() ? IoEventLog::kLineDtr : 0;
    bits |= IsRtsOn() ? IoEventLog::kLineRts : 0;
    bits |= m_cts     ? IoEventLog::kLineCts : 0;
    bits |= m_dcd     ? IoEventLog::kLineDcd : 0;
    bits |= isPending ? IoEventLog::kLineIrq : 0;

    return bits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::NoteLines
//
//  A serial log entry for the lines, when they differ from the last one.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::NoteLines()
{
    Byte  bits = 0;



    if (m_commSink == nullptr)
    {
        return;
    }

    bits = GetLineBits();

    if (bits != m_notedLines)
    {
        m_notedLines = bits;
        EmitComm (IoEventKind::SerialLines, 0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::GetLogControl
//
//  The transmit format as a 6551's control register has it, which is the form
//  the serial log's waveform is drawn from. The rate is in IoEvent::baud.
//
////////////////////////////////////////////////////////////////////////////////

Byte Scc8530Channel::GetLogControl() const
{
    constexpr int   kMaxWordBits = 8;
    constexpr int   kWordShift   = 5;
    constexpr Byte  kTwoStops    = 0x80;
    bool            isOneStop    = (m_wr[4] & kWr4StopMask) == kWr4OneStop;



    return (Byte) (((kMaxWordBits - GetTransmitBits()) << kWordShift) | (isOneStop ? 0 : kTwoStops));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::GetLogCommand
//
//  The parity and DTR as a 6551's command register has them.
//
////////////////////////////////////////////////////////////////////////////////

Byte Scc8530Channel::GetLogCommand() const
{
    constexpr Byte  kDtr        = 0x01;
    constexpr Byte  kParity     = 0x20;
    constexpr Byte  kEvenParity = 0x40;
    Byte            command     = 0;



    command |= IsDtrOn()                    ? kDtr        : 0;
    command |= (m_wr[4] & kWr4Parity)       ? kParity     : 0;
    command |= (m_wr[4] & kWr4EvenParity)   ? kEvenParity : 0;

    return command;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::EmitComm
//
//  A received byte's receive errors go in the entry's reg. A byte sent or
//  received also goes to the traffic log.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::EmitComm (
    IoEventKind              kind,
    Byte                     value,
    Byte                     errors,
    std::span<const Byte>    bytes)
{
    IoEvent  event    = IoEvent();
    bool     isSent   = kind == IoEventKind::SerialSent;
    bool     isLogged = (isSent && !m_isOutputMuted) || kind == IoEventKind::SerialReceived;



    if (isLogged && m_trafficLog)
    {
        m_trafficLog (isSent, value, m_elapsedCycles);
    }

    if (m_commSink == nullptr)
    {
        return;
    }

    event.kind    = kind;
    event.address = m_commandAddress;
    event.chip    = m_commPort;
    event.value   = value;
    event.reg     = errors;
    event.control = GetLogControl();
    event.command = GetLogCommand();
    event.lines   = GetLineBits();
    event.baud    = (uint32_t) std::llround (GetTransmitBaud());

    m_commSink->OnCommEvent (event, bytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::GetDiagnostics
//
//  The registers as a guest reads them, without the effects of a read, then the
//  format they set, the modem lines, and the traffic.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::GetDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    DiagnosticsGroup  registers { "8530", {} };
    DiagnosticsGroup  lines     { "Modem lines", {} };
    DiagnosticsGroup  traffic   { "Traffic", {} };
    std::string       attached  = "none";



    if (m_endpoint != nullptr)
    {
        attached = m_endpoint->GetDescription();
    }

    AddRegisterRows (registers);

    lines.rows.push_back (MakeFlagRow ("DTR", IsDtrOn()));
    lines.rows.push_back (MakeFlagRow ("RTS", IsRtsOn()));
    lines.rows.push_back (MakeFlagRow ("CTS", m_cts));
    lines.rows.push_back (MakeFlagRow ("DCD", m_dcd));

    traffic.rows.push_back (MakeFlagRow ("Sending",       m_txBusy || m_txFull));
    traffic.rows.push_back (MakeTextRow ("Bytes in FIFO", std::format ("{}", m_fifoCount)));
    traffic.rows.push_back (MakeTextRow ("Bytes waiting", std::format ("{}", GetQueuedReceiveCount())));
    traffic.rows.push_back (MakeTextRow ("Attachment",    attached));

    snapshot.groups.push_back (std::move (registers));
    snapshot.groups.push_back (std::move (lines));
    snapshot.groups.push_back (std::move (traffic));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::AddRegisterRows
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::AddRegisterRows (DiagnosticsGroup & group) const
{
    static constexpr int  kShownRegisters[] = { 1, 3, 4, 5, 10, 11, 12, 13, 14, 15 };



    group.rows.push_back (MakeByteRow ("RR0", GetStatus(), { "BREAK", "UNDERRUN", "CTS", "SYNC", "DCD", "TX EMPTY", "ZERO", "RX FULL" }));
    group.rows.push_back (MakeByteRow ("RR1", GetErrors(), { "EOF", "FRAMING", "OVERRUN", "PARITY", "", "", "", "ALL SENT" }));

    for (int index : kShownRegisters)
    {
        group.rows.push_back (MakeHexRow (std::format ("WR{}", index), m_wr[(size_t) index], kByteDigits));
    }

    group.rows.push_back (MakeTextRow ("Transmit baud", std::format ("{:g}", GetTransmitBaud())));
    group.rows.push_back (MakeTextRow ("Receive baud",  std::format ("{:g}", GetReceiveBaud())));
    group.rows.push_back (MakeTextRow ("Word length",   std::format ("{}", GetTransmitBits())));
    group.rows.push_back (MakeHexRow  ("Received",      PeekData(), kByteDigits));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::AddIoRegisters
//
//  The data register is two addresses above the command register.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::AddIoRegisters (std::vector<DiagnosticsIoRegister> & registers) const
{
    constexpr Word  kDataOffset = 2;



    registers.push_back ({ m_commandAddress,                        m_diagnosticsTitle + ": 8530 command register; a write selects a register for the next access" });
    registers.push_back ({ (Word) (m_commandAddress + kDataOffset), m_diagnosticsTitle + ": 8530 data register; read the received byte, write a byte to send" });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::SaveState
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::SaveState (StateWriter & writer) const
{
    std::vector<SerialByteQueue::Entry>  waiting;



    m_rxQueue.CopyTo (waiting);

    writer.WriteBytes  (m_wr.data(), m_wr.size());
    writer.WriteByte   (m_txBuffer);
    writer.WriteBool   (m_txFull);
    writer.WriteByte   (m_txShift);
    writer.WriteBool   (m_txBusy);
    writer.WriteUInt64 ((uint64_t) m_txRemaining);
    writer.WriteBool   (m_txPending);

    writer.WriteBool   (m_rxActive);
    writer.WriteUInt64 ((uint64_t) m_rxRemaining);
    writer.WriteByte   ((Byte) m_fifoCount);

    for (const ReceivedByte & received : m_fifo)
    {
        writer.WriteByte (received.value);
        writer.WriteByte (received.errors);
    }

    writer.WriteByte   (m_lastRead);
    writer.WriteByte   (m_rxErrors);
    writer.WriteBool   (m_isTopRead);
    writer.WriteBool   (m_isRxArmed);
    writer.WriteBool   (m_isFirstRx);
    writer.WriteUInt32 ((uint32_t) waiting.size());

    for (const SerialByteQueue::Entry & entry : waiting)
    {
        writer.WriteByte (entry.value);
        writer.WriteByte (entry.errors);
    }

    writer.WriteBool (m_cts);
    writer.WriteBool (m_dcd);
    writer.WriteBool (m_hasLoopback);
    writer.WriteBool (m_externalPending);
    writer.WriteBool (m_isLatched);
    writer.WriteByte (m_latchedBits);
    writer.WriteBool (m_notifiedDtr);
    writer.WriteBool (m_notifiedRts);
    writer.WriteBool (m_notifiedBreak);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::LoadState
//
//  A read past the end of the state sets its output to zero and the reader's
//  result to a failure, which the chip's EndSection returns.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Scc8530Channel::LoadState (StateReader & reader)
{
    constexpr uint32_t  kMaxWaiting = 1u << 20;
    HRESULT             hr          = S_OK;
    uint64_t            remaining   = 0;
    uint32_t            count       = 0;
    uint32_t            i           = 0;
    Byte                fifoCount   = 0;
    Byte                value       = 0;
    Byte                errors      = 0;



    reader.ReadBytes  (m_wr.data(), m_wr.size());
    reader.ReadByte   (m_txBuffer);
    reader.ReadBool   (m_txFull);
    reader.ReadByte   (m_txShift);
    reader.ReadBool   (m_txBusy);
    reader.ReadUInt64 (remaining);
    m_txRemaining = (int64_t) remaining;
    reader.ReadBool   (m_txPending);

    reader.ReadBool   (m_rxActive);
    reader.ReadUInt64 (remaining);
    m_rxRemaining = (int64_t) remaining;
    reader.ReadByte   (fifoCount);
    CBREx (fifoCount <= kFifoDepth, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    m_fifoCount = fifoCount;

    for (ReceivedByte & received : m_fifo)
    {
        reader.ReadByte (received.value);
        reader.ReadByte (received.errors);
    }

    reader.ReadByte   (m_lastRead);
    reader.ReadByte   (m_rxErrors);
    reader.ReadBool   (m_isTopRead);
    reader.ReadBool   (m_isRxArmed);
    reader.ReadBool   (m_isFirstRx);
    reader.ReadUInt32 (count);
    CBREx (count <= kMaxWaiting, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    m_rxQueue.Clear();

    for (i = 0; i < count; i++)
    {
        reader.ReadByte (value);
        reader.ReadByte (errors);
        m_rxQueue.PushEntry (value, errors);
    }

    LoadLines (reader);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel::LoadLines
//
//  The attachment is wiring, so the lines it has now are applied at the next
//  live tick when they differ from the ones loaded. A loopback plug's lines
//  follow the loaded DTR and RTS.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530Channel::LoadLines (StateReader & reader)
{
    m_replayedLines.reset();

    reader.ReadBool (m_cts);
    reader.ReadBool (m_dcd);
    reader.ReadBool (m_hasLoopback);
    reader.ReadBool (m_externalPending);
    reader.ReadBool (m_isLatched);
    reader.ReadByte (m_latchedBits);
    reader.ReadBool (m_notifiedDtr);
    reader.ReadBool (m_notifiedRts);
    reader.ReadBool (m_notifiedBreak);

    if (m_endpoint != nullptr && m_endpoint->IsLoopback())
    {
        m_endpoint->OnModemControlChanged (m_notifiedDtr, m_notifiedRts);
    }

    if (GetPendingModemBits() != GetModemBits())
    {
        m_modemInputDirty.store (true);
    }
}
