#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CWatchContext.h"
#include "Debugger/CWatchEvaluator.h"
#include "DebuggerTests/MockDebugTarget.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluatorTests
//
//  A frame's parameters and locals as watch rows, typed paths through
//  pointers, members, and elements, globals and file statics by name, and
//  the writes an edit makes, over a program built in memory and a mock
//  machine.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (CWatchEvaluatorTests)
    {
    public:

        static constexpr Word      kRc0     = 0x80;
        static constexpr Word      kBall    = 0x0FF0;
        static constexpr Word      kBounces = 0x2010;
        static constexpr Word      kCountA  = 0x2020;
        static constexpr Word      kCountB  = 0x2030;
        static constexpr uint32_t  kPc      = 0x2100;


        //  struct ball { uint8_t x, y; int8_t dx, dy; }; a function `step`
        //  with the parameter `b`, a pointer in RS2, and the locals `hitX`, a
        //  constant, and `pos`, a ball split across A, nothing, and zero page.
        //  The global `bounces`, and a file static `count` in each of a.c and
        //  b.c.
        struct Rig
        {
            MockDebugTarget                 target;
            std::shared_ptr<CDebugInfo>     info = std::make_shared<CDebugInfo>();
            int                             ball = -1;

            Rig()
            {
                CDebugInfo  & d    = *info;
                int           u8   = AddType ({ .kind = CType::Kind::Typedef, .name = "uint8_t", .target = AddType ({ .kind = CType::Kind::Base, .name = "unsigned char", .byteSize = 1, .encoding = CBaseEncoding::UnsignedChar }) });
                int           s8   = AddType ({ .kind = CType::Kind::Typedef, .name = "int8_t",  .target = AddType ({ .kind = CType::Kind::Base, .name = "signed char",   .byteSize = 1, .encoding = CBaseEncoding::SignedChar }) });
                int           sint = AddType ({ .kind = CType::Kind::Base, .name = "int",          .byteSize = 2, .encoding = CBaseEncoding::Signed });
                int           uint = AddType ({ .kind = CType::Kind::Base, .name = "unsigned int", .byteSize = 2, .encoding = CBaseEncoding::Unsigned });
                CType         ballType = { .kind = CType::Kind::Struct, .name = "ball", .byteSize = 4 };
                int           ptr  = -1;
                CFunction     step;
                CBlock        block;

                d.registerMap.SetRc0 (kRc0);
                d.files = { "a.c", "b.c" };
                d.units.push_back ({ .name = "src/a.c", .file = 0 });
                d.units.push_back ({ .name = "src/b.c", .file = 1 });

                ballType.members = { { "x", u8, 0 }, { "y", u8, 1 }, { "dx", s8, 2 }, { "dy", s8, 3 } };
                ball = AddType (ballType);
                ptr  = AddType ({ .kind = CType::Kind::Pointer, .byteSize = 2, .target = ball });

                step.parameters.push_back (AddVariable ("b", ptr, CVariableScope::Parameter, 0, { { .kind = CPieceKind::Register, .reg = CRegisterMap::GetRegister (CRegisterMap::kDwarfRsBase + 2) } }));
                block.variables.push_back (AddVariable ("hitX", sint, CVariableScope::Local, 0, { { .kind = CPieceKind::Constant, .constant = 1 } }));
                block.variables.push_back (AddVariable ("pos", ball, CVariableScope::Local, 0,
                                                        { { .kind = CPieceKind::Register, .size = 1, .reg = CRegisterMap::GetRegister (CRegisterMap::kDwarfA) },
                                                          { .kind = CPieceKind::Empty, .size = 1 },
                                                          { .kind = CPieceKind::Address, .size = 2, .address = 0x30 } }));
                d.blocks.push_back (block);

                step.name   = "step";
                step.ranges = { { kPc, kPc + 0x100 } };
                step.block  = 0;
                d.functions.push_back (step);

                d.units[0].globals.push_back (AddVariable ("bounces", uint, CVariableScope::Global,     0, { { .kind = CPieceKind::Address, .address = kBounces } }));
                d.units[0].globals.push_back (AddVariable ("count",   uint, CVariableScope::FileStatic, 0, { { .kind = CPieceKind::Address, .address = kCountA } }));
                d.units[1].globals.push_back (AddVariable ("count",   uint, CVariableScope::FileStatic, 1, { { .kind = CPieceKind::Address, .address = kCountB } }));

                target.registers.pc = (Word) kPc;
                target.memory[kRc0 + 4] = (Byte) kBall;
                target.memory[kRc0 + 5] = (Byte) (kBall >> 8);
                target.memory[kBall]     = 5;
                target.memory[kBall + 1] = 3;
                target.memory[kBall + 2] = 0xFF;
                target.memory[kBall + 3] = 1;
                target.memory[kBounces]  = 7;
                target.memory[kCountA]   = 11;
                target.memory[kCountB]   = 22;
            }

            int  AddType (CType type)
            {
                info->types.push_back (std::move (type));
                return (int) info->types.size() - 1;
            }

            int  AddVariable (const char * name, int type, CVariableScope scope, int unit, std::vector<CLocationPiece> pieces)
            {
                CVariable  variable = { .name = name, .type = type, .unit = unit, .scope = scope };

                variable.location.kind              = CLocationKind::Expression;
                variable.location.expression.pieces = std::move (pieces);
                info->variables.push_back (std::move (variable));
                return (int) info->variables.size() - 1;
            }
        };


        static CWatchRow FindRow (const std::vector<CWatchRow> & rows, const std::string & path)
        {
            for (const CWatchRow & row : rows)
            {
                if (row.path == path)
                {
                    return row;
                }
            }

            Assert::Fail (std::format (L"no row {}", TextEncoding::NarrowToWide (path)).c_str());
            return {};
        }


        static std::vector<CWatchRow> Evaluate (Rig & rig, const std::string & text)
        {
            CWatchContext    context (rig.target, *rig.info, { kPc, 0x9000 });
            CWatchEvaluator  evaluator (rig.info, context, nullptr);

            return evaluator.Evaluate (text);
        }



        TEST_METHOD (FrameRowsListParametersThenLocals)
        {
            Rig                     rig;
            CWatchContext           context (rig.target, *rig.info, { kPc, 0x9000 });
            CWatchEvaluator         evaluator (rig.info, context, nullptr);
            std::vector<CWatchRow>  rows = evaluator.GetFrameRows();



            Assert::AreEqual (std::string ("b"), rows[0].path);
            Assert::AreEqual (std::string ("struct ball *"), rows[0].typeName);
            Assert::AreEqual (std::string ("$0FF0"), rows[0].value);
            Assert::IsTrue   (rows[0].isExpandable);
            Assert::AreEqual (std::string ("5"),  FindRow (rows, "b->x").value);
            Assert::AreEqual (std::string ("-1"), FindRow (rows, "b->dx").value);
            Assert::AreEqual (std::string ("int8_t"), FindRow (rows, "b->dx").typeName);
            Assert::AreEqual (1, FindRow (rows, "b->dx").depth);
            Assert::AreEqual (std::string ("1"), FindRow (rows, "hitX").value);
            Assert::IsTrue   (FindRow (rows, "hitX").targets.empty(), L"a constant has nowhere to write to");
        }



        TEST_METHOD (SplitStructShowsEachMemberFromItsPlace)
        {
            Rig                     rig;
            std::vector<CWatchRow>  rows;



            rig.target.registers.a = 9;
            rig.target.memory[0x30] = 0xFE;
            rig.target.memory[0x31] = 2;
            rows = Evaluate (rig, "pos");

            Assert::AreEqual (std::string ("9"),  FindRow (rows, "pos.x").value);
            Assert::AreEqual (std::string ("<optimized out>"), FindRow (rows, "pos.y").value);
            Assert::IsTrue   (FindRow (rows, "pos.y").isError);
            Assert::IsTrue   (FindRow (rows, "pos.y").isMissing);
            Assert::AreEqual (std::string ("{x=9, y=<optimized out>, dx=-2, dy=2}"), FindRow (rows, "pos").value, L"the summary has the short form");
            Assert::AreEqual (std::string ("-2"), FindRow (rows, "pos.dx").value);
            Assert::AreEqual (std::string ("2"),  FindRow (rows, "pos.dy").value);
            Assert::IsFalse  (FindRow (rows, "pos.x").targets.empty());
        }



        //  A struct none of whose members is there is one dimmed row, with no
        //  rows under it, instead of a row for each member.
        TEST_METHOD (AStructWithEveryMemberOptimizedOutIsOneRow)
        {
            Rig                     rig;
            std::vector<CWatchRow>  rows;



            rig.info->blocks[0].variables.push_back (rig.AddVariable ("gone", rig.ball, CVariableScope::Local, 0, { { .kind = CPieceKind::Empty, .size = 4 } }));
            rows = Evaluate (rig, "gone");

            Assert::AreEqual ((size_t) 1, rows.size());
            Assert::AreEqual (std::string ("<optimized out>"), rows[0].value);
            Assert::IsTrue   (rows[0].isMissing);
            Assert::IsFalse  (rows[0].isExpandable);
            Assert::AreEqual ((size_t) 4, Evaluate (rig, "pos").size() - 1, L"a struct with one member there still has its rows");
        }



        TEST_METHOD (TypedPathsReadThroughPointers)
        {
            Rig  rig;



            Assert::AreEqual (std::string ("3"), Evaluate (rig, "b->y")[0].value);
            Assert::AreEqual (std::string ("1"), FindRow (Evaluate (rig, "*b"), "(*b).dy").value);
            Assert::AreEqual (std::string ("{x=5, y=3, dx=-1, dy=1}"), Evaluate (rig, "*b")[0].value);
            Assert::AreEqual (std::string ("'zz' isn't in scope here"), Evaluate (rig, "zz")[0].value);
            Assert::AreEqual (std::string ("'b' has no member 'z'"), Evaluate (rig, "b->z")[0].value);
        }



        //  An array longer than the list has a last row for the rest, so the
        //  list does not look like the whole array.
        TEST_METHOD (ALongArrayEndsWithARowForTheRest)
        {
            Rig  rig;
            int  u8    = rig.AddType ({ .kind = CType::Kind::Base, .name = "unsigned char", .byteSize = 1, .encoding = CBaseEncoding::UnsignedChar });
            int  array = rig.AddType ({ .kind = CType::Kind::Array, .byteSize = 256, .target = u8, .dimensions = { 256 } });
            int  four  = rig.AddType ({ .kind = CType::Kind::Array, .byteSize = 4, .target = u8, .dimensions = { 4 } });

            rig.info->units[0].globals.push_back (rig.AddVariable ("buf",  array, CVariableScope::Global, 0, { { .kind = CPieceKind::Address, .address = 0x4000 } }));
            rig.info->units[0].globals.push_back (rig.AddVariable ("four", four, CVariableScope::Global, 0, { { .kind = CPieceKind::Address, .address = 0x4200 } }));

            std::vector<CWatchRow>  rows = Evaluate (rig, "buf");

            Assert::AreEqual (std::string ("buf[63]"),      rows[64].path);
            Assert::AreEqual (std::string ("[64..255]"),    rows.back().name);
            Assert::IsTrue   (rows.back().value.starts_with ("192 more elements"));
            Assert::IsFalse  (rows.back().isExpandable);
            Assert::AreEqual ((size_t) 5, Evaluate (rig, "four").size(), L"a short array has its elements only");
        }



        TEST_METHOD (GlobalsAndFileStaticsByName)
        {
            Rig  rig;



            Assert::AreEqual (std::string ("7"),  Evaluate (rig, "bounces")[0].value);
            Assert::AreEqual (std::string ("11"), Evaluate (rig, "a.c::count")[0].value);
            Assert::AreEqual (std::string ("22"), Evaluate (rig, "b.c::count")[0].value);
            Assert::AreEqual (std::string ("a.c::count"), CWatchEvaluator::GetGlobalName (*rig.info, rig.info->FindGlobal ("a.c", "count")));
            Assert::AreEqual (std::string ("b.c::count"), CWatchEvaluator::GetGlobalName (*rig.info, rig.info->FindGlobal ("b.c", "count")));
            Assert::AreEqual (std::string ("bounces"),    CWatchEvaluator::GetGlobalName (*rig.info, rig.info->FindGlobal ("bounces")));
            Assert::IsTrue   (CWatchEvaluator::IsCExpression (*rig.info, "b.c::count"));
            Assert::IsTrue   (CWatchEvaluator::IsCExpression (*rig.info, "b->dx"));
            Assert::IsFalse  (CWatchEvaluator::IsCExpression (*rig.info, "COUT"));
        }



        //  Text with a C variable in it reads as C, with C's numbers; other
        //  text is left to 035's evaluator.
        TEST_METHOD (ExpressionsReadWithCRules)
        {
            Rig                     rig;
            std::vector<CWatchRow>  rows = Evaluate (rig, "b + 0");



            Assert::AreEqual (std::string ("4"),            Evaluate (rig, "b->x + b->dx")[0].value);
            Assert::AreEqual (std::string ("int"),          Evaluate (rig, "b->x + b->dx")[0].typeName);
            Assert::AreEqual (std::string ("17"),           Evaluate (rig, "bounces + 10")[0].value, L"10 is decimal");
            Assert::AreEqual (std::string ("1"),            Evaluate (rig, "bounces > 6")[0].value);
            Assert::AreEqual (std::string ("49157"),        Evaluate (rig, "b->x + $C000")[0].value);
            Assert::AreEqual (std::string ("unsigned int"), Evaluate (rig, "b->x + $C000")[0].typeName);
            Assert::AreEqual (std::string ("$0FF0"),        rows[0].value);
            Assert::AreEqual (std::string ("3"),            FindRow (rows, "(b + 0)->y").value, L"a computed pointer keeps its child rows");
            Assert::IsTrue   (CWatchEvaluator::IsCExpression (*rig.info, "bounces > 10"));
            Assert::IsFalse  (CWatchEvaluator::IsCExpression (*rig.info, "10 + 5"));
            Assert::IsFalse  (CWatchEvaluator::IsCExpression (*rig.info, "$C000.b"));
        }



        TEST_METHOD (OutOfScopeVariableIsAnError)
        {
            Rig                     rig;
            CWatchContext           context (rig.target, *rig.info, { kPc + 0x200, 0x9000 });
            CWatchEvaluator         evaluator (rig.info, context, nullptr, [] (const std::string & name, Word & address) { address = 0x1234; return name == "COUT"; });
            int64_t                 number = 0;
            std::string             error;



            Assert::AreEqual (std::string ("'pos' isn't in scope here"), evaluator.Evaluate ("pos.x + 1")[0].value);
            Assert::IsTrue   (evaluator.Evaluate ("pos.x + 1")[0].isError);
            Assert::AreEqual (IDebugExpressionContext::kNotInScope, evaluator.EvaluateNumber ("b->y == 3", number, error));
            Assert::AreEqual (std::string ("'b' isn't in scope here"), error);
            Assert::AreEqual (S_OK,   evaluator.EvaluateNumber ("bounces == 7", number, error));
            Assert::AreEqual ((int64_t) 1, number);
            Assert::AreEqual (S_OK,   evaluator.EvaluateNumber ("COUT + bounces", number, error));
            Assert::AreEqual ((int64_t) 0x123B, number);
            Assert::AreEqual (E_FAIL, evaluator.EvaluateNumber ("bounces / 0", number, error), L"any other failure");
        }



        TEST_METHOD (EditWritesEachByteOfTheValue)
        {
            Rig                                         rig;
            std::vector<std::pair<CByteTarget, Byte>>   writes;
            std::string                                 error;
            CWatchRow                                   dx   = Evaluate (rig, "b->dx")[0];
            CWatchRow                                   hitX = Evaluate (rig, "hitX")[0];



            Assert::IsTrue   (CWatchEvaluator::TryMakeEdit (dx, "-3", writes, error));
            Assert::AreEqual ((size_t) 1, writes.size());
            Assert::AreEqual ((Word) (kBall + 2), writes[0].first.address);
            Assert::AreEqual ((Byte) 0xFD, writes[0].second);

            Assert::IsFalse  (CWatchEvaluator::TryMakeEdit (hitX, "2", writes, error));
            Assert::AreEqual (std::string (CWatchEvaluator::kpszConstantEdit), error);
        }
    };
}
