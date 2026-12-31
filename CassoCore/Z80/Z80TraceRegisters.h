#pragma once

#include "Pch.h"

#include "Z80/Z80Registers.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80TraceRegisters
//
//  The registers in a trace entry of a Z80 instruction, as they were before it
//  ran. The alternates, I, R, and the interrupt state are left out, so an entry
//  is the size of a 6502 instruction's. The members have no initializers, since
//  CpuTrace::Entry has the struct in a union.
//
////////////////////////////////////////////////////////////////////////////////

struct Z80TraceRegisters
{
    Word    af;
    Word    bc;
    Word    de;
    Word    hl;
    Word    sp;
    Word    ix;
    Word    iy;

    static Z80TraceRegisters  Make         (const Z80Registers & registers);

    //  The Z80's registers, with 0 in the ones that aren't in the trace.
    Z80Registers              GetRegisters (Word pc) const;

    //  False for a register that isn't in the trace.
    bool                      TryGet       (const std::string & name, Word pc, Word & outValue) const;

    bool  operator== (const Z80TraceRegisters &) const = default;
};
