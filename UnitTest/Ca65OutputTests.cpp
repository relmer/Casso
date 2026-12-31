#include "Pch.h"

#include "Ca65DependencyFile.h"
#include "Ca65Fixture.h"
#include "Core/TextEncoding.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Ca65OutputTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Ca65OutputTests
    //
    //  Addresses, symbols, and files.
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
            Ca65Fixture::AssertBytes ("one = 1\n.proc main\n nop\ninner: rts\n.endproc\n .word one, main, main::inner\n", "ea60010003080408");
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



        //  The paths are those in ca65's object file.
        TEST_METHOD (IncludedFilesHaveThePathsOfTheCommandLine)
        {
            AssemblerOptions          options = {};
            MockFileReader            reader;
            AssemblyResult            result;
            std::vector<std::string>  files   = { "sub/m.s", "sub/lib/one.inc", "sub/two.inc", "./inc/three.inc", "bin/four.bin" };



            reader.files["sub/lib/one.inc"]   = " .include \"two.inc\"\n";
            reader.files["sub/two.inc"]       = " nop\n";
            reader.files["./inc/three.inc"]   = " .incbin \"four.bin\"\n";
            reader.files["bin/four.bin"]      = "A";
            reader.files["three.inc"]         = " .error \"The current folder is not searched\"\n";
            options.fileReader                = &reader;
            options.ca65.sourceName           = "sub/m.s";
            options.includeFolders            = { "./inc/" };
            options.ca65.binaryIncludeFolders = { "bin" };

            result = Ca65Fixture::AssembleObject (" .macpack generic\n .include \"lib/one.inc\"\n .include \"three.inc\"\n", options);

            Assert::IsTrue (result.success, TextEncoding::NarrowToWide (Ca65Fixture::FormatErrors (result)).c_str());
            Assert::IsTrue (result.sourceFiles == files);
        }



        TEST_METHOD (IncbinLooksInTheCurrentFolderFirst)
        {
            AssemblerOptions  options = {};
            MockFileReader    reader;



            reader.files["one.bin"]     = "A";
            reader.files["sub/one.bin"] = "B";
            reader.files["sub/two.bin"] = "C";
            options.fileReader          = &reader;
            options.ca65.sourceName     = "sub/m.s";

            Ca65Fixture::AssertBytes (" .incbin \"one.bin\"\n .incbin \"two.bin\"\n", "4143", options);
        }



        TEST_METHOD (ADependencyFileHasTheSourceFiles)
        {
            Assert::AreEqual (std::string ("my\\ obj.o:\ta.s inc/b\\ c.inc\n\na.s inc/b\\ c.inc:\n\n"),
                              Ca65DependencyFile::Compose ("my obj.o", { "a.s", "inc/b c.inc" }));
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



        TEST_METHOD (TheTargetDefinesItsSymbolsAndItsProcessor)
        {
            AssemblerOptions  options;
            std::string       source = ".ifdef __APPLE2__\n .byte 1\n.endif\n.ifdef __APPLE2ENH__\n .byte 2\n.endif\n .byte .cpu\n";



            Ca65Fixture::AssertBytes (source, "02");

            options.ca65.target = "apple2";
            Ca65Fixture::AssertBytes (source, "0102", options);

            options.ca65.target = "apple2enh";
            Ca65Fixture::AssertBytes (source, "010232", options);

            options.ca65.cpu = "6502";
            Ca65Fixture::AssertBytes (source, "010202", options);
        }



        TEST_METHOD (TheProcessorCanComeFromTheCommandLine)
        {
            AssemblerOptions  options;



            options.ca65.cpu = "65c02";
            Ca65Fixture::AssertBytes (" stz $10\n", "6410", options);
        }



        TEST_METHOD (FeaturesAndCaseCanComeFromTheCommandLine)
        {
            AssemblerOptions  options;



            options.ca65.features   = { "labels_without_colons" };
            options.ca65.ignoreCase = true;
            Ca65Fixture::AssertBytes ("Start nop\n jmp START\n", "ea4c0308", options);
        }



        TEST_METHOD (WarningsCanBeErrors)
        {
            AssemblerOptions  options;
            std::string       source = " nop\n .warning \"look\"\n";



            Assert::IsTrue (Ca65Fixture::Assemble (source).success);

            options.ca65.warningsAsErrors = true;
            Assert::IsFalse (Ca65Fixture::Assemble (source, options).success);
        }



        TEST_METHOD (UnresolvedSymbolsCanBeImports)
        {
            AssemblerOptions  options;
            AssemblyResult    result;



            options.ca65.autoImport = true;
            result                  = Ca65Fixture::AssembleObject (" jsr elsewhere\n", options);

            Assert::IsTrue  (result.success);
            Assert::IsFalse (Ca65Fixture::AssembleObject (" jsr elsewhere\n").success);

            result = Ca65Fixture::Assemble (" jsr elsewhere\n", options);

            Assert::IsFalse (result.success);
            Assert::IsTrue  (Ca65Fixture::FormatErrors (result).find ("\"elsewhere\"") != std::string::npos);
        }



        TEST_METHOD (IncbinHasSeparateFolders)
        {
            AssemblerOptions  options;
            MockFileReader    reader;
            AssemblyResult    result;



            reader.files["C:/bin/data.bin"]     = "AB";
            options.fileReader                = &reader;
            options.includeFolders            = { "C:/bin" };
            result                            = Ca65Fixture::Assemble (" .incbin \"data.bin\"\n", options);
            Assert::IsFalse (result.success);

            options.ca65.binaryIncludeFolders = { "C:/bin" };
            Ca65Fixture::AssertBytes (" .incbin \"data.bin\"\n", "4142", options);
        }



        TEST_METHOD (OutMessagesAreInTheResult)
        {
            AssemblyResult  result = Ca65Fixture::Assemble (" .out \"hello\"\n nop\n");



            Assert::AreEqual ((size_t) 1, result.messages.size());
            Assert::AreEqual (std::string ("hello"), result.messages[0]);
        }



        TEST_METHOD (TheWarningLevelSelectsWarnings)
        {
            AssemblerOptions  options;
            std::string       source = " .import unused\n .export big: zp\nbig = $1234\n:\n lda later\nlater = 5\n .warning \"look\"\n";



            options.ca65.warningLevel = 0;
            AssertWarnings (source, options, { 5, 7 });

            options.ca65.warningLevel = 1;
            AssertWarnings (source, options, { 3, 4, 5, 7 });
            AssertWarnings (source, {},      { 3, 4, 5, 7 });

            options.ca65.warningLevel = 2;
            AssertWarnings (source, options, { 1, 3, 4, 5, 7 });
        }



        TEST_METHOD (AHiddenWarningIsNotAnError)
        {
            AssemblerOptions  options;
            std::string       source = ":\n nop\n";



            options.ca65.warningsAsErrors = true;
            Assert::IsFalse (Ca65Fixture::AssembleObject (source, options).success);

            options.ca65.warningLevel = 0;
            Assert::IsTrue (Ca65Fixture::AssembleObject (source, options).success);
        }



        TEST_METHOD (UnusedSymbolsAreLevelTwoWarnings)
        {
            AssemblerOptions  options;



            options.ca65.warningLevel = 2;
            AssertWarnings ("one = 1\ntwo = 2\n .export three = 3\n .byte one\n", options, { 2 });
        }



        TEST_METHOD (RelaxChecksAllowsAnAddressInOneByte)
        {
            AssertRelaxed (" .import there\n .byte there\n");
            AssertRelaxed (" .import there\n lda #there\n");
        }



        TEST_METHOD (RelaxChecksAllowsABranchToAnotherFile)
        {
            AssertRelaxed (" .import there\n bne there\n");
        }



        TEST_METHOD (RelaxChecksAllowsAJmpPointerThatCrossesAPage)
        {
            AssertRelaxed (" jmp ($12FF)\n");
        }



        TEST_METHOD (RelaxChecksKeepsTheRangeOfAConstant)
        {
            AssemblerOptions  options;



            options.ca65.relaxChecks = true;
            Assert::IsFalse (Ca65Fixture::AssembleObject (" .byte 300\n", options).success);
        }



        TEST_METHOD (AlignmentsCanBeWarnings)
        {
            AssemblerOptions  options;
            std::string       source = " nop\n .align 4\n .align 4\n";
            AssemblyResult    result;



            AssertWarnings (source, options, {});

            options.ca65.warnAlignWaste = true;
            result                      = Ca65Fixture::AssembleObject (source, options);

            Assert::AreEqual ((size_t) 1, result.warnings.size());
            Assert::AreEqual (2, result.warnings[0].lineNumber);
            Assert::AreEqual (std::string ("The alignment adds 3 bytes"), result.warnings[0].message);
        }



        TEST_METHOD (ExpandMacrosListsTheLinesOfAMacro)
        {
            AssemblerOptions  options;
            std::string       source = ".macro two p1\n lda #p1\n.if 1\n.endif\n.endmacro\n two 7\n";



            AssertRows (source, options, { "000000r 1  A9 07         two 7" });

            options.ca65.expandMacros = 1;
            AssertRows (source, options, { "000000r 1                two 7", "000000r 0  A9 07        >  lda #p1" });
            Assert::AreEqual ((size_t) 0, CountRows (source, options, "> .IF 1"));

            options.ca65.expandMacros = 2;
            AssertRows (source, options, { "000000r 0  A9 07        >  lda #p1", "000002r 0               > .IF 1" });
        }



        TEST_METHOD (TheListingCanHaveMoreOrFewerBytes)
        {
            AssemblerOptions  options;
            std::string       source = " .byte 1,2,3,4,5,6,7,8,9,10,11,12,13\n";



            options.ca65.listBytes = 5;
            AssertRows (source, options, { "000004r 1  05           " });

            options.ca65.listBytes = 0;
            AssertRows (source, options, { "000008r 1  09 0A 0B 0C  ", "00000Cr 1  0D           " });
        }



        TEST_METHOD (ListbytesChangesTheLinesAfterIt)
        {
            AssertRows (" .listbytes 4\n .byte 1,2,3,4,5\n .listbytes unlimited\n .res 13\n", {}, { "000005r 1                .listbytes unlimited", "000011r 1  xx           " });
            Ca65Fixture::AssertError (" .listbytes 3\n", 1, "from 4 to 255");
        }



        TEST_METHOD (ListOffRemovesLines)
        {
            std::string  source = " .list off\n nop\n .list on\n rts\n";



            AssertRows (source, {}, { "000000r 1                .list off", "000001r 1                .list on", "000001r 1  60            rts" });
            Assert::AreEqual ((size_t) 0, CountRows (source, {}, "nop"));
        }



        TEST_METHOD (AnExtraListOffIsAnErrorInAListing)
        {
            AssemblerOptions  options;
            std::string       source = " .list off\n .list off\n nop\n";



            Assert::IsTrue (Ca65Fixture::AssembleObject (source, options).success);

            options.generateListing = true;
            Assert::IsFalse (Ca65Fixture::AssembleObject (source, options).success);
        }



        TEST_METHOD (TheListingCanHaveSegments)
        {
            AssemblerOptions  options;



            options.ca65.listsSegments = true;
            AssertRows (" nop\n .bss\n .res 1\n", options, { "00.000000r 1  EA            nop", "02.000000r 1  xx            .res 1", "Segment: 00 = CODE", "Segment: 02 = BSS" });
        }



        TEST_METHOD (TheListingCanHavePages)
        {
            AssemblerOptions  options;
            AssemblyResult    result;
            std::string       source;



            for (int line = 0; line < 40; line++)
            {
                source += " nop\n";
            }

            options.generateListing = true;
            result                  = Ca65Fixture::AssembleObject (source, options);
            Assert::AreEqual ((size_t) 45, result.listingRows.size());

            options.ca65.pageLength = 32;
            result                  = Ca65Fixture::AssembleObject (source, options);
            Assert::AreEqual ((size_t) 49, result.listingRows.size());
            Assert::AreEqual (std::string ("\fCassoCli ca65"), result.listingRows[32]);

            Assert::AreEqual ((size_t) 1, CountRows (" .pagelength 32\n" + source, {}, "\f"));
            Ca65Fixture::AssertError (" .pagelength 128\n", 1, "from 32 to 127");
        }

    private:

        //  The lines the warnings are on, in order.
        static void AssertWarnings (const std::string & source, const AssemblerOptions & options, const std::vector<int> & lines)
        {
            AssemblyResult    result = Ca65Fixture::AssembleObject (source, options);
            std::vector<int>  found;



            Assert::IsTrue (result.success, TextEncoding::NarrowToWide (Ca65Fixture::FormatErrors (result)).c_str());

            for (const AssemblyError & warning : result.warnings)
            {
                found.push_back (warning.lineNumber);
            }

            Assert::IsTrue (lines == found, TextEncoding::NarrowToWide (source).c_str());
        }



        //  An error that --relax-checks turns off.
        static void AssertRelaxed (const std::string & source)
        {
            AssemblerOptions  options;



            Assert::IsFalse (Ca65Fixture::AssembleObject (source, options).success);

            options.ca65.relaxChecks = true;
            Assert::IsTrue (Ca65Fixture::AssembleObject (source, options).success);
        }



        static size_t CountRows (const std::string & source, AssemblerOptions options, const std::string & text)
        {
            AssemblyResult  result;



            options.generateListing = true;
            result                  = Ca65Fixture::AssembleObject (source, options);

            Assert::IsTrue (result.success, TextEncoding::NarrowToWide (Ca65Fixture::FormatErrors (result)).c_str());

            return (size_t) std::ranges::count_if (result.listingRows, [&] (const std::string & row) { return row.find (text) != std::string::npos; });
        }



        static void AssertRows (const std::string & source, const AssemblerOptions & options, const std::vector<std::string> & rows)
        {
            for (const std::string & row : rows)
            {
                Assert::AreEqual ((size_t) 1, CountRows (source, options, row), TextEncoding::NarrowToWide (row).c_str());
            }
        }
    };
}
