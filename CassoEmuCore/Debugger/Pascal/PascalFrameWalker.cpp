#include "Pch.h"

#include "Debugger/Pascal/PascalFrameWalker.h"

#include "Debugger/Pascal/IPascalMemory.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalFrameWalker::Walk
//
//  The stack grows down, so each caller's frame is at a higher address than
//  the one before it. That ends the walk at a damaged link, and at the first
//  frame, whose link is to itself.
//
////////////////////////////////////////////////////////////////////////////////

void PascalFrameWalker::Walk (const PascalMachine & machine, std::vector<PascalFrame> & outFrames)
{
    PascalRegisters  registers;
    PascalFrame      frame;
    Word             previous = 0;



    outFrames.clear();

    if (!machine.TryGetRegisters (registers))
    {
        return;
    }

    const IPascalMemory & memory = machine.GetMemory();



    frame.seg  = registers.seg;
    frame.jtab = registers.jtab;
    frame.ipc  = registers.ipc;
    frame.mp   = registers.mp;

    while (outFrames.size() < kMostFrames && frame.mp > previous && machine.TryGetLocation (frame.seg, frame.jtab, frame.ipc, frame.location))
    {
        Word  dynamicLink = 0;
        Word  seg         = 0;
        Word  jtab        = 0;
        Word  ipc         = 0;
        Byte  extension   = 0;



        memory.TryPeekDataWord ((Word) (frame.mp + PascalMachine::kStaticLink),  frame.staticLink);
        memory.TryPeekDataWord ((Word) (frame.mp + PascalMachine::kDynamicLink), dynamicLink);
        outFrames.push_back (frame);

        previous = frame.mp;
        memory.TryPeekDataWord ((Word) (previous + PascalMachine::kSavedSeg),  seg);
        memory.TryPeekDataWord ((Word) (previous + PascalMachine::kSavedJtab), jtab);
        memory.TryPeekDataWord ((Word) (previous + PascalMachine::kSavedIpc),  ipc);

        if (machine.GetInterpreter().IsApple3())
        {
            memory.TryPeekData ((Word) (previous + PascalMachine::kSavedExtension), extension);
        }

        frame.seg      = PascalAddress::Make (extension, seg);
        frame.jtab     = PascalAddress::Make (extension, jtab);
        frame.ipc      = PascalAddress::Make (extension, ipc);
        frame.mp       = dynamicLink;
        frame.location = {};
        frame.isCaller = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalFrameWalker::TryGetOuterFrame
//
////////////////////////////////////////////////////////////////////////////////

bool PascalFrameWalker::TryGetOuterFrame (const PascalMachine & machine, Word mp, int levels, Word & outMp)
{
    const IPascalMemory & memory = machine.GetMemory();
    Word                  link   = 0;



    for (int i = 0; i < levels; i++)
    {
        if (!memory.TryPeekDataWord ((Word) (mp + PascalMachine::kStaticLink), link) || link <= mp)
        {
            return false;
        }

        mp = link;
    }

    outMp = mp;
    return true;
}
