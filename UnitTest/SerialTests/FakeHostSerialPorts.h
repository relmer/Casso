#pragma once

#include "Pch.h"

#include "Seams/IHostSerialPort.h"
#include "FakeHostSerialPortOpening.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FakeHostSerialPorts
//
////////////////////////////////////////////////////////////////////////////////

class FakeHostSerialPorts : public IHostSerialPorts
{
public:

    HRESULT                                  EnumeratePorts (std::vector<std::string> & outNames) override;
    std::unique_ptr<IHostSerialPortOpening>  StartOpen      (const std::string & name)            override;

    //  Whether opens stay pending, as for a port whose device does not
    //  respond. Setting it to false lets the pending ones finish.
    void  SetOpensPending (bool isPending) { *m_isPending = isPending; }

    //  A port present on the PC; its state, for the test to drive.
    std::shared_ptr<FakeSerialPortState>  AddPort (const std::string & name);

private:

    std::shared_ptr<bool>                              m_isPending = std::make_shared<bool> (false);
    std::vector<std::shared_ptr<FakeSerialPortState>>  m_ports;
};
