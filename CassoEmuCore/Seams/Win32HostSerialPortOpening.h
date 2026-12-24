#pragma once

#include "Pch.h"

#include "Seams/IHostSerialPort.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Win32HostSerialPortOpening
//
//  IHostSerialPortOpening over CreateFileW on another thread. An open that
//  is abandoned finishes on its thread, and the port is closed there.
//
////////////////////////////////////////////////////////////////////////////////

class Win32HostSerialPortOpening : public IHostSerialPortOpening
{
public:

    explicit Win32HostSerialPortOpening (const std::string & name);

    bool  TryGetResult (HRESULT & outHr, std::unique_ptr<IHostSerialPort> & outPort) override;

private:

    struct Result
    {
        HRESULT                           hr     = S_OK;
        std::unique_ptr<IHostSerialPort>  port;
        std::atomic<bool>                 isDone = false;
    };

    static HRESULT  Open (const std::string & name, std::unique_ptr<IHostSerialPort> & outPort);

    std::shared_ptr<Result>  m_result;
};
