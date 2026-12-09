#pragma once

#include "Pch.h"

class Disk2Controller;
class Sony35Drive;





////////////////////////////////////////////////////////////////////////////////
//
//  FloppyTurboGovernor
//
//  Whether a floppy load should run at Maximum speed right now: only while
//  the guest has moved data through a floppy within the last tenth of a
//  second of emulated time. A motor left on with nothing read or written,
//  as a program playing music with the drive running does, doesn't count.
//
////////////////////////////////////////////////////////////////////////////////

class FloppyTurboGovernor
{
public:
    void  Observe            (bool hadActivity, uint64_t nowCycle);
    bool  ShouldRunAtMaximum (bool isEnabled, uint64_t nowCycle, double cpuClockHz) const;

    //  Whether any controller or 3.5-inch mechanism moved data since the last
    //  call, clearing every one's flag.
    static bool  ConsumeActivity (std::span<Disk2Controller * const> controllers,
                                  std::span<Sony35Drive * const>     drives);

    static constexpr double  kAccessWindowSeconds = 0.1;

private:
    bool      m_hasActivity       = false;
    uint64_t  m_lastActivityCycle = 0;
};
