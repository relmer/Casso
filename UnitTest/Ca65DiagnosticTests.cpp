#include "Pch.h"

#include "Ca65Fixture.h"
#include "DiagnosticFormatter.h"
#include "Core/TextEncoding.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Ca65DiagnosticTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Ca65DiagnosticTests
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Ca65DiagnosticTests)
    {
    public:

        TEST_METHOD (UndefinedSymbolsAreErrors)
        {
            Ca65Fixture::AssertError (" nop\n jmp nowhere\n", 2, "Symbol is not defined: nowhere");
        }



        TEST_METHOD (AWordThatIsNotAnInstructionIsAnError)
        {
            Ca65Fixture::AssertError (" lad #1\n", 1, "lad is not an instruction, a directive, or a macro");
        }



        TEST_METHOD (LargeValuesAreErrors)
        {
            Ca65Fixture::AssertError (" lda #300\n",            1, "300 is not from 0 to 255");
            Ca65Fixture::AssertError (" .byte -1\n",            1, "-1 is not from 0 to 255");
            Ca65Fixture::AssertError ("x1: lda #x1\n",          1, "This is a 2-byte address");
            Ca65Fixture::AssertError ("x1: .res 200\n bne x1\n", 2, "out of range");
        }



        TEST_METHOD (UnknownAddressingModesAreErrors)
        {
            Ca65Fixture::AssertError (" sta #1\n",           1, "STA does not have this addressing mode");
            Ca65Fixture::AssertError (" jmp ($1234,x)\n",    1, "JMP does not have this addressing mode");
        }



        TEST_METHOD (CmosInstructionsNeedTheirProcessor)
        {
            Ca65Fixture::AssertError (" stz $12\n", 1, "stz is not an instruction");
        }



        TEST_METHOD (DuplicateSymbolsAreErrors)
        {
            Ca65Fixture::AssertError ("x1: nop\nx1: nop\n", 2, "x1");
        }



        TEST_METHOD (OpenBlocksAreErrors)
        {
            Ca65Fixture::AssertError (" nop\n.if 1\n nop\n",         2, ".if has no .endif");
            Ca65Fixture::AssertError (" nop\n.endif\n",               2, ".endif");
            Ca65Fixture::AssertError (".endproc\n",                   1, ".endproc has no .proc");
            Ca65Fixture::AssertError (".macro m\n nop\n",             1, "Macro has no .endmacro");
            Ca65Fixture::AssertError (".repeat 2\n nop\n",            1, ".repeat has no .endrepeat");
            Ca65Fixture::AssertError (" nop\n.proc main\n nop\n",    2, ".proc main has no .endproc");
            Ca65Fixture::AssertError (" nop\n.scope foo\n nop\n",    2, ".scope foo has no .endscope");
            Ca65Fixture::AssertError (" nop\n.scope\n nop\n",        2, "This .scope has no .endscope");
            Ca65Fixture::AssertError (" nop\n.proc\n nop\n",         2, "This .proc has no .endscope");
        }



        TEST_METHOD (SymbolsDefinedByThemselvesAreErrors)
        {
            Ca65Fixture::AssertError ("x1 = x2\nx2 = x1\n .word x1\n", 1, "Circular definition: x");
            Ca65Fixture::AssertError ("x1 = x2 + 1\nx2 = x1\n",         2, "Circular definition: x");
        }



        TEST_METHOD (ALongChainOfSymbolsAssembles)
        {
            constexpr int   kLinks  = 2000;
            constexpr Word  kStart  = 0x0803;
            std::string     source  = "s0: nop\n";
            AssemblyResult  result;



            for (int link = 1; link <= kLinks; link++)
            {
                source += std::format ("s{} = s{} + 1\n", link, link - 1);
            }

            source += std::format (" .word s{}\n", kLinks);
            result  = Ca65Fixture::Assemble (source);

            Assert::IsTrue (result.success);
            Assert::IsTrue (result.bytes == std::vector<Byte> { 0xEA, (Byte) (kStart + kLinks), (Byte) ((kStart + kLinks) >> 8) });
        }



        TEST_METHOD (DeepNestingIsAnError)
        {
            constexpr size_t  kDeep = 1000;
            std::string       minus (kDeep, '-');
            std::string       sum   = " .word later";



            for (size_t term = 0; term < kDeep; term++)
            {
                sum += "+1+later-later";
            }

            Ca65Fixture::AssertError (" .byte " + std::string (kDeep, '(') + "1" + std::string (kDeep, ')') + "\n", 1, "nested too deeply");
            Ca65Fixture::AssertError (" .byte " + minus + "1\n",                                                     1, "nested too deeply");
            Ca65Fixture::AssertError (sum + "\nlater: nop\n",                                                     1, "nested too deeply");
        }



        TEST_METHOD (EndlessExpansionsAreErrors)
        {
            AssemblerOptions  options;



            options.ca65.maxExpandedTokens = 20'000;

            Ca65Fixture::AssertError (".macro m1\n m1\n.endmacro\n m1\n",            2, "Macros are nested too deeply");
            Ca65Fixture::AssertError (".macro m1 a1\n m1 {a1 a1}\n.endmacro\n m1 x\n", 4, "expansion produced too much source", options);
            Ca65Fixture::AssertError (" .byte .sprintf (\"%2000000000d\", 1)\n",      1, "format");
        }



        //  ca65 stops at the same depth.
        TEST_METHOD (RepeatsHaveALimitOfNesting)
        {
            const std::string  source = ".macro m\nn .set n-1\n.if n > 0\n .repeat 1\n m\n .endrepeat\n.endif\n.endmacro\n";



            Ca65Fixture::AssertBytes (source + "n .set 129\n m\n nop\n", "ea");
            Ca65Fixture::AssertError (source + "n .set 130\n m\n nop\n", 6, "Macros and .repeat blocks are nested too deeply");
        }



        TEST_METHOD (ArgumentsThatDoubleInLengthAreAnError)
        {
            AssemblerOptions  options = {};
            AssemblyResult    result;



            options.ca65.maxExpansionSize = 100'000;

            result = Ca65Fixture::Assemble (".macro m1 a1\n m1 .concat (a1, a1)\n.endmacro\n m1 \"0123456789abcdef\"\n", options);

            Assert::IsTrue (Ca65Fixture::FormatErrors (result).find ("Macro and .repeat expansion produced too much source") != std::string::npos);
        }



        TEST_METHOD (ErrorAndAssertStopTheAssembly)
        {
            Ca65Fixture::AssertError (" .error \"not today\"\n",                         1, "not today");
            Ca65Fixture::AssertError (" nop\n .assert * = $1000, error, \"wrong place\"\n", 2, "wrong place");
        }



        TEST_METHOD (AssertWarningsDoNotStopTheAssembly)
        {
            AssemblyResult  result = Ca65Fixture::Assemble (" nop\n .assert 0, warning, \"look here\"\n");



            Assert::IsTrue   (result.success);
            Assert::AreEqual ((size_t) 1, result.warnings.size());
            Assert::IsTrue   (result.warnings[0].message.find ("look here") != std::string::npos);
        }



        static std::string FormatWarnings (const std::string & source, const AssemblerOptions & options = {})
        {
            AssemblyResult  result = Ca65Fixture::AssembleObject (source, options);
            std::string     text;



            Assert::IsTrue (result.success, TextEncoding::NarrowToWide (Ca65Fixture::FormatErrors (result)).c_str());

            for (const AssemblyError & warning : result.warnings)
            {
                text += DiagnosticFormatter::Format (warning, "test.s", DiagnosticSeverity::Warning) + "\n";
            }

            return text;
        }



        //  The lines are those of ca65.
        TEST_METHOD (AWarningInAMacroIsReportedForEachUse)
        {
            Assert::AreEqual (std::string ("test.s:5:2: warning: look\ntest.s:3:2: note: This line is in the macro\n"
                                           "test.s:7:2: warning: look\ntest.s:3:2: note: This line is in the macro\n"),
                              FormatWarnings (".macro mac\n nop\n .warning \"look\"\n.endmacro\n mac\n nop\n mac\n"));

            Assert::AreEqual (std::string ("test.s:7:2: warning: look\ntest.s:5:2: note: This line is in the macro\ntest.s:2:2: note: This line is in the macro\n"),
                              FormatWarnings (".macro inner\n .warning \"look\"\n.endmacro\n.macro outer\n inner\n.endmacro\n outer\n"));

            Assert::AreEqual (std::string ("test.s:4:2: warning: Assertion failed: nine\ntest.s:2:2: note: This line is in the macro\n"
                                           "test.s:5:2: warning: Assertion failed: nine\ntest.s:2:2: note: This line is in the macro\n"),
                              FormatWarnings (".macro mac v1\n .assert v1 = 9, warning, \"nine\"\n.endmacro\n mac 1\n mac 2\n"));
        }



        TEST_METHOD (AWarningInARepeatIsReportedOnce)
        {
            Assert::AreEqual (std::string ("test.s:3:1: warning: look\ntest.s:2:2: note: This line is in the .repeat\n"),
                              FormatWarnings (".repeat 3\n .warning \"look\"\n.endrepeat\n"));
        }



        TEST_METHOD (AWarningAtTheEndHasTheLineOfTheUse)
        {
            AssemblerOptions  options;



            options.ca65.warningLevel = 2;

            Assert::AreEqual (std::string ("test.s:5:2: warning: This unnamed label is never used\ntest.s:3:1: note: This line is in the macro\n"
                                           "test.s:5:2: warning: Symbol is defined but never used: one\ntest.s:2:1: note: This line is in the macro\n"
                                           "test.s:6:2: warning: This unnamed label is never used\ntest.s:3:1: note: This line is in the macro\n"
                                           "test.s:6:2: warning: Symbol is defined but never used: two\ntest.s:2:1: note: This line is in the macro\n"),
                              FormatWarnings (".macro mac v1\nv1: nop\n: nop\n.endmacro\n mac one\n mac two\n", options));
        }



        TEST_METHOD (AMacroInAnIncludedFileHasItsFileInTheNote)
        {
            MockFileReader    reader;
            AssemblerOptions  options;



            reader.files["mac.inc"] = ".macro mac\n .warning \"look\"\n.endmacro\n";
            reader.files["use.inc"] = " mac\n";
            options.fileReader      = &reader;

            Assert::AreEqual (std::string ("test.s:2:2: warning: look\nmac.inc:2:2: note: This line is in the macro\n"
                                           "use.inc:1:2: warning: look\nmac.inc:2:2: note: This line is in the macro\n"
                                           "use.inc:1:2: warning: look\nmac.inc:2:2: note: This line is in the macro\n"),
                              FormatWarnings (" .include \"mac.inc\"\n mac\n .include \"use.inc\"\n .include \"use.inc\"\n", options));
        }



        //  The line of the macro is first in ca65 too.
        TEST_METHOD (AWarningInAFileThatAMacroIncludesHasTheLineOfTheMacro)
        {
            MockFileReader    reader;
            AssemblerOptions  options;



            reader.files["one.inc"] = " .warning \"look\"\n";
            options.fileReader      = &reader;

            Assert::AreEqual (std::string ("test.s:2:2: warning: look\none.inc:1:2: note: This line is in the included file\n"),
                              FormatWarnings (".macro mac\n .include \"one.inc\"\n.endmacro\n mac\n", options));
        }



        TEST_METHOD (ARecursiveMacroHasALimitOfNotes)
        {
            AssemblyResult  result = Ca65Fixture::AssembleObject (".macro mac n1\n .if n1 > 0\n mac n1 - 1\n .else\n .warning \"look\"\n .endif\n.endmacro\n mac 10\n");



            Assert::AreEqual ((size_t) 1, result.warnings.size());
            Assert::AreEqual (8, result.warnings[0].lineNumber);
            Assert::AreEqual ((size_t) 9, result.warnings[0].notes.size());
            Assert::AreEqual (3, result.warnings[0].notes[0].lineNumber);
            Assert::AreEqual (8, result.warnings[0].notes[8].lineNumber);
            Assert::AreEqual (std::string ("The number of lines not printed: 3"), result.warnings[0].notes[8].message);
        }



        TEST_METHOD (AFatalWarningInAMacroHasTheLineOfTheUse)
        {
            AssemblerOptions  options;



            options.warningMode = WarningMode::FatalWarnings;

            Ca65Fixture::AssertError (".macro mac\n .warning \"look\"\n.endmacro\n mac\n", 4, "look", options);
        }



        //  ca65 has the line of the macro here too.
        TEST_METHOD (AnAddressSizeWarningHasTheLineOfTheMacro)
        {
            Assert::AreEqual (std::string ("test.s:2:11: warning: later is in zero page but is defined later, so this uses absolute addressing. Define it earlier to use zero page\n"),
                              FormatWarnings (".macro mac\n lda later\n.endmacro\n mac\n mac\nlater = 5\n"));
        }



        //  ca65 has the first use, and only when the definition is in the scope
        //  of the use.
        TEST_METHOD (AnAddressSizeWarningIsForTheFirstUseInTheScope)
        {
            Assert::AreEqual (std::string ("test.s:1:11: warning: later is in zero page but is defined later, so this uses absolute addressing. Define it earlier to use zero page\n"),
                              FormatWarnings (" lda later\n lda later+1\nlater = 5\n"));
            Assert::AreEqual (std::string(), FormatWarnings (".proc one\n lda later\n.endproc\nlater = 5\n"));
            Assert::AreEqual (std::string ("test.s:2:11: warning: later is in zero page but is defined later, so this uses absolute addressing. Define it earlier to use zero page\n"),
                              FormatWarnings (".proc one\n lda later\nlater = 5\n.endproc\n"));
        }



        TEST_METHOD (ErrorsInAMacroHaveTheLineOfTheMacro)
        {
            Ca65Fixture::AssertError (".macro m\n nop\n lda #300\n.endmacro\n m\n", 3, "300 is not from 0 to 255");
        }



        //  An infinite macro must end with an error.
        TEST_METHOD (MacrosThatNeverEndAreErrors)
        {
            Ca65Fixture::AssertError (".macro m\n m\n.endmacro\n m\n", 2, "m");
        }
    };
}
