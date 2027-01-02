#include "Pch.h"

#include "Ca65Fixture.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Ca65SegmentTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Ca65SegmentTests
    //
    //  The bytes are from ca65 and ld65 V2.19 with the apple2-asm configuration.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Ca65SegmentTests)
    {
    public:

        TEST_METHOD (SegmentsAreContiguousInAFixedOrder)
        {
            Ca65Fixture::AssertBytes (
                ".data\n"
                ".byte 1\n"
                ".code\n"
                ".byte 2\n"
                ".rodata\n"
                ".byte 3\n"
                ".bss\n"
                "b: .res 2\n"
                ".zeropage\n"
                "z1: .res 2\n"
                "z2: .res 1\n"
                ".code\n"
                ".word b, z2, *\n"
                "lda z2\n"
                ".word .sizeof(b)\n",
                "02100802000808a50202000301");
        }



        TEST_METHOD (SegmentAcceptsTheStandardSegments)
        {
            Ca65Fixture::AssertBytes (
                ".segment \"DATA\"\n"
                ".byte 1\n"
                ".segment \"CODE\"\n"
                "lda v\n"
                ".segment \"ZEROPAGE\"\n"
                "v: .res 1\n"
                ".segment \"RODATA\"\n"
                ".byte 9\n",
                "ad00000901");
        }



        TEST_METHOD (PushsegAndPopsegRestoreTheSegment)
        {
            Ca65Fixture::AssertBytes (
                ".byte 1\n"
                ".pushseg\n"
                ".data\n"
                ".byte 2\n"
                ".popseg\n"
                ".byte 3\n",
                "010302");
        }



        TEST_METHOD (OrgChangesAddressesAndNotTheOutput)
        {
            Ca65Fixture::AssertBytes (
                ".org $2000\n"
                "a1: nop\n"
                ".data\n"
                "d1: .byte 5\n"
                ".code\n"
                ".word a1, d1, *\n"
                ".reloc\n"
                "r1: .word r1\n",
                "ea0020012006200a0805");
        }



        TEST_METHOD (OrgPerSegIsPerSegment)
        {
            Ca65Fixture::AssertBytes (
                ".feature org_per_seg\n"
                ".org $2000\n"
                "a1: nop\n"
                ".data\n"
                "d1: .byte 5\n"
                ".code\n"
                ".word a1, d1, *\n",
                "ea00200a08052005");
        }



        TEST_METHOD (PcAssignmentSetsTheOrigin)
        {
            Ca65Fixture::AssertBytes (
                ".feature pc_assignment\n"
                "* = $300\n"
                ".word *\n",
                "0003");
        }
    };
}
