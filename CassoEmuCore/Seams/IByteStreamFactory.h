#pragma once

#include "Pch.h"

#include "Seams/ByteStreamSettings.h"
#include "Seams/IByteStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IByteStreamFactory
//
//  Lists COM ports and opens each kind of stream, so the code that searches
//  ports or starts a link runs against a fake in tests.
//
//  A listening TCP stream is open before any client connects: reads return
//  nothing and writes are discarded until one does, and after that client
//  disconnects the next one is accepted.
//
////////////////////////////////////////////////////////////////////////////////

class IByteStreamFactory
{
public:
    virtual ~IByteStreamFactory() = default;

    virtual HRESULT  ListComPorts (std::vector<std::wstring> & outPorts) = 0;
    virtual HRESULT  OpenComPort  (const std::wstring & port, const ComSettings & settings, std::unique_ptr<IByteStream> & outStream) = 0;
    virtual HRESULT  ListenTcp    (uint16_t port, LinkTransport transport, std::unique_ptr<IByteStream> & outStream) = 0;
    virtual HRESULT  ConnectTcp   (const std::string & host, uint16_t port, std::unique_ptr<IByteStream> & outStream) = 0;

    //  ConnectTcp that ends with ERROR_CANCELLED once `stop` is requested,
    //  for a connect to an address that does not answer. A factory whose
    //  connect returns at once does not override it.
    virtual HRESULT  ConnectTcp   (const std::string & host, uint16_t port, std::stop_token stop, std::unique_ptr<IByteStream> & outStream)
    {
        (void) stop;

        return ConnectTcp (host, port, outStream);
    }

    //  UDP datagrams to an original Uthernet's or a LANceGS's network shim
    //  at the address and port. A factory with no network doesn't override
    //  it.
    virtual HRESULT  OpenUdp      (const std::string & host, uint16_t port, std::unique_ptr<IByteStream> & outStream)
    {
        (void) host;
        (void) port;
        (void) outStream;

        return E_NOTIMPL;
    }

    //  A UDP socket bound to the port on this PC, as ADTPro's server listens
    //  for its Ethernet client: a UdpServerByteStream. A factory with no
    //  network doesn't override it.
    virtual HRESULT  OpenUdpServer (uint16_t port, std::unique_ptr<IByteStream> & outStream)
    {
        (void) port;
        (void) outStream;

        return E_NOTIMPL;
    }

    //  The cassette link on this PC's sound devices, an output to the Apple's
    //  cassette input and an input from its cassette output, each an endpoint
    //  id or empty for the default. A factory with no sound devices doesn't
    //  override it.
    virtual HRESULT  OpenCassette (const std::wstring & outputId, const std::wstring & inputId, std::unique_ptr<IByteStream> & outStream)
    {
        (void) outputId;
        (void) inputId;
        (void) outStream;

        return E_NOTIMPL;
    }

    //  The time on the factory's links, in milliseconds, which a link's
    //  deadlines are measured against while no stream is open: GetTickCount64
    //  for real ports and sockets, and the shared virtual time for a test's
    //  in-process pairs.
    virtual uint64_t  GetTickMs () { return GetTickCount64(); }

    //  A link's wait between attempts with no line open, up to `ms` or until
    //  `isReady` returns true: a real wait on `condition`, or, on virtual time,
    //  the time moved forward at once.
    virtual void      WaitIdle  (std::condition_variable_any & condition, std::unique_lock<std::mutex> & lock, std::stop_token stop, DWORD ms, const std::function<bool ()> & isReady)
    {
        condition.wait_for (lock, stop, std::chrono::milliseconds (ms), isReady);
    }
};
