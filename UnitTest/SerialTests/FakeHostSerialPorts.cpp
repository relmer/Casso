#include "Pch.h"

#include "FakeHostSerialPorts.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FakeHostSerialPorts::AddPort
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<FakeSerialPortState> FakeHostSerialPorts::AddPort (const std::string & name)
{
    std::shared_ptr<FakeSerialPortState>  state = std::make_shared<FakeSerialPortState>();



    state->name = name;
    m_ports.push_back (state);

    return state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeHostSerialPorts::EnumeratePorts
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FakeHostSerialPorts::EnumeratePorts (std::vector<std::string> & outNames)
{
    outNames.clear();

    for (const auto & state : m_ports)
    {
        if (state->isPresent && !state->isUnplugged)
        {
            outNames.push_back (state->name);
        }
    }

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeHostSerialPorts::StartOpen
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<IHostSerialPortOpening> FakeHostSerialPorts::StartOpen (const std::string & name)
{
    auto                                  found = std::find_if (m_ports.begin(), m_ports.end(), [&name] (const auto & state) { return state->name == name; });
    std::shared_ptr<FakeSerialPortState>  state = (found != m_ports.end()) ? *found : nullptr;



    return std::make_unique<FakeHostSerialPortOpening> (state, m_isPending);
}
