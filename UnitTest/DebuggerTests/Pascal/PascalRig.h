#pragma once

#include "Debugger/Pascal/PascalMachine.h"
#include "Debugger/Pascal/PascalTargetMemory.h"
#include "DebuggerTests/MockDebugTarget.h"
#include "DebuggerTests/Pascal/PascalImageBuilder.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalRig
//
//  A mock machine stopped at the fetch of an instruction in procedure 2 of
//  segment 1.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    struct PascalRig
    {
        static constexpr Word  kCode   = 0x8000;
        static constexpr Word  kMp     = 0x7000;
        static constexpr int   kOffset = 2;

        const PascalInterpreterTable::Row  & row;
        MockDebugTarget                      target;
        PascalTargetMemory                   memory;
        PascalMachine                        machine;
        PascalImageBuilder                   builder;
        Word                                 seg = 0;

        explicit PascalRig (const PascalInterpreterTable::Row & interpreter)
            : row (interpreter), memory (target), machine (memory), builder (target, interpreter.info)
        {
            BuiltFrame  frame;



            frame.mp    = kMp;
            frame.words = { 11, 22 };

            builder.PutInterpreter (row);
            seg = builder.LoadSegment (MakeSegment (5), kCode);
            builder.PutFrame (frame);
            builder.Run (seg, 2, kOffset, kMp);
            target.registers.sp = frame.sp;

            Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (machine.Update (false));
        }

        static BuiltSegment MakeSegment (Byte constant)
        {
            BuiltSegment  segment;



            segment.number             = 1;
            segment.name               = "LOOPS";
            segment.procedures         = { PascalImageBuilder::MakeProcedure (0), PascalImageBuilder::MakeProcedure (1) };
            segment.procedures[1].code[1] = constant;

            return segment;
        }
    };
}
