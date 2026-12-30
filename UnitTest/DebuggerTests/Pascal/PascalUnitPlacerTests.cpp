#include "Pch.h"

#include "Debugger/Pascal/PascalDeclarationParser.h"
#include "Debugger/Pascal/PascalUnitPlacer.h"
#include "DebuggerTests/Pascal/PascalListingRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUnitPlacerTests
//
//  A unit with two variables in its interface and two after it, and a program that
//  has the interface's from word 3 and the others where the Linker puts them.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalUnitPlacerTests)
    {
    public:

        using Rig = PascalListingRig;

        static constexpr Byte  kBig = 0x80;

        //  LDO of the two words, each a big operand, then a return.
        static PascalCodeSegment MakeSegment (Byte shared, Byte hidden)
        {
            BuiltSegment       built;
            BuiltProcedure     procedure = PascalImageBuilder::MakeProcedure (0);
            PascalCodeSegment  segment;



            procedure.code   = { (Byte) PCodeOp::Ldo, kBig, shared, (Byte) PCodeOp::Ldo, kBig, hidden, (Byte) PCodeOp::Rnp, 0 };
            built.number     = 7;
            built.procedures = { procedure };

            Assert::IsTrue (PascalCodeImage::TryReadSegment (PascalImageBuilder::MakeSegment (built), segment));
            return segment;
        }

        static PascalCodeSegment MakeUnit()
        {
            PascalCodeSegment  unit = MakeSegment (0, 0);



            unit.variables = { { .identifier = "MOVES", .operands = { 1 } }, { .identifier = "LASTMOVE", .isPrivate = true, .operands = { 4 } } };
            return unit;
        }

        static PascalDeclarations MakeDeclarations()
        {
            return PascalDeclarationParser::Parse (Rig::Read (Rig::MakeRow (1, 1, 1, {}, 1, "UNIT FIGURES;")        +
                                                              Rig::MakeRow (2, 7, 1, {}, 1, "INTERFACE")            +
                                                              Rig::MakeRow (3, 7, 1, {}, 1, "VAR X, Y : INTEGER;")  +
                                                              Rig::MakeRow (4, 7, 1, {}, 3, "    MOVES : INTEGER;") +
                                                              Rig::MakeRow (5, 7, 1, {}, 4, "IMPLEMENTATION")       +
                                                              Rig::MakeRow (6, 7, 1, {}, 4, "VAR LASTMOVE : INTEGER;") +
                                                              Rig::MakeRow (7, 7, 1, {}, 5, "    UNUSED : INTEGER;") +
                                                              Rig::MakeRow (8, 7, 1, 0,  0, "END.")));
        }

        //  The word of each variable, or -1 for one with no place. The last variable
        //  of X, Y has the first word.
        static std::vector<int> GetPlaces (const PascalDeclarations & declarations)
        {
            std::vector<int>  places;
            int               scope  = declarations.FindScope (7, 1);



            Assert::IsTrue (scope >= 0);

            for (const PascalVariable & variable : declarations.scopes[(size_t) scope].variables)
            {
                places.push_back (variable.isPlaced ? variable.offset : -1);
            }

            return places;
        }

        TEST_METHOD (The_places_are_from_the_words_the_Linker_wrote)
        {
            PascalDeclarations  declarations = MakeDeclarations();
            PascalCodeSegment   unit         = MakeUnit();
            PascalCodeSegment   linked       = MakeSegment (5, 12);
            std::vector<int>    places       = GetPlaces (PascalUnitPlacer::Place (declarations, 7, linked, &unit, nullptr));



            Assert::IsTrue (GetPlaces (declarations) == std::vector<int> ({ 2, 1, 3, 4, 5 }), L"in the listing");
            Assert::IsTrue (PascalUnitPlacer::IsSameCode (linked, unit));
            Assert::IsTrue (places == std::vector<int> ({ 4, 3, 5, 12, -1 }));
        }

        TEST_METHOD (Another_version_of_the_unit_is_not_the_same_code)
        {
            PascalCodeSegment  unit   = MakeUnit();
            PascalCodeSegment  linked = MakeSegment (5, 12);



            linked.bytes[0] = (Byte) PCodeOp::Lao;
            Assert::IsFalse (PascalUnitPlacer::IsSameCode (linked, unit));
            Assert::IsFalse (PascalUnitPlacer::IsSameCode (unit, MakeSegment (5, 12)), L"a linked unit has no Linker's list");
        }

        TEST_METHOD (Without_the_units_code_the_interface_is_placed_by_the_programs_listing)
        {
            PascalDeclarations  declarations = MakeDeclarations();
            PascalCodeSegment   linked       = MakeSegment (5, 12);
            PascalDeclarations  program      = PascalDeclarationParser::Parse (Rig::Read (Rig::MakeRow (1, 1, 1, {}, 1, "PROGRAM P;")           +
                                                                                          Rig::MakeRow (2, 7, 1, {}, 3, "VAR X, Y : INTEGER;")  +
                                                                                          Rig::MakeRow (3, 7, 1, {}, 5, "    MOVES : INTEGER;") +
                                                                                          Rig::MakeRow (4, 1, 1, {}, 6, "USES FIGURES;")        +
                                                                                          Rig::MakeRow (5, 1, 1, 0,  0, "BEGIN")                +
                                                                                          Rig::MakeRow (6, 1, 1, 0,  0, "END.")));



            Assert::IsFalse (program.extraScopes.empty());
            Assert::IsTrue  (GetPlaces (PascalUnitPlacer::Place (declarations, 7, linked, nullptr, &program)) == std::vector<int> ({ 4, 3, 5, -1, -1 }));
            Assert::IsTrue  (GetPlaces (PascalUnitPlacer::Place (declarations, 7, linked, nullptr, nullptr))  == std::vector<int> ({ -1, -1, -1, -1, -1 }));
        }
    };
}
