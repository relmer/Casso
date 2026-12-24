#include "Pch.h"

#include "Ca65Fixture.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Ca65ProcessorTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Ca65ProcessorTests
    //
    //  The bytes are from ca65 and ld65 V2.19 with the apple2-asm configuration.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Ca65ProcessorTests)
    {
    public:

        TEST_METHOD (SetcpuSelectsThe65C02)
        {
            Ca65Fixture::AssertBytes (
                ".setcpu \"65C02\"\n"
                "bra *\n"
                "lda ($12)\n"
                "stz $1234\n"
                "inc a\n"
                "dec\n"
                "trb $12\n"
                "bit #5\n"
                "jmp ($1234,x)\n"
                "bbr3 $12, *\n"
                "rmb0 $12\n"
                "phx\n",
                "80feb2129c34121a3a141289057c34123f12ff0712da");
        }



        TEST_METHOD (Pc02AndP02Switch)
        {
            Ca65Fixture::AssertBytes (
                ".pc02\n"
                "phy\n"
                ".p02\n"
                "lda #1\n"
                ".psc02\n"
                "ply\n"
                ".pushcpu\n"
                ".pc02\n"
                "smb7 $12\n"
                ".popcpu\n"
                "plx\n",
                "5aa9017af712fa");
        }



        TEST_METHOD (CpuConstantsSelectSource)
        {
            Ca65Fixture::AssertBytes (
                ".pc02\n"
                ".if .cpu .bitand CPU_ISET_65C02\n"
                ".byte 1\n"
                ".endif\n"
                ".ifpc02\n"
                ".byte 2\n"
                ".endif\n"
                ".ifp02\n"
                ".byte 3\n"
                ".endif\n",
                "0102");
        }



        TEST_METHOD (AddressSizePrefixesSelectAMode)
        {
            Ca65Fixture::AssertBytes (
                "lda a:$12\n"
                "lda z:$12\n"
                "lda absolute, x\n"
                "absolute = $10\n",
                "ad1200a512bd1000");
        }



        TEST_METHOD (TheAccumulatorIsOptional)
        {
            Ca65Fixture::AssertBytes (
                "asl\n"
                "asl a\n"
                "lsr\n"
                "rol a\n"
                "ror\n",
                "0a0a4a2a6a");
        }



        TEST_METHOD (IndexedForms)
        {
            Ca65Fixture::AssertBytes (
                "lda ($12,x)\n"
                "lda ($12),y\n"
                "lda $12,x\n"
                "lda $1234,x\n"
                "lda $12,y\n"
                "ldx $12,y\n"
                "stx $12,y\n"
                "jmp ($1234)\n",
                "a112b112b512bd3412b91200b61296126c3412");
        }



        TEST_METHOD (OperandsThatAreErrors)
        {
            Ca65Fixture::AssertError ("brk a:$12\n",          1, "BRK does not have this addressing mode");
            Ca65Fixture::AssertError (".pc02\nina a\n",       2, "INA cannot use the accumulator");
            Ca65Fixture::AssertError (".pc02\ndea a\n",       2, "DEA cannot use the accumulator");
            Ca65Fixture::AssertError (".p02x\nnop $1234,y\n", 2, "NOP does not have this addressing mode");
        }
    };
}
