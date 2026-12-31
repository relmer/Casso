#pragma once

#include "Pch.h"

class IZ80DebugInfo;





////////////////////////////////////////////////////////////////////////////////
//
//  IParallelProcessor
//
//  A processor on a card that runs at the same time as the 6502. The machine
//  calls Advance with the time each instruction took, and then Step, once for
//  each machine step, until IsDue is false. So one step of the machine is one
//  instruction of one processor. ICoprocessor is for a processor that runs
//  while the 6502 is stopped.
//
////////////////////////////////////////////////////////////////////////////////

class IParallelProcessor
{
public:
    virtual       ~IParallelProcessor() = default;

    // Adds time for the processor to run in.
    virtual void   Advance (uint32_t machineCycles) = 0;

    // Whether the processor has time left to run an instruction.
    virtual bool   IsDue   () const = 0;

    // One instruction.
    virtual void   Step    () = 0;

    // The processor's registers, for the debugger.
    virtual IZ80DebugInfo & GetZ80 () = 0;
};
