#pragma once

#include "Pch.h"

class IZ80DebugInfo;





////////////////////////////////////////////////////////////////////////////////
//
//  ICoprocessor
//
//  A second processor on a card, which the machine steps in place of the 6502
//  while the card has the bus. IsActive can change during either processor's
//  step, and the change takes effect at the next instruction.
//
////////////////////////////////////////////////////////////////////////////////

class ICoprocessor
{
public:
    virtual              ~ICoprocessor() = default;

    virtual bool          IsActive() const = 0;

    // Stops the coprocessor and resets it, for a machine reset or power cycle.
    virtual void          Reset() = 0;

    // One instruction. Returns the machine cycles it took, or 0 when its clocks
    // and the remainder of the last instruction are less than a machine cycle.
    virtual uint32_t      Step() = 0;

    // The processor's registers, for the debugger.
    virtual IZ80DebugInfo & GetZ80() = 0;
};
