#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveLamp
//
//  When a hard disk's lamp is lit: for `windowCycles` after the CPU cycle of
//  its last command, so a run of reads reads as steady activity. A drive
//  that has had no command has a last cycle of 0 and is dark.
//
////////////////////////////////////////////////////////////////////////////////

class DriveLamp
{
public:
    //  The lamp is lit for a tenth of a second.
    static constexpr uint32_t  kWindowsPerSecond = 10;

    static bool  IsLit (uint64_t lastActivityCycle, uint64_t nowCycle, uint64_t windowCycles)
    {
        return lastActivityCycle != 0 && nowCycle >= lastActivityCycle && nowCycle - lastActivityCycle < windowCycles;
    }

    //  A ProFile's READY light is on steadily while the drive is ready and
    //  flashes rapidly while it reads or writes. The half period is shorter
    //  than the lamp's window, so one command makes the light flash.
    static constexpr int64_t   kReadyFlashHalfMs = 50;

    static bool  IsReadyLit (bool isBusy, int64_t nowMs)
    {
        return !isBusy || (nowMs / kReadyFlashHalfMs) % 2 == 0;
    }
};
