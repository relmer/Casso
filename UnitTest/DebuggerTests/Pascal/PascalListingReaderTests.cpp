#include "Pch.h"
#include "DebuggerTests/Pascal/PascalListingRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingReaderTests
//
//  The compiler's listing read back to its lines.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalListingReaderTests)
    {
    public:

        using Rig = PascalListingRig;

        static bool IsRead (const std::string & text, std::string & outError)
        {
            PascalListing  listing;
            HRESULT        hr      = PascalListingReader::Read (text, listing, outError);



            return SUCCEEDED (hr);
        }

        TEST_METHOD (Each_line_has_its_columns)
        {
            PascalListing  listing = Rig::Read (Rig::MakeLoops());



            Assert::AreEqual ((size_t) 10, listing.lines.size());
            Assert::AreEqual (std::string ("LOOPS"), listing.identifier);
            Assert::IsFalse  (listing.isUnit);
            Assert::AreEqual (std::string ("ADD"),   listing.FindProcedure (1, 2));

            Assert::IsTrue (listing.lines[1] == PascalListingLine { 2, 1, 1, true,  0, 3, "VAR X : INTEGER;" });
            Assert::IsTrue (listing.lines[4] == PascalListingLine { 5, 1, 2, false, 1, 0, "  X := X + 2;" });
            Assert::IsTrue (listing.lines[6] == PascalListingLine { 7, 1, 2, false, 0, 18, "" });
        }

        TEST_METHOD (A_page_heading_and_blank_lines_are_skipped)
        {
            std::string  text = "\fPASCAL COMPILER II.1     PAGE   1\r\r" + Rig::MakeLoops();



            Assert::AreEqual ((size_t) 10, Rig::Read (text).lines.size());
            Assert::IsTrue   (PascalListingReader::IsListing (text));
        }

        TEST_METHOD (The_lines_of_an_included_file_are_in_the_order_they_were_read)
        {
            PascalListing  listing = Rig::Read (Rig::MakeRow (1, 1, 1, {}, 1, "PROGRAM P;")          +
                                                Rig::MakeRow (2, 1, 1, {}, 3, "(*$I DECLS.TEXT*)")   +
                                                Rig::MakeRow (2, 1, 1, {}, 3, "(*$I DECLS.TEXT*)")   +
                                                Rig::MakeRow (3, 1, 1, {}, 3, "VAR A : INTEGER;")    +
                                                Rig::MakeRow (4, 1, 1, 0,  0, "BEGIN")               +
                                                Rig::MakeRow (5, 1, 1, 0,  0, "END."));



            Assert::AreEqual ((size_t) 5, listing.lines.size());

            for (size_t i = 0; i < listing.lines.size(); i++)
            {
                Assert::AreEqual ((int) i + 1, listing.lines[i].number);
            }

            Assert::AreEqual (std::string ("VAR A : INTEGER;"), listing.lines[2].text);
        }

        TEST_METHOD (A_unit_has_the_segment_of_its_interface)
        {
            PascalListing  listing = Rig::Read (Rig::MakeRow (1, 1, 1, {}, 1, "UNIT FIGURES;")             +
                                                Rig::MakeRow (2, 7, 1, {}, 1, "INTERFACE")                 +
                                                Rig::MakeRow (3, 7, 1, {}, 1, "PROCEDURE DRAW;")           +
                                                Rig::MakeRow (4, 7, 1, {}, 1, "IMPLEMENTATION")            +
                                                Rig::MakeRow (5, 7, 2, {}, 1, "PROCEDURE DRAW;")           +
                                                Rig::MakeRow (6, 7, 2, 0,  0, "BEGIN")                     +
                                                Rig::MakeRow (7, 7, 2, 0,  0, "END;")                      +
                                                Rig::MakeRow (8, 7, 1, 0,  0, "END."));



            Assert::IsTrue   (listing.isUnit);
            Assert::AreEqual (std::string ("FIGURES"), listing.identifier);
            Assert::AreEqual (std::string ("DRAW"),    listing.FindProcedure (7, 2));
            Assert::IsTrue   (listing.segments.contains (7));
        }

        TEST_METHOD (A_listing_cut_short_is_an_error)
        {
            std::string  text  = Rig::MakeLoops();
            std::string  error;



            Assert::IsFalse  (IsRead (text.substr (0, text.size() / 2), error));
            Assert::AreEqual (std::string ("The listing stops before the end of the program."), error);
        }

        TEST_METHOD (Another_file_is_not_a_listing)
        {
            std::string  error;



            for (const char * text : { "", "PROGRAM LOOPS;\rBEGIN\rEND.\r", "     1   1    1:X     1 A\r", "1000 A9 00  LDA #$00\r" })
            {
                Assert::IsFalse  (IsRead (text, error), TextEncoding::NarrowToWide (text).c_str());
                Assert::AreEqual (std::string ("This file is not an Apple Pascal compiler listing."), error);
                Assert::IsFalse  (PascalListingReader::IsListing (text));
            }
        }
    };
}
