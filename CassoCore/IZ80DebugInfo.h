#pragma once

#include "Pch.h"

#include "Z80/Z80Registers.h"

class IZ80AccessSink;





////////////////////////////////////////////////////////////////////////////////
//
//  IZ80DebugInfo
//
//  Register access for a Z80, as I6502DebugInfo is for a 6502, and the memory
//  its instructions are in.
//
////////////////////////////////////////////////////////////////////////////////

class IZ80DebugInfo
{
public:
    virtual                 ~IZ80DebugInfo() = default;

    virtual Z80Registers     GetRegisters  () const = 0;
    virtual void             SetRegisters  (const Z80Registers & registers) = 0;

    //  The byte at the Z80's address, with no access to a device.
    virtual Byte             PeekMemory    (Word address) = 0;

    //  Where the instructions and the memory accesses are reported, or null.
    virtual void             SetAccessSink (IZ80AccessSink * sink) = 0;
};
