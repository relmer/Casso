#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IInterruptController
//
//  Aggregates per-source IRQ assertions and drives the CPU's IRQ line.
//  Up to 32 sources (single uint32_t bitmask). Assert / Clear recompute the
//  aggregate and call ICpu::SetInterruptLine(kMaskable, ...). Level-sensitive:
//  aggregate=true keeps the line asserted continuously.
//
//  AssertAt is Assert for a source that can compute the CPU cycle on which it
//  pulls the line low, as counted by ICpu::GetCycleCount. ClearAt is Clear for
//  one that can compute the first cycle on which it no longer does.
//
//  SetCause is what a source's next Assert is for, in the device's bits, for
//  the debugger's interrupt log. NoteMissed is a source's timer running out
//  while its request from the time before is on.
//
////////////////////////////////////////////////////////////////////////////////

using IrqSourceId = uint8_t;

class IInterruptController
{
public:
    virtual              ~IInterruptController () = default;

    virtual HRESULT       RegisterSource (IrqSourceId & outId) = 0;
    virtual void          Assert         (IrqSourceId source) = 0;
    virtual void          Clear          (IrqSourceId source) = 0;
    virtual bool          IsAnyAsserted  () const = 0;

    virtual void          SetCause       (IrqSourceId source, uint8_t cause)
    {
        UNREFERENCED_PARAMETER (source);
        UNREFERENCED_PARAMETER (cause);
    }

    virtual void          AssertAt       (IrqSourceId source, uint64_t cycle)
    {
        UNREFERENCED_PARAMETER (cycle);
        Assert (source);
    }

    virtual void          ClearAt        (IrqSourceId source, uint64_t cycle)
    {
        UNREFERENCED_PARAMETER (cycle);
        Clear (source);
    }

    virtual void          NoteMissed     (IrqSourceId source, uint32_t count)
    {
        UNREFERENCED_PARAMETER (source);
        UNREFERENCED_PARAMETER (count);
    }
};
