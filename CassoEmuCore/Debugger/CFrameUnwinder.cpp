#include "Pch.h"

#include "Debugger/CFrameUnwinder.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/Reply.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CFrameUnwinder::Unwind
//
//  The innermost function at the live PC with the live RS0, then each call
//  on the stack at its call site with the RS0 and registers it stored. A
//  caller with no C function, such as the startup code that calls `main`,
//  has no frame. A call made with JMP is on no stack and has no frame.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CFrame> CFrameUnwinder::Unwind (
    const CDebugInfo                    & info,
    uint32_t                              pc,
    Word                                  softStackPointer,
    const std::vector<CallStackFrame>   & calls)
{
    std::vector<CFrame>  frames;
    CFrame               innermost;



    innermost.pc               = pc;
    innermost.softStackPointer = softStackPointer;

    AddFrames (info, innermost, frames);

    for (const CallStackFrame & call : calls)
    {
        CFrame  caller;



        caller.pc               = call.callSite;
        caller.isOuter          = true;
        caller.softStackPointer = call.softStackPointer;
        caller.registers        = call.registers;
        caller.cycle            = call.cycle;

        if (info.FindFunctionAt (caller.pc) >= 0)
        {
            AddFrames (info, caller, frames);
        }
    }

    return frames;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CFrameUnwinder::AddFrames
//
//  One function's frames at its PC, innermost first: a frame for each inlined
//  call containing the PC, then the function. The innermost has the line at
//  the PC; each of the others has the line of its call of the frame above
//  it. In code with no C function, one frame with no function.
//
////////////////////////////////////////////////////////////////////////////////

void CFrameUnwinder::AddFrames (const CDebugInfo & info, const CFrame & base, std::vector<CFrame> & out)
{
    int               function = info.FindFunctionAt (base.pc);
    std::vector<int>  chain    = info.GetInlineChainAt (base.pc);



    for (int depth = (int) chain.size(); depth >= 0; depth--)
    {
        CFrame  frame = base;



        frame.inlineDepth = depth;
        frame.isInlined   = depth > 0;
        frame.function    = (depth > 0) ? info.inlinedCalls[chain[depth - 1]].function : function;

        if (depth == (int) chain.size())
        {
            TryFindLine (info, base.pc, frame.file, frame.line);
        }
        else
        {
            frame.file = info.inlinedCalls[chain[depth]].callFile;
            frame.line = info.inlinedCalls[chain[depth]].callLine;
        }

        if (frame.function >= 0 && frame.function < (int) info.functions.size())
        {
            frame.name = info.functions[frame.function].name;
        }

        if (frame.file >= 0 && frame.file < (int) info.files.size())
        {
            frame.path = info.files[frame.file];
        }

        out.push_back (std::move (frame));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CFrameUnwinder::GetWatchFrame
//
//  A frame whose RS0 is not known reads RS0 as 0, which makes every soft
//  stack slot not available.
//
////////////////////////////////////////////////////////////////////////////////

CWatchFrame CFrameUnwinder::GetWatchFrame (const CFrame & frame)
{
    CWatchFrame  watch;



    watch.pc               = frame.pc;
    watch.softStackPointer = frame.softStackPointer.value_or (0);
    watch.inlineDepth      = frame.inlineDepth;
    watch.isOuter          = frame.isOuter;
    watch.registers        = frame.registers;

    return watch;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CFrameUnwinder::TryFindLine
//
//  A row covers the addresses up to the next row's; an end of sequence row
//  ends one and covers nothing. A row with line 0 takes the line of the
//  nearest row before it in its sequence, as ElfDebugFileBuilder::AddLines
//  does for the source view.
//
////////////////////////////////////////////////////////////////////////////////

bool CFrameUnwinder::TryFindLine (const CDebugInfo & info, uint32_t pc, int & file, uint32_t & line)
{
    const CLineRow  * lastLine = nullptr;



    for (size_t i = 0; i + 1 < info.lines.size(); i++)
    {
        const CLineRow  & row  = info.lines[i];
        const CLineRow  & next = info.lines[i + 1];



        if (row.isEndSequence)
        {
            lastLine = nullptr;
            continue;
        }

        if (row.line != 0)
        {
            lastLine = &row;
        }

        if (lastLine == nullptr || pc < row.address || pc >= next.address)
        {
            continue;
        }

        file = lastLine->file;
        line = lastLine->line;
        return true;
    }

    return false;
}
