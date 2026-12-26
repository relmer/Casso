#pragma once

#include "Pch.h"

#include "Core/TextEncoding.h"
#include "ProgramRig.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramLine
//
//  A ProgramRig with the program loaded and its first Ready received, and the
//  PC's end of the line as bytes: the test sends each reserved byte and packet
//  itself, and reads the program's packets. The line runs at 115,200 baud.
//
////////////////////////////////////////////////////////////////////////////////

struct ProgramLine
{
    static constexpr uint64_t  kClockHz      = 1'020'484;
    static constexpr uint64_t  kBeatCycles   = kClockHz / 20;     // 50 ms at 1 MHz
    static constexpr uint64_t  kSettleCycles = kClockHz / 2;      // for the program to act on a packet and draw
    static constexpr Byte      kFastControl  = 0x10;              // 115,200 baud

    ProgramRig                              rig;
    std::unordered_map<std::string, Word>   symbols;
    std::vector<Byte>                       received;

    explicit ProgramLine (const std::vector<Byte> & drive1 = {}) : rig (drive1)
    {
        AssertSucceeded (LinkProgram::GetProgramSymbols (LinkChip::Acia, symbols));
        AssertSucceeded (rig.host->SetSpeed (kFastControl));

        rig.machine.GetRunner().RunCycles (kSettleCycles);
        TakePackets();
    }

    void  Run (uint64_t cycles) { rig.machine.GetRunner().RunCycles (cycles); }

    //  Bytes as they are, for the reserved ones and for damaged packets.
    void  SendRaw (const std::vector<Byte> & bytes)
    {
        AssertSucceeded (rig.pcEnd->Write (bytes.data(), bytes.size()));
    }

    static std::vector<Byte>  Pack (Byte command, const std::vector<Byte> & payload)
    {
        std::vector<Byte>  packet;
        std::vector<Byte>  escaped;



        AssertSucceeded (CassoLinkCodec::Encode (command, payload, packet));
        CassoLinkCodec::EscapeStream (packet, escaped);
        return escaped;
    }

    void  Send (Byte command, const std::vector<Byte> & payload = {}) { SendRaw (Pack (command, payload)); }

    //  Heartbeats, each `cycles` after the byte before it.
    void  Beat (int count, uint64_t cycles = kBeatCycles)
    {
        for (int i = 0; i < count; i++)
        {
            Run (cycles);
            SendRaw ({ CassoLinkCodec::kStreamHeartbeat });
        }
    }

    //  The whole packets received since the last call.
    std::vector<CassoLinkPacket>  TakePackets()
    {
        std::vector<CassoLinkPacket>  packets;
        std::vector<Byte>             bytes (rig.pcEnd->GetReadableCount());
        CassoLinkPacket               packet;
        size_t                        count    = 0;
        size_t                        consumed = 0;
        bool                          complete = true;



        if (!bytes.empty())
        {
            AssertSucceeded (rig.pcEnd->Read (bytes.data(), bytes.size(), 0, count));
            received.insert (received.end(), bytes.begin(), bytes.begin() + (ptrdiff_t) count);
        }

        while (complete && !received.empty())
        {
            AssertSucceeded (CassoLinkCodec::Decode (received, consumed, packet, complete));

            if (complete)
            {
                packets.push_back (packet);
                received.erase (received.begin(), received.begin() + (ptrdiff_t) consumed);
            }
        }

        return packets;
    }

    //  The commands received are exactly `expected`, in order.
    void  AssertReceived (const std::vector<Byte> & expected, const wchar_t * what)
    {
        std::vector<Byte>  commands;
        std::wstring       text;



        for (const CassoLinkPacket & packet : TakePackets())
        {
            commands.push_back (packet.command);
            text += std::format (L" {:02X}", packet.command);
        }

        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (expected == commands, std::format (L"{}: received{}", what, text).c_str());
    }

    //  Runs until a packet arrives, and returns the first.
    CassoLinkPacket  AwaitPacket (uint64_t limit)
    {
        static constexpr uint64_t     kStep = 1000;
        std::vector<CassoLinkPacket>  packets;



        for (uint64_t spent = 0; packets.empty() && spent < limit; spent += kStep)
        {
            Run (kStep);
            packets = TakePackets();
        }

        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsFalse (packets.empty(), L"a packet arrives");
        return packets.front();
    }

    Byte  Peek     (const char * symbol, int offset = 0)
    {
        auto  found = symbols.find (symbol);



        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (found != symbols.end(), TextEncoding::NarrowToWide (symbol).c_str());
        return rig.machine.GetCpu()->ReadByte ((Word) (found->second + offset));
    }

    void  PokeByte (const char * symbol, Byte value) { rig.machine.GetCpu()->WriteByte (symbols.at (symbol), value); }

    void  PokeWord (const char * symbol, Word value)
    {
        rig.machine.GetCpu()->WriteByte (symbols.at (symbol),              (Byte) (value & 0xFF));
        rig.machine.GetCpu()->WriteByte ((Word) (symbols.at (symbol) + 1), (Byte) (value >> 8));
    }

    Word  PeekWord (const char * symbol) { return (Word) (Peek (symbol) | (Peek (symbol, 1) << 8)); }

    bool  IsMotorOn() { return rig.machine.GetRefs().diskController->GetLines().IsMotorOn(); }

    //  A Full Send's screen, with one row.
    void  StartFullSend()
    {
        std::vector<Byte>  screen = { 1, 0, 0, 'F', 'S', 0 };



        Send (CassoLinkCodec::kSessionScreen, screen);
        Run (kSettleCycles);
        AssertReceived ({ CassoLinkCodec::kReady }, L"after the Full Send's screen");
    }
};