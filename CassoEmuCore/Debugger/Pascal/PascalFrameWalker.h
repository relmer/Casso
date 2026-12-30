#pragma once

#include "Pch.h"

#include "Debugger/Pascal/PascalMachine.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalFrame
//
//  One active procedure. The IPC of a caller is the instruction after its
//  call; that of the first frame is the p-machine's IPC. mp is where the
//  frame's words are, and base is where the words of its outermost procedure
//  are, which is where SLDO and LDO read.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalFrame
{
    PascalLocation  location;
    Word            seg        = 0;
    Word            jtab       = 0;
    Word            ipc        = 0;
    Word            mp         = 0;
    Word            staticLink = 0;
    bool            isCaller   = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalFrameWalker
//
//  The active procedures, innermost first, by the dynamic links in the mark
//  stack. A link that leads to no procedure ends the walk.
//
////////////////////////////////////////////////////////////////////////////////

class PascalFrameWalker
{
public:
    static void  Walk (const PascalMachine & machine, std::vector<PascalFrame> & outFrames);

    //  The frame of the procedure `levels` out from a frame, by the static
    //  links, as LOD and STR go. False for a damaged link.
    static bool  TryGetOuterFrame (const PascalMachine & machine, Word mp, int levels, Word & outMp);

private:
    //  More than the stack of a 64K machine has room for.
    static constexpr size_t  kMostFrames = 4096;
};
