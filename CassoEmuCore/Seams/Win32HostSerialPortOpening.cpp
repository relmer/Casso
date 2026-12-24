#include "Pch.h"

#include "Seams/Win32HostSerialPortOpening.h"
#include "Seams/Win32HostSerialPort.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Win32HostSerialPortOpening::Win32HostSerialPortOpening
//
//  The thread is detached, since a CreateFileW that is waiting on a device
//  cannot be canceled. The result is shared, so when this object is gone, the
//  port the thread opened is closed as the thread ends.
//
////////////////////////////////////////////////////////////////////////////////

Win32HostSerialPortOpening::Win32HostSerialPortOpening (const std::string & name)
    : m_result (std::make_shared<Result>())
{
    std::thread ([result = m_result, name]
    {
        result->hr = Open (name, result->port);
        result->isDone.store (true, std::memory_order_release);
    }).detach();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32HostSerialPortOpening::TryGetResult
//
////////////////////////////////////////////////////////////////////////////////

bool Win32HostSerialPortOpening::TryGetResult (
    HRESULT                           & outHr,
    std::unique_ptr<IHostSerialPort>  & outPort)
{
    bool  isDone = m_result->isDone.load (std::memory_order_acquire);



    if (isDone)
    {
        outHr   = m_result->hr;
        outPort = std::move (m_result->port);
    }

    return isDone;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32HostSerialPortOpening::Open
//
//  Windows opens a COM port for one handle at a time, so a port another
//  program has open fails with ERROR_ACCESS_DENIED.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32HostSerialPortOpening::Open (
    const std::string                 & name,
    std::unique_ptr<IHostSerialPort>  & outPort)
{
    HRESULT       hr     = S_OK;
    std::wstring  path   = L"\\\\.\\" + TextEncoding::NarrowToWide (name);
    HANDLE        handle = INVALID_HANDLE_VALUE;



    handle = CreateFileW (path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    CWR (handle != INVALID_HANDLE_VALUE);

    hr = Win32HostSerialPort::Prepare (handle);
    CHR (hr);

    outPort = std::make_unique<Win32HostSerialPort> (handle);
    handle  = INVALID_HANDLE_VALUE;

Error:
    if (handle != INVALID_HANDLE_VALUE)
    {
        CloseHandle (handle);
    }

    return hr;
}
