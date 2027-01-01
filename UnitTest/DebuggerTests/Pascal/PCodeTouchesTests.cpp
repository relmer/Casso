#include "Pch.h"

#include "Debugger/Pascal/PCodeTouches.h"
#include "Debugger/Pascal/PascalView.h"
#include "DebuggerTests/Pascal/PascalSessionRig.h"


using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeTouchesTests
//
//  What a p-code instruction reads and writes, from the stack and the frames at a
//  stop.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PCodeTouchesTests)
    {
    public:

        static constexpr Word  kOuterMp = 0x7100;
        static constexpr Word  kBase    = 0x7200;

        static constexpr int   kCase     = 4;
        static constexpr int   kCaseJump = 10;     // the jump after XJP
        static constexpr int   kFirst    = 1;      // the statement of the first case
        static constexpr int   kSecond   = 2;

        //  A jump to a CASE for 3 and 4. A case's word is the distance back to its
        //  statement, so the statements are ahead of the table.
        static std::vector<Byte> MakeCases()
        {
            return { (Byte) PCodeOp::Nop, (Byte) PCodeOp::Nop, (Byte) PCodeOp::Nop, (Byte) PCodeOp::Nop,
                     (Byte) PCodeOp::Xjp, 0, 3, 0, 4, 0, (Byte) PCodeOp::Ujp, 4, 11, 0, 12, 0, (Byte) PCodeOp::Rnp, 0 };
        }

        //  The touches of one instruction at the start of a procedure, with words on
        //  the stack, the last one pushed last. `>` is ahead of what is written.
        static std::string GetText (std::vector<Byte> code, const std::vector<Word> & pushed, std::optional<int> * outDepth = nullptr)
        {
            BuiltSegment      segment = PascalSessionRig::MakeLoops();
            std::string       text;



            code.insert (code.end(), { (Byte) PCodeOp::Nop, (Byte) PCodeOp::Nop, (Byte) PCodeOp::Nop, (Byte) PCodeOp::Rnp, 0 });
            segment.procedures[1].code           = code;
            segment.procedures[1].parameterBytes = 4;

            PascalSessionRig  rig (segment);

            rig.builder.PutFrame   ({ .mp = PascalSessionRig::kMp, .staticLink = kOuterMp, .dynamicLink = kOuterMp });
            rig.builder.Run        (rig.seg, 2, 0, PascalSessionRig::kMp);
            rig.builder.PokeSystem (PascalImageBuilder::GetRow (PascalVersion::Apple2_13).info.base, kBase);

            for (Word value : pushed)
            {
                rig.builder.Push (value);
            }

            std::shared_ptr<const PascalView>    view   = rig.session.GetPascalView();
            std::optional<PCodeTouches::Result>  result = PCodeTouches::Find (*view, 0, [&rig] (Word address, Word & outValue)
            {
                return rig.session.GetPascal().GetMachine().GetMemory().TryPeekDataWord (address, outValue);
            });



            Assert::IsTrue (result.has_value());

            for (const PCodeTouches::Item & item : result->items)
            {
                text += text.empty() ? "" : " ";
                text += item.isWrite ? ">" : "";
                text += (item.kind == PCodeTouches::Item::Kind::Stack)  ? std::format ("s{}", item.number)
                      : (item.kind == PCodeTouches::Item::Kind::Local)  ? std::format ("l{}", item.number)
                      : (item.kind == PCodeTouches::Item::Kind::Global) ? std::format ("g{}", item.number)
                      :                                                   std::format ("{:04X}{}", item.address, item.isByte ? "b" : "");
            }

            if (outDepth != nullptr)
            {
                *outDepth = result->depth;
            }

            return text;
        }

        TEST_METHOD (A_load_or_a_store_has_its_word)
        {
            Assert::AreEqual (std::string ("l3"),     GetText ({ (Byte) PCodeOp::Sldl + 2 }, {}));
            Assert::AreEqual (std::string ("l20"),    GetText ({ (Byte) PCodeOp::Ldl, 20 }, {}));
            Assert::AreEqual (std::string (">l5 s0"), GetText ({ (Byte) PCodeOp::Stl, 5 }, { 9 }));
            Assert::AreEqual (std::string ("g2"),     GetText ({ (Byte) PCodeOp::Sldo + 1 }, {}));
            Assert::AreEqual (std::string (">g4 s0"), GetText ({ (Byte) PCodeOp::Sro, 4 }, { 9 }));

            //  Word 2 of the procedure around this one is 14 bytes into its frame.
            Assert::AreEqual (std::string ("710E"),     GetText ({ (Byte) PCodeOp::Lod, 1, 2 }, {}));
            Assert::AreEqual (std::string (">710E s0"), GetText ({ (Byte) PCodeOp::Str, 1, 2 }, { 9 }));
        }

        TEST_METHOD (Memory_is_at_the_address_on_the_stack)
        {
            Assert::AreEqual (std::string ("6004 s0"),             GetText ({ (Byte) PCodeOp::Sind + 2 }, { 0x6000 }));
            Assert::AreEqual (std::string ("6012 s0"),             GetText ({ (Byte) PCodeOp::Ind, 9 }, { 0x6000 }));
            Assert::AreEqual (std::string (">6000 s0 s1"),         GetText ({ (Byte) PCodeOp::Sto }, { 0x6000, 9 }));
            Assert::AreEqual (std::string (">6000 s0 s1 s2"),      GetText ({ (Byte) PCodeOp::Stm, 2 }, { 0x6000, 1, 2 }));
            Assert::AreEqual (std::string ("6005b s0 s1"),         GetText ({ (Byte) PCodeOp::Ldb }, { 0x6000, 5 }));
            Assert::AreEqual (std::string (">6005b s0 s1 s2"),     GetText ({ (Byte) PCodeOp::Stb }, { 0x6000, 5, 65 }));
            Assert::AreEqual (std::string ("6000 s0 s1 s2"),       GetText ({ (Byte) PCodeOp::Ldp }, { 0x6000, 3, 0 }));
            Assert::AreEqual (std::string (">6000 s0 s1 s2 s3"),   GetText ({ (Byte) PCodeOp::Stp }, { 0x6000, 3, 0, 1 }));
            Assert::AreEqual (std::string (">6000 6100 s0 s1"),    GetText ({ (Byte) PCodeOp::Mov, 4 }, { 0x6000, 0x6100 }));
        }

        //  A set is as many words as the count over them.
        TEST_METHOD (An_operation_has_the_words_it_takes)
        {
            std::optional<int>  depth;



            Assert::AreEqual (std::string ("s0 s1"), GetText ({ (Byte) PCodeOp::Adi }, { 1, 2, 3 }, &depth));
            Assert::AreEqual (2, depth.value_or (-1));
            Assert::AreEqual (std::string ("s0 s1 s2 s3 s4"), GetText ({ (Byte) PCodeOp::Uni }, { 7, 1, 1, 5, 6, 2 }, &depth));
            Assert::IsFalse  (depth.has_value(), L"the set that the union makes");
            Assert::AreEqual (std::string ("s0 s1 s2 s3"), GetText ({ (Byte) PCodeOp::Inn }, { 9, 3, 5, 6, 2 }, &depth));
            Assert::AreEqual (2, depth.value_or (-1));
            Assert::AreEqual (std::string(), GetText ({ 12 }, { 1 }, &depth));
            Assert::AreEqual (2, depth.value_or (-1));
        }

        TEST_METHOD (A_call_has_its_parameters)
        {
            Assert::AreEqual (std::string ("s0 s1"), GetText ({ (Byte) PCodeOp::Clp, 2 }, { 1, 2, 3 }));
        }

        //  The cases, and the jump that a value with no case goes on to.
        TEST_METHOD (A_case_jump_goes_to_each_case)
        {
            BuiltSegment                         segment = PascalSessionRig::MakeLoops();
            std::optional<PCodeTouches::Result>  result;



            segment.procedures[1].code = MakeCases();

            PascalSessionRig  rig (segment);

            rig.builder.Run  (rig.seg, 2, kCase, PascalSessionRig::kMp);
            rig.builder.Push (4);

            std::shared_ptr<const PascalView>  view = rig.session.GetPascalView();

            result = PCodeTouches::Find (*view, 0, [&rig] (Word address, Word & outValue)
            {
                return rig.session.GetPascal().GetMachine().GetMemory().TryPeekDataWord (address, outValue);
            });

            Assert::IsTrue (result.has_value());

            for (int offset : { kFirst, kSecond, kCaseJump })
            {
                Assert::IsTrue (std::ranges::contains (result->next, offset), std::to_wstring (offset).c_str());
            }
        }
    };
}
