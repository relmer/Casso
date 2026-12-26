#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CDebug/CExpressionEvaluator.h"
#include "Debugger/CDebug/CExpressionParser.h"
#include "Debugger/CDebug/CTypeFormatter.h"
#include "Debugger/CDebug/ICExpressionContext.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluatorTests
//
//  C expressions evaluated over a program's types built in memory and a
//  fake context: promotions to a 16-bit int, signed and unsigned compares,
//  pointer arithmetic, members, two-dimensional indexing, enums, bit
//  fields, register variables, and each error text.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (CExpressionEvaluatorTests)
    {
    public:

        static constexpr Word  kBall    = 0x1000;
        static constexpr Word  kGrid    = 0x1100;
        static constexpr Word  kBounces = 0x1200;
        static constexpr Word  kColor   = 0x1202;
        static constexpr Word  kWide    = 0x1204;


        //  One variable of the fake: in memory at `address`, in A when
        //  `inA`, or optimized out when `isOut`.
        struct FakeVariable
        {
            std::string  name;
            int          type    = -1;
            Word         address = 0;
            bool         inA     = false;
            bool         isOut   = false;
            bool         inScope = true;
        };


        class FakeContext : public ICExpressionContext
        {
        public:
            const CDebugInfo           * info      = nullptr;
            std::vector<Byte>            memory    = std::vector<Byte> (0x10000, 0);
            std::vector<FakeVariable>    variables;
            Byte                         a         = 0;
            std::map<std::string, Word>  symbols = { { "COUT", 0xFDED } };
            bool                         isInC = true;

            int FindVariable (const std::string & file, const std::string & name) const override
            {
                (void) file;

                for (size_t i = 0; i < variables.size(); i++)
                {
                    if (variables[i].name == name && variables[i].inScope)
                    {
                        return (int) i;
                    }
                }

                return -1;
            }

            bool TryReadVariable (int variable, CValue & value) override
            {
                const FakeVariable  & v    = variables[variable];
                uint32_t              size = CTypeFormatter::GetSize (*info, v.type);

                value      = CValue();
                value.type = v.type;

                for (uint32_t i = 0; i < size; i++)
                {
                    value.bytes.bytes.push_back (v.inA ? a : memory[v.address + i]);
                    value.bytes.states.push_back (v.isOut ? CByteState::OptimizedOut : CByteState::Available);

                    if (v.inA)
                    {
                        value.targets.push_back (CByteTarget { .isRegister = true, .reg = CRegisterKind::A });
                    }
                    else if (v.isOut)
                    {
                        value.targets.push_back (std::nullopt);
                    }
                    else
                    {
                        value.targets.push_back (CByteTarget { .address = (Word) (v.address + i) });
                    }
                }

                return true;
            }

            bool TryReadMemory (Word address, Byte & value) const override
            {
                if (address >= 0xC000 && address < 0xC100)
                {
                    return false;
                }

                value = memory[address];
                return true;
            }

            bool TryGetRegister (const std::string & name, Word & value) const override
            {
                if (name != "A")
                {
                    return false;
                }

                value = a;
                return true;
            }

            bool TryReadRegister (const CRegister & reg, uint32_t & value) const override
            {
                value = reg.kind == CRegisterKind::Rc ? 0x12 : 0x3456;
                return true;
            }

            bool TryResolveSymbol (const std::string & name, Word & address) const override
            {
                auto  it = symbols.find (name);

                if (it == symbols.end())
                {
                    return false;
                }

                address = it->second;
                return true;
            }

            bool IsInCCode() const override
            {
                return isInC;
            }
        };


        struct Rig
        {
            CDebugInfo   info;
            FakeContext  context;
            int          u8    = -1;
            int          s8    = -1;
            int          sint  = -1;
            int          uint  = -1;
            int          ball  = -1;
            int          ptr   = -1;
            int          grid  = -1;
            int          color = -1;

            Rig()
            {
                CType  ballType = { .kind = CType::Kind::Struct, .name = "ball", .byteSize = 5 };



                u8    = AddType ({ .kind = CType::Kind::Base, .name = "unsigned char", .byteSize = 1, .encoding = CBaseEncoding::UnsignedChar });
                s8    = AddType ({ .kind = CType::Kind::Base, .name = "signed char",   .byteSize = 1, .encoding = CBaseEncoding::SignedChar });
                sint  = AddType ({ .kind = CType::Kind::Base, .name = "int",           .byteSize = 2, .encoding = CBaseEncoding::Signed });
                uint  = AddType ({ .kind = CType::Kind::Base, .name = "unsigned int",  .byteSize = 2, .encoding = CBaseEncoding::Unsigned });
                color = AddType ({ .kind = CType::Kind::Enum, .name = "color", .byteSize = 1, .enumerators = { { "red", 0 }, { "blue", 2 } } });

                ballType.members = { { "x", u8, 0 }, { "y", u8, 1 }, { "dx", s8, 2 }, { "dy", s8, 3 }, { "flags", uint, 4, 1, 3 } };
                ball = AddType (ballType);
                ptr  = AddType ({ .kind = CType::Kind::Pointer, .byteSize = 2, .target = ball });
                grid = AddType ({ .kind = CType::Kind::Array, .target = sint, .dimensions = { 3, 4 } });

                context.info      = &info;
                context.variables = { { "b", ptr, 0x80 }, { "bounces", uint, kBounces }, { "grid", grid, kGrid },
                                      { "c", color, kColor }, { "r", u8, 0, true }, { "gone", sint, 0, false, true },
                                      { "local", sint, 0x90, false, false, false }, { "neg", s8, kWide } };

                for (const FakeVariable & variable : context.variables)
                {
                    info.variables.push_back ({ .name = variable.name, .type = variable.type });
                }

                context.memory[0x80]      = (Byte) kBall;
                context.memory[0x81]      = (Byte) (kBall >> 8);
                context.memory[kBall]     = 200;
                context.memory[kBall + 1] = 23;
                context.memory[kBall + 2] = 0xFF;
                context.memory[kBall + 3] = 1;
                context.memory[kBall + 4] = 0x0A;
                context.memory[kBounces]  = 11;
                context.memory[kColor]    = 2;
                context.memory[kWide]     = 0xFE;

                for (int i = 0; i < 12; i++)
                {
                    context.memory[kGrid + i * 2] = (Byte) (i * 10);
                }
            }

            int AddType (CType type)
            {
                info.types.push_back (std::move (type));
                return (int) info.types.size() - 1;
            }

            bool TryEvaluate (const std::string & text, CValue & value, std::string & error)
            {
                CExpression           expression;
                CExpressionEvaluator  evaluator (info, context);
                HRESULT               hr = CExpressionParser::Parse (text, &info, expression, error);



                if (FAILED (hr))
                {
                    return false;
                }

                return evaluator.TryEvaluate (expression, value, error);
            }

            int64_t Number (const std::string & text)
            {
                CValue                value;
                std::string           error;
                int64_t               number = 0;
                CExpressionEvaluator  evaluator (info, context);



                Assert::IsTrue (TryEvaluate (text, value, error), TextEncoding::NarrowToWide (text + ": " + error).c_str());
                Assert::IsTrue (evaluator.TryGetNumber (value, number, error), TextEncoding::NarrowToWide (text + ": " + error).c_str());
                return number;
            }

            std::string Error (const std::string & text)
            {
                CValue       value;
                std::string  error;



                Assert::IsFalse (TryEvaluate (text, value, error), TextEncoding::NarrowToWide (text).c_str());
                return error;
            }

            std::string TypeName (const std::string & text)
            {
                CValue                value;
                std::string           error;
                CExpressionEvaluator  evaluator (info, context);



                Assert::IsTrue (TryEvaluate (text, value, error), TextEncoding::NarrowToWide (text + ": " + error).c_str());
                return evaluator.GetTypeName (value);
            }
        };



        TEST_METHOD (PromotesToA16BitInt)
        {
            Rig  rig;



            Assert::AreEqual ((int64_t) 223,    rig.Number ("b->x + b->y"),      L"unsigned chars add as int, past 255");
            Assert::AreEqual ((int64_t) 199,    rig.Number ("b->x + b->dx"));
            Assert::AreEqual ((int64_t) -32768, rig.Number ("32767 + 1"),        L"int wraps at 16 bits");
            Assert::AreEqual ((int64_t) 32768,  rig.Number ("32767u + 1"));
            Assert::AreEqual ((int64_t) 32768,  rig.Number ("32767L + 1"));
            Assert::AreEqual (std::string ("int"),          rig.TypeName ("b->x + b->y"));
            Assert::AreEqual (std::string ("unsigned int"), rig.TypeName ("bounces + 1"));
            Assert::AreEqual ((int64_t) 3,      rig.Number ("7 / 2"));
            Assert::AreEqual ((int64_t) -2,     rig.Number ("~1"));
            Assert::AreEqual ((int64_t) 1,      rig.Number ("!0"));
        }



        TEST_METHOD (ComparesSignedOrUnsignedByType)
        {
            Rig  rig;



            Assert::AreEqual ((int64_t) 1, rig.Number ("b->dx < 0"),                L"a signed char compares signed");
            Assert::AreEqual ((int64_t) 0, rig.Number ("bounces > -1"),             L"-1 converts to unsigned int");
            Assert::AreEqual ((int64_t) 1, rig.Number ("bounces > 10"));
            Assert::AreEqual ((int64_t) 1, rig.Number ("b->y == 23 && b->dy > 0"));
            Assert::AreEqual ((int64_t) 0, rig.Number ("b->y == 22 && *(int *) 0xC000"), L"the right side is not read");
            Assert::AreEqual ((int64_t) 1, rig.Number ("b->y == 23 || *(int *) 0xC000"));
        }



        TEST_METHOD (PointerArithmeticScalesByElementSize)
        {
            Rig  rig;



            Assert::AreEqual ((int64_t) (kBall + 5),  rig.Number ("b + 1"));
            Assert::AreEqual ((int64_t) (kBall - 10), rig.Number ("b - 2"));
            Assert::AreEqual ((int64_t) 3,            rig.Number ("(b + 3) - b"));
            Assert::AreEqual ((int64_t) 23,           rig.Number ("(*b).y"));
            Assert::AreEqual ((int64_t) 23,           rig.Number ("b[0].y"));
            Assert::AreEqual ((int64_t) 40,           rig.Number ("*(grid[1])"));
            Assert::AreEqual ((int64_t) 200,          rig.Number ("((struct ball *) $1000)->x"));
            Assert::AreEqual (std::string ("struct ball *"), rig.TypeName ("b + 1"));
        }



        TEST_METHOD (IndexesInTwoDimensions)
        {
            Rig  rig;



            Assert::AreEqual ((int64_t) 0,   rig.Number ("grid[0][0]"));
            Assert::AreEqual ((int64_t) 60,  rig.Number ("grid[1][2]"));
            Assert::AreEqual ((int64_t) 110, rig.Number ("grid[2][3]"));
            Assert::AreEqual (std::string ("Index 3 is past the end of the array."), rig.Error ("grid[3][0]"));
        }



        TEST_METHOD (EnumsAndBitFieldsAreOperands)
        {
            Rig  rig;



            Assert::AreEqual ((int64_t) 3, rig.Number ("c + 1"));
            Assert::AreEqual ((int64_t) 1, rig.Number ("c == 2"));
            Assert::AreEqual ((int64_t) 5, rig.Number ("b->flags"),     L"bits 1-3 of $0A");
            Assert::AreEqual ((int64_t) 6, rig.Number ("b->flags + 1"));
        }



        TEST_METHOD (MixesRegistersSymbolsAndHex)
        {
            Rig  rig;



            rig.context.a = 7;
            Assert::AreEqual ((int64_t) (200 + 0xC000), rig.Number ("b->x + $C000"));
            Assert::AreEqual ((int64_t) 8,              rig.Number ("@A + 1"));
            Assert::AreEqual ((int64_t) 0xFDED,         rig.Number ("COUT"));
            Assert::AreEqual ((int64_t) 0x12,           rig.Number ("RC4"));
            Assert::AreEqual ((int64_t) 0x3456,         rig.Number ("RS2"));
        }



        TEST_METHOD (AddressesOfMemoryAndRegisterVariables)
        {
            Rig  rig;



            Assert::AreEqual ((int64_t) kBounces,     rig.Number ("&bounces"));
            Assert::AreEqual ((int64_t) (kBall + 1),  rig.Number ("&b->y"));
            Assert::AreEqual ((int64_t) 23,           rig.Number ("*&b->y"));
            Assert::AreEqual (std::string (CExpressionEvaluator::kpszRegisterAddress), rig.Error ("&r"));
            Assert::AreEqual (std::string (CExpressionEvaluator::kpszNoAddress),       rig.Error ("&gone"));
        }



        TEST_METHOD (ErrorsHaveTheContractsText)
        {
            Rig  rig;



            rig.context.symbols["local"] = 0x4000;
            Assert::AreEqual (std::string ("'local' isn't in scope here"), rig.Error ("local + 1"), L"a C variable out of scope is not a symbol");
            Assert::AreEqual (std::string ("'zz' isn't in scope here"),    rig.Error ("zz"));
            Assert::AreEqual (std::string ("'b' has no member 'z'"),        rig.Error ("b->z"));
            Assert::AreEqual (std::string ("<optimized out>"),              rig.Error ("gone + 1"));
            Assert::AreEqual (std::string ("can't read memory at $C000"),  rig.Error ("*(int *) 0xC000"));
            Assert::AreEqual (std::string (CExpressionEvaluator::kpszDivideByZero), rig.Error ("1 / 0"));
            Assert::AreEqual (std::string (CExpressionParser::kpszCallError), rig.Error ("f (1)"));
        }



        TEST_METHOD (OutsideCSymbolsComeBeforeVariables)
        {
            Rig  rig;



            rig.context.symbols["bounces"] = 0x4000;
            Assert::AreEqual ((int64_t) 11,     rig.Number ("bounces"));

            rig.context.isInC = false;
            Assert::AreEqual ((int64_t) 0x4000, rig.Number ("bounces"));
            Assert::AreEqual ((int64_t) -2,     rig.Number ("neg"), L"a name only a C variable has reads as the variable");
        }



        //  The quotient does not fit in 64 bits, and the CPU traps on it.
        TEST_METHOD (LowestNumberDividedByMinusOneWraps)
        {
            Rig  rig;



            Assert::AreEqual (INT64_MIN,    rig.Number ("0x4000000000000000 * 2 / -1"));
            Assert::AreEqual ((int64_t) 0,  rig.Number ("0x4000000000000000 * 2 % -1"));
            Assert::AreEqual ((int64_t) -7, rig.Number ("7 / -1"));
            Assert::AreEqual ((int64_t) 0,  rig.Number ("7 % -1"));
        }



        TEST_METHOD (DeepestTreeThatParsesEvaluates)
        {
            constexpr int  kTerms = 128;
            constexpr int  kCasts = 126;
            Rig            rig;
            std::string    sum    = "1";
            std::string    casts;



            for (int i = 1; i < kTerms; i++)
            {
                sum += " + 1";
            }

            for (int i = 0; i < kCasts; i++)
            {
                casts += "(int) ";
            }

            Assert::AreEqual ((int64_t) kTerms, rig.Number (sum));
            Assert::AreEqual ((int64_t) 1,      rig.Number (casts + "1"));
        }
    };
}
