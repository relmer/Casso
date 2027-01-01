#include "Pch.h"

#include "Debugger/Pascal/PCodeEffect.h"
#include "Debugger/Pascal/PascalValueText.h"
#include "Debugger/Pascal/PascalView.h"
#include "DebuggerTests/Pascal/PascalSessionRig.h"


using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffectTests
//
//  The values a p-code instruction takes, and its result. The scenario tests
//  compare the same with Apple's interpreters.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PCodeEffectTests)
    {
    public:

        static constexpr Word  kMemory    = 0x6000;
        static constexpr Word  kOther     = 0x6100;
        static constexpr Word  kAbc       = 0x4103;     // a string's length and its first character
        static constexpr Word  kFirstWord = PascalSessionRig::kMp + 12;

        static std::string FormatValue (const PCodeEffect::Value & value)
        {
            std::string  text = (value.kind == PCodeEffect::Kind::Stack)  ? std::format ("s{}=", value.number)
                              : (value.kind == PCodeEffect::Kind::Local)  ? std::format ("l{}=", value.number)
                              : (value.kind == PCodeEffect::Kind::Global) ? std::format ("g{}=", value.number)
                              :                                             std::format ("{:04X}=", value.address);



            if (value.format == PCodeEffect::Format::Real)
            {
                return text + std::format ("{:g}", PascalValueText::GetReal (value.words));
            }

            if (value.format == PCodeEffect::Format::Boolean)
            {
                return text + (((value.words.front() & 1) != 0) ? "TRUE" : "FALSE");
            }

            if (value.format == PCodeEffect::Format::Set)
            {
                text += "set";
            }

            for (size_t i = 0; i < value.words.size(); i++)
            {
                text += (i == 0) ? "" : ",";
                text += (value.format == PCodeEffect::Format::Address) ? std::format ("${:04X}", value.words[i]) : std::to_string ((int16_t) value.words[i]);
            }

            return text;
        }

        //  The inputs, then the results or where it jumps; `?` for a result that
        //  isn't worked out. The last word is on top of the stack.
        static std::string GetText (std::vector<Byte> code, const std::vector<Word> & pushed)
        {
            BuiltSegment  segment = PascalSessionRig::MakeLoops();
            std::string   text;



            code.insert (code.end(), { (Byte) PCodeOp::Nop, (Byte) PCodeOp::Nop, (Byte) PCodeOp::Nop, (Byte) PCodeOp::Rnp, 0 });
            segment.procedures[1].code = code;

            PascalSessionRig  rig (segment);

            rig.builder.PutFrame ({ .mp = PascalSessionRig::kMp, .words = { 5, 6, (Word) -7 } });
            rig.builder.Run      (rig.seg, 2, 0, PascalSessionRig::kMp);
            rig.builder.PokeData (kMemory,     kAbc);
            rig.builder.PokeData (kMemory + 2, 0x4342);
            rig.builder.PokeData (kOther,      0x4402);
            rig.builder.PokeData (kOther + 2,  0x0045);

            for (Word value : pushed)
            {
                rig.builder.Push (value);
            }

            std::shared_ptr<const PascalView>   view   = rig.session.GetPascalView();
            std::optional<PCodeEffect::Result>  effect = PCodeEffect::Find (*view, [&rig] (Word address, Word & outValue)
            {
                return rig.session.GetPascal().GetMachine().GetMemory().TryPeekDataWord (address, outValue);
            });



            Assert::IsTrue (effect.has_value());

            for (const PCodeEffect::Value & value : effect->inputs)
            {
                text += FormatValue (value) + " ";
            }

            text += "->";

            for (const PCodeEffect::Value & value : effect->results)
            {
                text += " " + FormatValue (value);
            }

            text += effect->target.has_value()          ? std::format (" jump {}", *effect->target) : "";
            text += effect->passedTarget.has_value()    ? std::format (" no jump to {}", *effect->passedTarget) : "";
            text += effect->isKnown                     ? "" : " ?";
            return text;
        }

        //  The words of a real, the top one last.
        static std::vector<Word> PushReals (std::initializer_list<float> values)
        {
            std::vector<Word>  pushed;



            for (float value : values)
            {
                std::vector<Word>  words (2);



                PascalValueText::SetReal (value, words);
                pushed.push_back (words[1]);
                pushed.push_back (words[0]);
            }

            return pushed;
        }

        TEST_METHOD (A_load_leaves_the_value)
        {
            Assert::AreEqual (std::string ("-> s0=12"),                            GetText ({ 12 }, {}));
            Assert::AreEqual (std::string ("l3=-7 -> s0=-7"),                      GetText ({ (Byte) PCodeOp::Sldl + 2 }, {}));
            Assert::AreEqual (std::string ("s0=$6000 6002=17218 -> s0=17218"),     GetText ({ (Byte) PCodeOp::Sind + 1 }, { kMemory }));
            Assert::AreEqual (std::string ("s1=$6000 s0=3 6003=67 -> s0=67"),      GetText ({ (Byte) PCodeOp::Ldb }, { kMemory, 3 }));
            Assert::AreEqual (std::format ("-> s0=${:04X}", kFirstWord),           GetText ({ (Byte) PCodeOp::Lla, 1 }, {}));
            Assert::AreEqual (std::string ("-> s0=$0000"),                         GetText ({ (Byte) PCodeOp::Ldcn }, {}));
        }

        TEST_METHOD (A_store_writes_the_value)
        {
            Assert::AreEqual (std::string ("s0=9 -> l2=9"),                        GetText ({ (Byte) PCodeOp::Stl, 2 }, { 9 }));
            Assert::AreEqual (std::string ("s1=$6000 s0=9 -> 6000=9"),             GetText ({ (Byte) PCodeOp::Sto }, { kMemory, 9 }));
            Assert::AreEqual (std::string ("s2=$6000 s1=1 s0=66 -> 6001=66"),      GetText ({ (Byte) PCodeOp::Stb }, { kMemory, 1, 66 }));
            Assert::IsTrue   (GetText ({ (Byte) PCodeOp::Mov, 2 }, { kMemory, kOther }).ends_with ("-> 6000=17410,69"));
        }

        TEST_METHOD (Arithmetic_takes_the_first_operand_from_under_the_second)
        {
            Assert::AreEqual (std::string ("s1=7 s0=2 -> s0=5"),     GetText ({ (Byte) PCodeOp::Sbi },  { 7, 2 }));
            Assert::AreEqual (std::string ("s1=-7 s0=2 -> s0=-3"),   GetText ({ (Byte) PCodeOp::Dvi },  { (Word) -7, 2 }));
            Assert::AreEqual (std::string ("s1=7 s0=0 -> ?"),        GetText ({ (Byte) PCodeOp::Dvi },  { 7, 0 }));
            Assert::AreEqual (std::string ("s1=7 s0=2 -> s0=FALSE"), GetText ({ (Byte) PCodeOp::Lesi }, { 7, 2 }));
            Assert::AreEqual (std::string ("s2=5 s1=1 s0=9 -> s0=5"), GetText ({ (Byte) PCodeOp::Chk }, { 5, 1, 9 }));
            Assert::AreEqual (std::string ("s2=0 s1=1 s0=9 -> ?"),   GetText ({ (Byte) PCodeOp::Chk },  { 0, 1, 9 }), L"an error in the program");
        }

        TEST_METHOD (A_real_is_two_words)
        {
            Assert::AreEqual (std::string ("s2=7.5 s0=2.5 -> s0=3"),      GetText ({ (Byte) PCodeOp::Dvr }, PushReals ({ 7.5f, 2.5f })));
            Assert::AreEqual (std::string ("s0=3 -> s0=3"),               GetText ({ (Byte) PCodeOp::Flt }, { 3 }));
            Assert::AreEqual (std::string ("s2=7.5 s0=2.5 -> s0=TRUE"),   GetText ({ (Byte) PCodeOp::Grt, 2 }, PushReals ({ 7.5f, 2.5f })));
        }

        //  A set has its count over its words.
        TEST_METHOD (A_set_has_its_members)
        {
            Assert::AreEqual (std::string ("s0=3 -> s0=set8"),                   GetText ({ (Byte) PCodeOp::Sgs }, { 3 }));
            Assert::AreEqual (std::string ("s2=set5 s0=set2 -> s0=set7"),        GetText ({ (Byte) PCodeOp::Uni }, { 5, 1, 2, 1 }));
            Assert::AreEqual (std::string ("s2=2 s0=set5 -> s0=TRUE"),           GetText ({ (Byte) PCodeOp::Inn }, { 2, 5, 1 }));
            Assert::AreEqual (std::string ("s2=set1 s0=set5 -> s0=TRUE"),        GetText ({ (Byte) PCodeOp::Leq, 8 }, { 1, 1, 5, 1 }));
        }

        //  The interpreter reads the low byte of a field's first bit.
        TEST_METHOD (A_packed_field_is_some_bits_of_a_word)
        {
            Assert::AreEqual (std::string ("s2=$6000 s1=8 s0=8 6000=16643 -> s0=65"),  GetText ({ (Byte) PCodeOp::Ldp }, { kMemory, 8, 0x0108 }));
            Assert::AreEqual (std::string ("s3=$6000 s2=8 s1=0 s0=5 -> 6000=16645"),   GetText ({ (Byte) PCodeOp::Stp }, { kMemory, 8, 0x0100, 5 }));
        }

        TEST_METHOD (Strings_are_compared_at_their_addresses)
        {
            std::string  text = GetText ({ (Byte) PCodeOp::Les, 4 }, { kMemory, kOther });



            Assert::IsTrue (text.starts_with ("s1=$6000 s0=$6100"), TextEncoding::NarrowToWide (text).c_str());
            Assert::IsTrue (text.ends_with   ("-> s0=TRUE"),        TextEncoding::NarrowToWide (text).c_str());
        }

        TEST_METHOD (A_jump_has_where_it_goes)
        {
            Assert::AreEqual (std::string ("-> jump 4"),               GetText ({ (Byte) PCodeOp::Ujp, 2 }, {}));
            Assert::AreEqual (std::string ("s0=FALSE -> jump 4"),      GetText ({ (Byte) PCodeOp::Fjp, 2 }, { 0 }));
            Assert::AreEqual (std::string ("s0=TRUE -> no jump to 4"),      GetText ({ (Byte) PCodeOp::Fjp, 2 }, { 1 }));
            Assert::AreEqual (std::string ("s1=3 s0=3 -> jump 4"),     GetText ({ (Byte) PCodeOp::Nfj, 2 }, { 3, 3 }));
        }

        TEST_METHOD (A_call_has_only_its_parameters)
        {
            std::string  text = GetText ({ (Byte) PCodeOp::Csp, (Byte) PCodeStandard::Halt }, {});



            Assert::IsTrue (text.ends_with ("?"), TextEncoding::NarrowToWide (text).c_str());
        }
    };
}
