#pragma once

#include "Pch.h"

#include "Devices/IAciaEndpoint.h"
#include "Devices/Serial/SerialLineFormat.h"
#include "Seams/IHostSerialPort.h"

class ISerialChannel;
class SerialLinkReports;





////////////////////////////////////////////////////////////////////////////////
//
//  AciaComPortEndpoint
//
//  A serial port attached to a PC serial port. Each poll writes what the guest sent
//  and sets the port to the chip's format, at a fixed rate when one is given,
//  and to its DTR, RTS and break. It then reads what arrived with the errors
//  the driver latched, which go with the last byte read, and passes the
//  status lines to the chip.
//
//  What the guest sends is queued as runs, each with the format and controls
//  the chip had for it. A run with other settings starts once the port has
//  finished sending the one before, so the last bytes before a baud rate
//  change go out at the old rate. A break or a DTR pulse delayed this way
//  lasts as long as it did in the chip.
//
//  The port opens on another thread, since opening some ports, such as a
//  Bluetooth one whose device is off, takes seconds.
//
//  A rate the port cannot run at is replaced by its nearest, reported once
//  per rate when they differ by more than kRateTolerance, the room each end
//  of a line has: a receiver samples mid-bit, so 8N1's last sample, 9.5 bits
//  in, lands in its bit while the two clocks differ by under about 5%. A
//  word length, parity or stop bits the port does not support are reported,
//  and no data passes either way until the guest sets a format it does. A
//  port that fails, as an unplugged USB adapter does, is closed with DCD
//  off, and opened again every kReopenSeconds of emulated time until it
//  opens.
//
////////////////////////////////////////////////////////////////////////////////

class AciaComPortEndpoint : public IAciaEndpoint
{
public:
    static constexpr uint32_t  kReopenSeconds     = 2;
    static constexpr size_t    kReceiveQueueLimit = 64;
    static constexpr double    kRateTolerance     = 0.02;
    static constexpr size_t    kOutgoingLimit     = 4096;     // bytes

    AciaComPortEndpoint (ISerialChannel     & channel,
                         IHostSerialPorts   * ports,
                         SerialLinkReports  & reports,
                         std::string          portTitle,
                         std::string          portName,
                         uint32_t             fixedBaud = 0);

    void  OnByteTransmitted (Byte value) override;
    void  OnAttached        () override;
    bool  IsHostLink        () const override { return true; }
    bool  Poll              (uint64_t cycles) override;

    std::string  GetDescription () const override { return m_portName + ((m_port != nullptr) ? ", open" : ", not open"); }

    // The nearest rate a port can run at to `baud`; and the rate a program
    // chose that the 6551 runs `baud` for: 110 for 109.92, 134.5 for 134.58,
    // the rate itself for the others.
    static uint32_t  ChooseRate     (double baud, const std::vector<uint32_t> & rates, bool isAnyRate);
    static double    GetNominalBaud (double baud);

private:
    static constexpr uint32_t  kLongestCatchUpSeconds = 1;

    // The format and controls the port is set to for what is sent.
    struct LineSettings
    {
        SerialLineFormat  format;
        bool              dtr     = false;
        bool              rts     = false;
        bool              isBreak = false;

        bool operator== (const LineSettings & other) const = default;
    };

    // What the guest sent with one LineSettings, and the elapsed cycle count
    // at which the chip had them first.
    struct OutgoingRun
    {
        LineSettings       line;
        uint64_t           cycle = 0;
        std::vector<Byte>  bytes;
    };

    void          Open          ();
    void          CollectOpen   ();
    void          Close         (const std::string & problem);
    LineSettings  GetChipLine   () const;
    void          QueueLine     (uint64_t cycles);
    void          DiscardOutput ();
    HRESULT       CanApply      (const OutgoingRun & run, uint64_t cycles, bool & outCanApply);
    HRESULT       ApplyLine     (const OutgoingRun & run, uint64_t cycles);
    HRESULT       ApplyFormat   (const SerialLineFormat & format);
    HRESULT       WriteOutgoing (uint64_t cycles, bool & outIsBusy);
    HRESULT       Transfer      (bool & outIsBusy);
    void          PassReceived  (const Byte * bytes, size_t count, const SerialPortErrors & errors);
    void          Report        (const std::string & text);

    ISerialChannel                         & m_channel;
    IHostSerialPorts                       * m_ports              = nullptr;
    SerialLinkReports                      & m_reports;
    std::string                              m_portTitle;
    std::string                              m_portName;
    uint32_t                                 m_fixedBaud          = 0;      // the port's rate whatever the chip's; 0 to follow the chip
    std::unique_ptr<IHostSerialPortOpening>  m_opening;
    std::unique_ptr<IHostSerialPort>         m_port;
    std::vector<uint32_t>                    m_rates;
    bool                                     m_isAnyRate          = false;
    std::deque<OutgoingRun>                  m_outgoing;
    size_t                                   m_outgoingBytes      = 0;      // in every run
    bool                                     m_isOverflowReported = false;
    bool                                     m_isFormatRejected   = false;  // the port does not support m_line's format
    uint64_t                                 m_reopenAt           = 0;      // the elapsed cycle count to open the port again; 0 for none
    bool                                     m_isSet              = false;  // the port has m_line
    LineSettings                             m_line;
    uint64_t                                 m_lineCycle          = 0;      // when the chip had m_line first
    uint64_t                                 m_lineAppliedAt      = 0;      // when the port was set to m_line
    Byte                                     m_pendingErrors      = 0;      // errors latched with no byte, for the next one
    std::set<uint32_t>                       m_reportedRates;               // 6551 rates already reported as replaced
};
