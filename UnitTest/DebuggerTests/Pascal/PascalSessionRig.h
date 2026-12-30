#pragma once

#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/Handlers/PascalHandlers.h"
#include "DebuggerTests/HandlerTestRig.h"
#include "DebuggerTests/Pascal/PascalImageBuilder.h"
#include "TestHelpers.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSessionRig
//
//  A session whose memory has a program stopped in procedure 2 of segment 1, at
//  offset 3.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalSessionRig : HandlerRig<PascalHandlers>
{
    static constexpr Word  kCode = 0x8000;
    static constexpr Word  kMp   = 0x7000;

    PascalImageBuilder  builder;
    BreakpointHandlers  breakpoints;
    TestCpu             cpu;
    Word                seg = 0;

    PascalSessionRig() : builder (target, PascalImageBuilder::GetRow (PascalVersion::Apple2_13).info)
    {
        BuiltSegment  segment;
        BuiltFrame    frame;



        segment.name       = "LOOPS";
        segment.procedures = { PascalImageBuilder::MakeProcedure (0), PascalImageBuilder::MakeProcedure (1) };
        frame.mp           = kMp;

        cpu.InitForTest();
        session.AddHandler (&breakpoints);
        builder.PutInterpreter (PascalImageBuilder::GetRow (PascalVersion::Apple2_13));
        seg = builder.LoadSegment (segment, kCode);
        builder.PutFrame (frame);
        builder.Run (seg, 2, 3, kMp);
        target.registers.sp   = frame.sp;
        target.instructionSet = cpu.GetInstructionSet();
    }

    std::string GetText (const Reply & reply)
    {
        std::string  text;



        for (const std::string & line : reply.text)
        {
            text += line + "\n";
        }

        return text;
    }
};
