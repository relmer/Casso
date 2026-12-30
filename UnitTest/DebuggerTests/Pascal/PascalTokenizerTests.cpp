#include "Pch.h"
#include "Debugger/Pascal/PascalTokenizer.h"
#include "Debugger/Pascal/PCodeCalleeTable.h"
#include "Debugger/Pascal/PCodeStackTracker.h"
#include "DebuggerTests/Pascal/PascalListingRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTokenizerTests
//
//  The tokens of a listing's lines, and the evaluation stack over p-code.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalTokenizerTests)
    {
    public:

        static std::string Join (PascalTokenizer & tokenizer, const std::string & line)
        {
            std::vector<PascalToken>  tokens;
            std::string               text;



            tokenizer.Tokenize (line, tokens);

            for (const PascalToken & token : tokens)
            {
                text += (text.empty() ? "" : "|") + token.text;
            }

            return text;
        }

        TEST_METHOD (A_line_is_split_into_its_tokens)
        {
            PascalTokenizer  tokenizer;



            Assert::AreEqual (std::string ("IF|A_1|<=|10|THEN|B|:=|IT'S|;"), Join (tokenizer, "  if A_1<=10 then b:='IT''S';"));
            Assert::AreEqual (std::string ("X|[|1|..|5|]"),                     Join (tokenizer, "x[1..5]"));
            Assert::AreEqual (std::string(),                                    Join (tokenizer, "   "));
        }

        TEST_METHOD (A_comment_goes_on_over_lines)
        {
            PascalTokenizer  tokenizer;



            Assert::AreEqual (std::string ("A"),   Join (tokenizer, "A (* one"));
            Assert::AreEqual (std::string(),       Join (tokenizer, "B two } C"));
            Assert::AreEqual (std::string ("D"),   Join (tokenizer, "three *) D"));
            Assert::AreEqual (std::string ("E|F"), Join (tokenizer, "E { x (* } F"));
        }

        TEST_METHOD (Eight_letters_of_an_identifier_count)
        {
            Assert::AreEqual (std::string ("ABCDEFGH"), PascalTokenizer::GetSignificant ("ABCDEFGHIJ"));
            Assert::AreEqual (std::string ("AB"),       PascalTokenizer::GetSignificant ("A_B"));
        }

        TEST_METHOD (The_stack_is_empty_between_statements)
        {
            PascalCodeImage         image   = PascalListingRig::MakeImage (PascalListingRig::MakeSegment());
            PCodeCalleeTable        callees;
            PCodeStackTracker       tracker (callees, 1);
            std::vector<PCodeLine>  lines;
            std::vector<bool>       empties;



            callees.AddSegment (*image.FindSegment (1));
            image.FindSegment (1)->GetInstructions (2, lines);
            Assert::IsTrue (lines.size() > 1);

            for (const PCodeLine & line : lines)
            {
                empties.push_back (tracker.IsEmpty());
                tracker.Run (line);
            }

            //  X, 2, the sum, the store, and the return.
            empties.resize (5);
            Assert::IsTrue (empties == std::vector<bool> { true, false, false, false, true });
        }

        TEST_METHOD (A_callee_is_a_procedure_of_the_program_or_of_the_system)
        {
            PascalCodeImage     image   = PascalListingRig::MakeImage (PascalListingRig::MakeSegment());
            PCodeCalleeTable    callees;



            callees.AddSegment (*image.FindSegment (1));

            Assert::IsTrue   (callees.Find (1, 2).has_value());
            Assert::IsFalse  (callees.Find (1, 9).has_value());
            Assert::IsFalse  (callees.Find (9, 1).has_value());
            Assert::IsTrue   (callees.Find (0, 19).has_value());
            Assert::IsNotNull (PCodeSystemCall::Find (0, 19));
            Assert::IsNull    (PCodeSystemCall::Find (0, 99));
        }
    };
}
