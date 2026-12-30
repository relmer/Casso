#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IParallelProcessor
//
//  A processor on a card that runs at the same time as the 6502. The machine
//  calls Advance after each 6502 instruction. ICoprocessor is for a processor
//  that runs while the 6502 is stopped.
//
////////////////////////////////////////////////////////////////////////////////

class IParallelProcessor
{
public:
    virtual       ~IParallelProcessor() = default;

    virtual void   Advance (uint32_t machineCycles) = 0;
};
