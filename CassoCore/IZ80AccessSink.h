#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IZ80AccessSink
//
//  Gets each instruction that a CpuZ80 begins, then each byte of the instruction
//  as it is fetched and each byte of memory that the instruction reads or writes.
//  An interrupt taken in place of an instruction has memory accesses alone. A
//  halted Z80 has no reports.
//
////////////////////////////////////////////////////////////////////////////////

class IZ80AccessSink
{
public:
    virtual ~IZ80AccessSink() = default;

    virtual void  OnZ80Instruction (Word pc)                                 = 0;
    virtual void  OnZ80Fetch       (Word address)                            = 0;
    virtual void  OnZ80Read        (Word address)                            = 0;

    //  Called before the write. `previous` is the byte in memory.
    virtual void  OnZ80Write       (Word address, Byte previous, Byte value) = 0;
};
