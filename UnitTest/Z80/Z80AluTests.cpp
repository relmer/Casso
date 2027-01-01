#include "Pch.h"

#include "Z80/Z80Alu.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Z80Tests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Z80AluTests
    //
    //  Properties over every operand, where the vectors have a sample. The
    //  expected values come from decimal or signed arithmetic, not from the
    //  formulas in Z80Alu.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Z80AluTests)
    {
    public:

        TEST_METHOD (DaaMakesDecimalSumsAndDifferences)
        {
            for (int a = 0; a < 100; a++)
            {
                for (int b = 0; b < 100; b++)
                {
                    Byte  flags = 0;
                    Byte  value = Z80Alu::Add (ToBcd (a), ToBcd (b), false, flags);



                    value = Z80Alu::AdjustDecimal (value, flags);
                    Assert::AreEqual ((int) ToBcd ((a + b) % 100), (int) value);
                    Assert::AreEqual (a + b >= 100, (flags & Z80Alu::kCarry) != 0);

                    value = Z80Alu::Subtract (ToBcd (a), ToBcd (b), false, flags);
                    value = Z80Alu::AdjustDecimal (value, flags);
                    Assert::AreEqual ((int) ToBcd ((a - b + 100) % 100), (int) value);
                    Assert::AreEqual (a < b, (flags & Z80Alu::kCarry) != 0);
                }
            }
        }





        TEST_METHOD (OverflowMatchesSignedArithmetic)
        {
            int  mismatches = 0;



            for (int a = 0; a < 256; a++)
            {
                for (int b = 0; b < 256; b++)
                {
                    int   sum        = (SByte) a + (SByte) b;
                    int   difference = (SByte) a - (SByte) b;
                    Byte  flags      = 0;



                    Z80Alu::Add ((Byte) a, (Byte) b, false, flags);
                    mismatches += (sum < -128 || sum > 127) != ((flags & Z80Alu::kParity) != 0) ? 1 : 0;

                    Z80Alu::Subtract ((Byte) a, (Byte) b, false, flags);
                    mismatches += (difference < -128 || difference > 127) != ((flags & Z80Alu::kParity) != 0) ? 1 : 0;
                }
            }

            Assert::AreEqual (0, mismatches);
        }





        TEST_METHOD (ParityIsEvenForAnEvenBitCount)
        {
            for (int value = 0; value < 256; value++)
            {
                int  bits = 0;



                for (int bit = 0; bit < 8; bit++)
                {
                    bits += (value >> bit) & 1;
                }

                Assert::AreEqual (bits % 2 == 0, Z80Alu::HasEvenParity ((Byte) value));
            }
        }

    private:

        static Byte ToBcd (int value)
        {
            return (Byte) ((value / 10) * 16 + value % 10);
        }
    };
}
