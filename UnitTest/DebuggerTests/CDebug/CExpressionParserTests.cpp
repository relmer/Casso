#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CDebug/CExpressionParser.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParserTests
//
//  C expressions parsed into trees, checked as fully parenthesized text:
//  precedence, numbers as C writes them, `$` hex and `$` identifiers, `@`
//  registers, casts to the program's types, and the errors for calls and
//  assignments.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (CExpressionParserTests)
    {
    public:

        //  A program with `struct ball`, the typedef `ball_t`, `unsigned char`,
        //  and the variables `b`, `bounces`, and `$1`.
        static std::shared_ptr<CDebugInfo> MakeInfo()
        {
            std::shared_ptr<CDebugInfo>  info = std::make_shared<CDebugInfo>();



            info->types.push_back ({ .kind = CType::Kind::Struct, .name = "ball", .byteSize = 4 });
            info->types.push_back ({ .kind = CType::Kind::Typedef, .name = "ball_t", .target = 0 });
            info->types.push_back ({ .kind = CType::Kind::Base, .name = "unsigned char", .byteSize = 1, .encoding = CBaseEncoding::UnsignedChar });
            info->variables.push_back ({ .name = "b" });
            info->variables.push_back ({ .name = "bounces" });
            info->variables.push_back ({ .name = "$1" });
            return info;
        }


        static std::string Render (const CExpression & expression, int index)
        {
            const CExpressionNode  & node = expression.nodes[index];
            static const char      * kBinary[] = { "*", "/", "%", "+", "-", "<<", ">>", "<", "<=", ">", ">=", "==", "!=", "&", "^", "|", "&&", "||" };
            static const char      * kUnary[]  = { "-", "+", "!", "~", "*", "&" };



            switch (node.kind)
            {
                case CExpressionNode::Kind::Number:   return std::format ("{}{}", node.number, node.isSigned ? "" : "u");
                case CExpressionNode::Kind::Name:     return node.file.empty() ? node.name : node.file + "::" + node.name;
                case CExpressionNode::Kind::Register: return "@" + node.name;
                case CExpressionNode::Kind::Unary:    return std::format ("({}{})", kUnary[(int) node.op - (int) COperator::Negate], Render (expression, node.left));
                case CExpressionNode::Kind::Binary:   return std::format ("({} {} {})", Render (expression, node.left), kBinary[(int) node.op], Render (expression, node.right));
                case CExpressionNode::Kind::Member:   return std::format ("{}.{}", Render (expression, node.left), node.name);
                case CExpressionNode::Kind::Arrow:    return std::format ("{}->{}", Render (expression, node.left), node.name);
                case CExpressionNode::Kind::Index:    return std::format ("{}[{}]", Render (expression, node.left), Render (expression, node.right));
                case CExpressionNode::Kind::Cast:     return std::format ("(cast {} {} {})", node.castType, node.castPointers, Render (expression, node.left));
            }

            return "?";
        }


        static std::string Parse (const std::string & text, const CDebugInfo * info = nullptr)
        {
            CExpression  expression;
            std::string  error;
            HRESULT      hr = CExpressionParser::Parse (text, info, expression, error);



            if (FAILED (hr))
            {
                return "error: " + error;
            }

            return Render (expression, expression.root);
        }


        static void Check (const char * expected, const std::string & text, const CDebugInfo * info = nullptr)
        {
            Assert::AreEqual (std::string (expected), Parse (text, info), TextEncoding::NarrowToWide (text).c_str());
        }



        TEST_METHOD (BinaryOperatorsBindByCPrecedence)
        {
            Check ("(1 + (2 * 3))",               "1 + 2 * 3");
            Check ("((1 - 2) - 3)",               "1 - 2 - 3");
            Check ("((1 << 2) < 3)",              "1 << 2 < 3");
            Check ("((a == 1) && (b != 2))",      "a == 1 && b != 2");
            Check ("((a & 1) | (b ^ 2))",         "a & 1 | b ^ 2");
            Check ("((a || b) || (c && d))",      "a || b || c && d");
            Check ("((a + 1) * 2)",               "(a + 1) * 2");
            Check ("((a % 3) >= (b / 2))",        "a % 3 >= b / 2");
            Check ("((a >> 1) <= 2)",             "a >> 1 <= 2");
        }



        TEST_METHOD (PostfixBindsTighterThanUnary)
        {
            Check ("(*b->x)",                     "*b->x");
            Check ("(-a[2][3])",                  "-a[2][3]");
            Check ("(&s.m)",                      "&s.m");
            Check ("(!(~a))",                     "!~a");
            Check ("b->next->x",                  "b->next->x");
            Check ("(*(p + 1))",                  "*(p + 1)");
        }



        TEST_METHOD (NumbersAreCs)
        {
            Check ("10",                          "10");
            Check ("8",                           "010");
            Check ("255",                         "0xFF");
            Check ("49152u",                      "$C000");
            Check ("40000",                       "40000");
            Check ("65535u",                      "0xFFFF");
            Check ("5u",                          "5u");
            Check ("97",                          "'a'");
            Check ("10",                          "'\\n'");
            Check ("error: '9' isn't an octal digit.", "09");
        }



        TEST_METHOD (DollarNamesReadAsVariablesBeforeHex)
        {
            std::shared_ptr<CDebugInfo>  info = MakeInfo();



            Check ("($1 + $1)",                   "$1 + $1", info.get());
            Check ("(1 + 1)",                     "$1 + $1");
            Check ("(b->x + 49152u)",             "b->x + $C000", info.get());
        }



        TEST_METHOD (AtRegistersAndFileNames)
        {
            Check ("(@A + @PC)",                  "@a + @PC");
            Check ("bounce.c::count",             "bounce.c::count");
            Check ("error: '@Q' isn't a register.", "@Q");
        }



        TEST_METHOD (CastsToProgramTypes)
        {
            std::shared_ptr<CDebugInfo>  info = MakeInfo();



            Check ("(cast 1 1 p)",                "(ball_t *) p", info.get());
            Check ("(cast 0 2 p)",                "(struct ball **) p", info.get());
            Check ("(cast 2 0 b)",                "(unsigned char) b", info.get());
            Check ("(cast -1 0 b)",               "(long) b", info.get());
            Check ("b",                           "(b)", info.get());
        }



        TEST_METHOD (CallsAndAssignmentsAreErrors)
        {
            Check ("error: Function calls aren't supported in watches.",                      "step (b)");
            Check ("error: Assignments aren't supported in watches; edit the value instead.", "b = 1");
            Check ("error: Assignments aren't supported in watches; edit the value instead.", "b += 1");
            Check ("error: Assignments aren't supported in watches; edit the value instead.", "b++");
            Check ("error: The expression is incomplete.",                                    "1 +");
            Check ("error: The parentheses do not balance.",                                  "(1 + 2");
        }



        TEST_METHOD (CVariableTextIsFoundByItsNames)
        {
            std::shared_ptr<CDebugInfo>  info = MakeInfo();



            Assert::IsTrue  (CExpressionParser::HasCVariable (*info, "bounces > 10"));
            Assert::IsTrue  (CExpressionParser::HasCVariable (*info, "b->x + $C000"));
            Assert::IsTrue  (CExpressionParser::HasCVariable (*info, "b = 1"));
            Assert::IsFalse (CExpressionParser::HasCVariable (*info, "10 + 5"));
            Assert::IsFalse (CExpressionParser::HasCVariable (*info, "$C000.b"),  L"a width suffix is not a variable");
            Assert::IsFalse (CExpressionParser::HasCVariable (*info, "@A"));
            Assert::IsFalse (CExpressionParser::HasCVariable (*info, "COUT"));
        }



        TEST_METHOD (EveryEscapeHasItsCode)
        {
            Check ("0",  "'\\0'");
            Check ("7",  "'\\a'");
            Check ("8",  "'\\b'");
            Check ("9",  "'\\t'");
            Check ("10", "'\\n'");
            Check ("11", "'\\v'");
            Check ("12", "'\\f'");
            Check ("13", "'\\r'");
            Check ("34", "'\\\"'");
            Check ("39", "'\\''");
            Check ("92", "'\\\\'");
        }



        //  C requires a compiler to accept 63 nested parentheses.
        TEST_METHOD (ParenthesesNestedAsDeepAsCAllowsParse)
        {
            constexpr size_t  kDepth = 63;



            Check ("1", std::string (kDepth, '(') + "1" + std::string (kDepth, ')'));
        }



        TEST_METHOD (ExpressionNestedTooDeepFails)
        {
            constexpr size_t   kDepth    = 10000;
            const std::string  kExpected = std::string ("error: ") + CExpressionParser::kpszTooDeep;
            std::string        casts;
            std::string        indexes;
            std::string        sum       = "1";
            std::string        members   = "a";



            for (size_t i = 0; i < kDepth; i++)
            {
                casts   += "(int) ";
                indexes += "a[";
                sum     += "+1";
                members += ".b";
            }

            Assert::AreEqual (kExpected, Parse (std::string (kDepth, '(') + "1"), L"parentheses");
            Assert::AreEqual (kExpected, Parse (std::string (kDepth, '~') + "1"), L"unary operators");
            Assert::AreEqual (kExpected, Parse (casts + "1"),                     L"casts");
            Assert::AreEqual (kExpected, Parse (indexes + "1"),                   L"indexes");
            Assert::AreEqual (kExpected, Parse (sum),                             L"a sum, whose tree nests to the left");
            Assert::AreEqual (kExpected, Parse (members),                         L"members");
        }



        //  A register letter alone in a condition is the register, though the
        //  program has a variable of that name. A member, an element or a cast
        //  is only in C, and another C variable makes the whole condition C.
        TEST_METHOD (ARegisterLetterAloneIsNotACCondition)
        {
            std::shared_ptr<CDebugInfo>  info = MakeInfo();



            for (const char * name : { "a", "x", "y", "s", "p", "pc", "X" })
            {
                info->variables.push_back ({ .name = name });
            }

            for (const char * text : { "x == 5", "X == 5", "a >= 80 && y != 0", "x.b == 1", "p.c && a == 1", "*x == 4", "s", "pc == 300", "10 + 5" })
            {
                Assert::IsFalse (CExpressionParser::IsCCondition (*info, text), TextEncoding::NarrowToWide (text).c_str());
            }

            for (const char * text : { "p->x == 3", "s.count == 3", "a[2] == 3", "(int) x == 5", "bounces > 10", "x > bounces" })
            {
                Assert::IsTrue (CExpressionParser::IsCCondition (*info, text), TextEncoding::NarrowToWide (text).c_str());
            }
        }
    };
}
