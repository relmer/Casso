#pragma once

#include "Debugger/CWatchRow.h"
#include "Debugger/CallRegisters.h"

class CDebugInfo;
struct CallStackFrame;





////////////////////////////////////////////////////////////////////////////////
//
//  CFrame
//
//  One C entry of the call stack, innermost first. `pc` is the live PC for
//  the innermost function and the call site for a caller. `function` is the
//  function or the inlined function (CDebugInfo::functions), -1 in code with
//  no C function. `inlineDepth` is how many inlined calls contain this frame
//  at `pc`. A caller's `softStackPointer` and `registers` are the ones its
//  call stored, and `cycle` is when that call was made; a frame from the
//  stack walk has neither. `file` and `line` are where the frame is: the
//  line at `pc` for the innermost entry of each function, and the call site
//  of the inlined call it contains for the others.
//
////////////////////////////////////////////////////////////////////////////////

struct CFrame
{
    uint32_t                      pc          = 0;
    int                           function    = -1;
    int                           inlineDepth = 0;
    bool                          isInlined   = false;
    bool                          isOuter     = false;
    std::optional<Word>           softStackPointer;
    std::optional<CallRegisters>  registers;
    uint64_t                      cycle       = 0;
    int                           file        = -1;
    uint32_t                      line        = 0;
    std::string                   name;
    std::string                   path;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CFrameUnwinder
//
//  The C frames at a stop, from the live PC and RS0 and the call stack's
//  frames. Each function on the hardware stack is a frame, and each inlined
//  call containing its PC is another, above it. A caller's frames are read at
//  its call site, with the RS0 and registers its call stored.
//
////////////////////////////////////////////////////////////////////////////////

class CFrameUnwinder
{
public:
    //  calls is the call stack's frames, innermost first.
    static std::vector<CFrame>  Unwind (const CDebugInfo                    & info,
                                        uint32_t                              pc,
                                        Word                                  softStackPointer,
                                        const std::vector<CallStackFrame>   & calls);

    //  The frame a C value is read in for one of these frames.
    static CWatchFrame          GetWatchFrame (const CFrame & frame);

    //  The line at an address: the line table row whose range contains it.
    static bool                 TryFindLine   (const CDebugInfo & info, uint32_t pc, int & file, uint32_t & line);

private:
    static void                 AddFrames     (const CDebugInfo & info, const CFrame & base, std::vector<CFrame> & out);
};
