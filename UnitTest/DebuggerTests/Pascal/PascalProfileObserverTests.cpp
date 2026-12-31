#include "Pch.h"

#include "Debugger/Pascal/PascalProfileObserver.h"
#include "Debugger/RoutineProfile.h"
#include "DebuggerTests/Pascal/PascalRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalProfileObserverTests
//
//  The cycles of each Pascal procedure, with the frames of a program that
//  calls, returns, and exits put in a machine's memory.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalProfileObserverTests)
    {
    public:

        static constexpr Word  kMain  = 0x7000;
        static constexpr Word  kInner = 0x6F00;
        static constexpr Word  kDeep  = 0x6E00;

        //  Procedure 1 calls 2 and then 4, which is assembly. Procedure 2 calls
        //  3, and so does 1.
        struct Rig : PascalRig
        {
            RoutineProfile         counts;
            PascalProfileObserver  observer { target, counts };
            Word                   program  = 0;
            uint64_t               cycle    = 0;

            explicit Rig (const PascalInterpreterTable::Row & interpreter = PascalImageBuilder::GetRow (PascalVersion::Apple2_13)) : PascalRig (interpreter)
            {
                BuiltSegment    segment;
                BuiltProcedure  outer;
                BuiltProcedure  assembly;



                outer.code          = { (Byte) PCodeOp::Clp, 2, (Byte) PCodeOp::Clp, 4, (Byte) PCodeOp::Rnp, 0 };
                assembly.code       = { 0x68, 0x68, 0x60, 0x60 };
                assembly.isAssembly = true;
                segment.number      = 1;
                segment.procedures  = { outer, PascalImageBuilder::MakeProcedure (1), PascalImageBuilder::MakeProcedure (1), assembly };
                program             = builder.LoadSegment (segment, kCode);

                PutFrame (kMain, kMain);
            }

            void PutFrame (Word mp, Word caller)
            {
                BuiltFrame  frame;



                frame.mp          = mp;
                frame.dynamicLink = caller;
                frame.seg         = program;
                frame.jtab        = builder.GetJtab  (program, 1);
                frame.ipc         = (Word) (builder.GetEnter (program, 1) + 2);
                builder.PutFrame (frame);
            }

            //  The fetch of an instruction, and the cycles until the next one.
            void Fetch (int procedure, int offset, Word mp, uint64_t cycles)
            {
                builder.MapInterpreter();
                builder.Run (program, procedure, offset, mp);
                Run (row.info.fetch, cycles);
            }

            void Run (Word pc, uint64_t cycles)
            {
                target.registers.pc = pc;
                observer.OnInstruction (pc);
                observer.Record (DebugAddress (pc), cycles, cycle, RoutineProfile::kCyclesPerFrame);
                cycle += cycles;
            }

            //  The node of a procedure under its caller's, 0 for the program's.
            const RoutineProfile::Node & Find (int procedure, int caller = 0) const
            {
                for (const RoutineProfile::Node & node : counts.GetNodes())
                {
                    if (GetProcedure (node) == procedure && node.parent >= 0 && GetProcedure (counts.GetNodes()[(size_t) node.parent]) == caller)
                    {
                        return node;
                    }
                }

                Assert::Fail (std::format (L"Procedure {} is not in the counts under {}.", procedure, caller).c_str());
                return counts.GetNodes()[0];
            }

            int GetProcedure (const RoutineProfile::Node & node) const
            {
                const std::shared_ptr<const PascalPosition>  & procedure = counts.GetRoutines()[node.routine].procedure;



                return (procedure != nullptr) ? procedure->procedure : 0;
            }
        };

        TEST_METHOD (Cycles_go_to_the_running_procedure_in_every_build)
        {
            for (const PascalInterpreterTable::Row & row : PascalInterpreterTable::GetRows())
            {
                Rig           rig (row);
                std::wstring  label = std::format (L"version {}", (int) row.info.version);



                rig.Fetch (1, 0, kMain, 10);
                rig.PutFrame (kInner, kMain);
                rig.Fetch (2, 0, kInner, 200);
                rig.Fetch (2, 2, kInner, 300);
                rig.Fetch (1, 2, kMain, 40);

                Assert::AreEqual ((uint64_t) 50,  rig.Find (1).self,     label.c_str());
                Assert::AreEqual ((uint64_t) 500, rig.Find (2, 1).self,  label.c_str());
                Assert::AreEqual ((uint64_t) 1,   rig.Find (2, 1).calls, label.c_str());
                Assert::AreEqual ((uint64_t) 0,   rig.counts.GetNodes()[0].self, label.c_str());
                Assert::IsFalse  (rig.counts.GetRoutines()[1].procedure->segmentHash.empty(), label.c_str());
            }
        }

        TEST_METHOD (A_procedure_with_two_callers_has_a_node_under_each)
        {
            Rig  rig;



            rig.Fetch (1, 0, kMain, 1);
            rig.PutFrame (kInner, kMain);
            rig.Fetch (2, 0, kInner, 1);
            rig.PutFrame (kDeep, kInner);
            rig.Fetch (3, 0, kDeep, 100);
            rig.Fetch (2, 2, kInner, 1);
            rig.Fetch (1, 2, kMain, 1);

            for (int call = 0; call < 2; call++)
            {
                rig.PutFrame (kInner, kMain);
                rig.Fetch (3, 0, kInner, 7);
                rig.Fetch (1, 4, kMain, 1);
            }

            Assert::AreEqual ((uint64_t) 100, rig.Find (3, 2).self);
            Assert::AreEqual ((uint64_t) 14,  rig.Find (3, 1).self);
            Assert::AreEqual ((uint64_t) 2,   rig.Find (3, 1).calls);
        }

        //  A recursive call has the same procedure in another frame.
        TEST_METHOD (A_procedure_that_calls_itself_is_under_itself)
        {
            Rig  rig;



            rig.Fetch (1, 0, kMain, 1);
            rig.PutFrame (kInner, kMain);
            rig.Fetch (2, 0, kInner, 5);
            rig.PutFrame (kDeep, kInner);
            rig.Fetch (2, 0, kDeep, 9);
            rig.Fetch (2, 2, kInner, 5);

            Assert::AreEqual ((uint64_t) 10, rig.Find (2, 1).self);
            Assert::AreEqual ((uint64_t) 9,  rig.Find (2, 2).self);
        }

        //  EXIT of an outer procedure returns from every one in between, and the
        //  frame at the same address after it is a new call.
        TEST_METHOD (An_EXIT_returns_from_the_procedures_in_between)
        {
            Rig  rig;



            rig.Fetch (1, 0, kMain, 1);
            rig.PutFrame (kInner, kMain);
            rig.Fetch (2, 0, kInner, 1);
            rig.PutFrame (kDeep, kInner);
            rig.Fetch (3, 0, kDeep, 1);
            rig.Fetch (1, 2, kMain, 30);
            rig.PutFrame (kInner, kMain);
            rig.Fetch (3, 0, kInner, 4);

            Assert::AreEqual ((uint64_t) 31, rig.Find (1).self);
            Assert::AreEqual ((uint64_t) 4,  rig.Find (3, 1).self);
        }

        TEST_METHOD (An_assembly_procedure_has_the_cycles_to_the_next_fetch)
        {
            for (PascalVersion version : { PascalVersion::Apple2_13, PascalVersion::Apple3_12 })
            {
                Rig   rig (PascalImageBuilder::GetRow (version));
                Word  enter = rig.builder.GetEnter (rig.program, 4);



                rig.Fetch (1, 2, kMain, 3);
                rig.Run ((Word) (rig.row.info.fetch + 2), 4);
                enter = rig.builder.MapCode (enter);
                rig.Run (enter, 50);
                rig.Run ((Word) (enter + 1), 50);
                rig.Fetch (1, 4, kMain, 5);

                Assert::AreEqual ((uint64_t) 12,  rig.Find (1).self);
                Assert::AreEqual ((uint64_t) 100, rig.Find (4, 1).self);
                Assert::AreEqual ((uint64_t) 1,   rig.Find (4, 1).calls);
            }
        }

        //  The calls made before the counts start are not counted.
        TEST_METHOD (The_active_procedures_are_there_when_the_counts_start)
        {
            Rig  rig;



            rig.PutFrame (kInner, kMain);
            rig.Fetch (2, 0, kInner, 8);

            Assert::AreEqual ((uint64_t) 8, rig.Find (2, 1).self);
            Assert::AreEqual ((uint64_t) 0, rig.Find (2, 1).calls);

            rig.counts.Reset();
            rig.observer.Restart();
            rig.Fetch (2, 2, kInner, 6);
            Assert::AreEqual ((uint64_t) 6, rig.Find (2, 1).self);
        }

        TEST_METHOD (With_no_interpreter_every_cycle_is_outside_a_procedure)
        {
            MockDebugTarget        target;
            RoutineProfile         counts;
            PascalProfileObserver  observer (target, counts);



            for (Word pc = 0x0300; pc < 0x0310; pc++)
            {
                observer.OnInstruction (pc);
                observer.Record (DebugAddress (pc), 2, 0, RoutineProfile::kCyclesPerFrame);
            }

            Assert::AreEqual ((size_t) 1,    counts.GetRoutines().size());
            Assert::AreEqual ((uint64_t) 32, counts.GetNodes()[0].self);
        }

        //  A program that starts after the counts do.
        TEST_METHOD (An_interpreter_is_found_at_its_first_fetch)
        {
            Rig  rig;



            rig.target.memory[(size_t) rig.row.info.loader] ^= 0xFF;
            rig.Run (0x0300, 11);
            Assert::AreEqual ((uint64_t) 11, rig.counts.GetNodes()[0].self);

            rig.target.memory[(size_t) rig.row.info.loader] ^= 0xFF;
            rig.Fetch (1, 0, kMain, 5);
            Assert::AreEqual ((uint64_t) 5, rig.Find (1).self);
        }

        TEST_METHOD (Merged_counts_join_a_procedure_by_its_segment_and_number)
        {
            Rig             rig;
            Rig             later;
            RoutineProfile  sum;



            rig.Fetch   (1, 0, kMain, 10);
            later.Fetch (1, 0, kMain, 20);
            sum.Merge (rig.counts);
            sum.Merge (later.counts);

            Assert::AreEqual ((size_t) 2,    sum.GetRoutines().size());
            Assert::AreEqual ((uint64_t) 30, sum.GetNodes()[1].self);
            Assert::AreEqual (1,             sum.GetRoutines()[1].procedure->procedure);
        }
    };
}
