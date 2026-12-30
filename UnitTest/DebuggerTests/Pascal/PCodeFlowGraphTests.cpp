#include "Pch.h"

#include "Debugger/Pascal/PCodeFlowGraph.h"
#include "DebuggerTests/Pascal/PascalDecompileRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeFlowGraphTests
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PCodeFlowGraphTests)
    {
    public:

        using Rig = PascalDecompileRig;

        static PCodeFlowGraph Build (const std::string & code)
        {
            std::vector<PCodeLine>  lines = Rig::GetLines (PCodeText::Make (code));
            PCodeFlowGraph          graph;



            graph.Build (lines, Rig::FindReturn (lines));
            return graph;
        }

        static void CheckBlocks (const std::string & code, const std::vector<std::pair<int, std::vector<int>>> & expected)
        {
            PCodeFlowGraph  graph = Build (code);



            Assert::IsTrue   (graph.GetProblem() == PCodeFlowGraph::Problem::None);
            Assert::AreEqual (expected.size(), graph.GetBlocks().size());

            for (size_t i = 0; i < expected.size(); i++)
            {
                std::vector<int>  next = graph.GetBlocks()[i].next;

                std::ranges::sort (next);
                Assert::AreEqual (expected[i].first, graph.GetBlocks()[i].first);
                Assert::IsTrue   (expected[i].second == next, std::format (L"block {}", i).c_str());
            }
        }

        TEST_METHOD (Code_with_no_jump_is_one_block)
        {
            CheckBlocks ("SLDC 1; SRO 3; RBP 0", { { 0, {} } });
        }

        TEST_METHOD (A_jump_forward_ends_a_block_and_starts_two)
        {
            CheckBlocks ("SLDO 3; FJP DONE; SLDC 1; SRO 4; DONE: RBP 0", { { 0, { 3, 6 } }, { 3, { 6 } }, { 6, {} } });
        }

        TEST_METHOD (A_jump_back_goes_through_the_jump_table)
        {
            CheckBlocks ("LOOP: SLDO 3; FJP DONE; SLDC 0; SRO 3; UJP LOOP; DONE: RBP 0", { { 0, { 3, 8 } }, { 3, { 0 } }, { 8, {} } });
        }

        TEST_METHOD (A_case_table_has_an_edge_for_each_arm_and_its_jump)
        {
            PCodeFlowGraph  graph = Build ("SLDO 3; UJP TABLE; ONE: SLDC 1; SRO 4; UJP DONE; TWO: SLDC 2; SRO 4; UJP DONE; TABLE: XJP 1,2; UJP DONE; DW ONE; DW TWO; DONE: RBP 0");
            bool            isFound = false;



            Assert::IsTrue (graph.GetProblem() == PCodeFlowGraph::Problem::None);

            for (const PCodeBlock & block : graph.GetBlocks())
            {
                isFound = isFound || (std::ranges::contains (block.next, 3) && std::ranges::contains (block.next, 8));
            }

            Assert::IsTrue (isFound);
            Assert::IsTrue (graph.IsTarget (3));
            Assert::IsTrue (graph.IsTarget (8));
        }

        TEST_METHOD (A_jump_into_an_instruction_is_a_problem)
        {
            BuiltProcedure          procedure = PCodeText::Make ("SLDO 3; FJP DONE; LDCI 500; SRO 4; DONE: RBP 0");
            std::vector<PCodeLine>  lines;
            PCodeFlowGraph          graph;



            procedure.code[2] = 1;
            lines             = Rig::GetLines (procedure);
            graph.Build (lines, Rig::FindReturn (lines));

            Assert::IsTrue   (graph.GetProblem() == PCodeFlowGraph::Problem::JumpInside);
            Assert::AreEqual (1, graph.GetProblemOffset());
        }

        TEST_METHOD (A_jump_out_of_the_procedure_is_a_problem)
        {
            BuiltProcedure          procedure = PCodeText::Make ("SLDO 3; FJP DONE; DONE: RBP 0");
            std::vector<PCodeLine>  lines;
            PCodeFlowGraph          graph;



            procedure.code[2] = 100;
            lines             = Rig::GetLines (procedure);
            graph.Build (lines, Rig::FindReturn (lines));

            Assert::IsTrue (graph.GetProblem() == PCodeFlowGraph::Problem::JumpOutside);
        }

        TEST_METHOD (An_undefined_opcode_and_a_missing_return_are_problems)
        {
            PCodeFlowGraph          graph;
            std::vector<PCodeLine>  lines = Rig::GetLines (PCodeText::Make ("SLDC 1; DB 210; SRO 3; RBP 0"));



            graph.Build (lines, Rig::FindReturn (lines));
            Assert::IsTrue (graph.GetProblem() == PCodeFlowGraph::Problem::Undefined);

            lines = Rig::GetLines (PCodeText::Make ("SLDC 1; SRO 3; RBP 0"));
            graph.Build (lines, nullptr);
            Assert::IsTrue (graph.GetProblem() == PCodeFlowGraph::Problem::NoReturn);
        }
    };
}
