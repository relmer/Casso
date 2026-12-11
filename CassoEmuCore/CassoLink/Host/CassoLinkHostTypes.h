#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHostTypes
//
//  The types CassoLinkHost and its parts share. CassoLinkHost derives from it, so
//  each is also CassoLinkHost::<type>.
//
////////////////////////////////////////////////////////////////////////////////

struct CassoLinkHostTypes
{
    //  The four bytes Read3 sends ahead of a block: minute, hour, then the
    //  ProDOS date, low byte first.
    using ClockFn = std::function<std::array<Byte, 4> ()>;

    //  Which client the host serves. A request from the other is skipped as
    //  noise, so an ADTPro-compatible server connection serves only ADTPro's
    //  client, an audio cable serves both, and every other connection serves
    //  only Casso's.
    enum class Clients
    {
        Both,
        Casso,
        AdtPro,
    };

    static constexpr DWORD   kReplyTimeoutMs     = 3000;

    static constexpr DWORD   kOperationTimeoutMs = 30000;

    //  Where each of ADTPro's requests is reported, as a line of text, once
    //  it is served.
    using ActivityFn = std::function<void (const std::string & text)>;

    //  Where each block run of an ADTPro Get is reported once it is sent: the
    //  file's name, the blocks sent so far, and the file's blocks.
    //  `isComplete` is set on the one report made when the client
    //  acknowledges the last block, after it has written every block.
    using SendProgressFn = std::function<void (const std::string & fileName, int blocksSent, int totalBlocks, bool isComplete)>;

    //  Where what arrives from the Apple is counted, as it arrives: the
    //  bytes read from the line, and each ADTPro request decoded.
    using ReceiveFn = std::function<void (size_t bytes, size_t requests)>;

    //  The bytes from the Apple that decode to nothing, at most this many,
    //  listed once per line opened.
    static constexpr size_t  kNoiseBytesListed = 16;
};
