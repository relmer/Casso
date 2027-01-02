#include "Pch.h"

#include "Debugger/DebugExpressionEvaluator.h"
#include "MockExpressionContext.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DebugExpressionEvaluatorTests
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (DebugExpressionEvaluatorTests)
    {
    public:

        ////////////////////////////////////////////////////////////////////////
        //
        //  Expect
        //
        ////////////////////////////////////////////////////////////////////////

        static void Expect (const MockExpressionContext & context, const std::string & text, int32_t expected)
        {
            std::string  error;
            int32_t      value = 0;
            HRESULT      hr    = S_OK;



            hr = DebugExpressionEvaluator::ParseAndEvaluate (text, context, value, error);

            Assert::AreEqual (S_OK,     hr,    TextEncoding::NarrowToWide (text).c_str());
            Assert::AreEqual (expected, value, TextEncoding::NarrowToWide (text).c_str());
        }



        ////////////////////////////////////////////////////////////////////////
        //
        //  ExpectError
        //
        //  Asserts failure, and that the error text contains fragment.
        //
        ////////////////////////////////////////////////////////////////////////

        static void ExpectError (const MockExpressionContext & context, const std::string & text, const std::string & fragment)
        {
            std::string  error;
            int32_t      value = 0;
            HRESULT      hr    = S_OK;



            hr = DebugExpressionEvaluator::ParseAndEvaluate (text, context, value, error);

            Assert::IsTrue (FAILED (hr),                             TextEncoding::NarrowToWide (text).c_str());
            Assert::IsTrue (error.find (fragment) != std::string::npos, TextEncoding::NarrowToWide (error).c_str());
        }



        TEST_METHOD (Numbers)
        {
            MockExpressionContext context;



            Expect (context, "300",       0x300);
            Expect (context, "$300",      0x300);
            Expect (context, "$a",        0xA);
            Expect (context, "0A",        0xA);
            Expect (context, "#10",       0x10);
            Expect (context, "#A",        0x0A);
            Expect (context, "0n10",      10);
            Expect (context, "'A'",       0x41);
            Expect (context, "  1FF  ",   0x1FF);
            Expect (context, "FFFFFFFF",  -1);
        }



        //  0x and $ mark hex and 0n decimal in every syntax; # marks hex only
        //  in AppleWin's.
        TEST_METHOD (Numbers_Prefixes)
        {
            MockExpressionContext  appleWin;
            MockExpressionContext  winDbg;
            MockExpressionContext  gsSquared;



            winDbg.syntax    = NumberSyntax::WinDbg;
            gsSquared.syntax = NumberSyntax::GSSquared;

            for (MockExpressionContext * context : { &appleWin, &winDbg, &gsSquared })
            {
                Expect      (*context, "0x300",      0x300);
                Expect      (*context, "0X1f",       0x1F);
                Expect      (*context, "0n10",       10);
                Expect      (*context, "0n10+0x10",  26);
                Expect      (*context, "$300",       0x300);
                Expect      (*context, "300",        0x300);
                ExpectError (*context, "0n1A",       "0n1A is not a decimal number.");
            }

            Expect      (appleWin,  "#10", 0x10);
            ExpectError (winDbg,    "#10", "A value was expected");
            ExpectError (gsSquared, "#10", "A value was expected");
        }



        TEST_METHOD (Operators)
        {
            MockExpressionContext context;



            Expect (context, "300+10",    0x310);
            Expect (context, "10-20",     -0x10);
            Expect (context, "FF/10",     0xF);
            Expect (context, "FF//10",    0xF);
            Expect (context, "FF%10",     0xF);
            Expect (context, "F0&3C",     0x30);
            Expect (context, "F0|0F",     0xFF);
            Expect (context, "FF^0F",     0xF0);
            Expect (context, "~0",        0xFFFF);
            Expect (context, "-1",        -1);
            Expect (context, "<1234",     0x34);
            Expect (context, ">1234",     0x12);
            Expect (context, "3<4",       1);
            Expect (context, "4<=3",      0);
            Expect (context, "4>=4",      1);
            Expect (context, "5=5",       1);
            Expect (context, "5==6",      0);
            Expect (context, "5!=6",      1);
        }



        //  `<<` and `>>` shift, as in C, and bind between + and a
        //  comparison. With a space, `< <` is a comparison with a low byte.
        TEST_METHOD (Shifts)
        {
            MockExpressionContext context;



            Expect (context, "1<<4",        0x10);
            Expect (context, "F0>>4",       0x0F);
            Expect (context, "30>>4==3",    1);
            Expect (context, "1<<2+1",      8);
            Expect (context, "-10>>2",      -4);
            Expect (context, "1 < <1234",   1);
            Expect (context, "50 > >1234",  1);
        }



        TEST_METHOD (LogicalOperators)
        {
            MockExpressionContext context;



            Expect (context, "!0",            1);
            Expect (context, "!5",            0);
            Expect (context, "!(A == 41)",    0);
            Expect (context, "!(A == 42)",    1);
            Expect (context, "1 && 2",        1);
            Expect (context, "1 && 0",        0);
            Expect (context, "0 || 3",        1);
            Expect (context, "0 || 0",        0);
            Expect (context, "1 | 2 && 0",    0);
            Expect (context, "1 == 1 || 0 && 0", 1);
            Expect (context, "~~5",           5);
            Expect (context, "!!5",           1);
        }



        TEST_METHOD (PrecedenceAndParentheses)
        {
            MockExpressionContext context;



            Expect (context, "2*3+4",     0xA);
            Expect (context, "2+3*4",     0xE);
            Expect (context, "(2+3)*4",   0x14);
            Expect (context, "10-4-2",    0xA);
            Expect (context, "-(2+3)",    -5);
            Expect (context, "!-1",       0);
            Expect (context, "1|2&3",     3);
            Expect (context, "<(1234+1)", 0x35);
        }



        TEST_METHOD (Registers)
        {
            MockExpressionContext context;



            Expect (context, "A",         0x41);
            Expect (context, "a",         0x41);
            Expect (context, "PC+2",      0x302);
            Expect (context, "S",         0xFF);
            Expect (context, "X+Y",       0x3);
            Expect (context, "A=41",      1);
        }



        TEST_METHOD (MemoryDereference)
        {
            MockExpressionContext context;



            context.memory[0x0300] = 0xA9;
            context.memory[0x0301] = 0x42;

            Expect      (context, "*300",     0xA9);
            Expect      (context, "*PC",      0xA9);
            Expect      (context, "*(PC+1)",  0x42);
            Expect      (context, "2**300",   0x152);
            ExpectError (context, "*C000",    "$C000");
        }



        //  A width suffix reads memory at the value before it, as a watch
        //  does: .b the byte, .w the word. .s is text, read in a watch
        //  alone.
        TEST_METHOD (WidthSuffixesReadMemory)
        {
            MockExpressionContext context;



            context.symbols["COUNT"] = 0x0300;
            context.memory[0x0300]   = 0x05;
            context.memory[0x0301]   = 0x20;

            Expect      (context, "count.b",        0x05);

            //  P.B is the Break flag, a name, not the byte at P.
            context.symbols["P.B"] = 1;
            context.memory[0x30]   = 0x77;
            Expect      (context, "P.B",            1);
            Expect      (context, "p.b == 1",       1);

            //  F.S is the Z80's Sign flag, a name, not the text at $0F.
            context.symbols["F.S"] = 1;
            Expect      (context, "F.S",            1);
            Expect      (context, "F.S == 0",       0);
            Expect      (context, "count.w",        0x2005);
            Expect      (context, "count.B == 5",   1);
            Expect      (context, "-count.b",       -5);
            Expect      (context, "count.w + 1",    0x2006);
            Expect      (context, "count",          0x0300);
            Expect      (context, "300.b",          0x05);
            Expect      (context, "$300.W",         0x2005);
            ExpectError (context, "count.s",        "text");
        }



        TEST_METHOD (Symbols)
        {
            MockExpressionContext context;



            Expect      (context, "HOME",     0xFC58);
            Expect      (context, "home+1",   0xFC59);
            Expect      (context, "COUT-HOME", 0x195);
            ExpectError (context, "NOSUCH",   "NOSUCH");

            context.symbols["@1"] = 0x0300;
            Expect      (context, "@1+2",     0x302);
            ExpectError (context, "@",        "@n");
            ExpectError (context, "@9",       "@9");
        }



        //  A defined symbol comes before a register and a hex number, and @
        //  and a register's name is the register in every syntax.
        TEST_METHOD (SymbolsBeforeRegistersAndNumbers)
        {
            MockExpressionContext  appleWin;
            MockExpressionContext  winDbg;



            winDbg.syntax = NumberSyntax::WinDbg;

            appleWin.symbols["X"]   = 0x1234;
            appleWin.symbols["BAD"] = 0x0800;
            winDbg.symbols["X"]     = 0x1234;

            Expect      (appleWin, "X",    0x1234);
            Expect      (appleWin, "@X",   0x01);
            Expect      (appleWin, "@x+1", 0x02);
            Expect      (appleWin, "BAD",  0x0800);
            Expect      (appleWin, "$BAD", 0x0BAD);
            Expect      (appleWin, "Y",    0x02);
            Expect      (appleWin, "@P",   0x30);
            Expect      (appleWin, "@S",   0xFF);
            Expect      (appleWin, "@PC",  0x0300);
            ExpectError (appleWin, "@Q",   "@A, @X, @Y, @P, @S and @PC");

            Expect      (winDbg,   "X",    0x1234);
            Expect      (winDbg,   "@x",   0x01);
            Expect      (winDbg,   "a",    0x0A);
            Expect      (winDbg,   "@a",   0x41);
            Expect      (winDbg,   "@sp",  0xFF);
            Expect      (winDbg,   "@s",   0xFF);
            Expect      (winDbg,   "@fl",  0x30);
            ExpectError (winDbg,   "@q",   "@a, @x, @y, @sp, @pc and @fl");
        }



        //  A name not found among the symbols is not looked up again until
        //  the symbol revision changes.
        TEST_METHOD (ANameNotASymbolIsLookedUpAgainOnlyAfterTheSymbolsChange)
        {
            MockExpressionContext  context;
            Expression             expression;
            std::string            error;
            int32_t                value = 0;
            HRESULT                hr    = S_OK;



            context.revision = 1;

            hr = DebugExpressionEvaluator::Parse ("X", expression, error);
            Assert::AreEqual (S_OK, hr);

            hr = DebugExpressionEvaluator::Evaluate (expression, context, value, error);
            Assert::AreEqual (S_OK, hr);
            Assert::AreEqual (0x01, value, L"no symbol X, so the register");

            context.symbols["X"] = 0x1234;

            hr = DebugExpressionEvaluator::Evaluate (expression, context, value, error);
            Assert::AreEqual (S_OK, hr);
            Assert::AreEqual (0x01, value, L"the same revision, so no lookup");

            context.revision = 2;

            hr = DebugExpressionEvaluator::Evaluate (expression, context, value, error);
            Assert::AreEqual (S_OK, hr);
            Assert::AreEqual (0x1234, value, L"a new revision, so the symbol");
        }



        TEST_METHOD (Errors)
        {
            MockExpressionContext context;



            ExpectError (context, "",         "incomplete");
            ExpectError (context, "3+",       "incomplete");
            ExpectError (context, "(3",       "parentheses");
            ExpectError (context, "3)",       "parentheses");
            ExpectError (context, "10/0",     "divides by zero");
            ExpectError (context, "10%0",     "divides by zero");
            ExpectError (context, "$",        "column");
            ExpectError (context, "#12G",     "hex");
            ExpectError (context, "3G",       "hex");
            ExpectError (context, "3 4",      "operator");
            ExpectError (context, "'A",       "'c'");
            ExpectError (context, "123456789", "hex");
        }



        //  A result past 32 bits is an error, never a wrapped value or a
        //  hardware fault; checking a condition passes it, as it passes a
        //  zero divisor, since the values at a hit can differ.
        TEST_METHOD (OverflowIsAnError)
        {
            MockExpressionContext  context;
            Expression             expression;
            std::string            error;
            int32_t                value = 0;
            HRESULT                hr    = S_OK;



            ExpectError (context, "10000*10000",       "overflows");
            ExpectError (context, "7FFFFFFF+1",        "overflows");
            ExpectError (context, "0-7FFFFFFF-2",      "overflows");
            ExpectError (context, "-80000000",         "overflows");
            ExpectError (context, "80000000/FFFFFFFF", "overflows");
            Expect      (context, "80000000%FFFFFFFF", 0);
            Expect      (context, "FFFFFFFF+1",        0);

            hr = DebugExpressionEvaluator::Parse ("10000*10000", expression, error);
            Assert::AreEqual (S_OK, hr);

            hr = DebugExpressionEvaluator::Evaluate (expression, context, value, error, EvaluationMode::Check);
            Assert::AreEqual (S_OK, hr, L"a check passes an overflow");
        }



        TEST_METHOD (ParsedOnce_EvaluatedAgainstCurrentState)
        {
            MockExpressionContext context;
            Expression            expression;
            std::string           error;
            int32_t               value = 0;
            HRESULT               hr    = S_OK;



            hr = DebugExpressionEvaluator::Parse ("A=0", expression, error);
            Assert::AreEqual (S_OK, hr);
            Assert::IsFalse  (expression.postfix.empty());

            hr = DebugExpressionEvaluator::Evaluate (expression, context, value, error);
            Assert::AreEqual (S_OK, hr);
            Assert::AreEqual (0,    value);

            context.registers["A"] = 0;

            hr = DebugExpressionEvaluator::Evaluate (expression, context, value, error);
            Assert::AreEqual (S_OK, hr);
            Assert::AreEqual (1,    value);
        }
    };
}
