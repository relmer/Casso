#include "Pch.h"

#include "Debugger/BreakpointTable.h"
#include "Debugger/Pascal/PascalSegmentTable.h"
#include "Debugger/Pascal/PascalStopMonitor.h"
#include "DebuggerTests/MockExpressionContext.h"
#include "DebuggerTests/Pascal/PascalRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalAssemblyTests
//
//  A program whose first procedure calls two assembly procedures, 2 and 3.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalAssemblyTests)
    {
    public:

        static constexpr Byte  kPla  = 0x68;
        static constexpr Byte  kRts  = 0x60;
        static constexpr Word  kMain = 0xB700;       // where a 128K system has the assembly procedures

        struct Rig : PascalRig
        {
            int                    nextId  = 0;
            BreakpointTable        table   { nextId };
            PascalStopMonitor      monitor { table, memory };
            MockExpressionContext  context;
            Word                   program = 0;

            explicit Rig (const PascalInterpreterTable::Row & interpreter) : PascalRig (interpreter)
            {
                BuiltSegment    segment;
                BuiltProcedure  caller;
                BuiltProcedure  assembly;



                caller.code         = { (Byte) PCodeOp::Clp, 2, (Byte) PCodeOp::Clp, 3, (Byte) PCodeOp::Rnp, 0 };
                assembly.code       = { kPla, kPla, kRts, kRts };
                assembly.isAssembly = true;
                segment.number      = 1;
                segment.procedures  = { caller, assembly, assembly };
                program             = builder.LoadSegment (segment, kCode);
                builder.Run (program, 1, 0, kMp);
                Assert::IsTrue (monitor.GetMachine().Update (false));
            }

            bool PollAt (Word pc)
            {
                target.registers.pc = pc;
                return monitor.Poll (pc, context);
            }
        };

        TEST_METHOD (A_step_into_stops_at_the_first_6502_instruction_in_every_build)
        {
            for (const PascalInterpreterTable::Row & row : PascalInterpreterTable::GetRows())
            {
                Rig          rig (row);
                Word         enter = rig.builder.GetEnter (rig.program, 2);
                std::string  error;



                //  With two steps, the first ends at the call and the other in it.
                Assert::IsTrue  (rig.monitor.TryBeginStep (PascalStepKind::Into, 2, false, error));
                Assert::IsFalse (rig.PollAt (rig.row.info.fetch));
                enter = rig.builder.MapCode (enter);
                Assert::IsFalse (rig.PollAt ((Word) (enter + 1)), L"inside the procedure");

                //  The interpreter's code is at the same address in another bank.
                rig.builder.MapInterpreter();
                Assert::AreEqual (!row.info.IsApple3(), rig.PollAt (enter));

                rig.builder.MapCode (rig.builder.GetEnter (rig.program, 2));
                Assert::AreEqual (row.info.IsApple3(), rig.PollAt (enter));
                Assert::IsTrue  (rig.monitor.GetStop().assembly.has_value());
                Assert::AreEqual (2, rig.monitor.GetStop().assembly->procedure);
            }
        }

        TEST_METHOD (A_step_over_and_a_breakpoint_pass_the_call)
        {
            Rig              rig (PascalImageBuilder::GetRow (PascalVersion::Apple2_13));
            Word             enter = rig.builder.GetEnter (rig.program, 2);
            std::string      error;
            PascalBreakSpec  spec;



            spec.hasPosition          = true;
            spec.position.segment     = 1;
            spec.position.procedure   = 1;
            spec.position.offset      = 4;
            rig.table.AddPascal (spec);

            Assert::IsTrue  (rig.monitor.TryBeginStep (PascalStepKind::Over, 2, false, error));
            Assert::IsFalse (rig.PollAt (rig.row.info.fetch));
            Assert::IsFalse (rig.PollAt (enter));
        }

        TEST_METHOD (The_6502_is_in_a_procedure_until_it_returns)
        {
            Rig   rig (PascalImageBuilder::GetRow (PascalVersion::Apple2_13));
            Word  enter = rig.builder.GetEnter (rig.program, 2);



            for (int offset = 0; offset < 4; offset++)
            {
                rig.target.registers.pc = (Word) (enter + offset);
                Assert::IsTrue (rig.monitor.IsInAssembly());
            }

            rig.target.registers.pc = rig.row.info.fetch;
            Assert::IsFalse (rig.monitor.IsInAssembly());

            //  An RTS to the interpreter ends the procedure, and one inside it doesn't.
            rig.target.registers.sp = 0xF0;
            rig.target.registers.pc = enter;
            Assert::IsFalse (rig.monitor.IsLeavingAssembly(), L"not a return");
            rig.target.registers.pc = (Word) (enter + 2);
            rig.builder.PokeData (0x01F1, (Word) (rig.row.info.fetch - 1));
            Assert::IsTrue  (rig.monitor.IsLeavingAssembly());
            rig.builder.PokeData (0x01F1, enter);
            Assert::IsFalse (rig.monitor.IsLeavingAssembly(), L"from a subroutine in it");
        }

        //  In 1.2 the code is in the segment too and in 1.3 it isn't, so the tables have
        //  other distances to the same place in main memory.
        TEST_METHOD (An_assembly_procedure_that_was_moved_is_found)
        {
            for (bool isTakenOut : { false, true })
            {
                Rig                  rig (PascalImageBuilder::GetRow (PascalVersion::Apple2_13, true));
                PascalLoadedSegment  segment;
                std::string          hash;
                Word                 to      = kMain;
                int                  removed = isTakenOut ? 4 : 0;



                Assert::IsTrue (PascalSegmentTable::TryRead (rig.monitor.GetMachine(), rig.program, segment));
                Assert::AreEqual ((size_t) 2, segment.assembly.size());
                hash = segment.code.hash;

                for (int procedure : { 2, 3 })
                {
                    Word  at   = (Word) (rig.builder.GetJtab (rig.program, procedure) - 2);
                    Word  back = (Word) (at - to);



                    rig.builder.PokeCode (at,              (Byte) back);
                    rig.builder.PokeCode ((Word) (at + 1), (Byte) (back >> 8));

                    //  The code, and its table as it was before the code after it was
                    //  taken out.
                    rig.builder.PokeData (to,              (Word) (kPla | (kPla << 8)));
                    rig.builder.PokeData ((Word) (to + 2), (Word) (kRts | (kRts << 8)));
                    rig.builder.PokeData ((Word) (to + 4), (Word) (back - ((procedure == 2) ? removed : 0)));
                    rig.builder.PokeData ((Word) (to + 6), 0);
                    to += 8;
                }

                Assert::IsTrue   (PascalSegmentTable::TryRead (rig.monitor.GetMachine(), rig.program, segment));
                Assert::AreEqual (hash, segment.code.hash, L"the hash is of the p-code");
                Assert::AreEqual ((size_t) 2, segment.assembly.size());
                Assert::IsTrue   (segment.code.procedures[1].isMoved);

                for (int i = 0; i < 2; i++)
                {
                    Assert::AreEqual (kMain + i * 8,     (int) segment.assembly[(size_t) i].first);
                    Assert::AreEqual (kMain + i * 8 + 4, (int) segment.assembly[(size_t) i].end);
                }

                Assert::IsTrue  (rig.monitor.IsInAssembly ((Word) (kMain + 1)));
                Assert::IsFalse (rig.monitor.IsInAssembly ((Word) (kMain + 4)));
            }
        }
    };
}
