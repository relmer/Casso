#pragma once

#include "Pch.h"
#include "Debugger/DebugProcessor.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseOutcome
//
//  How a reverse command ended. Moved: the machine is at the target.
//  AtHistoryStart: no earlier position satisfied the command, so the machine
//  is at the oldest position in history. HistoryCut: a replay diverged from a
//  keyframe's checksum, history after the last good keyframe was dropped,
//  and the machine is live at that keyframe. Stopped: the user stopped the
//  search for the target, and the machine is at the last position it reached.
//  NoCaller: step back out found that no call in the recorded history entered
//  the code now running, and the machine has not moved.
//
////////////////////////////////////////////////////////////////////////////////

enum class ReverseOutcome
{
    Moved,
    AtHistoryStart,
    HistoryCut,
    Stopped,
    NoCaller,
};





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseResult
//
////////////////////////////////////////////////////////////////////////////////

struct ReverseResult
{
    ReverseOutcome  outcome  = ReverseOutcome::Moved;
    uint64_t        position = 0;
    uint64_t        cycle    = 0;

    //  Where both processors run, the one the command landed for. Not set
    //  after a move to a time.
    std::optional<DebugProcessor>  processor;
};
