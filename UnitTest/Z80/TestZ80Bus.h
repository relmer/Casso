#pragma once

#include "Pch.h"

#include "IZ80Bus.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TestZ80Bus
//
//  64 KB of memory and a list of port accesses, with nothing of the Apple II.
//
////////////////////////////////////////////////////////////////////////////////

class TestZ80Bus : public IZ80Bus
{
public:
    struct PortAccess
    {
        Word    port    = 0;
        Byte    value   = 0;
        bool    isWrite = false;
    };

    Byte    ReadMemory           (Word address) override             { return memory[address]; }
    void    WriteMemory          (Word address, Byte value) override { memory[address] = value; }
    Byte    PeekMemory           (Word address) override             { return memory[address]; }
    Byte    AcknowledgeInterrupt () override                         { return interruptByte; }

    Byte    ReadPort (Word port) override
    {
        accesses.push_back ({ port, portValue, false });
        return portValue;
    }

    void    WritePort (Word port, Byte value) override
    {
        accesses.push_back ({ port, value, true });
    }

    void    Load (Word address, std::initializer_list<Byte> bytes)
    {
        for (Byte value : bytes)
        {
            memory[address++] = value;
        }
    }

    std::vector<Byte>          memory        = std::vector<Byte> (0x10000);
    std::vector<PortAccess>    accesses;
    Byte                       portValue     = 0xFF;
    Byte                       interruptByte = 0xFF;
};
