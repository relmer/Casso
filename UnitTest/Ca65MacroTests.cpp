#include "Pch.h"

#include "Ca65Fixture.h"
#include "Cc65/Cc65ObjectReader.h"
#include "Core/TextEncoding.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Ca65MacroTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Ca65MacroTests
    //
    //  The bytes are from ca65 and ld65 V2.19 with the apple2-asm configuration.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Ca65MacroTests)
    {
    public:

        TEST_METHOD (ParametersAndLocalLabels)
        {
            Ca65Fixture::AssertBytes (
                ".macro ldi arg, v2\n"
                ".local skip\n"
                "lda #arg\n"
                ".ifnblank v2\n"
                "ldx #v2\n"
                ".endif\n"
                "bne skip\n"
                ".byte .paramcount\n"
                "skip:\n"
                ".endmacro\n"
                "ldi 1\n"
                "ldi 2,3\n"
                "ldi {<5}, 6\n",
                "a901d00101a902a203d00102a905a206d00102");
        }



        TEST_METHOD (ExitmacroStopsAnExpansion)
        {
            Ca65Fixture::AssertBytes (
                ".macro m x1\n"
                ".byte x1\n"
                ".if x1 = 2\n"
                ".exitmacro\n"
                ".endif\n"
                ".byte $ff\n"
                ".endmacro\n"
                "m 1\n"
                "m 2\n",
                "01ff02");
        }



        TEST_METHOD (MacrosCallThemselves)
        {
            Ca65Fixture::AssertBytes (
                ".macro down n\n"
                ".if n > 0\n"
                ".byte n\n"
                "down n-1\n"
                ".endif\n"
                ".endmacro\n"
                "down 3\n",
                "030201");
        }



        TEST_METHOD (AMacroCanReplaceItsDefinition)
        {
            Ca65Fixture::AssertBytes (
                ".macro m\n"
                ".byte 1\n"
                ".endmacro\n"
                "m\n"
                ".delmacro m\n"
                ".macro m\n"
                ".byte 2\n"
                ".endmacro\n"
                "m\n",
                "0102");
        }



        TEST_METHOD (RepeatHasACounter)
        {
            Ca65Fixture::AssertBytes (
                ".repeat 3, I\n"
                ".byte I*2\n"
                ".ident(.sprintf(\"lab%d\",I)):\n"
                ".endrepeat\n"
                ".word lab0, lab2\n",
                "00020404080608");
        }



        //  The text is ca65's, which is not C's for a string, a character, or #.
        TEST_METHOD (SprintfHasFlagsWidthsAndPrecisions)
        {
            struct Case
            {
                const char  * format;
                const char  * value;
                const char  * text;
            };

            const Case  cases[] =
            {
                { "[%5d]",             "42",        "[   42]" },
                { "[%-5d]",            "42",        "[42   ]" },
                { "[%05d]",            "-42",       "[-0042]" },
                { "[%-05d]",           "42",        "[42   ]" },
                { "[%+05d]",           "42",        "[+0042]" },
                { "[% d]",             "42",        "[ 42]" },
                { "[%+ d]",            "42",        "[+42]" },
                { "[%+u]",             "42",        "[+42]" },
                { "[%u]",              "-1",        "[4294967295]" },
                { "[%5.3d]",           "7",         "[  007]" },
                { "[%05.3d]",          "7",         "[  007]" },
                { "[%.0d]",            "0",         "[]" },
                { "[%.d]",             "0",         "[]" },
                { "[%#x]",             "0",         "[0x0]" },
                { "[%#X]",             "255",       "[0XFF]" },
                { "[%#08x]",           "255",       "[0x0000ff]" },
                { "[%-#8x]",           "255",       "[0xff    ]" },
                { "[%#o]",             "8",         "[010]" },
                { "[%#.5o]",           "8",         "[00010]" },
                { "[%x]",              "-1",        "[ffffffff]" },
                { "[%i]",              "$80000000", "[-2147483648]" },
                { "[%5s]",             "\"abc\"",   "[abc  ]" },
                { "[%-5s]",            "\"abc\"",   "[  abc]" },
                { "[%05s]",            "\"abc\"",   "[abc  ]" },
                { "[%.2s]",            "\"abc\"",   "[ab]" },
                { "[%5.2s]",           "\"abc\"",   "[ab   ]" },
                { "[%3c]",             "'x'",       "[x  ]" },
                { "[%-3c]",            "'x'",       "[  x]" },
                { "[%.0c]",            "'x'",       "[]" },
                { "[%- +#010.4d]",     "42",        "[+0042     ]" },
            };



            for (const Case & one : cases)
            {
                AssemblyResult  result = Ca65Fixture::Assemble (std::format (" .byte .sprintf (\"{}\", {}), \"|\"\n", one.format, one.value));

                Assert::AreEqual (one.text + std::string ("|"), std::string (result.bytes.begin(), result.bytes.end()));
            }

            Ca65Fixture::AssertError (" .byte .sprintf (\"%65536d\", 1)\n", 1, "Invalid .sprintf format");
            Ca65Fixture::AssertError (" .byte .sprintf (\"%f\", 1)\n",     1, "Invalid .sprintf format");
        }



        TEST_METHOD (RepeatsNest)
        {
            Ca65Fixture::AssertBytes (
                ".repeat 2, I\n"
                ".repeat 2, J\n"
                ".byte I*16+J\n"
                ".endrepeat\n"
                ".endrepeat\n",
                "00011011");
        }



        TEST_METHOD (DefineReplacesTokens)
        {
            Ca65Fixture::AssertBytes (
                ".define one 1\n"
                ".define add(v,w) v+w\n"
                ".byte one, add(2,3)*2, add(one,one)\n"
                ".undefine one\n"
                "one = 9\n"
                ".byte one\n",
                "010a0209");
        }



        TEST_METHOD (TokenFunctionsSelectTokens)
        {
            Ca65Fixture::AssertBytes (
                ".byte .strlen(\"abc\"), .strat(\"abc\",1), .concat(\"a\",\"b\")\n"
                ".byte .left(1, 5 + 6), .right(1, 7 , 8), .mid(2,1, 1 + 9), .tcount(a b c)\n",
                "0362616205080903");
        }



        TEST_METHOD (MatchComparesTokens)
        {
            Ca65Fixture::AssertBytes (
                ".macro op arg\n"
                ".if .xmatch(.left(1,{arg}), #)\n"
                "lda arg\n"
                ".elseif .match({arg}, x)\n"
                "txa\n"
                ".else\n"
                "lda arg\n"
                ".endif\n"
                ".endmacro\n"
                "op #5\n"
                "op x\n"
                "op $1234\n",
                "a9058aad3412");
        }



        TEST_METHOD (ConditionalsNest)
        {
            Ca65Fixture::AssertBytes (
                "A1 = 1\n"
                ".if A1\n"
                ".if 0\n"
                ".byte 1\n"
                ".elseif 1\n"
                ".byte 2\n"
                ".else\n"
                ".byte 3\n"
                ".endif\n"
                ".else\n"
                ".byte 4\n"
                ".endif\n"
                ".ifdef A1\n"
                ".byte 5\n"
                ".endif\n"
                ".ifndef B1\n"
                ".byte 6\n"
                ".endif\n"
                ".ifref A1\n"
                ".byte 7\n"
                ".endif\n",
                "02050607");
        }



        TEST_METHOD (SkippedSourceIsNotChecked)
        {
            Ca65Fixture::AssertBytes (
                ".if 0\n"
                "this is # not , valid (\n"
                ".error \"no\"\n"
                ".endif\n"
                ".byte 1\n",
                "01");
        }



        TEST_METHOD (GenericMacpackAddsBranches)
        {
            Ca65Fixture::AssertBytes (
                ".macpack generic\n"
                "x1: add #1\n"
                "sub #2\n"
                "blt x1\n"
                "bge x1\n"
                "bgt x1\n"
                "ble x1\n",
                "18690138e90290f8b0f6f002b0f2f0f090ee");
        }



        TEST_METHOD (LongbranchMacpackSelectsAForm)
        {
            Ca65Fixture::AssertBytes (
                ".macpack longbranch\n"
                "near: jeq near\n"
                "jne far\n"
                ".res 200\n"
                "far: jcc near\n",
                "f0fef0034cd20800000000000000000000000000000000000000000000000000"
                "0000000000000000000000000000000000000000000000000000000000000000"
                "0000000000000000000000000000000000000000000000000000000000000000"
                "0000000000000000000000000000000000000000000000000000000000000000"
                "0000000000000000000000000000000000000000000000000000000000000000"
                "0000000000000000000000000000000000000000000000000000000000000000"
                "000000000000000000000000000000b0034c0308");
        }



        TEST_METHOD (VariableNumbersOfArguments)
        {
            Ca65Fixture::AssertBytes (
                ".macro bytes a1, a2, a3\n"
                ".byte a1\n"
                ".ifnblank a2\n"
                "bytes a2, a3\n"
                ".endif\n"
                ".endmacro\n"
                "bytes 1, 2, 3\n"
                "bytes 4\n",
                "01020304");
        }



        TEST_METHOD (ConstantTestsOperands)
        {
            Ca65Fixture::AssertBytes (
                ".macro p v\n"
                ".if .const(v)\n"
                ".byte 1\n"
                ".else\n"
                ".byte 2\n"
                ".endif\n"
                ".endmacro\n"
                "q = 4\n"
                "p q\n"
                "p later\n"
                "later: .byte .def(q), .defined(zz), .blank(), .blank({x})\n",
                "010201000100");
        }



        TEST_METHOD (ModuleMacpackStartsADriver)
        {
            Assert::AreEqual (std::string ("HEADER"), FindSegmentWithBytes (".macpack module\n module_header _drv\n .byte 1\n"));
            Assert::AreEqual (std::string ("DATA"),   FindSegmentWithBytes ("DYN_DRV = 0\n.macpack module\n module_header _drv\n .byte 1\n"));

            Assert::IsFalse (Ca65Fixture::AssembleObject (".macpack module\n module_header _drv\n .word _drv\n").success);
            Assert::IsTrue  (Ca65Fixture::AssembleObject ("DYN_DRV = 0\n.macpack module\n module_header _drv\n .word _drv\n").success);
        }



        TEST_METHOD (CpuMacpackIsAWarning)
        {
            AssemblyResult  result = Ca65Fixture::AssembleObject (".macpack cpu\n .byte CPU_6502\n");



            Assert::IsTrue (result.success);
            Assert::AreEqual ((size_t) 1, result.warnings.size());
        }



        TEST_METHOD (AFileIsReadBeforeTheRestOfTheMacro)
        {
            AssemblerOptions  options = {};
            MockFileReader    reader;



            reader.files["one.inc"] = "foo: .byte 2\n";
            options.fileReader      = &reader;

            Ca65Fixture::AssertBytes (
                ".macro add file\n"
                ".proc bar\n"
                " .byte 1\n"
                " .include file\n"
                " .byte 3\n"
                ".endproc\n"
                ".endmacro\n"
                " add \"one.inc\"\n"
                " .byte 4\n"
                " .word bar::foo - bar\n",
                "010203040100",
                options);
        }



        TEST_METHOD (AFileIsReadInEachPassOfARepeat)
        {
            AssemblerOptions  options = {};
            MockFileReader    reader;



            reader.files["one.inc"] = " .byte 2\n";
            options.fileReader      = &reader;

            Ca65Fixture::AssertBytes (" .repeat 2, i\n .byte i\n .include \"one.inc\"\n .byte 3\n .endrepeat\n .byte 4\n", "00020301020304", options);
        }



        TEST_METHOD (AProcWithoutANameIsAScope)
        {
            AssemblyResult  result = Ca65Fixture::AssembleObject (" .proc\n nop\n .endscope\n");



            Assert::IsTrue (result.success);
            Assert::AreEqual ((size_t) 1, result.warnings.size());
            Assert::IsFalse (Ca65Fixture::AssembleObject (" .proc\n nop\n .endproc\n").success);
        }

    private:

        static std::string FindSegmentWithBytes (const std::string & source)
        {
            AssemblyResult  result = Ca65Fixture::AssembleObject (source);
            Cc65Object      object;
            std::string     error;
            std::string     name;



            Assert::IsTrue (result.success, TextEncoding::NarrowToWide (Ca65Fixture::FormatErrors (result)).c_str());
            Assert::IsTrue (Cc65ObjectReader::TryRead (result.bytes, object, error));

            for (const Cc65Section & section : object.sections)
            {
                name += section.size != 0 ? object.GetString (section.name) : std::string();
            }

            return name;
        }
    };
}
