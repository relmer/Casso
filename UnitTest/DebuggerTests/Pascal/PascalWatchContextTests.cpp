#include "Pch.h"

#include "Debugger/Pascal/PascalFrameWalker.h"
#include "Debugger/Pascal/PascalWatchContext.h"
#include "DebuggerTests/Pascal/PascalRig.h"
#include "DebuggerTests/Pascal/PascalVariableRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchContextTests
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalWatchContextTests)
    {
    public:

        TEST_METHOD (A_frame_has_its_parameter_and_local_words_in_every_build)
        {
            for (const PascalInterpreterTable::Row & row : PascalInterpreterTable::GetRows())
            {
                PascalRig                     rig (row);
                std::vector<PascalFrame>      frames;
                std::vector<PascalFrameWord>  words;

                PascalFrameWalker::Walk (rig.machine, frames);
                Assert::AreEqual ((size_t) 1, frames.size());

                frames[0].location.parameters = 2;
                frames[0].location.data       = 2;
                PascalWatchContext::GetWords (rig.machine, frames[0], words);

                Assert::AreEqual ((size_t) 2, words.size());
                Assert::AreEqual (1, words[0].number);
                Assert::AreEqual ((Word) 11, words[0].value);
                Assert::IsTrue   (words[0].isParameter);
                Assert::AreEqual (2, words[1].number);
                Assert::AreEqual ((Word) 22, words[1].value);
                Assert::IsFalse  (words[1].isParameter);
                Assert::AreEqual ((Word) (words[0].address + 2), words[1].address);
            }
        }

        TEST_METHOD (A_procedure_with_no_words_has_none)
        {
            PascalRig                     rig (PascalImageBuilder::GetRow (PascalVersion::Apple2_13));
            std::vector<PascalFrame>      frames;
            std::vector<PascalFrameWord>  words;



            PascalFrameWalker::Walk (rig.machine, frames);
            Assert::AreEqual ((size_t) 1, frames.size());
            frames[0].location.data = 0;
            PascalWatchContext::GetWords (rig.machine, frames[0], words);
            Assert::IsTrue (words.empty());
        }





        using Rows = std::vector<CWatchRow>;

        static Rows GetRows (PascalVariableRig & rig, size_t frame, const char * variable = nullptr)
        {
            std::shared_ptr<const PascalView>        view    = rig.session.GetPascalView();
            std::shared_ptr<const PascalSourceList>  sources = rig.session.GetPascalSources();
            PascalWatchContext                       context (*view, frame, *sources, rig.target);
            PascalWatchRows                          rows (context);



            return (variable != nullptr) ? rows.GetVariableRows (variable) : rows.GetFrameRows();
        }

        static const CWatchRow & Find (const Rows & rows, const char * path)
        {
            auto  found = std::ranges::find (rows, path, &CWatchRow::path);



            Assert::IsTrue (found != rows.end(), TextEncoding::NarrowToWide (path).c_str());
            return *found;
        }

        static void CheckValue (const Rows & rows, const char * path, const char * value)
        {
            Assert::AreEqual (std::string (value), Find (rows, path).value, TextEncoding::NarrowToWide (path).c_str());
        }

        TEST_METHOD (Each_call_of_a_recursive_procedure_has_its_values)
        {
            for (const PascalInterpreterTable::Row * row : PascalVariableRig::GetLayouts())
            {
                PascalVariableRig  rig (5, *row);
                Rows               inner  = GetRows (rig, 0);
                Rows               caller = GetRows (rig, 1);
                Rows               outer  = GetRows (rig, 2);



                Assert::AreEqual ((size_t) 3, inner.size());
                CheckValue (inner,  "N",     "11");
                CheckValue (inner,  "TAG",   "'IN'");
                CheckValue (inner,  "DEPTH", "1");
                CheckValue (caller, "N",     "12");
                CheckValue (caller, "TAG",   "'OUT'");
                CheckValue (caller, "DEPTH", "2");
                CheckValue (outer,  "TOTAL", "7");
                CheckValue (outer,  "X",     "1.50000");
                Assert::AreEqual (std::string ("WORD3"), Find (inner, "TAG").typeName);
            }
        }

        //  X is OUTER's, not the program's.
        TEST_METHOD (A_variable_is_the_one_in_scope)
        {
            PascalVariableRig  rig;



            CheckValue (GetRows (rig, 0, "X"),     "X",     "1.50000");
            CheckValue (GetRows (rig, 3, "X"),     "X",     "0");
            CheckValue (GetRows (rig, 0, "TOTAL"), "TOTAL", "7");
            CheckValue (GetRows (rig, 0, "COUNT"), "COUNT", "7");
            Assert::IsTrue (GetRows (rig, 0, "NOWHERE")[0].isError);
            Assert::IsTrue (GetRows (rig, 3, "DEPTH")[0].isError);
        }

        TEST_METHOD (A_VAR_parameter_is_the_variable_of_the_caller)
        {
            PascalVariableRig                          rig;
            Rows                                       rows    = GetRows (rig, 2, "TOTAL");
            std::vector<std::pair<CByteTarget, Byte>>  writes;
            std::string                                error;
            bool                                       isMade  = PascalWatchRows::TryMakeEdit (rows[0], "300", writes, error);



            Assert::IsTrue   (isMade, TextEncoding::NarrowToWide (error).c_str());
            Assert::AreEqual ((size_t) 2, writes.size());
            Assert::AreEqual ((Word) (PascalVariableRig::kBase + 16), writes[0].first.address);
            Assert::AreEqual ((Byte) 0x2C, writes[0].second);
            Assert::AreEqual ((Byte) 0x01, writes[1].second);
        }

        //  Before the copy, the string is where the caller has it, and can't be
        //  changed there.
        TEST_METHOD (A_structured_parameter_is_read_before_and_after_its_copy)
        {
            for (int offset : { 0, 2, 3 })
            {
                PascalVariableRig                          rig (offset);
                Rows                                       rows   = GetRows (rig, 0, "TAG");
                std::vector<std::pair<CByteTarget, Byte>>  writes;
                std::string                                error;



                rig.builder.PokeData (PascalVariableRig::kTitle, 0x4801);
                CheckValue (GetRows (rig, 0, "TAG"), "TAG", "'H'");
                Assert::IsFalse (PascalWatchRows::TryMakeEdit (rows[0], "'A'", writes, error));
                Assert::IsFalse (error.empty());
            }

            PascalVariableRig  rig;



            rig.builder.PokeData (PascalVariableRig::kTitle, 0x4801);
            CheckValue (GetRows (rig, 0, "TAG"), "TAG", "'IN'");
        }

        TEST_METHOD (A_record_a_set_and_a_pointer_have_rows_under_them)
        {
            PascalVariableRig  rig;
            Rows               flags = GetRows (rig, 3, "FLAGS");
            Rows               tints = GetRows (rig, 3, "TINTS");
            Rows               head  = GetRows (rig, 3, "HEAD");



            CheckValue (flags, "FLAGS",   "(A: 6, B: 5, C: TRUE)");
            CheckValue (flags, "FLAGS.A", "6");
            CheckValue (flags, "FLAGS.B", "5");
            CheckValue (flags, "FLAGS.C", "TRUE");
            CheckValue (tints, "TINTS",             "[RED, BLUE]");
            CheckValue (tints, "GREEN IN TINTS",    "FALSE");
            CheckValue (tints, "BLUE IN TINTS",     "TRUE");
            CheckValue (head,  "HEAD",              "^$0C00");
            CheckValue (head,  "HEAD^.VALUE",       "-5");
            CheckValue (head,  "HEAD^.NEXT",        "NIL");
            Assert::AreEqual (1, Find (head, "HEAD^.VALUE").depth);
            Assert::IsTrue   (Find (head, "HEAD^.NEXT^").isError);
        }

        TEST_METHOD (A_pointer_that_is_NIL_or_outside_the_heap_has_the_reason)
        {
            PascalVariableRig  rig;



            CheckValue (GetRows (rig, 3, "NONE"), "NONE^", "The pointer is NIL.");
            rig.builder.PokeData (PascalVariableRig::kNode + 2, PascalVariableRig::kNp - 2);
            CheckValue (GetRows (rig, 3, "HEAD"), "HEAD^.NEXT^", "$0CFE is outside the heap.");
            rig.builder.PokeData (PascalVariableRig::kNode + 2, 0x0100);
            CheckValue (GetRows (rig, 3, "HEAD"), "HEAD^.NEXT^", "$0100 is outside the heap.");
        }

        TEST_METHOD (A_long_array_lists_its_first_elements)
        {
            PascalVariableRig  rig;
            Rows               list = GetRows (rig, 3, "LIST");



            Assert::AreEqual ((size_t) 66, list.size());
            CheckValue (list, "LIST[1]",  "10");
            CheckValue (list, "LIST[64]", "640");
            Assert::AreEqual (std::string ("[65..100]"), list.back().name);
            Assert::IsTrue   (list.back().value.starts_with ("36 more elements."));
        }

        TEST_METHOD (An_edit_of_a_packed_field_writes_its_bits)
        {
            PascalVariableRig                          rig;
            Rows                                       flags  = GetRows (rig, 3, "FLAGS");
            Rows                                       tints  = GetRows (rig, 3, "TINTS");
            std::vector<std::pair<CByteTarget, Byte>>  writes;
            std::string                                error;



            Assert::IsTrue   (PascalWatchRows::TryMakeEdit (Find (flags, "FLAGS.A"), "1", writes, error));
            Assert::AreEqual ((size_t) 1, writes.size());
            Assert::AreEqual ((Byte) 0x4D, writes[0].second);
            Assert::IsTrue   (PascalWatchRows::TryMakeEdit (Find (tints, "GREEN IN TINTS"), "TRUE", writes, error));
            Assert::AreEqual ((Byte) 0x07, writes[0].second);
            Assert::IsFalse  (PascalWatchRows::TryMakeEdit (Find (flags, "FLAGS.A"), "8", writes, error));
            Assert::IsTrue   (writes.empty());
            Assert::IsFalse  (PascalWatchRows::IsValueEditable (Find (flags, "FLAGS")));
            Assert::IsTrue   (PascalWatchRows::IsValueEditable (Find (flags, "FLAGS.C")));
        }

        TEST_METHOD (With_no_listing_there_are_no_variables)
        {
            PascalVariableRig  rig (5, PascalImageBuilder::GetRow (PascalVersion::Apple2_13), false);



            Assert::IsTrue (GetRows (rig, 0).empty());
            Assert::IsTrue (GetRows (rig, 0, "N")[0].isError);
        }
    };
}
