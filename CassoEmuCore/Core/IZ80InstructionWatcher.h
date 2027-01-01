#pragma once

#include "Pch.h"

class IZ80DebugInfo;





////////////////////////////////////////////////////////////////////////////////
//
//  IZ80InstructionWatcher
//
//  Gets each instruction a card's Z80 is about to run, with its registers from
//  before the instruction. The position is the machine's: a gap between two of
//  them means that the 6502 ran.
//
////////////////////////////////////////////////////////////////////////////////

class IZ80InstructionWatcher
{
public:
    virtual       ~IZ80InstructionWatcher() = default;

    virtual void   OnZ80Instruction (IZ80DebugInfo & z80, uint64_t position) = 0;
};
