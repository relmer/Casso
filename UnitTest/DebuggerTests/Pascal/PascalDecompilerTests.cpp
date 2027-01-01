#include "Pch.h"

#include "Cpu.h"
#include "DebuggerTests/Pascal/PascalDecompileRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDecompilerTests
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalDecompilerTests)
    {
    public:

        using Rig = PascalDecompileRig;

        static constexpr const char  * kGood = "SLDC 1; SRO 3; RNP 0";

        //  A program whose second procedure is changed and whose third is as built.
        static PascalDecompiledText DecompileWith (const BuiltProcedure & second)
        {
            return Rig::Decompile ({ PCodeText::Make ("CLP 2; CLP 3; RBP 0", 0, 2, 1), second, PCodeText::Make (kGood, 1, 0, 0) });
        }

        static void CheckFailure (const BuiltProcedure & second, const std::string & reason)
        {
            PascalDecompiledText         text  = DecompileWith (second);
            const DecompiledProcedure  * found = text.Find (1, 2);



            Assert::IsNotNull (found);
            Assert::AreEqual  (reason, found->failure);
            Rig::CheckHas (text, "(* Casso can't show this procedure as Pascal: " + reason + ".\n");
            Rig::CheckHas (text, "PROCEDURE PROC3;\nBEGIN\n  G3 := 1\nEND;\n");
        }

        TEST_METHOD (A_program_decompiles)
        {
            Assert::AreEqual (std::string ("PROGRAM TEST;\n"
                                           "VAR G3 : INTEGER;\n"
                                           "\n"
                                           "PROCEDURE PROC2;\n"
                                           "BEGIN\n"
                                           "  G3 := 1\n"
                                           "END;\n"
                                           "\n"
                                           "PROCEDURE PROC3;\n"
                                           "BEGIN\n"
                                           "  G3 := 1\n"
                                           "END;\n"
                                           "\n"
                                           "BEGIN\n"
                                           "  PROC2;\n"
                                           "  PROC3\n"
                                           "END.\n"
                                           "\n"),
                              Rig::Join (DecompileWith (PCodeText::Make (kGood, 1, 0, 0))));
        }

        TEST_METHOD (A_procedure_that_is_not_decompiled_has_its_reason_and_its_p_code)
        {
            BuiltProcedure  outside = PCodeText::Make ("SLDO 3; FJP DONE; DONE: RNP 0", 1, 0, 0);
            BuiltProcedure  inside  = PCodeText::Make ("SLDO 3; FJP DONE; LDCI 500; SRO 3; DONE: RNP 0", 1, 0, 0);



            outside.code[2] = 100;
            inside.code[2]  = 1;

            CheckFailure (outside,                                                     "its p-code is damaged or encrypted");
            CheckFailure (inside,                                                      "its p-code was changed after it was compiled");
            CheckFailure (PCodeText::Make ("DB 210; SLDC 1; SRO 3; RNP 0", 1, 0, 0),         "its p-code is damaged or encrypted");
            CheckFailure (PCodeText::Make ("SLDC 1; SLDC 1; SRO 3; RNP 0", 1, 0, 0),         "it has an instruction pattern Casso doesn't recognize");

            Rig::CheckHas (DecompileWith (inside), "LDCI");
        }

        TEST_METHOD (Another_compilers_program_has_a_reason_for_every_procedure)
        {
            PascalDecompiledText  text = Rig::Decompile ({ PCodeText::Make ("CLP 2; RBP 0", 0, 2, 2), PCodeText::Make (kGood, 1, 0, 0) }, "MAINSEGX");



            Assert::AreEqual ((size_t) 2, text.procedures.size());

            for (const DecompiledProcedure & procedure : text.procedures)
            {
                Assert::AreEqual (std::string ("it was built with another compiler"), procedure.failure);
            }
        }

        TEST_METHOD (An_assembly_procedure_is_6502_code)
        {
            Cpu                   cpu;
            BuiltSegment          segment;
            BuiltProcedure        assembly;
            PascalDecompiledText  text;



            assembly.isAssembly = true;
            assembly.code       = { 0xA9, 0x05, 0x60, 0x00 };
            segment.name        = "TEST";
            segment.procedures  = { PCodeText::Make ("CGP 2; RBP 0", 0, 2, 2), assembly };
            PascalDecompiler::Decompile (PascalListingRig::MakeImage (segment), cpu.GetInstructionSet(), text);

            Rig::CheckHas (text, "PROCEDURE PROC2;\nEXTERNAL;\n(*\n");
            Rig::CheckHas (text, "LDA");
            Rig::CheckHas (text, "RTS");
        }

        TEST_METHOD (The_most_procedures_a_segment_has_decompile_fast)
        {
            static constexpr int                   kProcedures = 149;
            std::vector<BuiltProcedure>            procedures  = { PCodeText::Make ("SLDC 1; CLP 2; RBP 0", 0, 2, 20) };
            std::chrono::steady_clock::time_point  start;
            std::chrono::duration<double>          seconds;
            PascalDecompiledText                   text;



            for (int i = 2; i <= kProcedures; i++)
            {
                procedures.push_back (PCodeText::Make (std::format ("SLDC 1; STL 2; SLDL 1; STL 3; LOOP: SLDL 2; SLDL 3; LEQI; FJP DONE; SLDO 3; SLDL 2; ADI; SRO 3; SLDL 2; SLDC 1; ADI; STL 2; UJP LOOP;"
                                                                    "DONE: SLDL 1; CGP {}; RNP 0", (i % kProcedures) + ((i == kProcedures) ? 2 : 1)), 1, 1, 2));
            }

            start   = std::chrono::steady_clock::now();
            text    = Rig::Decompile (std::move (procedures));
            seconds = std::chrono::steady_clock::now() - start;

            Assert::AreEqual ((size_t) kProcedures, text.procedures.size());
            Assert::IsTrue   (std::ranges::all_of (text.procedures, [] (const DecompiledProcedure & each) { return each.failure.empty(); }));
            Assert::IsTrue   (seconds.count() < 2.0, std::format (L"{:.3f} s", seconds.count()).c_str());
        }
    };
}
