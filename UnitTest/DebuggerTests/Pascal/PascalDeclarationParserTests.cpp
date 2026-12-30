#include "Pch.h"
#include "Debugger/Pascal/PascalDeclarationParser.h"
#include "DebuggerTests/Pascal/PascalListingRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParserTests
//
//  Declarations read from a listing, with each variable at its word.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalDeclarationParserTests)
    {
    public:

        using Rig = PascalListingRig;

        //  Declaration lines of the program, each with its offset.
        static std::string MakeProgram (std::initializer_list<std::pair<int, const char *>> lines)
        {
            std::string  text   = Rig::MakeRow (1, 1, 1, {}, 1, "PROGRAM P;");
            int          number = 1;



            for (const auto & [offset, line] : lines)
            {
                text += Rig::MakeRow (++number, 1, 1, {}, offset, line);
            }

            return text + Rig::MakeRow (number + 1, 1, 1, 0, 0, "BEGIN") + Rig::MakeRow (number + 2, 1, 1, 0, 0, "END.");
        }

        static PascalDeclarations Parse (const std::string & text, bool hasProblems = false)
        {
            PascalDeclarations  declarations = PascalDeclarationParser::Parse (Rig::Read (text));
            std::string         problems;



            for (const std::string & problem : declarations.problems)
            {
                problems += problem + "\n";
            }

            Assert::AreEqual (hasProblems, !problems.empty(), TextEncoding::NarrowToWide (problems).c_str());
            return declarations;
        }

        static const PascalVariable & Find (const PascalDeclarations & declarations, int procedure, const char * identifier)
        {
            int                                       scope = declarations.FindScope (1, procedure);
            std::optional<PascalDeclarations::Found>  found = declarations.FindVariable (scope, identifier);



            Assert::IsTrue (found.has_value(), TextEncoding::NarrowToWide (identifier).c_str());
            return *found->variable;
        }

        static void CheckVariable (const PascalDeclarations & declarations, int procedure, const char * identifier, int offset, const char * type)
        {
            const PascalVariable  & variable = Find (declarations, procedure, identifier);
            std::wstring            label    = TextEncoding::NarrowToWide (identifier);



            Assert::AreEqual (offset, variable.offset, label.c_str());
            Assert::AreEqual (std::string (type), declarations.types.GetText (variable.type), label.c_str());
        }

        TEST_METHOD (Variables_are_at_the_words_of_the_listing)
        {
            PascalDeclarations  declarations = Parse (MakeProgram (
            {
                { 3,  "CONST LEN = 12; LOW = -5; MARK = '*';" },
                { 3,  "TYPE COLOR = (RED, GREEN, BLUE);" },
                { 3,  "     NAME = STRING[LEN];" },
                { 3,  "VAR A, B, C : INTEGER;" },
                { 6,  "    TITLE : NAME; HUE : COLOR;" },
                { 14, "    SMALL : LOW..9; BIG : INTEGER[LEN];" },
                { 19, "    TINT : SET OF COLOR;" },
                { 20, "    LAST : ARRAY[COLOR, 'A'..'C'] OF CHAR;" },
            }));



            CheckVariable (declarations, 1, "A",     5,  "INTEGER");
            CheckVariable (declarations, 1, "B",     4,  "INTEGER");
            CheckVariable (declarations, 1, "C",     3,  "INTEGER");
            CheckVariable (declarations, 1, "TITLE", 6,  "NAME");
            CheckVariable (declarations, 1, "HUE",   13, "COLOR");
            CheckVariable (declarations, 1, "SMALL", 14, "-5..9");
            CheckVariable (declarations, 1, "BIG",   15, "INTEGER[12]");
            CheckVariable (declarations, 1, "TINT",  19, "SET OF COLOR");
            CheckVariable (declarations, 1, "LAST",  20, "ARRAY[COLOR, 'A'..'C'] OF CHAR");
            Assert::IsTrue   (declarations.scopes[0].isGlobal);
            Assert::AreEqual (28, declarations.scopes[0].dataSize);
            Assert::AreEqual (2, declarations.FindConstant (0, "BLUE")->ordinal);
            Assert::AreEqual ((int) '*', declarations.FindConstant (0, "MARK")->ordinal);
        }

        //  A structured value parameter is an address, and its copy comes after
        //  the parameters.
        TEST_METHOD (Parameters_are_placed_from_the_last)
        {
            std::string  text =
                Rig::MakeRow (1,  1, 1, {}, 1,  "PROGRAM P;") +
                Rig::MakeRow (2,  1, 1, {}, 3,  "TYPE TITLE = STRING[5];") +
                Rig::MakeRow (3,  1, 2, {}, 1,  "PROCEDURE Q (S1, S2 : TITLE; VAR V : TITLE;") +
                Rig::MakeRow (4,  1, 2, {}, 4,  "             N : INTEGER; X : REAL);") +
                Rig::MakeRow (5,  1, 2, {}, 13, "VAR T : INTEGER;") +
                Rig::MakeRow (6,  1, 3, {}, 3,  "  FUNCTION F (A, B : INTEGER) : REAL;") +
                Rig::MakeRow (7,  1, 3, {}, 5,  "  VAR T : TITLE;") +
                Rig::MakeRow (8,  1, 3, 0,  0,  "  BEGIN CASE A OF 1 : F := 1 END END;") +
                Rig::MakeRow (9,  1, 2, 0,  0,  "BEGIN END;") +
                Rig::MakeRow (10, 1, 1, 0,  0,  "BEGIN END.");
            PascalDeclarations  declarations = Parse (text);
            int                 q            = declarations.FindScope (1, 2);
            int                 f            = declarations.FindScope (1, 3);



            CheckVariable (declarations, 2, "X",  1,  "REAL");
            CheckVariable (declarations, 2, "N",  3,  "INTEGER");
            CheckVariable (declarations, 2, "V",  4,  "TITLE");
            CheckVariable (declarations, 2, "S2", 7,  "TITLE");
            CheckVariable (declarations, 2, "S1", 10, "TITLE");
            CheckVariable (declarations, 2, "T",  13, "INTEGER");
            Assert::IsTrue   (Find (declarations, 2, "V").isByReference);
            Assert::AreEqual (5, Find (declarations, 2, "S2").source);
            Assert::AreEqual (6, Find (declarations, 2, "S1").source);
            Assert::AreEqual (6, declarations.scopes[(size_t) q].parameterSize);
            Assert::AreEqual (7, declarations.scopes[(size_t) q].dataSize);

            CheckVariable (declarations, 3, "B", 3,  "INTEGER");
            CheckVariable (declarations, 3, "A", 4,  "INTEGER");
            CheckVariable (declarations, 3, "F", 1,  "REAL");
            CheckVariable (declarations, 3, "T", 5,  "TITLE");
            CheckVariable (declarations, 3, "N", 3,  "INTEGER");
            Assert::IsTrue   (Find (declarations, 3, "F").isResult);
            Assert::AreEqual (q, declarations.scopes[(size_t) f].parent);
            Assert::AreEqual (4, declarations.scopes[(size_t) f].parameterSize);
        }

        TEST_METHOD (Records_have_their_variants_and_packing)
        {
            PascalDeclarations  declarations = Parse (MakeProgram (
            {
                { 3,  "TYPE KIND = (CIRCLE, OBLONG);" },
                { 3,  "     FIGURE = RECORD" },
                { 3,  "                X, Y : INTEGER;" },
                { 3,  "                CASE WHAT : KIND OF" },
                { 3,  "                  CIRCLE : (RADIUS : REAL);" },
                { 3,  "                  OBLONG : (WIDTH, HEIGHT, DEPTH : INTEGER)" },
                { 3,  "              END;" },
                { 3,  "VAR F : FIGURE;" },
                { 9,  "    D : PACKED RECORD MONTH : 0..12; DAY : 0..31; YEAR : 0..100 END;" },
                { 10, "    E : RECORD CASE BOOLEAN OF TRUE : (A : INTEGER); FALSE : () END;" },
            }));
            const PascalType  & figure = declarations.types.Get (Find (declarations, 1, "F").type);
            const PascalType  & date   = declarations.types.Get (Find (declarations, 1, "D").type);
            const PascalType  & bare   = declarations.types.Get (Find (declarations, 1, "E").type);



            Assert::AreEqual ((size_t) 7,             figure.fields.size());
            Assert::AreEqual (6,                      figure.size);
            Assert::AreEqual (std::string ("WHAT"),   figure.fields[2].identifier);
            Assert::AreEqual (std::string (""),       figure.fields[2].variant);
            Assert::AreEqual (std::string ("CIRCLE"), figure.fields[3].variant);
            Assert::AreEqual (3,                      figure.fields[3].part.offset);
            Assert::AreEqual (std::string ("WIDTH"),  figure.fields[4].identifier);
            Assert::AreEqual (std::string ("OBLONG"), figure.fields[4].variant);
            Assert::AreEqual (5,                      figure.fields[4].part.offset);
            Assert::AreEqual (1,                      date.size);
            Assert::AreEqual (9,                      date.fields[2].part.bitOffset);
            Assert::AreEqual (1,                      bare.size);
            Assert::AreEqual (std::string ("TRUE"),   bare.fields[0].variant);
        }

        TEST_METHOD (A_pointer_can_be_to_a_type_declared_later)
        {
            PascalDeclarations  declarations = Parse (MakeProgram (
            {
                { 3, "TYPE LINK = ^NODE; OTHER = LINK;" },
                { 3, "     NODE = RECORD VALUE : INTEGER; NEXT : LINK END;" },
                { 3, "VAR HEAD : LINK; TAIL : OTHER;" },
                { 5, "    NOTES : FILE OF INTEGER;" },
                { 306, "    RAW : FILE;" },
            }));
            const PascalType  & link  = declarations.types.Get (Find (declarations, 1, "HEAD").type);
            const PascalType  & other = declarations.types.Get (Find (declarations, 1, "TAIL").type);
            const PascalType  & node  = declarations.types.Get (link.base);



            Assert::AreEqual (std::string ("NODE"), node.identifier);
            Assert::AreEqual (link.base, other.base);
            Assert::AreEqual (Find (declarations, 1, "HEAD").type, node.fields[1].part.type);
            CheckVariable (declarations, 1, "NOTES", 5,   "FILE OF INTEGER");
            CheckVariable (declarations, 1, "RAW",   306, "FILE");
        }

        TEST_METHOD (A_procedure_declared_FORWARD_has_its_parameters)
        {
            std::string  text =
                Rig::MakeRow (1, 1, 1, {}, 1, "PROGRAM P;") +
                Rig::MakeRow (2, 1, 2, {}, 1, "PROCEDURE Q (A, B : INTEGER); FORWARD;") +
                Rig::MakeRow (3, 1, 3, {}, 1, "PROCEDURE R (C : INTEGER); EXTERNAL;") +
                Rig::MakeRow (4, 1, 2, {}, 3, "PROCEDURE Q;") +
                Rig::MakeRow (5, 1, 2, {}, 3, "VAR T : INTEGER;") +
                Rig::MakeRow (6, 1, 2, 0,  0, "BEGIN END;") +
                Rig::MakeRow (7, 1, 1, 0,  0, "BEGIN END.");
            PascalDeclarations  declarations = Parse (text);



            Assert::AreEqual ((size_t) 3, declarations.scopes.size());
            CheckVariable (declarations, 2, "A", 2, "INTEGER");
            CheckVariable (declarations, 2, "B", 1, "INTEGER");
            CheckVariable (declarations, 2, "T", 3, "INTEGER");
            CheckVariable (declarations, 3, "C", 1, "INTEGER");
        }

        //  The unit's lines come before the end of USES.
        TEST_METHOD (A_used_unit_has_its_interface)
        {
            std::string  text =
                Rig::MakeRow (1, 1, 1, {}, 1, "PROGRAM P;") +
                Rig::MakeRow (2, 7, 1, {}, 3, "TYPE POINT = RECORD X, Y : INTEGER END;") +
                Rig::MakeRow (3, 7, 1, {}, 3, "VAR ORIGIN : POINT;") +
                Rig::MakeRow (4, 7, 2, {}, 1, "PROCEDURE PLACE (VAR P : POINT);") +
                Rig::MakeRow (5, 7, 3, {}, 3, "FUNCTION AREA (P : POINT) : INTEGER;") +
                Rig::MakeRow (6, 1, 1, {}, 5, "USES FIGURES;") +
                Rig::MakeRow (7, 1, 1, {}, 5, "VAR START : POINT;") +
                Rig::MakeRow (8, 1, 1, 0,  0, "BEGIN END.");
            PascalDeclarations  declarations = Parse (text);
            int                 unit         = declarations.FindScope (7, 1);
            int                 area         = declarations.FindScope (7, 3);



            CheckVariable (declarations, 1, "START",  5, "POINT");
            CheckVariable (declarations, 1, "ORIGIN", 3, "POINT");
            Assert::IsTrue   (declarations.scopes[(size_t) unit].isGlobal);
            Assert::AreEqual (unit, declarations.scopes[(size_t) area].parent);
            Assert::AreEqual (2, Find (declarations, 1, "START").type - Find (declarations, 1, "ORIGIN").type + 2);
        }

        TEST_METHOD (A_unit_has_its_own_variables)
        {
            std::string  text =
                Rig::MakeRow (1, 1, 1, {}, 1, "UNIT FIGURES;") +
                Rig::MakeRow (2, 7, 1, {}, 1, "INTERFACE") +
                Rig::MakeRow (3, 7, 1, {}, 1, "VAR MOVES : INTEGER;") +
                Rig::MakeRow (4, 7, 2, {}, 1, "PROCEDURE PLACE (X : INTEGER);") +
                Rig::MakeRow (5, 7, 1, {}, 2, "IMPLEMENTATION") +
                Rig::MakeRow (6, 7, 1, {}, 2, "VAR LASTMOVE : INTEGER;") +
                Rig::MakeRow (7, 7, 2, {}, 2, "PROCEDURE PLACE;") +
                Rig::MakeRow (8, 7, 2, 0,  0, "BEGIN END;") +
                Rig::MakeRow (9, 7, 1, 0,  0, "END.");
            PascalDeclarations  declarations = Parse (text);
            int                 place        = declarations.FindScope (7, 2);



            Assert::AreEqual ((size_t) 2, declarations.scopes.size());
            Assert::AreEqual (2, declarations.FindVariable (place, "LASTMOVE")->variable->offset);
            Assert::AreEqual (1, declarations.FindVariable (place, "MOVES")->variable->offset);
            Assert::AreEqual (1, declarations.FindVariable (place, "X")->variable->offset);
        }

        TEST_METHOD (A_declaration_that_cannot_be_read_is_unknown_words)
        {
            PascalDeclarations  declarations = Parse (MakeProgram (
            {
                { 3,  "VAR A : INTEGER;" },
                { 4,  "    B, C : MYSTERY;" },
                { 10, "    D : INTEGER;" },
                { 11, "    E : RECORD X : MYSTERY; Y : INTEGER END;" },
                { 15, "" },
            }), true);
            const PascalVariable  & b = Find (declarations, 1, "B");
            const PascalVariable  & e = Find (declarations, 1, "E");



            CheckVariable (declarations, 1, "D", 10, "INTEGER");
            Assert::AreEqual (7, b.offset);
            Assert::AreEqual (4, Find (declarations, 1, "C").offset);
            Assert::AreEqual (3, declarations.types.Get (b.type).size);
            Assert::IsTrue   (declarations.types.Get (b.type).kind == PascalType::Kind::Unknown);
            Assert::AreEqual (11, e.offset);
            Assert::AreEqual (4, declarations.types.Get (e.type).size);
        }

        TEST_METHOD (An_identifier_is_read_to_its_eighth_character)
        {
            PascalDeclarations  declarations = Parse (MakeProgram ({ { 3, "VAR LONG_IDENTIFIER : INTEGER;" } }));



            CheckVariable (declarations, 1, "longident", 3, "INTEGER");
            Assert::IsFalse (declarations.FindVariable (0, "LONGID").has_value());
        }

        TEST_METHOD (A_type_is_parsed_from_text)
        {
            PascalDeclarations  declarations = Parse (MakeProgram ({ { 3, "TYPE COLOR = (RED, GREEN);" } }));
            std::string         error;
            int                 type         = 0;
            bool                isParsed     = PascalDeclarationParser::TryParseType ("array[color] of string[4]", 0, declarations, type, error);



            Assert::IsTrue   (isParsed, TextEncoding::NarrowToWide (error).c_str());
            Assert::AreEqual (6, declarations.types.Get (type).size);
            Assert::IsFalse  (PascalDeclarationParser::TryParseType ("SET OF PINK", 0, declarations, type, error));
            Assert::IsFalse  (error.empty());
            Assert::IsFalse  (PascalDeclarationParser::TryParseType ("INTEGER 5", 0, declarations, type, error));
            Assert::IsTrue   (declarations.problems.empty());
        }

        //  Text cut anywhere ends the parse, and never runs past the tokens.
        TEST_METHOD (Damaged_text_ends)
        {
            std::string  text = "VAR A : PACKED ARRAY[1..3, (X, Y)] OF RECORD CASE B : BOOLEAN OF TRUE, FALSE : (C : ^INTEGER) END;";



            for (size_t length = 0; length < text.size(); length++)
            {
                std::string         cut          = text.substr (0, length);
                PascalDeclarations  declarations = PascalDeclarationParser::Parse (Rig::Read (MakeProgram ({ { 3, cut.c_str() } })));



                Assert::AreEqual ((size_t) 1, declarations.scopes.size());
            }

            text = "TYPE A = ";

            for (int i = 0; i < 2000; i++)
            {
                text += "RECORD X : ";
            }

            Parse (MakeProgram ({ { 3, text.c_str() } }), true);
        }
    };
}
