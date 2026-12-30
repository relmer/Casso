#pragma once

#include "Pch.h"

#include "Core/IInterruptController.h"

class HostInputGate;
class IAciaEndpoint;
class ICommEventSink;
class IDiagnosticsProvider;
class InputJournal;

struct InputRecord;
struct SerialLineFormat;





////////////////////////////////////////////////////////////////////////////////
//
//  ISerialChannel
//
//  One serial port of a serial chip, whichever chip it is: a 6551, which has
//  one, or one of an 8530's two. The machine, an attachment, and the debugger
//  access a port through it.
//
//  EnqueueReceivedBytes and SetModemInputs are safe from any thread. Every
//  other call is for the emulation thread.
//
////////////////////////////////////////////////////////////////////////////////

class ISerialChannel
{
public:
    //  The serial log's port: a card's slot number, or a built-in port's
    //  number with this bit set.
    static constexpr Byte  kCommPortBuiltIn = 0x80;

    //  Receive errors a byte arrives with, in the positions of the 6551's
    //  status register.
    static constexpr Byte  kRxErrorParity   = 0x01;
    static constexpr Byte  kRxErrorFraming  = 0x02;
    static constexpr Byte  kRxErrorOverrun  = 0x04;

    //  How often a host link is polled: after a poll that moved something,
    //  and after one that did not.
    static constexpr uint32_t  kActivePollCycles = 1024;
    static constexpr uint32_t  kIdlePollCycles   = 8192;

    //  Each byte sent, except while muted, and each byte received, with the
    //  elapsed cycle count.
    using TrafficLogFn = std::function<void (bool fromGuest, Byte value, uint64_t cycle)>;

    virtual ~ISerialChannel () = default;

    //  Advances the line by the machine cycles an instruction took.
    virtual void    Tick                       (uint32_t cycles) = 0;

    //  Whatever is plugged into the port, caller-owned, or null. Any change
    //  empties the receive queue and turns the modem inputs on.
    virtual void             SetEndpoint       (IAciaEndpoint * endpoint) = 0;
    virtual IAciaEndpoint *  GetEndpoint       () const = 0;

    //  The machine is live again at a point in the past: the attachment
    //  closes its connection.
    virtual void    DropConnection             () = 0;

    //  While muted, transmitted bytes go to a loopback plug only.
    virtual void    SetOutputMuted             (bool isMuted) = 0;

    //  The attachment's side of the line. EnqueueLoopedBackByte is for a
    //  loopback plug's byte, which the chip itself sent.
    virtual void    EnqueueReceivedBytes       (const Byte * bytes, size_t count) = 0;
    virtual void    EnqueueLoopedBackByte      (Byte value) = 0;
    virtual void    SetModemInputs             (bool cts, bool dsr, bool dcd) = 0;
    virtual size_t  GetQueuedReceiveCount      () const = 0;

    //  Called by a host link from its poll: a byte with its receive errors, the
    //  levels of CTS, DSR, and DCD, and a connection opening or closing, with
    //  the far end's address. Each is journaled, while the journal is
    //  attached, as made during the instruction just run. The lines are
    //  journaled when Tick applies them, and only when they differ from the
    //  port's.
    virtual void    ReceiveFromHost            (Byte value, Byte errors) = 0;
    virtual void    SetHostLines               (bool cts, bool dsr, bool dcd) = 0;
    virtual void    NoteHostConnection         (bool isOpen, std::string_view peer) = 0;

    //  The same, put straight into the port without journaling: for an
    //  attachment's state at build time and when the machine drops its
    //  connections.
    virtual void    ReceiveFromHostNow         (Byte value, Byte errors) = 0;
    virtual void    ApplyHostLinesNow          (bool cts, bool dsr, bool dcd) = 0;

    //  A host link's clock: the cycles ticked since the port was built, which
    //  are never rewound, and the cycles in a second.
    virtual uint64_t  GetElapsedCycles         () const = 0;
    virtual uint32_t  GetCpuClockHz            () const = 0;

    //  The format the port's registers select.
    virtual SerialLineFormat  GetLineFormat    () const = 0;

    //  One character's time at the transmitter's format, in machine cycles,
    //  or 0 while the port has no clock.
    virtual double  GetTransmitCharacterCycles () const = 0;

    //  Whether a byte has arrived that the guest hasn't read.
    virtual bool    HasUnreadByte              () const = 0;

    virtual bool    IsCtsTrue                  () const = 0;
    virtual bool    IsDcdTrue                  () const = 0;
    virtual bool    IsDtrOn                    () const = 0;
    virtual bool    IsRtsOn                    () const = 0;
    virtual bool    IsBreakOn                  () const = 0;

    //  Reverse execution: the journal for the bytes taken from an attachment,
    //  or null, with this port's index among the machine's serial ports; the
    //  gate checked before they are taken; a journaled byte put back into the
    //  receive queue in a replay, or lines applied at the next tick; and,
    //  after a resume from the past, the bytes taken since then, queued again.
    virtual void    SetInputJournal            (InputJournal * journal, uint16_t portIndex) = 0;
    virtual void    SetHostInputGate           (const HostInputGate * gate) = 0;
    virtual bool    ApplyInput                 (const InputRecord & record) = 0;
    virtual void    RequeueReceivedBytes       (std::span<const Byte> bytes) = 0;

    //  The machine is live again at a point in the past, or a state file was
    //  loaded: the port has the attachment connected now, not the one it had
    //  then. True when the two differ.
    virtual bool    UseCurrentAttachment       () = 0;

    //  The debugger's serial log, or null, and the port's number in it.
    virtual void    SetCommEventSink           (ICommEventSink * sink) = 0;
    virtual Byte    GetCommPort                () const = 0;

    //  The --serial-log capture, or nowhere when empty.
    virtual void    SetTrafficLog              (TrafficLogFn log) = 0;

    //  The source the port's chip registered with the interrupt controller.
    virtual IrqSourceId  GetIrqSource          () const = 0;

    //  The port's panel in the debugger, or null for a port whose card has
    //  one.
    virtual const IDiagnosticsProvider *  GetDiagnosticsProvider () const = 0;
};
