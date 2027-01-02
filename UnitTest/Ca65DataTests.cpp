#include "Pch.h"

#include "Ca65Fixture.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Ca65DataTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Ca65DataTests
    //
    //  The bytes are from ca65 and ld65 V2.19 with the apple2-asm configuration.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Ca65DataTests)
    {
    public:

        TEST_METHOD (DataDirectivesHaveTheirWidths)
        {
            Ca65Fixture::AssertBytes (
                ".byte 1, 2\n"
                ".byt 3\n"
                ".addr $1234\n"
                ".word $1234\n"
                ".dbyt $1234\n"
                ".faraddr $123456\n"
                ".dword $12345678\n"
                ".lobytes $1234, $5678\n"
                ".hibytes $1234, $5678\n",
                "0102033412341212345634127856341234781256");
        }



        TEST_METHOD (StringsAreBytes)
        {
            Ca65Fixture::AssertBytes (
                ".byte \"Hello\", 0\n"
                ".asciiz \"ab\", \"cd\"\n",
                "48656c6c6f006162636400");
        }



        TEST_METHOD (ResFillsWithZeroOrAValue)
        {
            Ca65Fixture::AssertBytes (
                ".res 3\n"
                ".res 2, $ea\n"
                ".byte 1\n",
                "000000eaea01");
        }



        TEST_METHOD (AlignFillsToTheBoundary)
        {
            Ca65Fixture::AssertBytes (
                ".org $1000\n"
                "nop\n"
                ".align 8\n"
                "nop\n"
                ".align 4, $ff\n"
                "nop\n",
                "ea00000000000000eaffffffea");
        }



        TEST_METHOD (CharmapTranslatesStringsAndCharacters)
        {
            Ca65Fixture::AssertBytes (
                ".charmap $41, $5a\n"
                ".byte \"ABA\", 'A'\n"
                ".literal \"A\"\n"
                ".pushcharmap\n"
                ".charmap $42, 1\n"
                ".byte \"B\"\n"
                ".popcharmap\n"
                ".byte \"B\"\n",
                "5a425a5a410142");
        }



        TEST_METHOD (EnumsCountFromAnyValue)
        {
            Ca65Fixture::AssertBytes (
                ".enum E\n"
                "A1\n"
                "B1\n"
                "C1 = 10\n"
                "D1\n"
                ".endenum\n"
                ".enum\n"
                "F1 = 4\n"
                "G1\n"
                ".endenum\n"
                ".byte E::A1, E::B1, E::C1, E::D1, F1, G1\n",
                "00010a0b0405");
        }



        TEST_METHOD (StructsAndUnionsHaveOffsetsAndSizes)
        {
            Ca65Fixture::AssertBytes (
                ".struct P\n"
                "xx .word\n"
                "yy .byte 3\n"
                ".union\n"
                "u1 .byte\n"
                "u2 .dword\n"
                ".endunion\n"
                ".endstruct\n"
                ".byte P::yy, .sizeof(P), P::u2, .sizeof(P::yy)\n"
                "pp: .tag P\n"
                "lda pp+P::yy\n"
                ".byte .sizeof(pp)\n",
                "02090503000000000000000000ad090809");
        }



        TEST_METHOD (StringEscapesNeedTheirFeature)
        {
            Ca65Fixture::AssertBytes (
                ".feature string_escapes\n"
                ".byte \"a\\n\\x41\\101\"\n",
                "610a4141");
        }



        TEST_METHOD (ScreenCodesComeFromTheApple2Package)
        {
            Ca65Fixture::AssertBytes (
                ".macpack apple2\n"
                "scrcode \"Ab\", 5, 'c'\n",
                "c1e285e3");
        }
    };
}
