#include "Pch.h"
#include "Debugger/Pascal/PascalCodeFiles.h"
#include "Debugger/Pascal/PascalListingLines.h"
#include "Debugger/Pascal/PascalSources.h"
#include "Debugger/Pascal/PCodeCalleeTable.h"
#include "Debugger/IDebugTarget.h"
#include "DebuggerTests/Pascal/PascalListingRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSourceMapTests
//
//  The code of a listing's lines, and the line of a place in the code.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalSourceMapTests)
    {
    public:

        using Rig = PascalListingRig;

        static PascalLineRange MakeRange (int procedure, int offset, int end, int line, bool isStart = true)
        {
            return { { "hash", 1, procedure, offset }, end, line, isStart };
        }

        static bool IsLoaded (PascalSources & sources, const std::string & path, const std::string & text, std::string & outError)
        {
            HRESULT  hr = sources.Load (path, text, outError);



            return SUCCEEDED (hr);
        }

        static PascalSourceMap MakeMap()
        {
            PascalSourceMap  map;



            //  Lines 10 to 14, with a FOR on line 11 whose increment follows
            //  its body, and a loop's jump back.
            map.Set ({ MakeRange (2, 30, 40, 14), MakeRange (2, 0, 3, 10), MakeRange (2, 3, 14, 11), MakeRange (2, 14, 25, 12),
                       MakeRange (2, 25, 30, 11), MakeRange (3, 0, 4, 20), MakeRange (3, 4, 6, 18, false) });
            return map;
        }

        TEST_METHOD (A_place_in_the_code_has_its_line)
        {
            PascalSourceMap  map = MakeMap();



            Assert::AreEqual (10, map.Find ({ "hash", 1, 2, 0 })->line);
            Assert::AreEqual (10, map.Find ({ "hash", 1, 2, 2 })->line);
            Assert::AreEqual (11, map.Find ({ "hash", 1, 2, 26 })->line);
            Assert::AreEqual (20, map.Find ({ "hash", 1, 3, 1 })->line);
            Assert::IsNull   (map.Find ({ "hash",  1, 2, 40 }));
            Assert::IsNull   (map.Find ({ "hash",  1, 4, 0 }));
            Assert::IsNull   (map.Find ({ "hash",  2, 2, 0 }));
            Assert::IsNull   (map.Find ({ "other", 1, 2, 0 }), L"the same place in another program");
        }

        TEST_METHOD (A_step_stops_only_where_a_line_starts)
        {
            PascalSourceMap  map = MakeMap();



            Assert::IsTrue  (map.IsLineStart ({ "hash", 1, 2, 14 }));
            Assert::IsTrue  (map.IsLineStart ({ "hash", 1, 2, 25 }), L"the increment is a stop on the FOR");
            Assert::IsFalse (map.IsLineStart ({ "hash", 1, 2, 15 }));
            Assert::IsFalse (map.IsLineStart ({ "hash", 1, 3, 4 }),  L"a jump back is not");
        }

        TEST_METHOD (A_line_with_no_code_is_the_next_that_has_some)
        {
            PascalSourceMap  map = MakeMap();



            Assert::AreEqual (10, map.FindLine (1)->line);
            Assert::AreEqual (3,  map.FindLine (11)->first.offset, L"the FOR's first code, not its increment");
            Assert::AreEqual (14, map.FindLine (13)->line);
            Assert::AreEqual (20, map.FindLine (15)->line);
            Assert::IsFalse  (map.FindLine (21).has_value());
            Assert::IsTrue   (map.HasCode (11));
            Assert::IsFalse  (map.HasCode (13));
            Assert::IsTrue   (map.HasProcedure ({ "hash", 1, 3, 0 }));
            Assert::IsFalse  (map.HasProcedure ({ "hash", 1, 5, 0 }));
        }

        //  SHORTRUN of the loops fixture, as Apple's compiler writes it.
        TEST_METHOD (Code_the_compiler_wrote_after_reading_the_next_line_is_the_statements)
        {
            static constexpr std::array<std::tuple<int, int, int>, 6>  kExpected = { { { 0, 3, 4 }, { 3, 14, 5 }, { 14, 25, 6 }, { 25, 32, 5 }, { 32, 41, 7 }, { 41, 46, 8 } } };
            BuiltSegment                                               segment   = Rig::MakeSegment();
            std::vector<PascalLineRange>                               ranges;
            PCodeCalleeTable                                           callees;
            PascalCodeImage                                            image;
            PascalListing                                              listing;



            segment.procedures[1].code           = { 0x00, 0xCC, 0x02, 0x01, 0xCC, 0x03, 0xD8, 0xCC, 0x04, 0xDA, 0xDB, 0xC8, 0xA1, 0x12, 0xD9, 0xDA, 0x03, 0x8F, 0x82, 0xDA, 0x02, 0x86, 0x95,
                                                     0xCC, 0x02, 0xDA, 0x01, 0x82, 0xCC, 0x03, 0xB9, 0xF6, 0xEB, 0xD9, 0xC7, 0xE8, 0x03, 0x8E, 0x82, 0xAB, 0x04, 0xAD, 0x00 };
            segment.procedures[1].lexLevel       = 1;
            segment.procedures[1].parameterBytes = 2;
            segment.procedures[1].dataBytes      = 6;

            //  The jump back is through the word before the attributes.
            segment.procedures[1].jumps          = { 9 };

            image   = Rig::MakeImage (segment);
            listing = Rig::Read (Rig::MakeRow (1,  1, 1, {}, 1,  "PROGRAM LOOPS;")                          +
                                 Rig::MakeRow (2,  1, 2, {}, 1,  "PROCEDURE SHORTRUN (TIMES : INTEGER);")   +
                                 Rig::MakeRow (3,  1, 2, 0,  0,  "BEGIN")                                   +
                                 Rig::MakeRow (4,  1, 2, 1,  0,  "  SUM := 0;")                             +
                                 Rig::MakeRow (5,  1, 2, 1,  3,  "  FOR K := 1 TO TIMES DO")                +
                                 Rig::MakeRow (6,  1, 2, 2,  14, "    SUM := SUM + K * 3 - K DIV 2;")       +
                                 Rig::MakeRow (7,  1, 2, 1,  32, "  TOTAL := TOTAL + SUM MOD 1000")         +
                                 Rig::MakeRow (8,  1, 2, 0,  34, "END;")                                    +
                                 Rig::MakeRow (9,  1, 1, 0,  0,  "BEGIN")                                   +
                                 Rig::MakeRow (10, 1, 1, 0,  0,  "END."));

            callees.AddSegment (*image.FindSegment (1));
            PascalListingLines::AddRanges (listing, 1, *image.FindSegment (1), callees, ranges);
            std::erase_if (ranges, [] (const PascalLineRange & range) { return range.first.procedure != 2; });

            Assert::AreEqual (kExpected.size(), ranges.size());

            for (size_t i = 0; i < ranges.size(); i++)
            {
                std::wstring  label = std::format (L"range {}", i);

                Assert::AreEqual (std::get<0> (kExpected[i]), ranges[i].first.offset, label.c_str());
                Assert::AreEqual (std::get<2> (kExpected[i]), ranges[i].line,         label.c_str());
                Assert::IsTrue   (ranges[i].isStart, label.c_str());
            }
        }

        //  A program and the unit it uses, each with a listing.
        TEST_METHOD (Two_listings_are_matched_with_one_code_file)
        {
            BuiltSegment                    unit     = Rig::MakeSegment();
            std::vector<BuiltSegment>       segments = { Rig::MakeSegment(), unit };
            DebugMountedDisk                disk;
            PascalCodeFiles                 files;
            PascalSources                   sources;
            std::string                     error;
            std::string                     unitText = Rig::MakeRow (1, 1, 1, {}, 1,  "UNIT FIGURES;")   +
                                                       Rig::MakeRow (2, 7, 1, {}, 1,  "INTERFACE")       +
                                                       Rig::MakeRow (3, 7, 1, {}, 1,  "PROCEDURE ADD;")  +
                                                       Rig::MakeRow (4, 7, 2, {}, 1,  "PROCEDURE ADD; VAR X : INTEGER;") +
                                                       Rig::MakeRow (5, 7, 2, 0,  0,  "BEGIN")           +
                                                       Rig::MakeRow (6, 7, 2, 1,  0,  "  X := X + 3;")   +
                                                       Rig::MakeRow (7, 7, 2, 0,  5,  "END;")            +
                                                       Rig::MakeRow (8, 7, 2, 0,  18, "")                +
                                                       Rig::MakeRow (9, 7, 1, 0,  0,  "END.");



            segments[1].number                = 7;
            segments[1].name                  = "FIGURES";
            segments[1].procedures[0].code    = { 0xC1, 0x00 };
            segments[1].procedures[1].code[1] = 0x03;
            disk.sectors                      = PascalImageBuilder::MakeDisk ("WORK");
            PascalImageBuilder::AddFile (disk.sectors, "PROG.CODE", PascalImageBuilder::MakeCodeFile (segments));
            files.SetDisks ({ disk });
            Assert::AreEqual ((size_t) 1, files.GetFiles().size());

            Assert::IsTrue (IsLoaded (sources, "C:\\Work\\prog.lst",    Rig::MakeLoops(), error));
            Assert::IsTrue (IsLoaded (sources, "C:\\Work\\figures.lst", unitText,         error));
            Assert::IsTrue (sources.HasUnmatched());
            Assert::IsTrue (sources.Match (files, {}));

            for (const PascalLoadedListing & listing : sources.GetListings())
            {
                Assert::IsTrue (listing.state == PascalLoadedListing::State::Matched, TextEncoding::NarrowToWide (listing.source->file + ": " + listing.reason).c_str());
            }

            for (const auto & [number, file, line] : { std::tuple (1, "prog.lst", 5), std::tuple (7, "figures.lst", 6) })
            {
                const PascalCodeSegment  * code  = files.GetFiles()[0].FindSegment (number);
                const PascalLineRange    * range = nullptr;
                const PascalSource       * found = PascalSources::Find (*sources.GetAll(), { code->hash, number, 2, 1 }, &range);

                Assert::IsNotNull (found);
                Assert::AreEqual  (std::string (file), found->file);
                Assert::AreEqual  (line, range->line);
                Assert::AreEqual  (std::string ("ADD"), found->FindProcedure ({ code->hash, number, 2, 0 }));
            }

            Assert::IsFalse (sources.Match (files, {}), L"nothing changed");
            Assert::AreEqual (std::string(), sources.GetNotice ({}));
        }

        TEST_METHOD (A_listing_loaded_again_takes_the_place_of_the_last)
        {
            PascalSources  sources;
            std::string    error;



            Assert::IsTrue   (IsLoaded (sources, "C:\\Work\\a.lst", Rig::MakeLoops(), error));
            Assert::IsTrue   (IsLoaded (sources, "C:\\Work\\b.lst", Rig::MakeLoops(), error));
            Assert::AreEqual ((size_t) 1, sources.GetAll()->size(), L"the same program");
            Assert::IsNotNull (PascalSources::FindFile (*sources.GetAll(), "B.LST").get());
            Assert::IsNotNull (PascalSources::FindFile (*sources.GetAll(), "c:\\work\\b.lst").get());
            Assert::IsNull    (PascalSources::FindFile (*sources.GetAll(), "a.lst").get());
            Assert::IsFalse  (IsLoaded (sources, "C:\\Work\\c.lst", "text", error));
            Assert::AreEqual ((size_t) 1, sources.GetAll()->size());

            sources.Unload ("C:\\Work\\b.lst");
            Assert::IsTrue   (sources.GetAll()->empty());
        }
    };
}
