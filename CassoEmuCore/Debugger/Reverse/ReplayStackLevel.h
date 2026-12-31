#pragma once

#include "Pch.h"
#include "Debugger/DebugProcessor.h"
#include "Z80/Z80Disassembler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReplayStackLevel
//
//  The stack pointer one replayed instruction began with, for a search for a
//  call. A Z80 instruction has its PC and kind too: the Z80's stack pointer
//  changes by the same two bytes for a POP as for a return.
//
////////////////////////////////////////////////////////////////////////////////

struct ReplayStackLevel
{
    Word            sp        = 0;
    Word            pc        = 0;
    DebugProcessor  processor = DebugProcessor::M6502;
    Z80FlowKind     kind      = Z80FlowKind::Plain;
};
