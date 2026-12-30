#include "Pch.h"
#include "Debugger/Pascal/PascalListingCheck.h"
#include "Debugger/Pascal/PCodeDialect.h"
#include "DebuggerTests/Pascal/PCodeText.h"
#include "DebuggerTests/Pascal/PascalListingRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingCheckTests
//
//  A listing compared with code it is of, and with code it is not of.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalListingCheckTests)
    {
    public:

        using Rig = PascalListingRig;

        static bool TryMatch (const std::string & text, const BuiltSegment & segment, std::string & outReason)
        {
            PascalCodeImage               image   = Rig::MakeImage (segment);
            const PascalCodeSegment     * code    = image.FindSegment (1);
            PascalListingCheck::Segments  segments;



            return PascalListingCheck::TryMatch (Rig::Read (text), std::span (&code, 1), segments, outReason);
        }

        TEST_METHOD (The_listing_of_the_code_matches)
        {
            std::string  reason;



            Assert::IsTrue (TryMatch (Rig::MakeLoops(), Rig::MakeSegment(), reason), TextEncoding::NarrowToWide (reason).c_str());
        }

        TEST_METHOD (A_procedure_of_another_length_does_not_match)
        {
            BuiltSegment  segment = Rig::MakeSegment();
            std::string   reason;



            segment.procedures[1].code.insert (segment.procedures[1].code.begin(), { 0xD7, 0xD7 });

            Assert::IsFalse  (TryMatch (Rig::MakeLoops(), segment, reason));
            Assert::IsTrue   (reason.contains ("procedure 2"), TextEncoding::NarrowToWide (reason).c_str());
            Assert::IsTrue   (reason.contains ("18"),          TextEncoding::NarrowToWide (reason).c_str());
        }

        TEST_METHOD (A_line_at_an_operand_does_not_match)
        {
            BuiltSegment  segment = Rig::MakeSegment();
            std::string   text    = Rig::MakeLoops();
            std::string   reason;



            //  The store is two bytes, from offset 3.
            text.replace (text.find (Rig::MakeRow (6, 1, 2, 0, 5, "END;")), Rig::MakeRow (6, 1, 2, 0, 5, "END;").size(), Rig::MakeRow (6, 1, 2, 0, 4, "END;"));

            Assert::IsFalse (TryMatch (text, segment, reason));
            Assert::IsTrue  (reason.contains ("line 6"), TextEncoding::NarrowToWide (reason).c_str());
        }

        TEST_METHOD (Code_with_more_data_than_the_listing_declares_words_for_is_checked)
        {
            std::string  text = Rig::MakeLoops();
            std::string  row  = Rig::MakeRow (4, 1, 2, 0, 0, "BEGIN");
            std::string  reason;



            //  The listing's next variable is at word 90, past the data the code
            //  has.
            text.insert (text.find (row), Rig::MakeRow (3, 1, 2, {}, 90, "VAR A : ARRAY [1..89] OF INTEGER; B : INTEGER;"));

            Assert::IsFalse (TryMatch (text, Rig::MakeSegment(), reason));
            Assert::IsFalse (reason.empty());
        }

        //  A program with a call, and what its listing's lines have. The code of
        //  `W := PI` is counted from the line after it, as the compiler does for a
        //  statement with no semicolon.
        static BuiltSegment MakeUses()
        {
            BuiltSegment  segment;



            segment.name       = "USES";
            segment.procedures = { PCodeText::Make ("SLDC 5; SRO 5; SLDO 5; CGP 2; CGP 3; RBP 0", 0, 0, 6),
                                   PCodeText::Make ("SLDL 1; SRO 4; RNP 0", 1, 1, 0),
                                   PCodeText::Make ("SLDO 4; SRO 3; RNP 0", 1, 0, 0) };
            return segment;
        }

        static std::string MakeUsesListing (const std::vector<std::string> & lines)
        {
            return Rig::MakeRow (1,  1, 1, {}, 1,  "PROGRAM USES;")                    +
                   Rig::MakeRow (2,  1, 1, {}, 3,  "CONST FIVE = 5;")                  +
                   Rig::MakeRow (3,  1, 1, {}, 3,  "VAR C, B, A : INTEGER;")           +
                   Rig::MakeRow (4,  1, 2, {}, 1,  "PROCEDURE PUT (N : INTEGER);")     +
                   Rig::MakeRow (5,  1, 2, 0,  0,  "BEGIN")                            +
                   Rig::MakeRow (6,  1, 2, 1,  0,  lines[0])                           +
                   Rig::MakeRow (7,  1, 2, 0,  3,  "END;")                             +
                   Rig::MakeRow (8,  1, 3, {}, 1,  "PROCEDURE NEXT;")                  +
                   Rig::MakeRow (9,  1, 3, 0,  0,  "BEGIN")                            +
                   Rig::MakeRow (10, 1, 3, 1,  0,  lines[1])                           +
                   Rig::MakeRow (11, 1, 3, 0,  3,  "END;")                             +
                   Rig::MakeRow (12, 1, 1, 0,  0,  "BEGIN")                            +
                   Rig::MakeRow (13, 1, 1, 1,  0,  lines[2])                           +
                   Rig::MakeRow (14, 1, 1, 1,  3,  lines[3])                           +
                   Rig::MakeRow (15, 1, 1, 1,  6,  lines[4])                           +
                   Rig::MakeRow (16, 1, 1, 0,  8,  "END.");
        }

        TEST_METHOD (A_line_that_uses_something_else_does_not_match)
        {
            const std::vector<std::string>  lines = { "  B := N;", "  A := B;", "  C := 5;", "  PUT (C);", "  NEXT;" };
            std::string                     reason;



            Assert::IsTrue (TryMatch (MakeUsesListing (lines), MakeUses(), reason), TextEncoding::NarrowToWide (reason).c_str());

            for (const auto & [at, line, expected] : { std::tuple (0, "  B := 7;",   "line 6 has 7, which is not in its p-code"),
                                                       std::tuple (0, "  C := N;",   "line 6 has C, which is not in its p-code"),
                                                       std::tuple (1, "  B := A;",   "line 10 has an assignment to B, which is not in its p-code"),
                                                       std::tuple (1, "  A := C;",   "line 10 has C, which is not in its p-code"),
                                                       std::tuple (2, "  C := 6;",   "line 13 has 6, which is not in its p-code"),
                                                       std::tuple (3, "  NEXT;",     "line 14 has NEXT, which is not in its p-code"),
                                                       std::tuple (3, "  PUT (A);",  "line 14 has A, which is not in its p-code"),
                                                       std::tuple (4, "  PUT;",      "line 15 has PUT, which is not in its p-code"),
                                                       std::tuple (4, "  EXIT (NEXT);", "the p-code of line 15 has NEXT, which is not in the line") })
            {
                std::vector<std::string>  changed = lines;



                changed[(size_t) at] = line;
                Assert::IsFalse  (TryMatch (MakeUsesListing (changed), MakeUses(), reason), TextEncoding::NarrowToWide (line).c_str());
                Assert::AreEqual (std::string (expected), reason);
            }
        }

        TEST_METHOD (A_line_can_be_written_another_way)
        {
            std::string  reason;



            for (const auto & [at, line] : { std::tuple (2, "  C := FIVE;"), std::tuple (2, "  c:=5; (* FIVE, NOT 6 *)"), std::tuple (3, "  put (C);") })
            {
                std::vector<std::string>  lines = { "  B := N;", "  A := B;", "  C := 5;", "  PUT (C);", "  NEXT;" };



                lines[(size_t) at] = line;
                Assert::IsTrue (TryMatch (MakeUsesListing (lines), MakeUses(), reason), TextEncoding::NarrowToWide (reason).c_str());
            }
        }

        //  The compiler counts the last of the code of a statement with no
        //  semicolon after it from the next line.
        TEST_METHOD (The_end_of_a_statement_can_be_in_the_next_lines_code)
        {
            std::vector<std::string>  lines = { "  B := N;", "  A := B;", "  C := 5;", "  PUT (C);", "  NEXT;" };
            std::string               text;
            std::string               reason;



            text = MakeUsesListing (lines);
            text.replace (text.find (Rig::MakeRow (7, 1, 2, 0, 3, "END;")), Rig::MakeRow (7, 1, 2, 0, 3, "END;").size(), Rig::MakeRow (7, 1, 2, 0, 1, "END;"));
            text.replace (text.find ("  B := N;"), 9, "  B := N");
            Assert::IsTrue (TryMatch (text, MakeUses(), reason), TextEncoding::NarrowToWide (reason).c_str());

            text.replace (text.find ("  B := N"), 8, "  C := N");
            Assert::IsFalse (TryMatch (text, MakeUses(), reason));
            Assert::IsTrue  (reason.contains ("line 6"), TextEncoding::NarrowToWide (reason).c_str());
        }

        //  A jump into an instruction is made by a patch, so what the code uses
        //  isn't known.
        TEST_METHOD (Altered_code_is_checked_by_its_lengths_and_lines_alone)
        {
            std::vector<std::string>  lines   = { "  B := N;", "  A := B;", "  C := 6;", "  PUT (C);", "  NEXT;" };
            BuiltSegment              segment = MakeUses();
            std::string               reason;



            Assert::IsFalse (TryMatch (MakeUsesListing (lines), segment, reason));

            //  In place of SLDC 5 and SRO 5.
            segment.procedures[0].code[0] = (Byte) PCodeOp::Nop;
            segment.procedures[0].code[1] = (Byte) PCodeOp::Ujp;
            segment.procedures[0].code[2] = 2;
            Assert::IsTrue (TryMatch (MakeUsesListing (lines), segment, reason), TextEncoding::NarrowToWide (reason).c_str());
        }

        TEST_METHOD (The_program_is_found_by_its_identifier)
        {
            BuiltSegment               segment = Rig::MakeSegment();
            PascalCodeImage            same    = Rig::MakeImage (segment);
            const PascalCodeSegment  * code    = same.FindSegment (1);



            Assert::IsTrue (PascalListingCheck::IsSameProgram (Rig::Read (Rig::MakeLoops()), std::span (&code, 1)));

            segment.name = "OTHER";
            same         = Rig::MakeImage (segment);
            code         = same.FindSegment (1);

            Assert::IsFalse (PascalListingCheck::IsSameProgram (Rig::Read (Rig::MakeLoops()), std::span (&code, 1)));
        }

        TEST_METHOD (A_listing_dated_before_its_code_is_older)
        {
            constexpr auto  makeDate = [] (int year, int month, int day) { return (Word) ((year << 9) | (day << 4) | month); };



            Assert::IsTrue  (PascalListingCheck::IsOlder (makeDate (82, 5, 3),   makeDate (82, 5, 4)));
            Assert::IsTrue  (PascalListingCheck::IsOlder (makeDate (82, 4, 30),  makeDate (82, 5, 1)));
            Assert::IsTrue  (PascalListingCheck::IsOlder (makeDate (81, 12, 31), makeDate (82, 1, 1)));
            Assert::IsFalse (PascalListingCheck::IsOlder (makeDate (82, 5, 4),   makeDate (82, 5, 4)));
            Assert::IsFalse (PascalListingCheck::IsOlder (makeDate (82, 5, 5),   makeDate (82, 5, 4)));
            Assert::IsFalse (PascalListingCheck::IsOlder (0,                     makeDate (82, 5, 4)));
        }
    };
}
