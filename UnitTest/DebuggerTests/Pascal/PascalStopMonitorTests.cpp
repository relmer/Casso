#include "Pch.h"

#include "Debugger/BreakpointTable.h"
#include "Debugger/Pascal/PascalStopMonitor.h"
#include "DebuggerTests/MockExpressionContext.h"
#include "DebuggerTests/Pascal/PascalRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStopMonitorTests
//
//  The machine is at the fetch of the instruction at offset 2 of procedure 2,
//  and each test moves the p-machine and polls as a run would.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalStopMonitorTests)
    {
    public:

        struct MonitorRig : PascalRig
        {
            static constexpr Word  kCallerMp = 0x7100;
            static constexpr Word  kCalleeMp = 0x6F00;

            int                    nextId  = 0;
            BreakpointTable        table   { nextId };
            PascalStopMonitor      monitor { table, memory };
            MockExpressionContext  context;

            explicit MonitorRig (const PascalInterpreterTable::Row & interpreter) : PascalRig (interpreter)
            {
            }

            PascalBreakSpec GetSpec (int procedure, int offset)
            {
                PascalBreakSpec  spec;



                spec.hasPosition          = true;
                spec.position.segment     = 1;
                spec.position.procedure   = procedure;
                spec.position.offset      = offset;
                spec.position.segmentHash = monitor.GetHash (builder.GetCode (seg));

                return spec;
            }

            bool PollAt (int procedure, int offset, Word mp)
            {
                builder.Run (seg, procedure, offset, mp);
                return monitor.Poll (row.info.fetch, context);
            }
        };

        static bool HasMarkedPage (PascalStopMonitor & monitor)
        {
            DebugHookFilter::Table  pages = {};



            monitor.MarkPages (pages);
            return std::ranges::contains (pages, true);
        }

        static const PascalInterpreterTable::Row & GetRow()
        {
            return PascalImageBuilder::GetRow (PascalVersion::Apple2_13);
        }

        TEST_METHOD (A_breakpoint_stops_at_its_instruction_only_in_every_build)
        {
            for (const PascalInterpreterTable::Row & row : PascalInterpreterTable::GetRows())
            {
                MonitorRig  rig (row);
                int         id = 0;

                Assert::IsTrue  (rig.monitor.GetMachine().Update (false));
                id = rig.table.AddPascal (rig.GetSpec (2, 3));

                Assert::IsFalse  (rig.PollAt (2, 2, PascalRig::kMp));
                Assert::IsFalse  (rig.PollAt (1, 3, PascalRig::kMp), L"another procedure");
                Assert::IsFalse  (rig.monitor.Poll ((Word) (row.info.fetch + 1), rig.context), L"no fetch");
                Assert::IsFalse  (rig.monitor.HasStop());
                Assert::IsTrue   (rig.PollAt (2, 3, PascalRig::kMp));
                Assert::IsTrue   (rig.monitor.HasStop());
                Assert::IsTrue   (rig.monitor.GetStop().reason == StopReason::Breakpoint);
                Assert::AreEqual (id, rig.monitor.GetStop().breakpointId.value_or (-1));
            }
        }

        static bool PollError (MonitorRig & rig, int number, int offset)
        {
            Word  error  = rig.row.info.error;
            bool  isStop = false;



            rig.builder.Run (rig.seg, 2, offset, PascalRig::kMp);
            rig.builder.PokeSystem (error, rig.row.info.GetErrorOpcode());
            rig.context.registers["A"] = (Word) number;
            rig.target.registers.pc    = error;
            isStop                     = rig.monitor.Poll (error, rig.context);
            rig.target.registers.pc    = rig.row.info.fetch;
            return isStop;
        }

        TEST_METHOD (An_execution_error_stops_in_every_build)
        {
            for (const PascalInterpreterTable::Row & row : PascalInterpreterTable::GetRows())
            {
                MonitorRig       rig (row);
                PascalBreakSpec  spec;
                PascalLocation   location;
                int              id = 0;



                spec.kind = PascalBreakSpec::Kind::Error;
                Assert::IsTrue  (rig.monitor.GetMachine().Update (false));
                Assert::IsFalse (PollError (rig, 6, 3), L"with no breakpoint");

                id = rig.table.AddPascal (spec);
                Assert::IsFalse  (rig.PollAt (2, 3, PascalRig::kMp), L"no error");
                Assert::IsTrue   (PollError (rig, 6, 3));
                Assert::AreEqual (id, rig.monitor.GetStop().breakpointId.value_or (-1));
                Assert::AreEqual (6,  rig.monitor.GetStop().error.value_or (-1));
                Assert::IsTrue   (rig.monitor.GetMachine().TryGetLocation (location));
                Assert::AreEqual (2, location.procedure);
                Assert::AreEqual (3, location.offset);

                Assert::IsTrue   (rig.table.TrySetEnabled (id, false));
                Assert::IsFalse  (PollError (rig, 6, 3), L"it is off");
            }
        }

        TEST_METHOD (An_execution_error_breakpoint_can_be_for_one_number)
        {
            MonitorRig       rig (GetRow());
            PascalBreakSpec  spec;



            spec.kind  = PascalBreakSpec::Kind::Error;
            spec.error = 1;
            Assert::IsTrue  (rig.monitor.GetMachine().Update (false));
            rig.table.AddPascal (spec);
            Assert::IsFalse (PollError (rig, 6, 3));
            Assert::IsTrue  (PollError (rig, 1, 3));
        }

        TEST_METHOD (Another_program_with_the_same_numbers_does_not_stop)
        {
            MonitorRig       rig (GetRow());
            PascalBreakSpec  spec;



            Assert::IsTrue (rig.monitor.GetMachine().Update (false));
            spec = rig.GetSpec (2, 3);
            rig.table.AddPascal (spec);

            rig.builder.LoadSegment (PascalRig::MakeSegment (6), PascalRig::kCode);
            rig.monitor.Rebase();
            Assert::IsFalse (rig.PollAt (2, 3, PascalRig::kMp));

            spec.position.segmentHash.clear();
            rig.table.AddPascal (spec);
            Assert::IsTrue (rig.PollAt (2, 3, PascalRig::kMp), L"with no hash, any segment with the number");
        }

        TEST_METHOD (A_segment_load_reads_the_code_again)
        {
            constexpr int  kLoaded = 7;

            MonitorRig      rig (GetRow());
            BuiltProcedure  caller;
            BuiltSegment    segment;
            Word            seg     = 0;



            caller.code        = { (Byte) PCodeOp::Cxp, kLoaded, 1, (Byte) PCodeOp::Rnp, 0 };
            segment.number     = 2;
            segment.procedures = { caller };
            seg                = rig.builder.LoadSegment (segment, 0x5000);

            Assert::IsTrue (rig.monitor.GetMachine().Update (false));
            rig.table.AddPascal (rig.GetSpec (2, 3));
            rig.builder.LoadSegment (PascalRig::MakeSegment (6), PascalRig::kCode);
            rig.builder.SetCount (kLoaded, 0);

            rig.builder.Run (seg, 1, 0, PascalRig::kMp);
            Assert::IsFalse (rig.monitor.Poll (rig.row.info.fetch, rig.context));
            Assert::IsFalse (rig.PollAt (2, 3, PascalRig::kMp), L"the segment there now is another one");
        }

        TEST_METHOD (A_segment_that_loads_calls_back_once_at_the_next_instruction)
        {
            constexpr int    kUnit   = 7;
            MonitorRig       rig (GetRow());
            BuiltSegment     segment = PascalRig::MakeSegment (9);
            PascalBreakSpec  spec    = rig.GetSpec (1, 0);
            int              calls   = 0;



            spec.position.segmentHash = "of no segment";
            rig.table.AddPascal (spec);
            rig.monitor.SetOnLoad ([&calls] { calls++; });

            segment.number             = 1;
            segment.procedures[1].code = { (Byte) PCodeOp::Cxp, kUnit, 1, 0xD7, (Byte) PCodeOp::Rnp, 0 };
            rig.seg = rig.builder.LoadSegment (segment, 0x4000);
            rig.builder.SetCount (kUnit, 0);
            rig.builder.Run (rig.seg, 2, 0, PascalRig::kMp);
            Assert::IsFalse  (rig.monitor.Poll (rig.row.info.fetch, rig.context));
            Assert::AreEqual (0, calls, L"at the call");

            rig.builder.Run (rig.seg, 1, 0, PascalRig::kMp);

            for (int i = 0; i < 2; i++)
            {
                Assert::IsFalse  (rig.monitor.Poll (rig.row.info.fetch, rig.context));
                Assert::AreEqual (1, calls, L"in the segment");
            }
        }

        TEST_METHOD (A_breakpoint_stops_wherever_its_segment_loads)
        {
            constexpr Word   kFirst  = 0x4000;
            constexpr Word   kSecond = 0x4800;
            MonitorRig       rig (GetRow());
            BuiltSegment     segment = PascalRig::MakeSegment (9);
            PascalBreakSpec  spec;
            Word             seg     = 0;



            segment.number = 7;
            Assert::IsTrue (rig.monitor.GetMachine().Update (false));

            //  Set before the segment is in memory, by the hash of the file's code.
            spec                      = rig.GetSpec (2, 3);
            spec.position.segment     = 7;
            seg                       = rig.builder.LoadSegment (segment, kFirst);
            spec.position.segmentHash = rig.monitor.GetHash (rig.builder.GetCode (seg));
            rig.monitor.Rebase();
            rig.table.AddPascal (spec);

            for (Word first : { kFirst, kSecond })
            {
                seg = rig.builder.LoadSegment (segment, first);
                rig.builder.Run (seg, 2, 0, PascalRig::kMp);
                Assert::IsFalse (rig.monitor.Poll (rig.row.info.fetch, rig.context));
                rig.builder.Run (seg, 2, 3, PascalRig::kMp);
                Assert::IsTrue  (rig.monitor.Poll (rig.row.info.fetch, rig.context));
            }
        }

        TEST_METHOD (A_step_into_ends_at_the_next_instruction)
        {
            MonitorRig   rig (GetRow());
            std::string  error;



            Assert::IsTrue   (rig.monitor.TryBeginStep (PascalStepKind::Into, 1, false, error));
            Assert::IsTrue   (rig.PollAt (1, 0, MonitorRig::kCalleeMp));
            Assert::IsTrue   (rig.monitor.GetStop().reason == StopReason::PascalStep);
            Assert::IsFalse  (rig.monitor.GetStop().breakpointId.has_value());

            rig.monitor.ClearStop();
            rig.monitor.EndStep();
            Assert::IsTrue   (rig.monitor.TryBeginStep (PascalStepKind::Into, 3, false, error));
            Assert::IsFalse  (rig.PollAt (2, 3, PascalRig::kMp));
            Assert::IsFalse  (rig.PollAt (2, 5, PascalRig::kMp));
            Assert::IsTrue   (rig.PollAt (2, 0, PascalRig::kMp), L"the third instruction");
        }

        TEST_METHOD (A_step_over_passes_the_calls_and_ends_on_a_return)
        {
            MonitorRig   rig (GetRow());
            std::string  error;



            Assert::IsTrue  (rig.monitor.TryBeginStep (PascalStepKind::Over, 1, false, error));
            Assert::IsFalse (rig.PollAt (1, 0, MonitorRig::kCalleeMp));
            Assert::IsFalse (rig.PollAt (1, 1, MonitorRig::kCalleeMp));
            Assert::IsTrue  (rig.PollAt (2, 3, PascalRig::kMp));

            Assert::IsTrue  (rig.monitor.TryBeginStep (PascalStepKind::Over, 1, false, error));
            Assert::IsTrue  (rig.PollAt (1, 2, MonitorRig::kCallerMp), L"the step was a return");
        }

        TEST_METHOD (A_step_out_ends_in_the_caller)
        {
            MonitorRig   rig (GetRow());
            std::string  error;



            Assert::IsTrue  (rig.monitor.TryBeginStep (PascalStepKind::Out, 1, false, error));
            Assert::IsFalse (rig.PollAt (1, 0, MonitorRig::kCalleeMp));
            Assert::IsFalse (rig.PollAt (2, 5, PascalRig::kMp));
            Assert::IsTrue  (rig.PollAt (1, 2, MonitorRig::kCallerMp));
        }

        TEST_METHOD (A_breakpoint_stops_a_step_over)
        {
            MonitorRig   rig (GetRow());
            std::string  error;



            Assert::IsTrue (rig.monitor.TryBeginStep (PascalStepKind::Over, 1, false, error));
            rig.table.AddPascal (rig.GetSpec (1, 3));
            Assert::IsTrue (rig.PollAt (1, 3, MonitorRig::kCalleeMp));
            Assert::IsTrue (rig.monitor.GetStop().reason == StopReason::Breakpoint);
        }

        TEST_METHOD (No_page_is_marked_while_nothing_is_armed)
        {
            MonitorRig   rig (GetRow());
            std::string  error;
            int          id = 0;



            Assert::IsTrue  (rig.monitor.GetMachine().Update (false));
            Assert::IsFalse (HasMarkedPage (rig.monitor));

            id = rig.table.AddPascal (rig.GetSpec (2, 3));
            Assert::IsTrue  (HasMarkedPage (rig.monitor));
            Assert::IsTrue  (rig.table.TrySetEnabled (id, false));
            Assert::IsFalse (HasMarkedPage (rig.monitor));
            Assert::IsFalse (rig.PollAt (2, 3, PascalRig::kMp));

            Assert::IsTrue  (rig.monitor.TryBeginStep (PascalStepKind::Into, 1, false, error));
            Assert::IsTrue  (HasMarkedPage (rig.monitor));
            rig.monitor.EndStep();
            Assert::IsFalse (HasMarkedPage (rig.monitor));
        }

        TEST_METHOD (A_replay_ends_where_its_step_does_and_passes_the_breakpoints)
        {
            MonitorRig  rig (GetRow());



            Assert::IsTrue (rig.monitor.GetMachine().Update (false));
            rig.table.AddPascal (rig.GetSpec (1, 3));
            rig.monitor.SetReplay();
            Assert::IsTrue  (rig.PollAt (1, 3, MonitorRig::kCalleeMp));
            Assert::IsFalse (rig.monitor.HasStop());

            rig.monitor.SetReplayStep (PascalStepKind::Over, PascalRig::kMp, std::nullopt);
            Assert::IsFalse (rig.PollAt (1, 3, MonitorRig::kCalleeMp));
            Assert::IsTrue  (rig.PollAt (2, 2, PascalRig::kMp));
            Assert::IsTrue  (rig.PollAt (2, 3, PascalRig::kMp), L"every instruction in the frame");
        }

        //  Lines 5, for offsets 0 to 4, and 6 of procedure 2, and 9 and 10 of
        //  procedure 1.
        static std::shared_ptr<const PascalSourceList> MakeSources (MonitorRig & rig, bool hasMain)
        {
            std::shared_ptr<PascalSource>  source = std::make_shared<PascalSource>();
            std::string                    hash   = rig.monitor.GetHash (rig.seg);
            std::vector<PascalLineRange>   ranges = { { { hash, 1, 2, 0 }, 5, 5, true }, { { hash, 1, 2, 5 }, 7, 6, true } };



            if (hasMain)
            {
                ranges.push_back ({ { hash, 1, 1, 0 }, 5, 9,  true });
                ranges.push_back ({ { hash, 1, 1, 5 }, 7, 10, true });
            }

            source->id = 1;
            source->map.Set (std::move (ranges));
            return std::make_shared<PascalSourceList> (PascalSourceList { source });
        }

        TEST_METHOD (A_step_by_line_ends_at_the_start_of_another_line)
        {
            MonitorRig   rig (GetRow());
            std::string  error;



            Assert::IsTrue  (rig.monitor.GetMachine().Update (false));
            rig.monitor.SetSources (MakeSources (rig, true));

            Assert::IsTrue  (rig.monitor.TryBeginStep (PascalStepKind::Into, 1, true, error));
            Assert::IsFalse (rig.PollAt (2, 3, PascalRig::kMp),          L"the same line");
            Assert::IsFalse (rig.PollAt (2, 0, PascalRig::kMp),          L"the same line's start, as in a loop on one line");
            Assert::IsTrue  (rig.PollAt (2, 5, PascalRig::kMp),          L"the next line");
            rig.monitor.EndStep();

            rig.builder.Run (rig.seg, 2, 2, PascalRig::kMp);
            Assert::IsTrue  (rig.monitor.TryBeginStep (PascalStepKind::Into, 1, true, error));
            Assert::IsTrue  (rig.PollAt (2, 0, MonitorRig::kCalleeMp),   L"the same line in a recursive call");
            rig.monitor.EndStep();

            rig.builder.Run (rig.seg, 2, 2, PascalRig::kMp);
            Assert::IsTrue  (rig.monitor.TryBeginStep (PascalStepKind::Over, 1, true, error));
            Assert::IsFalse (rig.PollAt (2, 0, MonitorRig::kCalleeMp),   L"a call is run through");
            Assert::IsFalse (rig.PollAt (1, 3, MonitorRig::kCallerMp),   L"inside the caller's line");
            Assert::IsFalse (rig.PollAt (2, 0, PascalRig::kMp),          L"the caller's next call, in a frame where the first one was");
            Assert::IsTrue  (rig.PollAt (1, 5, MonitorRig::kCallerMp),   L"the caller's next line");
        }

        TEST_METHOD (A_step_out_by_line_ends_in_a_caller)
        {
            MonitorRig   rig (GetRow());
            std::string  error;



            Assert::IsTrue  (rig.monitor.GetMachine().Update (false));
            rig.monitor.SetSources (MakeSources (rig, true));

            Assert::IsTrue  (rig.monitor.TryBeginStep (PascalStepKind::Out, 1, true, error));
            Assert::IsFalse (rig.PollAt (2, 5, PascalRig::kMp));
            Assert::IsFalse (rig.PollAt (1, 2, MonitorRig::kCallerMp),   L"inside the line of the call");
            Assert::IsTrue  (rig.PollAt (1, 5, MonitorRig::kCallerMp));
        }

        TEST_METHOD (A_procedure_with_no_lines_is_run_through_and_stepped_by_p_code)
        {
            MonitorRig   rig (GetRow());
            std::string  error;



            Assert::IsTrue  (rig.monitor.GetMachine().Update (false));
            rig.monitor.SetSources (MakeSources (rig, false));

            Assert::IsTrue  (rig.monitor.TryBeginStep (PascalStepKind::Into, 1, true, error));
            Assert::IsFalse (rig.PollAt (1, 0, MonitorRig::kCalleeMp));
            Assert::IsTrue  (rig.PollAt (2, 5, PascalRig::kMp));
            rig.monitor.EndStep();

            rig.builder.Run (rig.seg, 1, 0, PascalRig::kMp);
            Assert::IsTrue  (rig.monitor.TryBeginStep (PascalStepKind::Into, 1, true, error));
            Assert::IsTrue  (rig.PollAt (1, 1, PascalRig::kMp),          L"the next p-code instruction");
        }

        TEST_METHOD (A_replay_by_line_ends_at_another_line_or_at_the_start_of_this_one)
        {
            MonitorRig  rig (GetRow());



            Assert::IsTrue  (rig.monitor.GetMachine().Update (false));
            rig.monitor.SetSources (MakeSources (rig, true));
            rig.monitor.SetReplay();

            rig.monitor.SetReplayStep (PascalStepKind::Over, PascalRig::kMp, PascalStepLine { 1, 6 });
            Assert::IsFalse (rig.PollAt (2, 5, PascalRig::kMp), L"the line the step began at");
            Assert::IsFalse (rig.PollAt (2, 3, PascalRig::kMp));
            Assert::IsTrue  (rig.PollAt (2, 0, PascalRig::kMp));

            rig.monitor.SetReplayStep (PascalStepKind::Over, PascalRig::kMp, PascalStepLine());
            Assert::IsTrue  (rig.PollAt (2, 5, PascalRig::kMp), L"a step from inside the line");
        }

        TEST_METHOD (A_step_with_no_interpreter_fails)
        {
            MockDebugTarget     target;
            PascalTargetMemory  memory (target);
            int                 nextId = 0;
            BreakpointTable     table (nextId);
            PascalStopMonitor   monitor (table, memory);
            std::string         error;



            Assert::IsFalse (monitor.TryBeginStep (PascalStepKind::Into, 1, false, error));
            Assert::IsFalse (error.empty());
            Assert::IsFalse (monitor.HasStep());
        }
    };
}
