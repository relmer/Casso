#pragma once

#include "Pch.h"

#include "Seams/IHostSerialPort.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Win32HostSerialPort
//
//  IHostSerialPort over a COM port handle. Reads return at once: the read
//  timeouts are set so ReadFile takes only what has arrived, which
//  ClearCommError measures, along with the errors latched since the last
//  call. Hardware and software flow control in the driver are off; DTR and
//  RTS are set through EscapeCommFunction and set again in SetCommState.
//
//  The handle is open for overlapped I/O. A write copies its bytes and
//  returns before it is complete, since some drivers complete one only once
//  it is sent; until then, Write takes nothing more. A driver's queue can be
//  empty while the last bytes are in the device, so IsSendDone also waits the
//  time they take at the baud rate.
//
////////////////////////////////////////////////////////////////////////////////

class Win32HostSerialPort : public IHostSerialPort
{
public:

    explicit Win32HostSerialPort (HANDLE handle);
    ~Win32HostSerialPort () override;

    Win32HostSerialPort (const Win32HostSerialPort &)             = delete;
    Win32HostSerialPort & operator= (const Win32HostSerialPort &) = delete;

    //  Sets the buffers and the timeouts on a handle just opened.
    static HRESULT  Prepare (HANDLE handle);

    HRESULT  GetBaudRates (std::vector<uint32_t> & outRates, bool & outIsAnyRate)                  override;
    HRESULT  Configure    (const SerialLineFormat & format)                                        override;
    HRESULT  SetControl   (bool dtr, bool rts)                                                     override;
    HRESULT  SetBreak     (bool isOn)                                                              override;
    HRESULT  Write        (std::span<const Byte> bytes, size_t & outWritten)                       override;
    HRESULT  Read         (std::span<Byte> buffer, size_t & outRead, SerialPortErrors & outErrors) override;
    HRESULT  GetLines     (SerialPortLines & outLines)                                             override;
    HRESULT  IsSendDone   (bool & outIsDone)                                                       override;

private:
    using Clock = std::chrono::steady_clock;

    static constexpr DWORD  kBufferBytes = 4096;

    HRESULT  FinishWrite ();

    HANDLE             m_handle           = INVALID_HANDLE_VALUE;
    bool               m_dtr              = false;
    bool               m_rts              = false;
    OVERLAPPED         m_readOverlapped   = {};
    OVERLAPPED         m_writeOverlapped  = {};
    std::vector<Byte>  m_writeBuffer;                 // the write under way
    bool               m_isWriting        = false;
    DWORD              m_latchedErrors    = 0;        // cleared in the driver but not yet returned by Read
    double             m_characterSeconds = 0.0;
    Clock::time_point  m_sentBy           = {};       // the estimated end of the last write's transmission
};
