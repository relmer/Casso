#include "Pch.h"

#include "Ca65Fixture.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Ca65ExpressionTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Ca65ExpressionTests
    //
    //  The bytes are from ca65 and ld65 V2.19 with the apple2-asm configuration.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Ca65ExpressionTests)
    {
    public:

        TEST_METHOD (OperatorsHaveCa65Precedence)
        {
            Ca65Fixture::AssertBytes (
                ".byte 1+2*3|4, 1|2+4, 7&3+1, 1<<2+1, 5=5, !0+1, !1||1\n"
                ".byte 3 .xor 0, 6^3, 1 < 2, 1 > 2, 17/3, 10 .mod 3\n",
                "07070405010000010501000501");
        }



        TEST_METHOD (ByteOperatorsSelectPartsOfAValue)
        {
            Ca65Fixture::AssertBytes (
                ".byte <$1234, >$1234, ^$123456, .lobyte($1234), .hibyte($1234), .bankbyte($563412)\n"
                ".word .loword($12345678), .hiword($12345678)\n",
                "34121234125678563412");
        }



        TEST_METHOD (ShiftRightIsLogical)
        {
            Ca65Fixture::AssertBytes (
                ".byte $80000000>>31\n",
                "01");
        }



        TEST_METHOD (DivisionRoundsTowardZero)
        {
            Ca65Fixture::AssertBytes (
                ".byte (-7/2)&255\n",
                "fd");
        }



        TEST_METHOD (MinAndMaxReturnOneOperand)
        {
            Ca65Fixture::AssertBytes (
                ".byte .max(1,3), .min(2,1)\n",
                "0301");
        }



        TEST_METHOD (NumbersHaveThreeBases)
        {
            Ca65Fixture::AssertBytes (
                ".byte $ff, %1010, 12, 0ffh, 0Ah\n",
                "ff0a0cff0a");
        }



        TEST_METHOD (ForwardReferencesResolve)
        {
            Ca65Fixture::AssertBytes (
                ".word later, later-start\n"
                "start: .res 3\n"
                "later: .byte later-start\n",
                "0a08030000000003");
        }



        TEST_METHOD (TheProgramCounterIsTheStartOfTheStatement)
        {
            Ca65Fixture::AssertBytes (
                ".byte 1\n"
                ".word *, *\n"
                "lda *\n",
                "0104080608ad0808");
        }



        TEST_METHOD (ForwardZeroPageSymbolsUseAbsoluteAddressing)
        {
            Ca65Fixture::AssertBytes (
                "lda later\n"
                "lda early\n"
                "early = $10\n"
                "later = $20\n"
                "lda early\n",
                "ad2000ad1000a510");
        }



        TEST_METHOD (ComparisonsReturnOneOrZero)
        {
            Ca65Fixture::AssertBytes (
                ".byte 2>=2, 2<=1, 2<>2, 1&&0, 1||0, 1 .xor 1, .not 5\n",
                "01000000010000");
        }
    };
}
