#pragma once

#include "Pch.h"

#include "Debugger/Pascal/PascalFrameWalker.h"
#include "Debugger/Pascal/PascalInterpreterTable.h"
#include "Debugger/Pascal/PascalMachine.h"
#include "Debugger/Pascal/PascalWatchContext.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSegmentView
//
//  A segment in memory, the code file it is from when a mounted disk has it,
//  and its code. The name is the code file's, or `segment <n>`.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalSegmentView
{
    int                                       number = 0;
    std::string                               name;
    std::string                               file;      // VOLUME:FILE, or empty
    PCodeAddress                              first  = 0;
    PCodeAddress                              last   = 0;
    std::shared_ptr<const PascalCodeSegment>  code;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalFrameView
//
//  offset is that of the instruction the procedure is at: the call, for a
//  caller.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalFrameView
{
    PascalFrame     frame;
    PascalPosition  position;
    std::string     segmentName;
    std::string     procedureName;     // `procedure <n>` when nothing has its name
    std::string     file;              // of the line, or empty
    int             line = 0;

    std::vector<PascalFrameWord>  words;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalView
//
//  The contents of the Pascal panes and commands, read from memory at a stop. The
//  panes are built on another thread, so nothing here refers to the machine.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalView
{
    PascalInterpreterInfo                  interpreter;
    PascalRegisters                        registers;
    bool                                   isAtFetch = false;     // the 6502 is between two p-code instructions
    std::vector<PascalFrameView>           frames;                // the running procedure first
    std::vector<PascalStackWord>           stack;
    std::vector<PascalSegmentView>         segments;

    //  On a 128K system, main memory below $C000, which has the variables. The
    //  CPU can have auxiliary memory mapped there at a stop. On the Apple ///, the
    //  extended memory with the variables, and its extension byte.
    std::shared_ptr<const std::vector<Byte>>  data;
    Byte                                      extension = 0;

    const PascalSegmentView *  FindSegment (int number) const
    {
        auto  found = std::ranges::find (segments, number, &PascalSegmentView::number);



        return (found != segments.end()) ? &*found : nullptr;
    }
};
