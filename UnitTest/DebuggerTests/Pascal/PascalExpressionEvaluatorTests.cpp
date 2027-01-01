#include "Pch.h"

#include "Debugger/Pascal/PascalDeclarationParser.h"
#include "Debugger/Pascal/PascalExpressionEvaluator.h"
#include "Debugger/Pascal/PascalExpressionParser.h"
#include "DebuggerTests/Pascal/PascalListingRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluatorTests
//
//  A program and its procedure, each with a variable X, and memory with a value for
//  each variable.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalExpressionEvaluatorTests)
    {
    public:

        struct MockContext : IPascalExpressionContext
        {
            static constexpr Word  kBase = 0x1000;
            static constexpr Word  kMp   = 0x2000;
            static constexpr Word  kNode = 0x3000;

            std::shared_ptr<const PascalDeclarations>  declarations = std::make_shared<const PascalDeclarations> (PascalDeclarationParser::Parse (PascalListingRig::Read (MakeListing())));
            std::map<Word, Word>                       words;
            int                                        scope        = -1;

            MockContext()
            {
                scope = declarations->FindScope (1, 2);
                Assert::IsTrue (scope >= 0, L"the procedure has no scope");

                Set ("X",      { 5 });
                Set ("COUNT",  { 7 });
                Set ("BIG",    { 32767 });
                Set ("DONE",   { 1 });
                Set ("CH",     { 'K' });
                Set ("HUE",    { 2 });
                Set ("TINTS",  { 0x0005 });
                Set ("WHO",    { 0x4B03, 0x5941, 0 });
                Set ("HEAD",   { kNode });
                Set ("NONE",   { 0 });
                Set ("RATE",   { 0x0000, 0x3FC0 });
                Set ("LIST",   { 10, 20, 30, 40, 50 });
                Set ("FLAGS",  { 0x0075 });
                Set ("LONG",   { 0x0000, 0x0000, 0x1234, 0x5678 });

                words[kNode]     = (Word) -5;
                words[kNode + 2] = 0;
            }

            static std::string MakeListing()
            {
                using Rig = PascalListingRig;

                return Rig::MakeRow (1,  1, 1, {}, 1,   "PROGRAM P;")                                          +
                       Rig::MakeRow (2,  1, 1, {}, 3,   "CONST MOST = 5; GREETING = 'HI';")                    +
                       Rig::MakeRow (3,  1, 1, {}, 3,   "TYPE LINK = ^NODE;")                                  +
                       Rig::MakeRow (4,  1, 1, {}, 3,   "     NODE = RECORD VALUE : INTEGER; NEXT : LINK END;") +
                       Rig::MakeRow (5,  1, 1, {}, 3,   "     COLOR = (RED, GREEN, BLUE);")                    +
                       Rig::MakeRow (6,  1, 1, {}, 3,   "VAR X, COUNT, BIG : INTEGER; DONE : BOOLEAN;")         +
                       Rig::MakeRow (7,  1, 1, {}, 7,   "    CH : CHAR; HUE : COLOR; TINTS : SET OF COLOR;")    +
                       Rig::MakeRow (8,  1, 1, {}, 10,  "    WHO : STRING[5]; HEAD, NONE : LINK; RATE : REAL;") +
                       Rig::MakeRow (9,  1, 1, {}, 17,  "    LIST : ARRAY[1..5] OF INTEGER;")                   +
                       Rig::MakeRow (10, 1, 1, {}, 22,  "    FLAGS : PACKED RECORD A, B : 0..7; C : BOOLEAN END;") +
                       Rig::MakeRow (11, 1, 1, {}, 23,  "    LONG : INTEGER[12];")                              +
                       Rig::MakeRow (12, 1, 2, {}, 1,   "PROCEDURE Q;")                                        +
                       Rig::MakeRow (13, 1, 2, {}, 1,   "VAR X : REAL;")                                       +
                       Rig::MakeRow (14, 1, 2, 0,  0,   "BEGIN")                                               +
                       Rig::MakeRow (15, 1, 2, 0,  0,   "END;")                                                +
                       Rig::MakeRow (16, 1, 1, 0,  0,   "BEGIN")                                               +
                       Rig::MakeRow (17, 1, 1, 0,  0,   "END.");
            }

            //  A variable of the program.
            void Set (const char * identifier, std::initializer_list<int> values)
            {
                std::optional<PascalDeclarations::Found>  found   = declarations->FindVariable (declarations->FindScope (1, 1), identifier);
                Word                                      address = 0;



                Assert::IsTrue (found.has_value(), TextEncoding::NarrowToWide (identifier).c_str());
                address = (Word) (kBase + 2 * found->variable->offset);

                for (int value : values)
                {
                    words[address]  = (Word) value;
                    address        += 2;
                }
            }

            const std::shared_ptr<const PascalDeclarations> & GetDeclarations() const override { return declarations; }
            int                                               GetScope       () const override { return scope; }

            bool TryFindVariable (const std::string & identifier, PascalPlace & outPlace, std::string & outError) const override
            {
                std::optional<PascalDeclarations::Found>  found = declarations->FindVariable (scope, identifier);



                if (!found.has_value())
                {
                    outError = identifier + " isn't declared here.";
                    return false;
                }

                outPlace = { .type = found->variable->type, .address = (Word) ((found->scope->isGlobal ? kBase : kMp) + 2 * found->variable->offset) };
                return true;
            }

            bool TryDeref (const PascalPlace & pointer, PascalPlace & outPlace, std::string & outError) const override
            {
                std::vector<Word>  target;



                if (!TryRead (pointer, target) || target[0] == 0)
                {
                    outError = "The pointer is NIL.";
                    return false;
                }

                outPlace = { .type = declarations->types.Get (pointer.type).base, .address = target[0] };
                return true;
            }

            bool TryRead (const PascalPlace & place, std::vector<Word> & outWords) const override
            {
                int  size = declarations->types.Get (place.type).size;



                outWords.clear();

                for (int i = 0; i < (std::max) (size, 1); i++)
                {
                    auto  found = words.find ((Word) (place.address + 2 * i));



                    outWords.push_back ((found != words.end()) ? found->second : (Word) 0);
                }

                return true;
            }
        };

        static void Check (const MockContext & context, const char * text, const char * expected, const char * type)
        {
            PascalSyntax  syntax;
            PascalValue   value;
            std::string   error;
            std::wstring  label       = TextEncoding::NarrowToWide (text);
            bool          isParsed    = PascalExpressionParser::TryParse (text, syntax, error);
            bool          isEvaluated = isParsed && PascalExpressionEvaluator (context).TryEvaluate (syntax, value, error);



            Assert::IsTrue   (isEvaluated, (label + L": " + TextEncoding::NarrowToWide (error)).c_str());
            Assert::AreEqual (std::string (expected), value.GetText     (context.declarations->types), label.c_str());
            Assert::AreEqual (std::string (type),     value.GetTypeText (context.declarations->types), label.c_str());
        }

        static void CheckError (const MockContext & context, const char * text, const char * expected)
        {
            PascalSyntax  syntax;
            PascalValue   value;
            std::string   error;
            std::wstring  label = TextEncoding::NarrowToWide (text);



            Assert::IsTrue   (PascalExpressionParser::TryParse (text, syntax, error), label.c_str());
            Assert::IsFalse  (PascalExpressionEvaluator (context).TryEvaluate (syntax, value, error), label.c_str());
            Assert::AreEqual (std::string (expected), error, label.c_str());
        }

        TEST_METHOD (Integer_arithmetic_has_16_bits)
        {
            MockContext  context;



            Check (context, "COUNT + 2",         "9",       "INTEGER");
            Check (context, "COUNT - 10",        "-3",      "INTEGER");
            Check (context, "COUNT * 3",         "21",      "INTEGER");
            Check (context, "BIG + 1",           "-32768",  "INTEGER");
            Check (context, "COUNT DIV 2",       "3",       "INTEGER");
            Check (context, "-COUNT DIV 2",      "-3",      "INTEGER");
            Check (context, "COUNT MOD 4",       "3",       "INTEGER");
            Check (context, "(-7) MOD 4",        "3",       "INTEGER");
            Check (context, "-COUNT",            "-7",      "INTEGER");
            Check (context, "MOST",              "5",       "INTEGER");
        }

        TEST_METHOD (A_real_operand_makes_a_REAL)
        {
            MockContext  context;



            Check (context, "RATE",              "1.50000", "REAL");
            Check (context, "RATE + COUNT",      "8.50000", "REAL");
            Check (context, "RATE * 2",          "3.00000", "REAL");
            Check (context, "COUNT / 2",         "3.50000", "REAL");
            Check (context, "-RATE",             "-1.50000", "REAL");
            Check (context, "ROUND (RATE)",      "2",       "INTEGER");
            Check (context, "TRUNC (RATE)",      "1",       "INTEGER");
            Check (context, "RATE > 1",          "TRUE",    "BOOLEAN");
        }

        TEST_METHOD (Comparisons_and_BOOLEAN_operators)
        {
            MockContext  context;



            for (const auto & [text, expected] : { std::pair { "COUNT = 7", "TRUE" }, { "COUNT <> 7", "FALSE" }, { "COUNT < 8", "TRUE" }, { "COUNT <= 6", "FALSE" }, { "COUNT > 7", "FALSE" },
                                                   { "COUNT >= 7", "TRUE" }, { "NOT DONE", "FALSE" }, { "DONE AND (CH = 'K')", "TRUE" }, { "(CH = 'J') OR DONE", "TRUE" },
                                                   { "HUE = BLUE", "TRUE" }, { "HUE < GREEN", "FALSE" }, { "WHO = 'KAY'", "TRUE" }, { "WHO > 'KAX'", "TRUE" },
                                                   { "WHO < 'KAY1'", "TRUE" }, { "NONE = NIL", "TRUE" }, { "HEAD <> NIL", "TRUE" }, { "HEAD = NONE", "FALSE" },
                                                   { "GREETING = 'HI'", "TRUE" }, { "(NONE <> NIL) AND (NONE^.VALUE = 1)", "FALSE" }, { "DONE OR (LIST[9] = 0)", "TRUE" } })
            {
                Check (context, text, expected, "BOOLEAN");
            }
        }

        TEST_METHOD (Sets)
        {
            MockContext  context;



            Check (context, "RED IN TINTS",                "TRUE",          "BOOLEAN");
            Check (context, "GREEN IN TINTS",              "FALSE",         "BOOLEAN");
            Check (context, "CH IN ['A'..'Z']",            "TRUE",          "BOOLEAN");
            Check (context, "CH IN []",                    "FALSE",         "BOOLEAN");
            Check (context, "TINTS + [GREEN]",             "[RED..BLUE]", "SET OF COLOR");
            Check (context, "TINTS * [GREEN, BLUE]",       "[BLUE]",        "SET OF COLOR");
            Check (context, "TINTS - [BLUE]",              "[RED]",         "SET OF COLOR");
            Check (context, "TINTS = [RED, BLUE]",         "TRUE",          "BOOLEAN");
            Check (context, "[RED] <= TINTS",              "TRUE",          "BOOLEAN");
            Check (context, "TINTS >= [GREEN]",            "FALSE",         "BOOLEAN");
        }

        TEST_METHOD (The_parts_of_a_variable)
        {
            MockContext  context;



            Check (context, "LIST[3]",           "30",    "INTEGER");
            Check (context, "LIST[COUNT - 5]",   "20",    "INTEGER");
            Check (context, "LIST[MOST]",        "50",    "INTEGER");
            Check (context, "HEAD^.VALUE + 1",   "-4",    "INTEGER");
            Check (context, "HEAD^.NEXT = NIL",  "TRUE",  "BOOLEAN");
            Check (context, "FLAGS.B",           "5",     "0..7");
            Check (context, "FLAGS.C",           "TRUE",  "BOOLEAN");
            Check (context, "WHO[2]",            "'A'",   "CHAR");
            Check (context, "HUE",               "BLUE",  "COLOR");
        }

        TEST_METHOD (The_functions)
        {
            MockContext  context;



            Check (context, "ORD (CH)",          "75",     "INTEGER");
            Check (context, "ORD (HUE)",         "2",      "INTEGER");
            Check (context, "CHR (65)",          "'A'",    "CHAR");
            Check (context, "SUCC (CH)",         "'L'",    "CHAR");
            Check (context, "PRED (HUE)",        "GREEN",  "COLOR");
            Check (context, "ODD (COUNT)",       "TRUE",   "BOOLEAN");
            Check (context, "ABS (HEAD^.VALUE)", "5",      "INTEGER");
            Check (context, "SQR (COUNT)",       "49",     "INTEGER");
            Check (context, "LENGTH (WHO)",      "3",      "INTEGER");
        }

        TEST_METHOD (A_long_integer_has_all_of_its_digits)
        {
            MockContext   context;
            PascalSyntax  syntax;
            PascalValue   value;
            std::string   error;



            Check (context, "100000 * 100000",  "10000000000",  "INTEGER[11]");
            Check (context, "100000 > COUNT",   "TRUE",         "BOOLEAN");
            Assert::IsTrue (PascalExpressionParser::TryParse ("LONG = LONG", syntax, error));
            Assert::IsTrue (PascalExpressionEvaluator (context).TryEvaluate (syntax, value, error), TextEncoding::NarrowToWide (error).c_str());
        }

        //  X is the procedure's REAL, and the program's INTEGER.
        TEST_METHOD (An_identifier_is_the_one_in_scope)
        {
            MockContext  context;



            context.words[(Word) (MockContext::kMp + 2 * 1)] = 0;
            context.words[(Word) (MockContext::kMp + 2 * 2)] = 0x4000;
            Check (context, "X", "2.00000", "REAL");

            context.scope = context.declarations->FindScope (1, 1);
            Check (context, "X", "5", "INTEGER");
        }

        TEST_METHOD (An_expression_with_no_value_has_a_reason)
        {
            MockContext  context;



            CheckError (context, "LIST[COUNT]",        "The index 7 is outside 1..5.");
            CheckError (context, "LIST[CH]",           "The index is CHAR, not 1..5.");
            CheckError (context, "NONE^.VALUE",        "The pointer is NIL.");
            CheckError (context, "NOWHERE + 1",        "NOWHERE isn't declared here.");
            CheckError (context, "HEAD^.SIZE",         "NODE has no field SIZE.");
            CheckError (context, "COUNT DIV 0",        "The expression divides by zero.");
            CheckError (context, "COUNT / 0",          "The expression divides by zero.");
            CheckError (context, "COUNT AND DONE",     "AND needs BOOLEAN values. Put each comparison in parentheses.");
            CheckError (context, "COUNT + CH",         "Can't use + with INTEGER and CHAR.");
            CheckError (context, "HUE = CH",           "Can't use = with COLOR and CHAR.");
            CheckError (context, "Q (1)",              "An expression can't call Q.");
            CheckError (context, "NOT COUNT",          "NOT needs a BOOLEAN value, not INTEGER.");
            CheckError (context, "COUNT^",             "INTEGER isn't a pointer.");
            CheckError (context, "COUNT[1]",           "INTEGER has no elements.");
        }

        TEST_METHOD (A_procedure_with_no_listing_has_no_values)
        {
            MockContext  context;



            context.declarations = nullptr;
            context.scope        = -1;
            CheckError (context, "COUNT", "No listing has the variables of this procedure.");
        }

        TEST_METHOD (A_condition_is_BOOLEAN)
        {
            MockContext                context;
            PascalExpressionEvaluator  evaluator (context);
            PascalSyntax               syntax;
            std::string                error;
            bool                       isTrue = false;



            Assert::IsTrue   (PascalExpressionParser::TryParse ("COUNT = 7", syntax, error));
            Assert::IsTrue   (evaluator.TryTest (syntax, isTrue, error));
            Assert::IsTrue   (isTrue);
            Assert::IsTrue   (PascalExpressionParser::TryParse ("COUNT", syntax, error));
            Assert::IsFalse  (evaluator.TryTest (syntax, isTrue, error));
            Assert::AreEqual (std::string ("The condition is INTEGER, not BOOLEAN."), error);
        }

        TEST_METHOD (Every_operator_has_a_text)
        {
            Assert::IsTrue ((int) PascalOperator::Count_ > 1);

            for (int op = 1; op < (int) PascalOperator::Count_; op++)
            {
                Assert::AreNotEqual (std::string(), std::string (PascalOperators::GetText ((PascalOperator) op)));
            }
        }
    };
}
