#pragma once

#include "Pch.h"

#include "Debugger/IDiagnosticsProvider.h"
#include "Devices/ISerialChannel.h"
#include "Devices/Serial/SerialLineFormat.h"
#include "Devices/SerialByteQueue.h"

class StateReader;
class StateWriter;

struct DiagnosticsGroup;

enum class IoEventKind : uint8_t;





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Clocks
//
//  What a board connects to the chip's clock pins. A crystal at RTxC is a
//  clock only while write register 11's bit 7 turns its oscillator on.
//
////////////////////////////////////////////////////////////////////////////////

struct Scc8530Clocks
{
    uint32_t  rtxcHz        = 0;
    bool      isRtxcCrystal = false;
    uint32_t  pclkHz        = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  IScc8530ChannelOwner
//
//  The chip a channel is part of, called when a channel's pending interrupts
//  may have changed.
//
////////////////////////////////////////////////////////////////////////////////

class IScc8530ChannelOwner
{
public:
    virtual       ~IScc8530ChannelOwner() = default;

    virtual void         OnInterruptsChanged () = 0;
    virtual IrqSourceId  GetIrqSource        () const = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530Channel
//
//  One of an 8530's two channels, in asynchronous mode: its registers, its
//  transmitter and receiver, its baud rate generator, and its interrupt
//  conditions. Scc8530 has what the two channels share: the register pointer
//  decoding, write registers 2 and 9, and read registers 2 and 3.
//
//  Both directions take one character time per byte, in machine cycles. The
//  transmitter has one buffer register in front of its shift register. The
//  receiver has a FIFO of three bytes, each with its error bits. A byte that
//  arrives with the FIFO full replaces the newest byte in it and sets that
//  byte's overrun bit. The overrun bit latches when the byte is read, until
//  the error reset command.
//
//  Bytes from an attachment go into a queue that the guest can't read, and
//  arrive one character time apart, whatever the guest reads. While the
//  receiver is off or has no clock they stay in the queue, as they do for the
//  6551.
//
//  A change of a modem input that write register 15 enables latches the
//  enabled modem bits of read register 0 until the reset external/status
//  command.
//
//  Not emulated: the synchronous modes, whose registers are stored and read
//  back only; the digital phase-locked loop; the zero count interrupt; and
//  the break bit of read register 0. A break from an attachment is received
//  as a zero with a framing error.
//
//  Written from Zilog's SCC User's Manual (1992).
//
////////////////////////////////////////////////////////////////////////////////

class Scc8530Channel : public ISerialChannel, public IDiagnosticsProvider
{
public:
    static constexpr size_t  kFifoDepth        = 3;
    static constexpr int     kRegisterCount    = 16;

    // Read register 0.
    static constexpr Byte    kRr0RxAvailable   = 0x01;
    static constexpr Byte    kRr0TxEmpty       = 0x04;
    static constexpr Byte    kRr0Dcd           = 0x08;
    static constexpr Byte    kRr0Cts           = 0x20;
    static constexpr Byte    kRr0TxUnderrun    = 0x40;

    // Read register 1.
    static constexpr Byte    kRr1AllSent       = 0x01;
    static constexpr Byte    kRr1Residue       = 0x06;
    static constexpr Byte    kRr1Parity        = 0x10;
    static constexpr Byte    kRr1Overrun       = 0x20;
    static constexpr Byte    kRr1Framing       = 0x40;

    // Write register 0's commands, bits 3 to 5.
    static constexpr Byte    kCommandPointHigh      = 0x08;
    static constexpr Byte    kCommandResetExternal  = 0x10;
    static constexpr Byte    kCommandNextRxInt      = 0x20;
    static constexpr Byte    kCommandResetTxInt     = 0x28;
    static constexpr Byte    kCommandErrorReset     = 0x30;

    // Write register 1.
    static constexpr Byte    kWr1ExternalInt   = 0x01;
    static constexpr Byte    kWr1TxInt         = 0x02;
    static constexpr Byte    kWr1ParitySpecial = 0x04;
    static constexpr Byte    kWr1RxIntMask     = 0x18;
    static constexpr Byte    kWr1RxIntFirst    = 0x08;
    static constexpr Byte    kWr1RxIntAll      = 0x10;
    static constexpr Byte    kWr1RxIntSpecial  = 0x18;

    // Write register 3.
    static constexpr Byte    kWr3RxEnable      = 0x01;
    static constexpr Byte    kWr3AutoEnables   = 0x20;

    // Write register 4.
    static constexpr Byte    kWr4Parity        = 0x01;
    static constexpr Byte    kWr4EvenParity    = 0x02;
    static constexpr Byte    kWr4StopMask      = 0x0C;
    static constexpr Byte    kWr4OneStop       = 0x04;

    // Write register 5.
    static constexpr Byte    kWr5Rts           = 0x02;
    static constexpr Byte    kWr5TxEnable      = 0x08;
    static constexpr Byte    kWr5Break         = 0x10;
    static constexpr Byte    kWr5Dtr           = 0x80;

    // Write register 11.
    static constexpr Byte    kWr11Crystal      = 0x80;

    // Write register 14.
    static constexpr Byte    kWr14Generator    = 0x01;
    static constexpr Byte    kWr14FromPclk     = 0x02;
    static constexpr Byte    kWr14AutoEcho     = 0x08;
    static constexpr Byte    kWr14Loopback     = 0x10;

    // Write register 15, whose bits are read register 0's.
    static constexpr Byte    kWr15ResetValue   = 0xF8;

    Scc8530Channel (IScc8530ChannelOwner & owner, const Scc8530Clocks & clocks, Word commandAddress);

    // ISerialChannel
    void              Tick                       (uint32_t cycles) override;
    void              SetEndpoint                (IAciaEndpoint * endpoint) override;
    IAciaEndpoint *   GetEndpoint                () const override { return m_endpoint; }
    void              DropConnection             () override;
    void              SetOutputMuted             (bool isMuted) override { m_isOutputMuted = isMuted; }
    void              EnqueueReceivedBytes       (const Byte * bytes, size_t count) override { m_rxInbox.Push (bytes, count); }
    void              EnqueueLoopedBackByte      (Byte value) override { m_rxQueue.Push (&value, 1); }
    void              SetModemInputs             (bool cts, bool dsr, bool dcd) override;
    size_t            GetQueuedReceiveCount      () const override { return m_rxInbox.GetCount() + m_rxQueue.GetCount(); }
    void              ReceiveFromHost            (Byte value, Byte errors) override;
    void              SetHostLines               (bool cts, bool dsr, bool dcd) override;
    void              NoteHostConnection         (bool isOpen, std::string_view peer) override;
    void              ReceiveFromHostNow         (Byte value, Byte errors) override { m_rxQueue.PushEntry (value, errors); }
    void              ApplyHostLinesNow          (bool cts, bool dsr, bool dcd) override;
    uint64_t          GetElapsedCycles           () const override { return m_elapsedCycles; }
    uint32_t          GetCpuClockHz              () const override { return m_cpuClockHz; }
    SerialLineFormat  GetLineFormat              () const override;
    double            GetTransmitCharacterCycles () const override;
    bool              HasUnreadByte              () const override { return m_fifoCount != 0; }
    bool              IsCtsTrue                  () const override { return m_cts; }
    bool              IsDcdTrue                  () const override { return m_dcd; }
    bool              IsDtrOn                    () const override { return (m_wr[5] & kWr5Dtr) != 0; }
    bool              IsRtsOn                    () const override { return (m_wr[5] & kWr5Rts) != 0; }
    bool              IsBreakOn                  () const override { return (m_wr[5] & kWr5Break) != 0; }
    void              SetInputJournal            (InputJournal * journal, uint16_t portIndex) override;
    void              SetHostInputGate           (const HostInputGate * gate) override { m_inputGate = gate; }
    bool              ApplyInput                 (const InputRecord & record) override;
    void              RequeueReceivedBytes       (std::span<const Byte> bytes) override { m_rxQueue.Push (bytes.data(), bytes.size()); }
    bool              UseCurrentAttachment       () override;
    void              SetCommEventSink           (ICommEventSink * sink) override;
    void              SetTrafficLog              (TrafficLogFn log) override { m_trafficLog = std::move (log); }
    Byte              GetCommPort                () const override { return m_commPort; }

    IrqSourceId                   GetIrqSource           () const override { return m_owner.GetIrqSource(); }
    const IDiagnosticsProvider *  GetDiagnosticsProvider () const override { return m_diagnosticsId.empty() ? nullptr : this; }

    // IDiagnosticsProvider
    std::string  GetDiagnosticsId    () const override { return m_diagnosticsId; }
    std::string  GetDiagnosticsTitle () const override { return m_diagnosticsTitle; }
    void         GetDiagnostics      (DiagnosticsSnapshot & snapshot) const override;
    void         AddIoRegisters      (std::vector<DiagnosticsIoRegister> & registers) const override;

    void    SetCpuClockHz              (uint32_t hz);
    void    SetCommPort                (Byte port) { m_commPort = port; }
    void    SetDiagnosticsName         (std::string id, std::string title);

    // The chip's side: the registers by number, a read of the data register
    // with its effects and without, and the two resets.
    void    WriteRegister              (int index, Byte value);
    void    RunCommand                 (Byte command);
    void    WriteData                  (Byte value);
    Byte    ReadData                   ();
    Byte    PeekData                   () const { return m_fifoCount != 0 ? m_fifo[0].value : m_lastRead; }
    Byte    GetStatus                  () const;
    Byte    GetErrors                  () const;
    Byte    GetWriteRegister           (int index) const { return m_wr[(size_t) index]; }
    void    Reset                      (bool isHardware);

    // The interrupts pending, each already limited to what write register 1
    // enables. A special condition is a kind of receive interrupt.
    bool    IsRxPending                () const;
    bool    IsTxPending                () const { return m_txPending && (m_wr[1] & kWr1TxInt) != 0; }
    bool    IsExternalPending          () const { return m_externalPending && (m_wr[1] & kWr1ExternalInt) != 0; }
    bool    HasSpecialCondition        () const;

    // Bits per second for each direction, or 0 with no clock.
    double  GetTransmitBaud            () const;
    double  GetReceiveBaud             () const;

    // The channel's part of the chip's state.
    void     SaveState                 (StateWriter & writer) const;
    HRESULT  LoadState                 (StateReader & reader);

private:
    // Fixed point: cycle counts are stored scaled by 2^16 so pacing never
    // accumulates rounding.
    static constexpr int   kFixedShift = 16;

    struct ReceivedByte
    {
        Byte  value  = 0;
        Byte  errors = 0;
    };

    enum class ClockSource : Byte
    {
        Rtxc,
        Trxc,
        Generator,
        PhaseLockedLoop,
    };

    double   GetClockHz              (ClockSource source) const;
    double   GetRtxcHz               () const;
    double   GetBaud                 (ClockSource source) const;
    int      GetTransmitBits         () const;
    int      GetReceiveBits          () const;
    int64_t  GetCharacterFixedCycles (double baud, int wordBits) const;
    bool     IsLoopback              () const { return (m_wr[14] & kWr14Loopback) != 0; }
    bool     IsReceiverOn            () const;
    bool     CanLoadTransmitter      () const;
    bool     IsReceiverLocked        () const;
    Byte     GetSpecialErrors        () const;
    void     ArmFirstRxInterrupt     ();
    void     TryLoadTransmitter      ();
    void     AdvanceTransmitter      (int64_t fixedCycles);
    void     FinishTransmit          (Byte sent);
    void     TakeHostBytes           (uint32_t cycles);
    void     PollHostLink            (uint32_t cycles);
    void     CloseConnection         ();
    void     NoteClosedConnection    (uint32_t cycles);
    void     NoteFormat              ();
    void     AdvanceReceiver         (int64_t fixedCycles);
    void     LandReceivedByte        (Byte value, Byte errors);
    Byte     FrameReceivedByte       (Byte value) const;
    void     PopReceivedByte         ();
    void     ResetErrors             ();
    void     ResetExternal           ();
    void     ApplyPendingModemInputs (uint32_t cycles);
    void     ApplyModemBits          (Byte bits);
    Byte     GetPendingModemBits     () const;
    void     LatchExternal           ();
    Byte     GetModemBits            () const;
    void     NotifyModemControl      ();
    Byte     GetLogControl           () const;
    Byte     GetLogCommand           () const;
    Byte     GetLineBits             () const;
    void     NoteLines               ();
    void     EmitComm                (IoEventKind kind, Byte value, Byte errors = 0, std::span<const Byte> bytes = {});
    void     LoadLines               (StateReader & reader);
    void     AddRegisterRows         (DiagnosticsGroup & group) const;

    IScc8530ChannelOwner  & m_owner;
    Scc8530Clocks           m_clocks;
    Word                    m_commandAddress = 0;
    uint32_t                m_cpuClockHz     = 0;

    std::array<Byte, kRegisterCount>  m_wr = {};

    Byte     m_txBuffer    = 0;
    bool     m_txFull      = false;
    Byte     m_txShift     = 0;
    bool     m_txBusy      = false;
    int64_t  m_txRemaining = 0;
    bool     m_txPending   = false;

    SerialByteQueue                       m_rxInbox;             // an attachment's bytes, until the emulation thread takes them
    SerialByteQueue                       m_rxQueue;
    bool                                  m_rxActive    = false;
    int64_t                               m_rxRemaining = 0;
    std::array<ReceivedByte, kFifoDepth>  m_fifo        = {};    // the oldest byte first
    size_t                                m_fifoCount   = 0;
    Byte                                  m_lastRead    = 0;
    Byte                                  m_rxErrors    = 0;     // latched when their byte was read
    bool                                  m_isTopRead   = false; // the oldest byte was read while the FIFO was locked
    bool                                  m_isRxArmed   = false; // the next byte causes a first-character interrupt
    bool                                  m_isFirstRx   = false; // that interrupt is pending

    bool                 m_cts              = true;
    bool                 m_dcd              = true;
    atomic<bool>         m_pendingCts       = true;
    atomic<bool>         m_pendingDcd       = true;
    atomic<bool>         m_modemInputDirty  = false;
    std::optional<Byte>  m_replayedLines;                    // journaled lines, for the next tick
    bool                 m_externalPending  = false;
    bool                 m_isLatched        = false;
    Byte                 m_latchedBits      = 0;

    bool  m_notifiedDtr   = false;
    bool  m_notifiedRts   = false;
    bool  m_notifiedBreak = false;

    IAciaEndpoint        * m_endpoint      = nullptr;
    bool                   m_isOutputMuted = false;
    bool                   m_hasLoopback   = false;   // at this point in history
    bool                   m_isHostLink    = false;
    int64_t                m_pollRemaining = 0;       // cycles to the host link's next poll
    uint64_t               m_elapsedCycles = 0;
    uint32_t               m_tickCycles    = 0;       // the cycles of the tick being run, for journal stamps

    std::optional<SerialLineFormat>  m_notedFormat;       // the format last passed to the endpoint
    std::optional<std::string>       m_connectedPeer;     // the far end of the attachment's open connection
    std::optional<std::string>       m_closedPeer;        // of one closed outside a poll, for the next live tick to log

    InputJournal         * m_inputJournal  = nullptr;
    uint16_t               m_portIndex     = 0;
    const HostInputGate  * m_inputGate     = nullptr;
    ICommEventSink       * m_commSink      = nullptr;
    Byte                   m_commPort      = 0;
    Byte                   m_notedLines    = 0;       // the lines in the last serial log entry
    TrafficLogFn           m_trafficLog;

    std::string  m_diagnosticsId;
    std::string  m_diagnosticsTitle;
};
