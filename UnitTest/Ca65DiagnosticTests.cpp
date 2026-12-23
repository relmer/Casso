#include "Pch.h"

#include "Ca65Fixture.h"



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

            Ca65Fixture::AssertError (".macro m1\n m1\n.endmacro\n m1\n",            2, "nested too deeply");
            Ca65Fixture::AssertError (".macro m1 a1\n m1 {a1 a1}\n.endmacro\n m1 x\n", 4, "expansion produced too much source", options);
            Ca65Fixture::AssertError (" .byte .sprintf (\"%2000000000d\", 1)\n",      1, "format");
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
