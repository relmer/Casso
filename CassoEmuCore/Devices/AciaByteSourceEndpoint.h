#pragma once

#include "Pch.h"

#include "Devices/IAciaEndpoint.h"

class ISerialChannel;





////////////////////////////////////////////////////////////////////////////////
//
//  AciaByteSourceEndpoint
//
//  A fixed run of bytes sent into a serial port, as if typed at the far end of the
//  cable: the contents of a host file, read by the caller. Start queues them
//  all at once, and the port delivers them one character time apart.
//  Transmitted bytes are discarded.
//
//  Reading the file is the caller's job, so the endpoint itself touches no
//  file system and a test can supply the bytes directly.
//
////////////////////////////////////////////////////////////////////////////////

class AciaByteSourceEndpoint : public IAciaEndpoint
{
public:
    AciaByteSourceEndpoint (ISerialChannel * port, vector<Byte> bytes);

    // Queues the bytes. Call after ISerialChannel::SetEndpoint, which empties the
    // queue.
    void    Start ();

    std::string  GetDescription () const override { return "file"; }

    void    OnByteTransmitted (Byte value) override;

private:
    ISerialChannel *    m_port = nullptr;
    vector<Byte>        m_bytes;
};
