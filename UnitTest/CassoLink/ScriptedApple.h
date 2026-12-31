#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "InMemoryCassoLinkFolder.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "Seams/IByteStream.h"

using Microsoft::VisualStudio::CppUnitTestFramework::Assert;





////////////////////////////////////////////////////////////////////////////////
//
//  ScriptedApple
//
//  A line to an Apple whose replies a test schedules, on one thread and on a
//  clock that moves only when the host waits or the test advances it. What
//  the host sends is listed by the stream rules: each packet, heartbeat,
//  resync, and Cancel, with the time. onPacket and onResync are called as
//  each one arrives, to schedule the reply, and onRead before the host waits.
//
//  With isPlain, the Apple is a shim or an older program: a packet has its
//  bytes as they are, and a reserved byte between packets is listed as
//  the control it would be to the current program.
//
////////////////////////////////////////////////////////////////////////////////

class ScriptedApple : public IByteStream
{
public:
    static constexpr uint64_t  kStartMs = 3'600'000;

    struct Event
    {
        uint64_t         ms      = 0;
        Byte             control = 0;   // the reserved byte, or 0 for a packet
        CassoLinkPacket  packet;
    };

    std::vector<Event>                             events;
    std::vector<size_t>                            writeSizes;
    std::function<void (const CassoLinkPacket &)>  onPacket;
    std::function<void ()>                         onResync;
    std::function<void ()>                         onRead;
    bool                                           isPlain = false;
    uint64_t                                       stallMs = 0;     // the time the next write takes

    //  IByteStream, the host's end
    HRESULT  Write (const Byte * data, size_t count) override
    {
        writeSizes.push_back (count);
        m_nowMs += std::exchange (stallMs, 0);

        for (size_t i = 0; i < count; i++)
        {
            Take (data[i]);
        }

        return S_OK;
    }

    HRESULT  Read (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override
    {
        uint64_t  deadline = m_nowMs + timeoutMs;



        outRead = 0;

        if (onRead)
        {
            onRead();
        }

        if (m_arriving.empty() || m_arriving.begin()->first > deadline)
        {
            m_nowMs = deadline;
            return S_OK;
        }

        m_nowMs = std::max (m_nowMs, m_arriving.begin()->first);

        while (outRead < capacity && !m_arriving.empty() && m_arriving.begin()->first <= m_nowMs)
        {
            buffer[outRead++] = m_arriving.begin()->second;
            m_arriving.erase (m_arriving.begin());
        }

        return S_OK;
    }

    size_t    GetReadableCount() override        { return (size_t) std::distance (m_arriving.begin(), m_arriving.upper_bound (m_nowMs)); }
    bool      IsClosed        () const override  { return false; }
    void      Close           () override        {}
    uint64_t  GetTickMs       () override        { return m_nowMs; }
    uint64_t  GetTickUs       () override        { return m_nowMs * 1000; }
    void      Pause           (uint64_t microseconds) override  { m_nowMs += (microseconds + 999) / 1000; }

    void  Advance (uint64_t ms) { m_nowMs += ms; }

    //  A packet from the Apple, delayMs from now.
    void  SendPacket (Byte command, const std::vector<Byte> & payload, uint64_t delayMs = 1, bool isDamaged = false)
    {
        std::vector<Byte>  wire;



        AssertSucceeded (CassoLinkCodec::Encode (command, payload, wire));
        wire.back() ^= isDamaged ? 0xFF : 0;

        for (Byte b : wire)
        {
            m_arriving.emplace (m_nowMs + delayMs, b);
        }
    }

    void  SendReady (uint64_t delayMs = 1)
    {
        SendReadyFrom (LinkProgram::kProgramVersion, delayMs);
    }

    //  A Ready from a program of `version`, or from the shim for 0.
    void  SendReadyFrom (Word version, uint64_t delayMs = 1, Byte flags = 0)
    {
        SendPacket (CassoLinkCodec::kReady, { (Byte) (version & 0xFF), (Byte) (version >> 8), (Byte) (LinkProgram::kShimVersion | flags), 0x03 }, delayMs);
    }

    //  A byte with no packet, as the shim's ACK for a page.
    void  SendByte (Byte value, uint64_t delayMs = 1)
    {
        m_arriving.emplace (m_nowMs + delayMs, value);
    }

    void  SendStatus (uint64_t delayMs = 1, Byte error = 0)
    {
        SendPacket (CassoLinkCodec::kStatus, { 1, 1, 0, 1, error }, delayMs);
    }

    //  The events of one reserved byte, or the packets of one command.
    std::vector<Event>  GetControls (Byte control) const { return Select ([control] (const Event & event) { return event.control == control; }); }
    std::vector<Event>  GetPackets  (Byte command) const { return Select ([command] (const Event & event) { return event.control == 0 && event.packet.command == command; }); }

private:
    std::vector<Event>  Select (const std::function<bool (const Event &)> & isWanted) const
    {
        std::vector<Event>  found;

        std::copy_if (events.begin(), events.end(), std::back_inserter (found), isWanted);
        return found;
    }

    void  Take (Byte value)
    {
        CassoLinkPacket  packet;
        size_t           consumed = 0;
        bool             complete = false;
        bool             isInside = isPlain && !m_partial.empty();



        if (!isInside && value >= CassoLinkCodec::kStreamHeartbeat && value <= CassoLinkCodec::kStreamCancel)
        {
            Assert::IsTrue (m_partial.empty(), L"no reserved byte inside a packet");
            events.push_back (Event { m_nowMs, value, {} });

            if (value == CassoLinkCodec::kStreamResync && onResync)
            {
                onResync();
            }

            return;
        }

        if (!isInside && value == CassoLinkCodec::kStreamEscape)
        {
            m_isEscaped = true;
            return;
        }

        m_partial.push_back (m_isEscaped ? (Byte) (value ^ CassoLinkCodec::kEscapeFlip) : value);
        m_isEscaped = false;

        AssertSucceeded (CassoLinkCodec::Decode (m_partial, consumed, packet, complete));

        if (complete)
        {
            m_partial.clear();
            events.push_back (Event { m_nowMs, 0, packet });

            if (onPacket)
            {
                onPacket (packet);
            }
        }
    }

    uint64_t                       m_nowMs     = kStartMs;
    std::multimap<uint64_t, Byte>  m_arriving;
    std::vector<Byte>              m_partial;
    bool                           m_isEscaped = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ScriptedLine
//
//  A host with the stream rules at the program's current version, and its
//  ScriptedApple.
//
////////////////////////////////////////////////////////////////////////////////

struct ScriptedLine
{
    std::shared_ptr<ScriptedApple>  apple = std::make_shared<ScriptedApple>();
    InMemoryCassoLinkFolder         folder;
    std::unique_ptr<CassoLinkHost>  host;
    std::vector<std::string>        activity;

    ScriptedLine()
    {
        host = std::make_unique<CassoLinkHost> (apple, folder, [] () { return std::array<Byte, 4> {}; });
        host->SetStreamRulesVersion (LinkProgram::kProgramVersion);
        host->SetActivitySink ([this] (const std::string & text) { activity.push_back (text); });
    }

    //  A Ready taken, so the turn is the PC's at the Apple's command loop.
    void  TakeReady()
    {
        apple->SendReady();
        AssertSucceeded (host->ServeOne (10));
        Assert::IsTrue (host->HasStreamRules());
        apple->events.clear();
        apple->writeSizes.clear();
    }

    //  The first bytes of a packet, and the others after a pause, or never.
    void  SendStart (Byte command, const std::vector<Byte> & payload, size_t firstSize, std::optional<uint64_t> pauseMs = std::nullopt)
    {
        std::vector<Byte>  wire;



        AssertSucceeded (CassoLinkCodec::Encode (command, payload, wire));

        for (size_t i = 0; i < wire.size() && (i < firstSize || pauseMs.has_value()); i++)
        {
            apple->SendByte (wire[i], i < firstSize ? 1 : *pauseMs);
        }
    }

    //  A read of one sector, whose reply is a Status alone, as from a drive
    //  that can't read it.
    HRESULT  ReadOne()
    {
        const Byte         sectors[] = { 5 };
        std::vector<Byte>  data;
        CassoLinkStatus    status;

        return host->ReadSectors (1, 0, sectors, data, status);
    }
};
