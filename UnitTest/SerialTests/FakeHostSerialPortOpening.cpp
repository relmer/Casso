#include "Pch.h"

#include "FakeHostSerialPortOpening.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FakeHostSerialPortOpening::FakeHostSerialPortOpening
//
////////////////////////////////////////////////////////////////////////////////

FakeHostSerialPortOpening::FakeHostSerialPortOpening (
    std::shared_ptr<FakeSerialPortState>  state,
    std::shared_ptr<bool>                 isPending)
    : m_state     (std::move (state)),
      m_isPending (std::move (isPending))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeHostSerialPortOpening::TryGetResult
//
////////////////////////////////////////////////////////////////////////////////

bool FakeHostSerialPortOpening::TryGetResult (
    HRESULT                           & outHr,
    std::unique_ptr<IHostSerialPort>  & outPort)
{
    bool  isDone = !*m_isPending;



    if (isDone)
    {
        outHr = Open (outPort);
    }

    return isDone;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeHostSerialPortOpening::Open
//
//  A port open already, here or in another program, is in use, as Windows
//  opens a COM port for one handle at a time.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FakeHostSerialPortOpening::Open (std::unique_ptr<IHostSerialPort> & outPort)
{
    HRESULT  hr      = S_OK;
    bool     isHere  = m_state != nullptr && m_state->isPresent && !m_state->isUnplugged;
    bool     isTaken = isHere && (m_state->isInUse || m_state->isOpen);



    CBREx (isHere,   HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));
    CBREx (!isTaken, HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED));

    outPort = std::make_unique<FakeHostSerialPort> (m_state);

Error:
    return hr;
}
