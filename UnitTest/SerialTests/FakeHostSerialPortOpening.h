#pragma once

#include "Pch.h"

#include "Seams/IHostSerialPort.h"
#include "FakeHostSerialPort.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FakeHostSerialPortOpening
//
//  One open of a fake port; `state` is null for a port that is not there.
//  There is no result while `isPending` is true.
//
////////////////////////////////////////////////////////////////////////////////

class FakeHostSerialPortOpening : public IHostSerialPortOpening
{
public:

    FakeHostSerialPortOpening (std::shared_ptr<FakeSerialPortState> state, std::shared_ptr<bool> isPending);

    bool  TryGetResult (HRESULT & outHr, std::unique_ptr<IHostSerialPort> & outPort) override;

private:

    HRESULT  Open (std::unique_ptr<IHostSerialPort> & outPort);

    std::shared_ptr<FakeSerialPortState>  m_state;
    std::shared_ptr<bool>                 m_isPending;
};
