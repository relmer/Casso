#include "Pch.h"

#include "Ca65Fixture.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Ca65LabelTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Ca65LabelTests
    //
    //  The bytes are from ca65 and ld65 V2.19 with the apple2-asm configuration.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Ca65LabelTests)
    {
    public:

        TEST_METHOD (UnnamedLabelsCountInBothDirections)
        {
            Ca65Fixture::AssertBytes (
                ":\n"
                "nop\n"
                ": bne :-\n"
                "beq :+\n"
                "bne :--\n"
                ": nop\n"
                "jmp :-\n"
                "beq :++\n"
                ": nop\n"
                ": rts\n",
                "ead0fef002d0f9ea4c0a08f001ea60");
        }



        TEST_METHOD (UnnamedLabelsAcceptAngleBrackets)
        {
            Ca65Fixture::AssertBytes (
                ": nop\n"
                "bne :<\n"
                "beq :>\n"
                ": rts\n",
                "ead0fdf00060");
        }



        TEST_METHOD (CheapLocalsEndAtTheNextLabel)
        {
            Ca65Fixture::AssertBytes (
                "one:\n"
                "@a: nop\n"
                "bne @a\n"
                "two: beq @a\n"
                "@a: rts\n",
                "ead0fdf00060");
        }



        TEST_METHOD (AProcedureHasALabelAndAScope)
        {
            Ca65Fixture::AssertBytes (
                ".proc foo\n"
                "lda bar\n"
                "bar: .res 3\n"
                "@a: rts\n"
                ".endproc\n"
                ".byte .sizeof(foo), .sizeof(foo::bar)\n"
                "lda foo::bar\n"
                "jmp foo\n",
                "ad0608000000600703ad06084c0308");
        }



        TEST_METHOD (ScopesNest)
        {
            Ca65Fixture::AssertBytes (
                "x1 = 1\n"
                ".scope outer\n"
                "x1 = 2\n"
                ".scope inner\n"
                "x1 = 3\n"
                ".byte x1, ::x1, outer::x1\n"
                ".endscope\n"
                ".byte x1, inner::x1\n"
                ".endscope\n"
                ".byte x1, outer::x1, outer::inner::x1\n",
                "0301020203010203");
        }



        TEST_METHOD (AnInnerSymbolReplacesAnOuterOneInLaterReferences)
        {
            Ca65Fixture::AssertBytes (
                "y1 = 5\n"
                ".proc p\n"
                ".byte y1\n"
                "y1 = 6\n"
                ".byte y1\n"
                ".endproc\n"
                ".byte y1\n",
                "060605");
        }



        TEST_METHOD (SetVariablesChange)
        {
            Ca65Fixture::AssertBytes (
                "v .set 1\n"
                ".byte v\n"
                "v .set v+1\n"
                ".byte v\n",
                "0102");
        }



        TEST_METHOD (ColonEqualsDefinesALabel)
        {
            Ca65Fixture::AssertBytes (
                "port := $c000\n"
                "lda port\n"
                "sta port+16\n",
                "ad00c08d10c0");
        }



        TEST_METHOD (ExportAndGlobalAreAccepted)
        {
            Ca65Fixture::AssertBytes (
                ".export a1, b1:absolute\n"
                ".exportzp c1\n"
                ".global d1\n"
                ".globalzp c2\n"
                "a1: nop\n"
                "b1 = $1234\n"
                "c1 = $12\n"
                "c2 = $13\n"
                "d1: lda c2\n"
                "lda c1\n"
                ".export e1 = 7\n"
                ".byte e1\n",
                "eaa513a51207");
        }



        TEST_METHOD (GlobalZpSymbolsUseZeroPageBeforeTheirDefinition)
        {
            Ca65Fixture::AssertBytes (
                ".globalzp ptr\n"
                "lda ptr\n"
                "lda (ptr),y\n"
                "ptr = $20\n",
                "a520b120");
        }



        TEST_METHOD (LocalCharChangesTheCheapLocalPrefix)
        {
            Ca65Fixture::AssertBytes (
                ".localchar '?'\n"
                "x1:\n"
                "?a: bne ?a\n"
                "x2:\n"
                "?a: beq ?a\n",
                "d0fef0fe");
        }



        TEST_METHOD (UnusedImportsAreAccepted)
        {
            Ca65Fixture::AssertBytes (
                ".import foo, bar\n"
                ".importzp baz\n"
                "rts\n",
                "60");
        }
    };
}
