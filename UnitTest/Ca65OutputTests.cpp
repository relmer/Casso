#include "Pch.h"

#include "Ca65Fixture.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Ca65OutputTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Ca65OutputTests
    //
    //  Addresses, symbols, files, and the listing.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Ca65OutputTests)
    {
    public:

        TEST_METHOD (TheDefaultStartIs0803)
        {
            AssemblyResult  result = Ca65Fixture::Assemble (" .word *\n");



            Assert::AreEqual ((Word) 0x0803, result.startAddress);
            Assert::AreEqual ((Word) 0x0805, result.endAddress);
        }



        TEST_METHOD (TheStartAddressCanChange)
        {
            AssemblerOptions  options = {};



            options.startAddress = (Word) 0x6000;

            Ca65Fixture::AssertBytes (" .word *\n", "0060", options);
            Assert::AreEqual ((Word) 0x6000, Ca65Fixture::Assemble (" .word *\n", options).startAddress);
        }



        TEST_METHOD (OrgSetsTheLoadAddress)
        {
            Assert::AreEqual ((Word) 0x0300, Ca65Fixture::Assemble (" .org $300\n nop\n").startAddress);
        }



        TEST_METHOD (SymbolsHaveTheirScopes)
        {
            AssemblyResult  result = Ca65Fixture::Assemble ("one = 1\n.proc main\n nop\ninner: rts\n.endproc\n");



            Assert::AreEqual ((Word) 1,      result.symbols.at ("one"));
            Assert::AreEqual ((Word) 0x0803, result.symbols.at ("main"));
            Assert::AreEqual ((Word) 0x0804, result.symbols.at ("main::inner"));
            Assert::AreEqual ((size_t) 0,    result.symbols.count ("CPU_6502"));
        }



        TEST_METHOD (PredefinedSymbolsAreConstants)
        {
            AssemblerOptions  options = {};



            options.predefinedSymbols = { { "SLOT", 6 } };

            Ca65Fixture::AssertBytes (".ifdef SLOT\n .byte SLOT\n.endif\n", "06", options);
        }



        TEST_METHOD (IncludesAreBesideTheFileThatIncludesThem)
        {
            AssemblerOptions  options = {};
            MockFileReader    reader;



            reader.files["lib/one.inc"] = " .byte 1\n .include \"two.inc\"\n";
            reader.files["lib/two.inc"] = " .byte 2\n";
            options.fileReader          = &reader;

            Ca65Fixture::AssertBytes (" .include \"lib/one.inc\"\n .byte 3\n", "010203", options);
        }



        TEST_METHOD (IncludeFoldersAreSearchedLast)
        {
            AssemblerOptions  options = {};
            MockFileReader    reader;



            reader.files["C:/inc/apple2.inc"] = "KBD := $C000\n";
            reader.files["C:/inc/local.inc"]  = "MINE = 1\n";
            reader.files["local.inc"]         = "MINE = 2\n";
            options.fileReader                = &reader;
            options.includeFolders            = { "C:/inc" };

            Ca65Fixture::AssertBytes (" .include \"apple2.inc\"\n .include \"local.inc\"\n lda KBD\n .byte MINE\n", "ad00c002", options);
        }



        TEST_METHOD (IncbinHasAnOffsetAndASize)
        {
            AssemblerOptions  options = {};
            MockFileReader    reader;



            reader.files["data.bin"] = std::string ("he\r\nlo\0!", 8);
            options.fileReader       = &reader;

            Ca65Fixture::AssertBytes (" .incbin \"data.bin\"\n .incbin \"data.bin\", 1, 2\n .incbin \"data.bin\", 6\n", "68650d0a6c6f0021650d0021", options);
        }



        TEST_METHOD (MissingFilesAreErrors)
        {
            AssemblerOptions  options = {};
            MockFileReader    reader;
            AssemblyResult    result;



            options.fileReader = &reader;
            result             = Ca65Fixture::Assemble (" nop\n .include \"gone.inc\"\n", options);

            Assert::AreEqual ((size_t) 1, result.errors.size());
            Assert::AreEqual (2, result.errors[0].lineNumber);
            Assert::IsTrue   (result.errors[0].message.find ("gone.inc") != std::string::npos);
        }



        TEST_METHOD (OutMessagesAreInTheResult)
        {
            AssemblyResult  result = Ca65Fixture::Assemble (" .out \"hello\"\n nop\n");



            Assert::AreEqual ((size_t) 1, result.messages.size());
            Assert::AreEqual (std::string ("hello"), result.messages[0]);
        }



        TEST_METHOD (TheListingHasEveryLine)
        {
            AssemblerOptions  options = {};
            AssemblyResult    result;



            options.generateListing = true;
            result                  = Ca65Fixture::Assemble ("start:\n lda #1\n.repeat 2\n nop\n.endrepeat\n rts\n", options);

            Assert::AreEqual ((size_t) 6, result.listing.size());
            Assert::AreEqual (std::string (" lda #1"), result.listing[1].sourceText);
            Assert::AreEqual ((Word) 0x0803, result.listing[1].address);
            Assert::IsTrue   (result.listing[1].bytes == std::vector<Byte> { 0xA9, 0x01 });
            Assert::IsTrue   (result.listing[2].bytes == std::vector<Byte> { 0xEA, 0xEA });
            Assert::AreEqual ((Word) 0x0807, result.listing[5].address);
        }
    };
}
