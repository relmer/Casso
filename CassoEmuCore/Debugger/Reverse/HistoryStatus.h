#pragma once

#include "Debugger/Reverse/ReverseOutcome.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryStatus
//
//  Where the machine stands in its recorded history, for the debugger's
//  views: whether history is being recorded, and how far behind live the
//  machine is, in instructions and in CPU cycles, and how many disks hold
//  writes not yet saved to their image files. outcome is how the last
//  reverse command ended, kept until the machine next runs; empty when no
//  reverse command has run since.
//
//  While recording, how much of the memory budget history holds, and the CPU
//  cycle its oldest snapshot was taken at, where history begins. Once the
//  budget is full the oldest snapshots are dropped, so that cycle moves
//  forward, and isFull says so. beginWallTime is the host's clock when that
//  snapshot was taken, as a UTC FILETIME, or 0 when unknown. storedBytes is
//  the size of the snapshots and of the hard disk writes since the oldest one,
//  and arenaBytes the part of the budget for them after the store's table and
//  work state.
//
//  cycle is the machine's CPU cycle count since power-on, where it stands,
//  and wallTime the host's clock when the machine stood there live, counted
//  on from the newest snapshot at or before it; 0 when unknown. position is
//  the instructions it has retired.
//
////////////////////////////////////////////////////////////////////////////////

struct HistoryStatus
{
    bool                           isRecording        = false;
    bool                           isBehindLive       = false;
    uint64_t                       instructionsBehind = 0;
    uint64_t                       cyclesBehind       = 0;
    int                            unsavedDisks       = 0;
    std::optional<ReverseOutcome>  outcome;

    bool                           hasHistory         = false;
    bool                           isFull             = false;
    uint64_t                       beginCycle         = 0;
    uint64_t                       beginWallTime      = 0;
    size_t                         budgetBytes        = 0;
    size_t                         usedBytes          = 0;
    size_t                         storedBytes        = 0;
    size_t                         arenaBytes         = 0;

    uint64_t                       cycle              = 0;
    uint64_t                       wallTime           = 0;
    uint64_t                       position           = 0;

    //  The emulated clock's rate, and the host time at cycle given the host
    //  time at baseCycle: 0 when that is unknown.
    static constexpr double        kCyclesPerSecond   = 1020484.0;

    static uint64_t                GetWallTimeAt      (uint64_t baseWallTime, uint64_t baseCycle, uint64_t cycle);
};
