#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IZ80Bus
//
//  What a CpuZ80 uses for everything outside its registers. The Z80 calls these
//  in the order a real Z80 accesses the bus within an instruction, and it never
//  accesses memory any other way.
//
////////////////////////////////////////////////////////////////////////////////

class IZ80Bus
{
public:
    virtual         ~IZ80Bus() = default;

    virtual Byte     ReadMemory           (Word address) = 0;
    virtual void     WriteMemory          (Word address, Byte value) = 0;

    // The byte in memory with no access to a device, for the debugger. It is 0
    // where the address isn't memory.
    virtual Byte     PeekMemory           (Word address) = 0;

    // The full 16-bit port address, as the Z80 puts it on the address bus.
    virtual Byte     ReadPort             (Word port) = 0;
    virtual void     WritePort            (Word port, Byte value) = 0;

    // The byte on the data bus when the Z80 accepts a maskable interrupt.
    virtual Byte     AcknowledgeInterrupt () = 0;
};
