#include "Pch.h"
#include "Debugger/Pascal/PascalListingCheck.h"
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
