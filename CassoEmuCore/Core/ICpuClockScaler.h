#pragma once

#include "Pch.h"

#include "Core/IMachineState.h"
#include "Core/MemoryBus.h"
#include "Ui/UiCommandTypes.h"

class IDiagnosticsProvider;





////////////////////////////////////////////////////////////////////////////////
//
//  AcceleratorSpeedSample
//
//  The machine cycles since the last sample, those of them run at the
//  machine's clock, and why the last of those were.
//
////////////////////////////////////////////////////////////////////////////////

struct AcceleratorSpeedSample
{
    uint64_t        cycles     = 0;
    uint64_t        slowCycles = 0;
    SlowdownReason  reason     = SlowdownReason::None;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ICpuClockScaler
//
//  The clock of a CPU that runs faster than the rest of its machine, as the
//  //c Plus's and the IIgs's do. Scale converts each instruction's CPU cycles
//  into the machine cycles it takes, by the speed in force and the I/O
//  accesses the bus reported during it.
//
////////////////////////////////////////////////////////////////////////////////

class ICpuClockScaler : public IIoAccessObserver, public IMachineState
{
public:
    virtual                         ~ICpuClockScaler  () = default;

    virtual Byte                    Scale             (Byte cpuCycles) = 0;
    virtual void                    Reset             () = 0;

    //  The cycles Scale counted since the last call.
    virtual AcceleratorSpeedSample  TakeSpeedSample   () = 0;

    virtual SlowdownReason          GetSlowdownReason () const = 0;
    virtual bool                    IsFast            () const = 0;

    //  The clock's panel in the debugger, or null for one without a panel.
    virtual const IDiagnosticsProvider *  GetDiagnosticsProvider () const { return nullptr; }
};
