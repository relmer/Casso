#include "Pch.h"

#include "Debugger/Pascal/PascalExpressionParser.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionParserTests
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalExpressionParserTests)
    {
    public:

        using Kind = PascalSyntax::Kind;

        static PascalSyntax Parse (const std::string & text)
        {
            PascalSyntax  syntax;
            std::string   error;
            bool          isParsed = PascalExpressionParser::TryParse (text, syntax, error);



            Assert::IsTrue (isParsed, TextEncoding::NarrowToWide (text + ": " + error).c_str());
            return syntax;
        }

        //  Every operator with parentheses around its operands.
        static std::string Describe (const PascalSyntax & syntax)
        {
            std::string  parts;



            for (const PascalSyntax & part : syntax.parts)
            {
                parts += (parts.empty() ? "" : ",") + Describe (part);
            }

            switch (syntax.kind)
            {
            case Kind::Nil:        return "NIL";
            case Kind::Identifier: return syntax.identifier;
            case Kind::Index:      return Describe (syntax.parts[0]) + "[" + Describe (syntax.parts[1]) + "]";
            case Kind::Field:      return Describe (syntax.parts[0]) + "." + syntax.identifier;
            case Kind::Deref:      return Describe (syntax.parts[0]) + "^";
            case Kind::Call:       return syntax.identifier + "(" + parts + ")";
            case Kind::Set:        return "[" + parts + "]";
            case Kind::Range:      return Describe (syntax.parts[0]) + ".." + Describe (syntax.parts[1]);
            case Kind::Unary:      return std::string ("(") + PascalOperators::GetText (syntax.op) + " " + Describe (syntax.parts[0]) + ")";
            case Kind::Binary:     return "(" + Describe (syntax.parts[0]) + " " + PascalOperators::GetText (syntax.op) + " " + Describe (syntax.parts[1]) + ")";

            case Kind::Constant:
                switch (syntax.constant.kind)
                {
                case PascalConstant::Kind::Real:        return std::format ("{:g}", syntax.constant.real);
                case PascalConstant::Kind::String:      return "'" + syntax.constant.text + "'";
                case PascalConstant::Kind::LongInteger: return syntax.constant.text + "L";
                default:                                return (syntax.constant.type == PascalTypes::kChar) ? std::string ("#") + (char) syntax.constant.ordinal : std::to_string (syntax.constant.ordinal);
                }
            }

            return "?";
        }

        static void Check (const char * text, const char * expected)
        {
            Assert::AreEqual (std::string (expected), Describe (Parse (text)), TextEncoding::NarrowToWide (text).c_str());
        }

        TEST_METHOD (A_variable_and_its_parts)
        {
            Check ("count",               "COUNT");
            Check ("LIST[3]",             "LIST[3]");
            Check ("GRID[I, J+1]",        "GRID[I][(J + 1)]");
            Check ("HEAD^.NEXT^.VALUE",   "HEAD^.NEXT^.VALUE");
            Check ("ROOM[2].NAME[1]",     "ROOM[2].NAME[1]");
            Check ("INPUT^",              "INPUT^");
        }

        //  NOT, then the multiplying operators, then the adding ones, then the
        //  relations.
        TEST_METHOD (The_operators_have_the_precedence_of_Pascal)
        {
            Check ("A+B*C",                       "(A + (B * C))");
            Check ("(A+B)*C",                     "((A + B) * C)");
            Check ("A-B-C",                       "((A - B) - C)");
            Check ("A DIV B MOD C / D",           "(((A DIV B) MOD C) / D)");
            Check ("A OR B AND NOT C",            "(A OR (B AND (NOT C)))");
            Check ("(A > 1) AND (B <= 2)",        "((A > 1) AND (B <= 2))");
            Check ("A = B + 1",                   "(A = (B + 1))");
            Check ("A <> B",                      "(A <> B)");
            Check ("A >= B",                      "(A >= B)");
            Check ("A < B",                       "(A < B)");
            Check ("-A + B",                      "((- A) + B)");
            Check ("-(A * B)",                    "(- (A * B))");
            Check ("CH IN ['A'..'Z', '_']",       "(CH IN [#A..#Z,#_])");
        }

        TEST_METHOD (The_constants)
        {
            Check ("12",            "12");
            Check ("$1F",           "31");
            Check ("1.5",           "1.5");
            Check ("2.5E3",         "2500");
            Check ("1E-2",          "0.01");
            Check ("'A'",           "#A");
            Check ("'IT''S'",       "'IT'S'");
            Check ("''",            "''");
            Check ("NIL",           "NIL");
            Check ("nil",           "NIL");
            Check ("TRUE",          "TRUE");
            Check ("[]",            "[]");
            Check ("[1, 3..5]",     "[1,3..5]");
            Check ("32767",         "32767");
            Check ("32768",         "32768L");
            Check ("123456789012",  "123456789012L");
            Check ("ORD('A') + 1",  "(ORD(#A) + 1)");
        }

        TEST_METHOD (An_error_has_its_column)
        {
            const std::pair<const char *, const char *>  kErrors[] =
            {
                { "A + ",       "A value is missing at column 5." },
                { "",           "A value is missing at column 1." },
                { "LIST[3",     "] is missing at column 7." },
                { "(A + B",     ") is missing at column 7." },
                { "A B",        "An operator is missing before B at column 3." },
                { "A + AND",    "There is AND in place of a value at column 5." },
                { "A = 'B",     "The closing quote is missing at column 7." },
                { "A.",         "A field is missing at column 3." },
                { "A = B = C",  "An operator is missing before = at column 7." },
            };



            for (const auto & [text, expected] : kErrors)
            {
                PascalSyntax  syntax;
                std::string   error;



                Assert::IsFalse  (PascalExpressionParser::TryParse (text, syntax, error), TextEncoding::NarrowToWide (text).c_str());
                Assert::AreEqual (std::string (expected), error, TextEncoding::NarrowToWide (text).c_str());
            }
        }

        TEST_METHOD (Many_parentheses_are_an_error)
        {
            constexpr size_t  kCount = 5000;

            PascalSyntax  syntax;
            std::string   error;



            Assert::IsFalse (PascalExpressionParser::TryParse (std::string (kCount, '(') + "A" + std::string (kCount, ')'), syntax, error));
            Assert::IsTrue  (error.contains ("too many parentheses"));

            for (const char * unit : { "NOT ", "A[", "[", "ABS(" })
            {
                std::string  text;



                for (size_t i = 0; i < kCount; i++)
                {
                    text += unit;
                }

                Assert::IsFalse (PascalExpressionParser::TryParse (text, syntax, error), TextEncoding::NarrowToWide (unit).c_str());
            }
        }

        TEST_METHOD (The_identifiers_are_all_but_the_fields)
        {
            std::vector<std::string>  identifiers;



            Parse ("A.B + C[D]^ + ORD (E)").AddIdentifiers (identifiers);

            for (const char * each : { "A", "C", "D", "E" })
            {
                Assert::IsTrue (std::ranges::contains (identifiers, each), TextEncoding::NarrowToWide (each).c_str());
            }

            Assert::IsFalse (std::ranges::contains (identifiers, "B"));
        }
    };
}
