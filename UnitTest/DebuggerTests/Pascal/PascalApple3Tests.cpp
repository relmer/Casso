#include "Pch.h"

#include "Debugger/Pascal/PascalDeclarationParser.h"
#include "Debugger/Pascal/PascalFrameWalker.h"
#include "Debugger/Pascal/PascalReplyText.h"
#include "Debugger/Pascal/PascalSegmentTable.h"
#include "Debugger/Pascal/PascalValueText.h"
#include "DebuggerTests/Pascal/PascalPaneRig.h"
#include "DebuggerTests/Pascal/PascalRig.h"
#include "DebuggerTests/Pascal/PascalVariableRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalApple3Tests
//
//  The extended memory of the Apple ///, whose layout on a 256K machine has the
//  frames, the program, and a unit in different banks.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalApple3Tests)
    {
    public:

        static constexpr Byte  kUnitExtension = 0x86;
        static constexpr int   kUnit          = 9;

        //  An address in the second bank of a pair is in the first bank of the next.
        TEST_METHOD (An_extended_address_is_in_one_of_two_banks)
        {
            Assert::AreEqual (std::string ("$1234"),       PascalAddress::Format (PascalAddress::Make (0,    0x1234)));
            Assert::AreEqual (std::string ("BANK3:$3234"), PascalAddress::Format (PascalAddress::Make (0x83, 0x1234)));
            Assert::AreEqual (std::string ("BANK4:$3234"), PascalAddress::Format (PascalAddress::Make (0x83, 0x9234)));
            Assert::AreEqual (PascalAddress::GetPlace (PascalAddress::Make (0x83, 0x9234)), PascalAddress::GetPlace (PascalAddress::Make (0x84, 0x1234)));
            Assert::AreEqual (PascalAddress::GetPlace (PascalAddress::Make (0x83, 0x9234)), PascalAddress::GetPlace (DebugAddress::MakeBank (4, 0x3234)));
            Assert::AreNotEqual (PascalAddress::GetPlace (PascalAddress::Make (0x80, 0x1234)), PascalAddress::GetPlace (DebugAddress::MakeSystem (0x1234)));
        }

        //  Two segments with the same address, with other extension bytes.
        TEST_METHOD (A_caller_in_a_unit_in_other_banks_is_read_from_there)
        {
            const PascalInterpreterTable::Row  & row = PascalImageBuilder::GetRow (PascalVersion::Apple3_12);
            MockDebugTarget                      target;
            PascalTargetMemory                   memory  (target);
            PascalMachine                        machine (memory);
            PascalImageBuilder                   builder (target, row.info);
            BuiltSegment                         unit    = PascalRig::MakeSegment (6);
            BuiltFrame                           inner;
            BuiltFrame                           outer;
            std::vector<PascalFrame>             frames;
            std::vector<PascalLoadedSegment>     segments;
            Word                                 seg     = 0;



            unit.number = kUnit;
            builder.SetExtensions  (PascalVariableRig::kDataExtension, kUnitExtension, PascalVariableRig::kBanks + 1);
            builder.PutInterpreter (row);

            seg               = builder.LoadSegment (unit, PascalRig::kCode);
            inner.mp          = PascalRig::kMp;
            inner.dynamicLink = PascalRig::kMp + 0x100;
            inner.staticLink  = inner.dynamicLink;
            inner.seg         = seg;
            inner.jtab        = builder.GetJtab (seg, 1);
            inner.ipc         = (Word) (builder.GetEnter (seg, 1) + 3);
            inner.words       = { 11, 22 };
            outer.mp          = inner.dynamicLink;
            outer.dynamicLink = outer.mp;
            builder.PutFrame (inner);
            builder.PutFrame (outer);

            builder.SetExtensions (PascalVariableRig::kDataExtension, PascalVariableRig::kCodeExtension, PascalVariableRig::kBanks + 1);
            Assert::AreEqual (seg, builder.LoadSegment (PascalRig::MakeSegment (5), PascalRig::kCode));
            builder.Run (seg, 2, 2, PascalRig::kMp);

            Assert::IsTrue (machine.Update (false));
            PascalFrameWalker::Walk (machine, frames);
            PascalSegmentTable::Read (machine, segments);

            Assert::AreEqual ((size_t) 2, frames.size());
            Assert::AreEqual (1,     frames[0].location.segment);
            Assert::AreEqual (kUnit, frames[1].location.segment);
            Assert::AreEqual (3,     frames[1].location.offset);
            Assert::AreEqual ((size_t) 2, segments.size());
            Assert::AreNotEqual (segments[0].last, segments[1].last);
            Assert::AreNotEqual (segments[0].code.hash, segments[1].code.hash);
        }

        //  SOS, and a segment's 6502 code, run with another bank at the address of
        //  the interpreter's fetch.
        TEST_METHOD (The_address_of_the_fetch_in_another_bank_is_not_a_fetch)
        {
            PascalRig  rig (PascalImageBuilder::GetRow (PascalVersion::Apple3_11));



            Assert::IsTrue  (rig.machine.IsAtFetch());
            rig.target.mappedBank = (Byte) 0;
            Assert::IsFalse (rig.machine.IsAtFetch());
        }

        TEST_METHOD (The_segments_have_their_banks_in_the_reply)
        {
            PascalVariableRig  rig (5, PascalImageBuilder::GetRow (PascalVersion::Apple3_12));
            std::string        text = rig.GetText (rig.RunOk ("PASCAL SEGMENTS"));



            Assert::AreNotEqual (std::string::npos, text.find ("BANK4:$2000-$"), TextEncoding::NarrowToWide (text).c_str());
        }

        TEST_METHOD (A_variable_is_set_in_its_bank)
        {
            PascalVariableRig  rig (5, PascalImageBuilder::GetRow (PascalVersion::Apple3_12));
            constexpr Word     kDepth = PascalVariableRig::kInner + 20;



            rig.RunOk ("PASCAL SET DEPTH := 77");
            Assert::AreEqual ((Word) 77, rig.PeekWord (kDepth));
            Assert::AreEqual ((Byte) 77, rig.target.banks[4][kDepth]);
        }

        //  A heap below the Apple II's text screen, and a file's size.
        TEST_METHOD (The_heap_starts_below_the_address_it_has_on_the_Apple_II)
        {
            Assert::IsTrue (PascalImageBuilder::GetRow (PascalVersion::Apple3_10).info.GetHeapFirst() < PascalImageBuilder::GetRow (PascalVersion::Apple2_13).info.GetHeapFirst());
        }

        TEST_METHOD (A_listing_with_files_of_the_Apple_III_has_its_variables_in_place)
        {
            using Rig = PascalListingRig;

            for (int text : { 301, 551 })
            {
                std::shared_ptr<const PascalDeclarations>  declarations;
                std::string                                rows = Rig::MakeRow (1, 1, 1, {}, 1,        "PROGRAM FILES;")   +
                                                                  Rig::MakeRow (2, 1, 1, {}, 3,        "VAR NOTES : TEXT;") +
                                                                  Rig::MakeRow (3, 1, 1, {}, 3 + text, "    LAST : INTEGER;") +
                                                                  Rig::MakeRow (4, 1, 1, 0,  0,        "BEGIN")            +
                                                                  Rig::MakeRow (5, 1, 1, 0,  0,        "END.");
                PascalListing                              listing;
                std::string                                error;



                Assert::AreEqual (S_OK, PascalListingReader::Read (rows, listing, error));
                declarations = std::make_shared<const PascalDeclarations> (PascalDeclarationParser::Parse (listing));

                Assert::AreEqual ((size_t) 0, declarations->problems.size());
                Assert::AreEqual (text,     declarations->types.Get (PascalTypes::kText).size);
                Assert::AreEqual (3 + text, declarations->scopes[0].variables.back().offset);
            }
        }

        //  EOLN and EOF are the low bits of the second word, and the fourth has
        //  whether the file is open.
        TEST_METHOD (The_state_of_a_file_is_in_the_words_of_the_Apple_III)
        {
            PascalTypes         types;
            std::vector<Word>   value (551, 0);



            types.SetApple3();
            Assert::AreEqual (std::string ("closed"), PascalValueText::Format (types, PascalTypes::kText, value));
            value[3] = 1;
            Assert::AreEqual (std::string ("open"),   PascalValueText::Format (types, PascalTypes::kText, value));

            Assert::IsTrue (types.GetFileEoln() == PascalPart { PascalTypes::kBoolean, 1, 0, 1 });
            Assert::IsTrue (types.GetFileEof()  == PascalPart { PascalTypes::kBoolean, 1, 1, 1 });
        }
    };
}
