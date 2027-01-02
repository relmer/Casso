#pragma once

#include "Pch.h"

#include "Z80/Z80Registers.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80State
//
//  Everything that a CpuZ80 has between two steps: the registers, a DD or FD
//  prefix that the next step continues from (0 for none), and the interrupt
//  inputs.
//
////////////////////////////////////////////////////////////////////////////////

struct Z80State
{
    Z80Registers    registers;
    Byte            pendingPrefix    = 0;
    uint64_t        totalTStates     = 0;
    bool            isIntAsserted    = false;
    bool            isNmiAsserted    = false;
    bool            isNmiPending     = false;
    bool            isIff2InParity   = false;

    bool operator== (const Z80State &) const = default;
};
