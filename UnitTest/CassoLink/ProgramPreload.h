#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/TestMachine.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/LinkProgram.h"
#include "Seams/InProcessByteStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramPreload
//
//  Starts the link program on a machine whose shim is running, in a fraction
//  of the cycles a whole load takes. The program is written to memory but for
//  its first page, which is sent to the shim as a load of one page: the shim
//  receives, checks and acknowledges that page and starts the program, whose
//  Ready the host reads next. Over a card run through its firmware, each byte
//  is two characters, its halves in their low four bits.
//
////////////////////////////////////////////////////////////////////////////////

class ProgramPreload
{
public:
    static void  Load (TestMachine & machine, InProcessByteStream & pcEnd)
    {
        static constexpr size_t  kPageBytes = 256;
        static constexpr Byte    kOnePage[] = { 1 };

        std::vector<Byte>  program;
        std::vector<Byte>  encoded;
        std::string        errors;
        bool               isText = false;
        Byte               reply  = 0;



        AssertSucceeded (LinkProgram::AssembleProgram (program, errors));
        isText = ReadReady (machine, pcEnd);

        for (size_t at = kPageBytes; at < program.size(); at++)
        {
            machine.GetCpu()->WriteByte ((Word) (LinkProgram::kProgramAddress + at), program[at]);
        }

        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kLoadProgram, kOnePage, encoded));
        AssertSucceeded (CassoLinkCodec::EncodeSectorData (0, 0, std::span<const Byte> (program).first (kPageBytes), encoded));
        encoded = isText ? MakeText (encoded) : encoded;
        AssertSucceeded (pcEnd.Write (encoded.data(), encoded.size()));

        reply = ReadByte (machine, pcEnd);
        reply = isText ? (Byte) ((reply << 4) | (ReadByte (machine, pcEnd) & 0x0F)) : reply;
        Assert::AreEqual<int> (CassoLinkCodec::kAck, reply, L"the shim's reply to the program's first page");
    }

private:
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;

    static constexpr Byte      kTextHigh    = 0x40;             // CassoLinkHost's, with a byte's high nibble
    static constexpr Byte      kTextLow     = 0x60;             // and with its low one
    static constexpr uint64_t  kStepCycles  = 1'000;
    static constexpr uint64_t  kReadyCycles = 60'000;           // a Ready in characters at 9,600 baud, and less than the second between two
    static constexpr uint64_t  kMostCycles  = 5'000'000;


    //  The shim's Ready, read whole and dropped, and whether it is in
    //  characters.
    static bool  ReadReady (TestMachine & machine, InProcessByteStream & pcEnd)
    {
        Byte    rest[64] = {};
        size_t  read     = 0;
        Byte    first    = ReadByte (machine, pcEnd);
        bool    isText   = (first & 0x7F) == (kTextHigh | (CassoLinkCodec::kStart >> 4));



        Assert::IsTrue (isText || first == CassoLinkCodec::kStart, L"the shim's Ready");
        machine.GetRunner().RunCycles (kReadyCycles);
        AssertSucceeded (pcEnd.Read (rest, sizeof (rest), 0, read));

        return isText;
    }


    static std::vector<Byte>  MakeText (const std::vector<Byte> & bytes)
    {
        std::vector<Byte>  text;



        for (Byte value : bytes)
        {
            text.push_back ((Byte) (kTextHigh | (value >> 4)));
            text.push_back ((Byte) (kTextLow  | (value & 0x0F)));
        }

        return text;
    }


    static Byte  ReadByte (TestMachine & machine, InProcessByteStream & pcEnd)
    {
        Byte      value = 0;
        size_t    read  = 0;
        uint64_t  spent = 0;



        while (read == 0 && spent < kMostCycles)
        {
            AssertSucceeded (pcEnd.Read (&value, 1, 0, read));

            if (read == 0)
            {
                spent += machine.GetRunner().RunCycles (kStepCycles);
            }
        }

        Assert::IsTrue (read == 1, L"a byte from the shim");
        return value;
    }
};
