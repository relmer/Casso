#include "Pch.h"

#include "Debugger/Pascal/PascalLineReferences.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLineReferencesTests
//
//  The variables in a line of Pascal, and the ones it assigns.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalLineReferencesTests)
    {
    public:

        //  Each reference, with `*` ahead of an assigned one.
        static std::string GetText (const std::string & line)
        {
            std::string  text;



            for (const PascalReference & reference : PascalLineReferences::Get (line))
            {
                text += (text.empty() ? "" : " ") + std::string (reference.isAssigned ? "*" : "") + reference.text;
            }

            return text;
        }

        TEST_METHOD (Variables_have_their_fields_indexes_and_pointers)
        {
            Assert::AreEqual (std::string ("*HEAD^.VALUE LIST[I+1] I"),     GetText ("  head^.value := list[i + 1];"));
            Assert::AreEqual (std::string ("*GRID[ROW,COL].X ROW COL *Y"),  GetText ("grid[row, col].x := 1; y := 2"));
            Assert::AreEqual (std::string ("*A[B[C]][D] B[C] C D"),         GetText ("A[B[C]][D] := 0;"));
            Assert::AreEqual (std::string ("X"),                            PascalLineReferences::Get ("X.Y := 1").front().root);
        }

        TEST_METHOD (Comments_strings_and_calls_are_not_variables)
        {
            Assert::AreEqual (std::string ("*N COUNT"), GetText ("N := ABS(COUNT) { TOTAL } + LENGTH('SIZE') (* X *);"));
            Assert::AreEqual (std::string ("END"),      GetText ("END."));
            Assert::AreEqual (std::string(),            GetText (""));
        }

        TEST_METHOD (Read_assigns_its_parameters)
        {
            Assert::AreEqual (std::string ("*F *LIST[I] I *N"), GetText ("READLN(F, LIST[I], N);"));
            Assert::AreEqual (std::string ("N *M N"),           GetText ("WRITELN(N); M := N"));
        }

        TEST_METHOD (An_index_on_another_line_is_left_out)
        {
            Assert::AreEqual (std::string ("*A B I"), GetText ("A := B[I,"));
        }

        TEST_METHOD (An_index_is_replaced_by_its_value)
        {
            auto  getIndex = [] (const std::string & expression) { return (expression == "I+1") ? std::optional<std::string> ("4") : (expression == "J") ? std::optional<std::string> ("7") : std::nullopt; };



            Assert::AreEqual (std::string ("A[4]"),          PascalLineReferences::ResolveIndexes ("A[I+1]",        getIndex));
            Assert::AreEqual (std::string ("A[4,7].X^"),     PascalLineReferences::ResolveIndexes ("A[I+1,J].X^",   getIndex));
            Assert::AreEqual (std::string ("A[K DIV 2][7]"), PascalLineReferences::ResolveIndexes ("A[K DIV 2][J]", getIndex));
            Assert::AreEqual (std::string ("N"),             PascalLineReferences::ResolveIndexes ("N",             getIndex));
        }

        TEST_METHOD (A_path_is_on_the_way_to_a_part)
        {
            Assert::IsTrue  (PascalLineReferences::IsOnPath ("A",       "A[1,2].X"));
            Assert::IsTrue  (PascalLineReferences::IsOnPath ("A[1][2]", "A[1,2].X"));
            Assert::IsTrue  (PascalLineReferences::IsOnPath ("a[1,2].x", "A[1,2].X"));
            Assert::IsFalse (PascalLineReferences::IsOnPath ("A[1][3]", "A[1,2].X"));
            Assert::IsFalse (PascalLineReferences::IsOnPath ("A",       "AB"));
            Assert::IsFalse (PascalLineReferences::IsOnPath ("A.X",     "A"));
        }
    };
}
