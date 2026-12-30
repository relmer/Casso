#include "Pch.h"

#include "Debugger/Pascal/PascalIdentifiers.h"
#include "Debugger/Pascal/PascalLabeler.h"
#include "DebuggerTests/Pascal/PascalDecompileRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUserLabelsTests
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalUserLabelsTests)
    {
    public:

        using Rig  = PascalDecompileRig;
        using Kind = UserLabel::Kind;

        //  G3 is a pointer to a record of three words, and G5, G6, and G7 are words.
        //  PROC2 has a parameter and a local.
        static PascalDecompiledText Decompile (std::span<const UserLabel> labels = {})
        {
            return Rig::Decompile ({ PCodeText::Make ("SLDO 3; INC 2; SLDC 7; STO; SLDO 3; SLDO 3; SIND 2; SLDC 1; ADI; STO; SLDC 1; CLP 2; SLDO 5; SRO 6; SLDC 4; SRO 7; RBP 0", 0, 2, 5),
                                     PCodeText::Make ("SLDL 1; STL 2; SLDL 2; SRO 5; RNP 0", 1, 1, 1) }, "TEST", labels);
        }

        static int GetScope (const PascalDecompiledText & text, int procedure)
        {
            return text.declarations.FindScope (1, procedure);
        }

        //  What a command does with a target, an identifier, and a type.
        static bool TryAdd (std::vector<UserLabel> & ioLabels, int procedure, const std::string & target, const std::string & identifier, const std::string & type, std::string & outError)
        {
            PascalDecompiledText  text  = Decompile (ioLabels);
            UserLabel             label;



            if (!PascalLabeler::TryFind (text.generated, text.declarations, GetScope (text, procedure), target, label, outError))
            {
                return false;
            }

            label.identifier = identifier;
            label.type       = type;

            if (!PascalLabeler::TryCheck (text.generated, ioLabels, label, outError))
            {
                return false;
            }

            ioLabels.push_back (label);
            return true;
        }

        static void Add (std::vector<UserLabel> & ioLabels, int procedure, const std::string & target, const std::string & identifier, const std::string & type = std::string())
        {
            std::string  error;
            bool         isAdded = TryAdd (ioLabels, procedure, target, identifier, type, error);



            Assert::IsTrue (isAdded, TextEncoding::NarrowToWide (target + ": " + error).c_str());
        }

        static void CheckNotAdded (std::vector<UserLabel> labels, int procedure, const std::string & target, const std::string & identifier, const std::string & type, const std::string & expected)
        {
            std::string  error;
            bool         isAdded = TryAdd (labels, procedure, target, identifier, type, error);



            Assert::IsFalse  (isAdded, TextEncoding::NarrowToWide (target + " " + identifier).c_str());
            Assert::AreEqual (expected, error);
        }

        //  Labels change what a line has, not which line it is.
        static void CheckLines (const PascalDecompiledText & text)
        {
            PascalDecompiledText  plain = Decompile();



            Assert::AreEqual (plain.lines.size(), text.lines.size());
            Assert::IsTrue   (!plain.ranges.empty() && plain.ranges.size() == text.ranges.size());

            for (size_t i = 0; i < plain.ranges.size(); i++)
            {
                Assert::AreEqual (plain.ranges[i].line, text.ranges[i].line);
            }
        }

        TEST_METHOD (Labels_take_the_place_of_the_decompilers_identifiers)
        {
            std::vector<UserLabel>  labels;
            PascalDecompiledText    text;



            Add (labels, 2, "PROC2",     "SETSCORE");
            Add (labels, 2, "P1",        "NEW_SCORE");
            Add (labels, 2, "L2",        "COPY1");
            Add (labels, 1, "G5",        "SCORE");
            Add (labels, 1, "G3",        "PLAYER");
            Add (labels, 1, "PLAYER^.R1F2", "LEVEL");
            text = Decompile (labels);

            Rig::CheckHas (text, "PROCEDURE SETSCORE (NEW_SCORE : INTEGER);\nVAR COPY1 : INTEGER;\nBEGIN\n  COPY1 := NEW_SCORE;\n  SCORE := COPY1\nEND;\n");
            Rig::CheckHas (text, "PLAYER^.LEVEL := 7;\n");
            Rig::CheckHas (text, "SETSCORE (1);\n");
            Rig::CheckHas (text, "LEVEL : INTEGER");
            CheckLines (text);
            Assert::AreEqual (std::string ("SETSCORE"), text.declarations.scopes[(size_t) GetScope (text, 2)].identifier);
            Assert::AreEqual (std::string ("PROC2"),    text.generated.scopes[(size_t) GetScope (text, 2)].identifier);
        }

        TEST_METHOD (A_type_with_more_words_has_those_of_the_variables_after_it)
        {
            std::vector<UserLabel>  labels;
            PascalDecompiledText    text;



            Add (labels, 1, "G5", "SCORES", "ARRAY[1..2] OF INTEGER");
            Add (labels, 1, "G7", "ISDONE", "BOOLEAN");
            text = Decompile (labels);

            Rig::CheckHas (text, "SCORES : ARRAY[1..2] OF INTEGER;\n\n");
            Rig::CheckHas (text, "ISDONE : BOOLEAN;\n");
            Rig::CheckHas (text, "SCORES[2] := SCORES[1]");
            Assert::IsFalse (Rig::Join (text).contains ("G6"));
            CheckLines (text);
        }

        TEST_METHOD (A_type_with_fewer_words_has_the_rest_after_it)
        {
            std::vector<UserLabel>  labels;
            PascalDeclarations      declarations = Decompile().declarations;
            UserLabel               label;
            std::string             error;
            int                     scope        = declarations.FindScope (1, 1);
            int                     index        = declarations.types.MakeSubrange (PascalTypes::kInteger, 1, 3);
            auto                  & variables    = declarations.scopes[(size_t) scope].variables;
            auto                    found        = std::ranges::find (variables, 5, &PascalVariable::offset);



            found->type = declarations.types.MakeArray (index, PascalTypes::kInteger, false);
            variables.erase (found + 1, variables.end());

            Assert::IsTrue (PascalLabeler::TryFind (declarations, declarations, scope, "G5", label, error));
            label.identifier = "FIRST";
            label.type       = "INTEGER";
            labels.push_back (label);
            PascalLabeler::Apply (labels, declarations);

            Assert::AreEqual (std::string ("FIRST"), variables[variables.size() - 2].identifier);
            Assert::AreEqual (std::string ("G6"),    variables.back().identifier);
            Assert::AreEqual (2,                     declarations.types.Get (variables.back().type).size);
        }

        TEST_METHOD (A_label_with_a_type_the_words_cannot_have_is_not_accepted)
        {
            std::vector<UserLabel>  labels;



            CheckNotAdded ({ }, 2, "P1",    "",     "REAL",                      "REAL is 2 words, and there is 1.");
            CheckNotAdded ({ }, 1, "G7",    "",     "ARRAY[1..9] OF INTEGER",    "ARRAY[1..9] OF INTEGER is 9 words, and there is 1.");
            CheckNotAdded ({ }, 1, "PROC2", "MAIN", "INTEGER",                   "A procedure has no type.");

            Add (labels, 1, "G6", "NEXT");
            CheckNotAdded (labels, 1, "G5", "", "REAL", "REAL is 2 words, and NEXT is in one of them.");
        }

        TEST_METHOD (An_identifier_the_program_cannot_have_is_not_accepted)
        {
            std::vector<UserLabel>  labels;



            CheckNotAdded ({ }, 1, "G5", "2ND",      "", "2ND isn't a Pascal identifier. Use a letter, and then letters, digits, or underscores.");
            CheckNotAdded ({ }, 1, "G5", "MY SCORE", "", "MY SCORE isn't a Pascal identifier. Use a letter, and then letters, digits, or underscores.");
            CheckNotAdded ({ }, 1, "G5", "BEGIN",    "", "Pascal has BEGIN already.");
            CheckNotAdded ({ }, 1, "G5", "writeln",  "", "Pascal has writeln already.");
            CheckNotAdded ({ }, 1, "G5", "G6",       "", "The program has G6 already.");
            CheckNotAdded ({ }, 1, "G5", "PROC2",    "", "The program has PROC2 already.");
            CheckNotAdded ({ }, 1, "G5", "L2",       "", "The program has L2 already.");

            Add (labels, 1, "G5", "HIGHSCORE1");
            CheckNotAdded (labels, 1, "G6", "HIGH_SCORE2", "", "HIGH_SCORE2 and HIGHSCORE1 are the same to Pascal, which reads only the first 8 characters.");
        }

        TEST_METHOD (Every_reserved_word_is_predeclared)
        {
            for (const char * word : { "AND", "ARRAY", "BEGIN", "CASE", "END", "FUNCTION", "WITH", "INTEGER", "STRING", "TRUE", "NIL", "CONCAT", "implementation" })
            {
                Assert::IsTrue (PascalIdentifiers::IsPredeclared (word), TextEncoding::NarrowToWide (word).c_str());
            }

            Assert::IsFalse (PascalIdentifiers::IsPredeclared ("SCORE"));
        }

        TEST_METHOD (A_target_is_found_by_its_number_its_identifier_or_its_procedure)
        {
            PascalDecompiledText  text  = Decompile();
            UserLabel             label;
            std::string           error;



            Assert::IsTrue   (PascalLabeler::TryFind (text.generated, text.declarations, -1, "1.2", label, error));
            Assert::IsTrue   (label.kind == Kind::Procedure);
            Assert::AreEqual (2, label.procedure);

            Assert::IsTrue   (PascalLabeler::TryFind (text.generated, text.declarations, GetScope (text, 1), "PROC2.L2", label, error));
            Assert::IsTrue   (label.kind == Kind::Variable);
            Assert::AreEqual (2, label.offset);

            Assert::IsTrue   (PascalLabeler::TryFind (text.generated, text.declarations, GetScope (text, 1), "R1F2", label, error));
            Assert::IsTrue   (label.kind == Kind::Field);
            Assert::AreEqual (3,                 label.offset);
            Assert::AreEqual (std::string ("^"), label.path);

            Assert::IsFalse  (PascalLabeler::TryFind (text.generated, text.declarations, GetScope (text, 1), "L2", label, error));
            Assert::AreEqual (std::string ("The program has no L2."), error);
            Assert::IsFalse  (PascalLabeler::TryFind (text.generated, text.declarations, GetScope (text, 1), "1.9", label, error));
            Assert::AreEqual (std::string ("There is no procedure 1.9."), error);
            Assert::IsFalse  (PascalLabeler::TryFind (text.generated, text.declarations, GetScope (text, 1), "G3^.X", label, error));
            Assert::AreEqual (std::string ("There is no field X."), error);
        }

        TEST_METHOD (Labels_are_for_the_code_file_they_were_made_for)
        {
            PascalUserLabels  labels;
            UserLabel         label;



            label.segment    = 1;
            label.procedure  = 2;
            label.identifier = "SETSCORE";
            labels.Set ("AAAA", label);

            Assert::AreEqual ((size_t) 1, labels.Find ("AAAA").size());
            Assert::AreEqual ((size_t) 0, labels.Find ("BBBB").size());

            label.identifier = "ADDSCORE";
            labels.Set ("AAAA", label);
            Assert::AreEqual ((size_t) 1, labels.Find ("AAAA").size());
            Assert::IsNotNull (labels.Find ("AAAA", label));
            Assert::AreEqual (std::string ("ADDSCORE"), labels.Find ("AAAA", label)->identifier);

            Assert::IsFalse (labels.Remove ("BBBB", label));
            Assert::IsTrue  (labels.Remove ("AAAA", label));
            Assert::IsFalse (labels.Remove ("AAAA", label));
            Assert::IsTrue  (labels.GetAll().empty());
        }

        TEST_METHOD (Every_kind_has_text)
        {
            for (int i = 0; i < (int) Kind::Count_; i++)
            {
                Assert::IsTrue (UserLabel::FindKind (UserLabel::GetKindText ((Kind) i)) == (Kind) i);
            }

            Assert::IsFalse (UserLabel::FindKind ("other").has_value());
        }
    };
}
