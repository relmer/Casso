#include "Pch.h"

#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/Handlers/ExecutionHandlers.h"
#include "HandlerTestRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RunStopHookSourceStepTests
//
//  Stepping by C statement: a step ends only at an address the line table
//  marks as a statement, and into, over, and out compare how many inlined
//  calls contain the address. The program is a debug file built in memory
//  over NOPs:
//
//      $0300  line 10        main
//      $0302  line 11
//      $0303  line 10        not a statement
//      $0304  line 30        draw, inlined into main at line 12
//      $0305  line 40, 41    put, inlined into draw at line 30
//      $0307  line 30        draw again, not a statement
//      $0308  line 31
//      $030A  line 13        JSR sub
//      $030E  line 14
//      $030F  line 15        RTS, with the stack set up to return to $0330
//      $0320  line 50, 51    sub, a real function
//      $0330                 no line: NOP, JMP $0300
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (RunStopHookSourceStepTests)
    {
    public:

        using Rig = MachineHandlerRig<ExecutionHandlers>;

        static constexpr Word  kStart    = 0x0300;
        static constexpr Word  kLine11   = 0x0302;
        static constexpr Word  kDraw     = 0x0304;
        static constexpr Word  kPut      = 0x0305;
        static constexpr Word  kPutLast  = 0x0306;
        static constexpr Word  kDrawNext = 0x0308;
        static constexpr Word  kCall     = 0x030A;
        static constexpr Word  kAfter    = 0x030E;
        static constexpr Word  kNoLine   = 0x0330;
        static constexpr Byte  kStackTop = 0xF0;


        struct Row
        {
            Word  address     = 0;
            Word  size        = 0;
            int   line        = 0;
            bool  isStatement = true;
        };


        //  With isMidLine, the return address of the JSR at $030B is part of
        //  line 13 and not a statement start.
        static DebugFile MakeFile (bool isMidLine = false)
        {
            static constexpr Row  kRows[] =
            {
                { 0x0300, 2, 10 },
                { 0x0302, 1, 11 },
                { 0x0303, 1, 10, false },
                { 0x0304, 1, 30 },
                { 0x0305, 1, 40 },
                { 0x0306, 1, 41 },
                { 0x0307, 1, 30, false },
                { 0x0308, 2, 31 },
                { 0x030A, 4, 13 },
                { 0x030E, 1, 14 },
                { 0x030F, 1, 15 },
                { 0x0320, 1, 50 },
                { 0x0321, 1, 51 },
            };

            DebugFile                     file;
            std::shared_ptr<CDebugInfo>   info = std::make_shared<CDebugInfo>();

            file.files    = { { .id = 0, .name = "demo.c" } };
            file.segments = { { .id = 0, .name = "CODE", .start = 0, .size = 0x10000 } };

            for (Row row : kRows)
            {
                int  id = (int) file.spans.size();

                if (isMidLine && row.address == kAfter)
                {
                    row.line        = 13;
                    row.isStatement = false;
                }

                file.spans.push_back ({ .id = id, .segment = 0, .start = row.address, .size = row.size });
                file.lines.push_back ({ .id = id, .file = 0, .line = row.line, .type = DebugLineType::External, .spans = { id }, .isStatement = row.isStatement });
            }

            info->files        = { "demo.c" };
            info->functions    = { { .name = "main", .ranges = { { 0x0300, 0x0310 } }, .block = 0 },
                                   { .name = "sub",  .ranges = { { 0x0320, 0x0322 } } },
                                   { .name = "draw" },
                                   { .name = "put" } };
            info->inlinedCalls = { { .function = 2, .ranges = { { 0x0304, 0x030A } }, .callFile = 0, .callLine = 12, .block = 1 },
                                   { .function = 3, .ranges = { { 0x0305, 0x0307 } }, .callFile = 0, .callLine = 30, .block = 2 } };
            info->blocks       = { { .inlinedCalls = { 0 } }, { .inlinedCalls = { 1 } }, {} };

            file.cDebugInfo = info;
            return file;
        }


        static void Load (Rig & rig, Word start, bool isMidLine = false)
        {
            Cpu6502Registers  registers;

            for (Word address = 0x0300; address < 0x0340; address++)
            {
                rig.target.TryPoke (address, 0xEA);
            }

            rig.Load (0x030B, { 0x20, 0x20, 0x03 }, start);    // JSR $0320
            rig.Load (0x030F, { 0x60 }, start);                // RTS
            rig.Load (0x0321, { 0x60 }, start);                // RTS
            rig.Load (0x0331, { 0x4C, 0x00, 0x03 }, start);    // JMP $0300
            rig.Load (0x01F1, { 0x2F, 0x03 }, start);          // the RTS at $030F returns to $0330

            registers    = rig.target.GetRegisters();
            registers.sp = kStackTop;
            rig.target.SetRegisters (registers);

            rig.session.GetFiles().SetDebugFile (MakeFile (isMidLine), L"C:\\Work\\demo.elf");
            rig.RunOk ("SRC ON");
        }


        static Word Step (Rig & rig, const char * command)
        {
            rig.RunOk (command);
            return rig.LastStop().pc;
        }


        //  Line 10 comes back at $0303, but not as a statement.
        TEST_METHOD (StepIntoPassesALineThatIsNotAStatement)
        {
            Rig  rig;

            Load (rig, kLine11);

            Assert::AreEqual (kDraw, Step (rig, "T"), L"the first statement after line 11 is draw's");
            Assert::AreEqual (30,    rig.LastStop().sourceLine);
        }


        TEST_METHOD (StepIntoEntersAnInlinedCall)
        {
            Rig  rig;

            Load (rig, kDraw);

            Assert::AreEqual (kPut, Step (rig, "T"), L"put's first statement");
            Assert::AreEqual (40,   rig.LastStop().sourceLine);
        }


        //  draw and put are inlined into line 12's code; a step over runs
        //  through both, as it would through calls.
        TEST_METHOD (StepOverRunsThroughInlinedCalls)
        {
            Rig  rig;

            Load (rig, kLine11);

            Assert::AreEqual (kCall, Step (rig, "P"), L"main's next statement");
            Assert::AreEqual (13,    rig.LastStop().sourceLine);
        }


        TEST_METHOD (StepOverRunsThroughACall)
        {
            Rig  rig;

            Load (rig, kCall);

            Assert::AreEqual (kAfter, Step (rig, "P"));
        }


        //  Off the end of put, the step over stops at draw's next statement,
        //  not at the rest of line 30, which is not one.
        TEST_METHOD (StepOverOffTheEndOfAnInlinedCallStopsInItsCaller)
        {
            Rig  rig;

            Load (rig, kPutLast);

            Assert::AreEqual (kDrawNext, Step (rig, "P"));
            Assert::AreEqual (31,        rig.LastStop().sourceLine);
        }


        //  No JSR or RTS: the step out ends at a smaller inline depth.
        TEST_METHOD (StepOutLeavesTheInnermostInlinedCall)
        {
            Rig  rig;

            Load (rig, kPut);

            Assert::AreEqual (kDrawNext, Step (rig, "RTS"), L"the statement in draw after the call of put");
            Assert::AreEqual (31,        rig.LastStop().sourceLine);
        }


        TEST_METHOD (StepOutOfAnInlinedCallReturnsToItsFunction)
        {
            Rig  rig;

            Load (rig, kDrawNext);

            Assert::AreEqual (kCall, Step (rig, "RTS"), L"main's statement after draw");
        }


        //  A real function's step out goes by its return, as for assembly.
        TEST_METHOD (StepOutOfAFunctionReturnsToItsCaller)
        {
            Rig  rig;

            Load (rig, kCall);
            Assert::AreEqual ((Word) 0x0320, Step (rig, "T"), L"into sub");

            Assert::AreEqual (kAfter, Step (rig, "RTS"));
        }


        //  The return address is in the middle of the caller's line: the step
        //  out stops right after the return, on that line.
        TEST_METHOD (StepOutStopsRightAfterTheReturnOnTheCallersLine)
        {
            Rig  rig;

            Load (rig, kCall, true);
            Assert::AreEqual ((Word) 0x0320, Step (rig, "T"), L"into sub");

            Assert::AreEqual (kAfter, Step (rig, "RTS"), L"the instruction after the call");
            Assert::AreEqual (13,     rig.LastStop().sourceLine);
        }


        TEST_METHOD (StepIntoFromCodeWithNoLineRunsToALine)
        {
            Rig  rig;

            Load (rig, kNoLine);

            Assert::AreEqual (kStart, Step (rig, "T"));
            Assert::AreEqual (10,     rig.LastStop().sourceLine);
        }
    };
}
