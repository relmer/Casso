#pragma once

#include "Pch.h"

#include "Z80/Z80Registers.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IZ80DebugInfo
//
//  Register access for a Z80, as I6502DebugInfo is for a 6502.
//
////////////////////////////////////////////////////////////////////////////////

class IZ80DebugInfo
{
public:
    virtual                 ~IZ80DebugInfo() = default;

    virtual Z80Registers     GetRegisters () const = 0;
    virtual void             SetRegisters (const Z80Registers & registers) = 0;
};
