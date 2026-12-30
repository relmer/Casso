#include "Pch.h"

#include "Debugger/Pascal/PascalLongInteger.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLongIntegerTests
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalLongIntegerTests)
    {
    public:

        using Long = PascalLongInteger;

        static void Check (const char * expected, const Long & number)
        {
            Assert::AreEqual (std::string (expected), number.GetText());
        }

        TEST_METHOD (Small_numbers_have_the_results_of_the_machine)
        {
            for (int a = -25; a <= 25; a++)
            {
                for (int b = -25; b <= 25; b++)
                {
                    Assert::AreEqual (std::to_string (a + b), (Long (a) + Long (b)).GetText());
                    Assert::AreEqual (std::to_string (a - b), (Long (a) - Long (b)).GetText());
                    Assert::AreEqual (std::to_string (a * b), (Long (a) * Long (b)).GetText());
                    Assert::IsTrue   ((a <=> b) == (Long (a) <=> Long (b)));

                    if (b != 0)
                    {
                        Assert::AreEqual (std::to_string (a / b), (Long (a) / Long (b)).GetText());
                    }
                }
            }
        }

        TEST_METHOD (Numbers_of_36_digits)
        {
            Long  most ("999999999999999999999999999999999999");
            Long  one  (1);



            Check ("1000000000000000000000000000000000000",                                     most + one);
            Check ("999999999999999999999999999999999998000000000000000000000000000000000001",  most * most);
            Check ("111111111111111111111111111111111111",                                      most / Long (9));
            Check ("-999999999999999999999999999999999999",                                     most.GetNegated());
            Check ("0",                                                                         most - most);
            Check ("0",                                                                         Long (0).GetNegated());
            Check ("0",                                                                         Long ("-000"));
            Check ("12",                                                                        Long ("0012"));
        }
    };
}
