#include "Pch.h"

#include "CassoLink/CassoLinkSearch.h"
#include "CassoLink/CassoLinkCodec.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSearch::Find
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkSearch::Find (IByteStreamFactory & factory, const ComSettings & settings, std::span<const DWORD> speeds,
                               DWORD replyTimeoutMs, std::wstring & outPort, std::stop_token stop)
{
    HRESULT                    hr       = S_OK;
    std::vector<std::wstring>  ports;
    ComSettings                opening  = settings;
    bool                       replied  = false;



    outPort.clear();

    hr = factory.ListComPorts (ports);
    CHR (hr);

    for (const std::wstring & port : ports)
    {
        for (DWORD speed : speeds)
        {
            std::unique_ptr<IByteStream>  stream;
            HRESULT                       opened  = S_OK;
            bool                          stopped = stop.stop_requested();

            CBREx (!stopped, HRESULT_FROM_WIN32 (ERROR_CANCELLED));

            opening.baud = speed;
            opened       = factory.OpenComPort (port, opening, stream);

            //  A port another program has open is skipped at every speed.
            if (FAILED (opened))
            {
                break;
            }

            hr = Probe (*stream, replyTimeoutMs, replied);
            stream->Close();
            IGNORE_RETURN_VALUE (hr, S_OK);

            if (replied)
            {
                break;
            }
        }

        if (replied)
        {
            outPort = port;
            break;
        }
    }

    hr = replied ? S_OK : HRESULT_FROM_WIN32 (ERROR_NOT_FOUND);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSearch::Probe
//
//  A Hello, then whatever arrives until a Ready packet decodes or the time is
//  up. Bytes that do not decode are dropped one at a time, so a device's own
//  output ahead of the reply does not hide it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkSearch::Probe (IByteStream & stream, DWORD replyTimeoutMs, bool & outReplied)
{
    HRESULT            hr       = S_OK;
    std::vector<Byte>  hello;
    std::vector<Byte>  received;
    Byte               chunk[256];
    size_t             got      = 0;
    uint64_t           until    = stream.GetTickMs() + replyTimeoutMs;
    CassoLinkPacket    packet;



    outReplied = false;

    hr = CassoLinkCodec::Encode (CassoLinkCodec::kHello, {}, hello);
    CHR (hr);

    hr = stream.Write (hello.data(), hello.size());
    CHR (hr);

    while (!outReplied && stream.GetTickMs() < until)
    {
        DWORD  left = (DWORD) (until - (std::min) (until, stream.GetTickMs()));

        hr = stream.Read (chunk, sizeof (chunk), left, got);
        CHR (hr);

        received.insert (received.end(), chunk, chunk + got);

        while (!received.empty() && !outReplied)
        {
            size_t   consumed = 0;
            bool     complete = false;
            HRESULT  decoded  = CassoLinkCodec::Decode (received, consumed, packet, complete);

            if (FAILED (decoded))
            {
                received.erase (received.begin());
                continue;
            }

            if (!complete)
            {
                break;
            }

            received.erase (received.begin(), received.begin() + (ptrdiff_t) consumed);
            //  An Apple running the CassoLink ProDOS disk's driver sends block
            //  requests rather than Ready. The driver sends each request
            //  again, so the one read here gets its reply the next time.
            outReplied = packet.command == CassoLinkCodec::kReady || packet.command == CassoLinkCodec::kVirtualBlock;
        }
    }

Error:
    return hr;
}
