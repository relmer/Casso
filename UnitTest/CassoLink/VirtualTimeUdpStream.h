#pragma once

#include "Pch.h"

#include "../NetworkTests/FakeHostNetwork.h"
#include "Seams/UdpServerByteStream.h"
#include "VirtualTimeLine.h"





////////////////////////////////////////////////////////////////////////////////
//
//  VirtualTimeUdpStream
//
//  The PC's UDP server on a VirtualTimeLine's clock: a UdpServerByteStream
//  bound to its port on the fake network that an emulated Uthernet II's NAT
//  sends from. Each read and write moves the NAT's datagrams to that port into
//  the listener, with the NAT socket's endpoint as the sender, and the
//  listener's replies back into the NAT socket, from the address the Apple
//  sent to. A read with nothing there moves the clock until a datagram arrives
//  or the timeout passes.
//
////////////////////////////////////////////////////////////////////////////////

struct VirtualTimeUdpStream : IByteStream
{
    VirtualTimeLine                       & line;
    FakeHostNetwork                       & network;
    uint16_t                                port;
    std::unique_ptr<UdpServerByteStream>    listener;
    std::map<uint16_t, HostEndpoint>        servers;   // by NAT port, the address the Apple sent to

    VirtualTimeUdpStream (VirtualTimeLine & onLine, FakeHostNetwork & onNetwork, uint16_t toPort) : line (onLine), network (onNetwork), port (toPort) {}

    void  MoveDatagrams()
    {
        std::shared_ptr<FakeSocketState>  bound = network.FindBound (HostSocketKind::Udp, port);



        if (!bound)
        {
            return;
        }

        for (const std::shared_ptr<FakeSocketState> & state : network.GetSockets())
        {
            if (state == bound)
            {
                continue;
            }

            for (const FakeSocketState::Datagram & datagram : state->sentDatagrams)
            {
                if (datagram.peer.port == port)
                {
                    servers[state->local.port] = datagram.peer;
                    bound->inboundDatagrams.push_back ({ state->local, datagram.bytes });
                }
            }

            std::erase_if (state->sentDatagrams, [this] (const FakeSocketState::Datagram & datagram) { return datagram.peer.port == port; });
        }

        for (const FakeSocketState::Datagram & datagram : bound->sentDatagrams)
        {
            for (const std::shared_ptr<FakeSocketState> & state : network.GetSockets())
            {
                if (state != bound && !state->destroyed && state->local.port == datagram.peer.port && servers.contains (datagram.peer.port))
                {
                    state->inboundDatagrams.push_back ({ servers[datagram.peer.port], datagram.bytes });
                }
            }
        }

        bound->sentDatagrams.clear();
    }

    HRESULT  Read (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override
    {
        HRESULT   hr       = S_OK;
        uint64_t  deadline = line.GetTickUs() + (std::max) ((uint64_t) timeoutMs * VirtualTimeLine::kUsPerMs, VirtualTimeLine::kStepUs);



        MoveDatagrams();
        hr = listener->Read (buffer, capacity, 0, outRead);

        while (SUCCEEDED (hr) && outRead == 0 && !line.IsClosed() && line.GetTickUs() < deadline)
        {
            line.WaitIdle ((std::min) (deadline - line.GetTickUs(), VirtualTimeLine::kUsPerMs));
            MoveDatagrams();
            hr = listener->Read (buffer, capacity, 0, outRead);
        }

        return hr;
    }

    HRESULT  Write (const Byte * data, size_t count) override
    {
        HRESULT  hr = listener->Write (data, count);



        MoveDatagrams();
        return hr;
    }

    size_t    GetReadableCount () override             { MoveDatagrams(); return listener->GetReadableCount(); }
    bool      IsClosed         () const override       { return line.IsClosed() || listener->IsClosed(); }
    void      Close            () override             { listener->Close(); }
    uint64_t  GetTickMs        () override             { return line.GetTickMs(); }
    uint64_t  GetTickUs        () override             { return line.GetTickUs(); }
    bool      IsClockedByReads () const override       { return true; }
    void      Pause            (uint64_t us) override  { line.Pause (us); }
};
