#include "Pch.h"

#include "Ca65Fixture.h"
#include "CommandLineParser.h"
#include "Cli/ArtifactWriter.h"
#include "Cli/Ld65Mode.h"
#include "Cc65/Cc65ExprOp.h"
#include "Cc65/Cc65ObjectReader.h"
#include "Cc65/Cc65SearchPaths.h"
#include "Cc65/Ld65ConfigParser.h"
#include "Cc65/Ld65LinkInput.h"
#include "Cc65/Ld65Linker.h"
#include "Cc65/Ld65Report.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Ld65LinkTests
{
    static std::wstring Widen (const std::string & text)
    {
        return TextEncoding::NarrowToWide (text);
    }





    static std::vector<Byte> AssembleBytes (const std::string & source)
    {
        AssemblerOptions  options = {};
        AssemblyResult    result;



        options.ca65.sourceName  = "game.s";

        result = Ca65Fixture::AssembleObject (source, options);

        Assert::IsTrue (result.success, Widen (Ca65Fixture::FormatErrors (result)).c_str());

        return result.bytes;
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Ld65LinkTests
    //
    //  Modules a.o, b.o and so on, linked with a configuration.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Ld65LinkTests)
    {
    public:

        TEST_METHOD (AnImportHasTheAddressOfTheExport)
        {
            Assert::AreEqual (std::string ("20 04 10 60 EA 60"),
                              Link (kPlain, { " .import there\n jsr there\n rts\n", " .export there\nthere: nop\n rts\n" }));
        }



        TEST_METHOD (SegmentsOfOneTitleAreJoined)
        {
            Assert::AreEqual (std::string ("01 03 02 04"),
                              Link (kPlain, { " .byte 1\n .data\n .byte 2\n", " .byte 3\n .data\n .byte 4\n" }));
        }



        TEST_METHOD (AModulesAlignmentIsFilled)
        {
            Assert::AreEqual (std::string ("01 00 00 00 02"), Link (kPlain, { " .byte 1\n", " .align 4\n .byte 2\n" }));
        }



        TEST_METHOD (SegmentAttributesSetTheAddress)
        {
            Assert::AreEqual (std::string ("01 FF FF FF 04 10"),
                              Link ("MEMORY { M: start=$1000, size=$100, fillval=$FF; }\nSEGMENTS { CODE: load=M; DATA: load=M, align=4; }", { " .byte 1\n .data\n .addr *\n" }));
            Assert::AreEqual (std::string ("01 00 00 03 10"),
                              Link ("MEMORY { M: start=$1000, size=$100; }\nSEGMENTS { CODE: load=M; DATA: load=M, start=$1003; }", { " .byte 1\n .data\n .addr *\n" }));
            Assert::AreEqual (std::string ("01 00 02 10"),
                              Link ("MEMORY { M: start=$1000, size=$100; }\nSEGMENTS { CODE: load=M; DATA: load=M, offset=2; }", { " .byte 1\n .data\n .addr *\n" }));
        }



        TEST_METHOD (AFilledAreaHasItsFullSize)
        {
            Assert::AreEqual (std::string ("01 EA EA EA"),
                              Link ("MEMORY { M: start=$1000, size=4, fill=yes, fillval=$EA; }\nSEGMENTS { CODE: load=M; }", { " .byte 1\n" }));
        }



        TEST_METHOD (ASegmentRunsInAnotherArea)
        {
            Assert::AreEqual (std::string ("01 00 20 01 10 00 20 02 00"),
                              Link ("MEMORY { M: start=$1000, size=$100; R: file=\"\", start=$2000, size=$100; }\n"
                                    "SEGMENTS { CODE: load=M; DATA: load=M, run=R, define=yes; }",
                                    { " .import __DATA_LOAD__, __DATA_RUN__, __DATA_SIZE__\n .byte 1\n .data\n .addr *\n",
                                      " .import __DATA_LOAD__, __DATA_RUN__, __DATA_SIZE__\n .segment \"LAST\"\n .addr __DATA_LOAD__, __DATA_RUN__, __DATA_SIZE__\n" }));
        }



        TEST_METHOD (AnAreaDefinesItsSymbols)
        {
            Assert::AreEqual (std::string ("00 10 00 01 08 10 00 00"),
                              Link ("MEMORY { M: start=$1000, size=$100, define=yes; }\nSEGMENTS { CODE: load=M; }",
                                    { " .import __M_START__, __M_SIZE__, __M_LAST__, __M_FILEOFFS__\n .addr __M_START__, __M_SIZE__, __M_LAST__, __M_FILEOFFS__\n" }));
        }



        TEST_METHOD (AnOverwriteSegmentReplacesBytes)
        {
            Assert::AreEqual (std::string ("01 09 01 01"),
                              Link ("MEMORY { M: start=$1000, size=$100; }\nSEGMENTS { CODE: load=M; DATA: load=M, type=overwrite, start=$1001; }",
                                    { " .res 4, 1\n .data\n .byte 9\n" }));
        }



        TEST_METHOD (AreasWriteSeparateFiles)
        {
            std::vector<Ld65OutputFile>  files;
            Ld65Report                   report;



            Assert::IsTrue (TryLink ("MEMORY { M: start=$1000, size=$100, file=%O; N: start=$2000, size=$100, file=\"%O.n\"; Z: start=0, size=1, file=\"\"; }\nSEGMENTS { CODE: load=M; DATA: load=N; }",
                                     { " .byte 1\n .data\n .addr *\n" }, {}, files, report));

            Assert::AreEqual ((size_t) 2, files.size());
            Assert::AreEqual (std::string ("game"), files[0].path);
            Assert::AreEqual ((uint32_t) 0x1000, files[0].address);
            Assert::AreEqual (std::string ("game.n"), files[1].path);
            Assert::AreEqual ((uint32_t) 0x2000, files[1].address);
            Assert::AreEqual (std::string ("00 20"), Format (files[1].bytes));
        }



        TEST_METHOD (CondesTablesAreSortedByPriority)
        {
            const char                * text    = "MEMORY { M: start=$1000, size=$100; }\nSEGMENTS { CODE: load=M; DATA: load=M; }\n"
                                                  "FEATURES { CONDES: type=constructor, label=table, count=total, segment=DATA; }";
            std::vector<std::string>    sources = { " .import table, total\n .addr table\n .byte <total\n",
                                                    " .constructor late, 20\n .constructor early, 5\nlate: nop\nearly: nop\n" };



            //  A higher priority is called first, from the end of the table.
            Assert::AreEqual (std::string ("05 10 02 EA EA 04 10 03 10"), Link (text, sources));

            Assert::AreEqual (std::string ("05 10 02 EA EA 03 10 04 10"),
                              Link (std::string (text).replace (std::string (text).find ("segment=DATA"), 12, "segment=DATA, order=decreasing"), sources));
        }



        TEST_METHOD (AnExportReplacesAWeakSymbol)
        {
            std::string  text = std::string (kPlain) + "SYMBOLS { size: type=weak, value=$1234; }";



            Assert::AreEqual (std::string ("34 12"), Link (text, { " .import size\n .addr size\n" }));
            Assert::AreEqual (std::string ("78 56"), Link (text, { " .import size\n .addr size\n", " .export size = $5678\n" }));
        }



        TEST_METHOD (TheCommandLineDefinesAndImportsSymbols)
        {
            Ld65LinkInput                input;
            std::vector<Ld65OutputFile>  files;
            Ld65Report                   report;



            input.definitions.push_back ({ "size", 0x1234 });
            Assert::IsTrue (TryLink (kPlain, { " .import size\n .addr size\n" }, input, files, report));
            Assert::AreEqual (std::string ("34 12"), Format (files.at (0).bytes));

            input.forcedImports.push_back ({ "missing" });
            Assert::IsFalse (TryLink (kPlain, { " .import size\n .addr size\n" }, input, files, report));
            AssertContains (report, "The symbol \"missing\" is not defined\n       Used in the command line");
        }



        TEST_METHOD (EveryUndefinedSymbolIsReportedWithItsModules)
        {
            std::string  text = GetErrors (kPlain, { " .import one, two\n jsr one\n jsr two\n", " .import one\n jsr one\n" });



            Assert::AreEqual (std::string ("Error: The symbol \"one\" is not defined\n"
                                           "       Used in a.o: game.s(2)\n"
                                           "       Used in b.o: game.s(2)\n"
                                           "Error: The symbol \"two\" is not defined\n"
                                           "       Used in a.o: game.s(3)\n"), text);
        }



        TEST_METHOD (ASymbolWithTwoDefinitionsIsAnError)
        {
            Assert::AreEqual (std::string ("Error: The symbol \"one\" is defined more than once\n"
                                           "       In a.o: game.s(2)\n"
                                           "       In b.o: game.s(1)\n"),
                              GetErrors (kPlain, { " .export one\none: nop\n", " .export one = 5\n" }));
        }



        TEST_METHOD (ExportsThatDependOnEachOtherAreAnError)
        {
            std::string  text = GetErrors (kPlain, { " .import two\n .export one = two + 1\n .addr one\n", " .import one\n .export two = one + 1\n" });



            Assert::IsTrue (text.find ("Circular reference: ") != std::string::npos, Widen (text).c_str());
        }



        TEST_METHOD (AnAreaTooSmallIsReportedWithItsBytes)
        {
            std::string  text = GetErrors ("MEMORY { M: start=$1000, size=4; }\nSEGMENTS { CODE: load=M; DATA: load=M; }", { " .res 3\n .data\n .res 5\n" });



            Assert::AreEqual (std::string ("Error: The memory area \"M\" is 4 bytes too small\n"
                                           "       The first segment past its end is \"DATA\".\n"
                                           "       It has $4 bytes from $1000, and its segments need $8.\n"
                                           "       In game.cfg(1)\n"), text);
        }



        TEST_METHOD (AValueTooLargeForItsBytesIsAnError)
        {
            std::string  text = GetErrors (kPlain, { " .importzp big\n nop\n lda #big\n", " .exportzp big = $1234\n" });



            Assert::IsTrue (text.find ("Error: The value $1234 does not fit in 1 byte\n       In a.o: game.s(3)\n") != std::string::npos, Widen (text).c_str());
        }



        TEST_METHOD (ASegmentWithoutAPlaceIsAnError)
        {
            Assert::AreEqual (std::string ("Error: The configuration does not place the segment \"OTHER\"\n       In a.o\n"),
                              GetErrors (kPlain, { " .segment \"OTHER\"\n nop\n" }));
        }



        TEST_METHOD (AnAssertionIsCheckedAfterPlacement)
        {
            std::vector<Ld65OutputFile>  files;
            Ld65Report                   report;
            Ld65Report                   passed;
            std::string                  text   = GetErrors (kPlain, { " .assert * = $2000, lderror, \"moved\"\n nop\n" });



            Assert::AreEqual (std::string ("Error: Assertion failed: moved\n       In a.o: game.s(1)\n"), text);

            Assert::IsTrue (TryLink (kPlain, { " .assert * = $2000, ldwarning, \"moved\"\n nop\n" }, {}, files, report));
            Assert::IsTrue (report.HasWarnings());

            Assert::IsTrue (TryLink (kPlain, { " .assert * = $1000, lderror, \"moved\"\n nop\n" }, {}, files, passed));
            Assert::IsFalse (passed.HasWarnings());
        }



        TEST_METHOD (TwoAddressSizesAreAWarning)
        {
            std::vector<Ld65OutputFile>  files;
            Ld65Report                   report;



            Assert::IsTrue (TryLink (kPlain, { " .importzp ptr\n lda ptr\n", " .export ptr:absolute = $12\n" }, {}, files, report));
            Assert::AreEqual (std::string ("Warning: The symbol \"ptr\" is exported and imported with different address sizes\n"
                                           "       Exported as absolute in b.o: game.s(1)\n"
                                           "       Imported as zeropage in a.o: game.s(2)\n"), report.GetText());
        }



        //  References from an object to parts that do not exist.
        TEST_METHOD (ADamagedObjectIsAnError)
        {
            for (Byte op : { Cc65Format::kExprSection, Cc65Format::kExprSymbol, Cc65Format::kExprSegment, Cc65Format::kExprMemArea, (Byte) 0x3F, (Byte) 0x7F })
            {
                Ld65LinkInput  input;
                Cc65Object     object;
                Cc65Section    section;
                Cc65Fragment   fragment;
                Cc65ExprNode   node;

                node.op               = op;
                node.number           = 1000;
                object.title          = "bad.o";
                section.name          = object.AddString ("CODE");
                section.size          = 2;
                fragment.type         = Cc65Format::kFragmentExpr;
                fragment.exprBytes    = 2;
                fragment.expr         = object.AddExpr (node);
                section.fragments.push_back (fragment);
                object.sections.push_back (section);
                input.AddObject (object);

                std::vector<Ld65OutputFile>  files;
                Ld65Report                   report;

                Assert::IsFalse (TryLink (kPlain, {}, input, files, report));
                Assert::IsTrue (files.empty());
            }
        }



        //  Any byte of an object can be wrong. The link ends either way.
        TEST_METHOD (AnObjectWithOneWrongByteEndsTheLink)
        {
            constexpr Byte     kFlip   = 0xFF;
            std::vector<Byte>  bytes   = AssembleBytes (" .export start\n .import there\nstart: jsr there\n .addr start + 2\n .assert * > 5, lderror, \"x\"\n .constructor start\n");
            Byte               correct = 0;



            for (size_t index = 0; index < bytes.size(); index++)
            {
                Ld65LinkInput                input;
                Cc65Object                   object;
                std::string                  problem;
                std::vector<Ld65OutputFile>  files;
                Ld65Report                   report;
                bool                         isLinked = false;

                correct      = bytes[index];
                bytes[index] = (Byte) (correct ^ kFlip);

                if (Cc65ObjectReader::TryRead (bytes, object, problem))
                {
                    input.AddObject (object);
                    input.definitions.push_back ({ "there", 5 });
                    isLinked = TryLink (kPlain, {}, input, files, report);
                    Assert::AreNotEqual (isLinked, report.HasErrors());
                }

                bytes[index] = correct;
            }
        }



    private:

        static constexpr const char  * kPlain = "MEMORY { M: start=$1000, size=$100; Z: file=\"\", start=0, size=$100; }\n"
                                                "SEGMENTS { CODE: load=M; DATA: load=M, optional=yes; ZEROPAGE: load=Z, type=zp, optional=yes; }\n";



        static bool TryLink (const std::string & text, const std::vector<std::string> & sources, Ld65LinkInput input,
                             std::vector<Ld65OutputFile> & files, Ld65Report & report)
        {
            Ld65ConfigParser::Settings  settings;
            Ld65Config                  config;
            Ld65LinkOutput              output;
            bool                        isParsed = false;
            bool                        isLinked = false;



            settings.title      = "game.cfg";
            settings.outputFile = "game";

            for (const std::string & source : sources)
            {
                Cc65Object   object;
                std::string  problem;

                Assert::IsTrue (Cc65ObjectReader::TryRead (AssembleBytes (source), object, problem), Widen (problem).c_str());

                object.title = std::string (1, (char) ('a' + input.objects.size())) + ".o";
                input.AddObject (std::move (object));
            }

            isParsed = Ld65ConfigParser::TryParse (AddLastSegment (text, sources), settings, config, report);

            Assert::IsTrue (isParsed, Widen (report.GetText()).c_str());

            isLinked = Ld65Linker::TryLink (input, config, output, report);
            files    = output.files;

            return isLinked;
        }



        //  Places LAST at the end of M for the sources that use it.
        static std::string AddLastSegment (const std::string & text, const std::vector<std::string> & sources)
        {
            bool  isUsed = !sources.empty() && sources.back().find ("\"LAST\"") != std::string::npos;



            return isUsed ? text + "\nSEGMENTS { LAST: load=M; }" : text;
        }



        static std::string Link (const std::string & text, const std::vector<std::string> & sources)
        {
            std::vector<Ld65OutputFile>  files;
            Ld65Report                   report;
            bool                         isLinked = TryLink (text, sources, {}, files, report);



            Assert::IsTrue (isLinked, Widen (report.GetText()).c_str());
            Assert::AreEqual ((size_t) 1, files.size());

            return Format (files[0].bytes);
        }



        static std::string GetErrors (const std::string & text, const std::vector<std::string> & sources)
        {
            std::vector<Ld65OutputFile>  files;
            Ld65Report                   report;



            Assert::IsFalse (TryLink (text, sources, {}, files, report));
            Assert::IsTrue (files.empty());

            return report.GetText();
        }



        static void AssertContains (const Ld65Report & report, const std::string & text)
        {
            Assert::IsTrue (report.GetText().find (text) != std::string::npos, Widen (report.GetText()).c_str());
        }



        static std::string Format (const std::vector<Byte> & bytes)
        {
            std::string  text;



            for (Byte value : bytes)
            {
                text += std::format ("{}{:02X}", text.empty() ? "" : " ", value);
            }

            return text;
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Cc65SearchPathsTests
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Cc65SearchPathsTests)
    {
    public:

        TEST_METHOD (FoldersAreInTheOrderOfTheRealTools)
        {
            Cc65SearchPaths  paths ({ "inc", "libs", "cfgs", "objs", "C:/cc65" });



            paths.AddFolder (Cc65SearchPaths::Kind::Config, "mine");

            Assert::IsTrue (paths.GetFolders (Cc65SearchPaths::Kind::Config)  == std::vector<std::string> { "mine", "cfgs", "C:/cc65/cfg" });
            Assert::IsTrue (paths.GetFolders (Cc65SearchPaths::Kind::Include) == std::vector<std::string> { "inc",  "C:/cc65/asminc" });
            Assert::IsTrue (paths.GetFolders (Cc65SearchPaths::Kind::Library) == std::vector<std::string> { "libs", "C:/cc65/lib" });
            Assert::IsTrue (paths.GetFolders (Cc65SearchPaths::Kind::Object)  == std::vector<std::string> { "objs", "C:/cc65/lib" });
        }



        TEST_METHOD (TheCurrentFolderIsFirst)
        {
            Cc65SearchPaths  paths ({ "", "", "cfgs", "", "" });



            Assert::AreEqual (std::string ("a.cfg"),      paths.Find (Cc65SearchPaths::Kind::Config, "a.cfg", [] (const std::string &) { return true; }));
            Assert::AreEqual (std::string ("cfgs/a.cfg"), paths.Find (Cc65SearchPaths::Kind::Config, "a.cfg", [] (const std::string & path) { return path != "a.cfg"; }));
            Assert::AreEqual (std::string(),              paths.Find (Cc65SearchPaths::Kind::Config, "a.cfg", [] (const std::string &) { return false; }));
        }



        TEST_METHOD (AnIncludeErrorListsTheFolders)
        {
            AssemblerOptions  options = {};
            MockFileReader    reader;
            AssemblyResult    result;



            options.fileReader       = &reader;
            options.includeFolders   = { "one", "C:/cc65/asminc" };

            result = Ca65Fixture::AssembleObject (" .include \"apple2.inc\"\n", options);

            Assert::IsTrue (Ca65Fixture::FormatErrors (result).find ("(folders searched: the folder of the source, one, C:/cc65/asminc; CC65_HOME sets") != std::string::npos,
                            Widen (Ca65Fixture::FormatErrors (result)).c_str());
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Ld65ModeTests
    //
    //  The ld65 command from its command line to its output, on files that are
    //  in memory.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Ld65ModeTests)
    {
    public:

        TEST_METHOD (AnObjectLinksWithABuiltInConfiguration)
        {
            Assert::AreEqual (0, Run ({ "-C", "apple2-asm.cfg", "-S", "$4000", "-o", "game", "a.o" }));
            Assert::AreEqual (std::string ("game"), m_sink.path);
            Assert::AreEqual (0x4000, (int) m_sink.startAddress);
            Assert::IsTrue (m_sink.bytes == std::vector<Byte> { 0x4C, 0x00, 0x40 });
        }



        TEST_METHOD (AConfigurationFileReplacesTheBuiltInOne)
        {
            m_environment.home            = "C:/cc65";
            m_files["C:/cc65/cfg/none.cfg"] = "MEMORY { M: start=$2000, size=9; }\nSEGMENTS { CODE: load=M; }";

            Assert::AreEqual (0, Run ({ "-t", "none", "a.o" }));
            Assert::AreEqual (0x2000, (int) m_sink.startAddress);
            Assert::AreEqual (std::string ("a.out"), m_sink.path);
        }



        TEST_METHOD (EveryMissingObjectIsReported)
        {
            Assert::AreEqual (2, Run ({ "-t", "none", "x.o", "a.o", "y.o" }));
            Assert::IsTrue (m_messages.find ("The object file \"x.o\" is not found") != std::string::npos);
            Assert::IsTrue (m_messages.find ("The object file \"y.o\" is not found") != std::string::npos);
            Assert::IsTrue (m_messages.find ("CC65_HOME") != std::string::npos);
            Assert::IsFalse (m_sink.isWritten);
        }



        TEST_METHOD (AMissingConfigurationIsReported)
        {
            Assert::AreEqual (2, Run ({ "-C", "c64.cfg", "a.o" }));
            Assert::IsTrue (m_messages.find ("The linker configuration \"c64.cfg\" is not found") != std::string::npos);
        }



        TEST_METHOD (AnOutputThatIsAnInputIsAnError)
        {
            Assert::AreEqual (2, Run ({ "-C", "apple2-asm.cfg", "-o", "./A.O", "a.o" }));
            Assert::IsTrue (m_messages.find ("is also an input file") != std::string::npos);
            Assert::IsFalse (m_sink.isWritten);
        }



        TEST_METHOD (DamagedAndMissingFilesAreErrors)
        {
            m_files["a.lib"]     = std::string ("\x6E\x61\x55\x7A\x0D\x00\x00\x00\xFF\x00\x00\x00", 12);
            m_files["empty.lib"] = std::string ("\x6E\x61\x55\x7A\x0D\x00\x00\x00\x0C\x00\x00\x00\x00", 13);
            m_files["a.txt"]     = "text";

            Assert::AreEqual (3, Run ({ "-t", "none", "a.o", "a.lib" }));
            Assert::IsTrue (m_messages.find ("The library is damaged") != std::string::npos, Widen (m_messages).c_str());

            Assert::AreEqual (3, Run ({ "-t", "none", "empty.lib" }));
            Assert::IsTrue (m_messages.find ("There is no object file to link") != std::string::npos, Widen (m_messages).c_str());

            Assert::AreEqual (2, Run ({ "-t", "none", "a.o", "b.lib" }));
            Assert::IsTrue (m_messages.find ("The library \"b.lib\" is not found") != std::string::npos, Widen (m_messages).c_str());

            Assert::AreEqual (3, Run ({ "-t", "none", "a.txt" }));
            Assert::IsTrue (m_messages.find ("\"a.txt\" can't be linked") != std::string::npos, Widen (m_messages).c_str());
        }



        //  ld65 searches the folders of libraries for `.lib` and `.a`, and the
        //  folders of objects for `.o` and `.obj`. An option sets the folders
        //  for any extension.
        TEST_METHOD (TheExtensionOrTheOptionSelectsTheFolders)
        {
            m_objects["libs/x.o"]   = AssembleBytes ("start: jmp start\n");
            m_files["libs/e.lib"]   = std::string ("\x6E\x61\x55\x7A\x0D\x00\x00\x00\x0C\x00\x00\x00\x00", 13);
            m_files["libs/e.data"]  = m_files["libs/e.lib"];

            Assert::AreEqual (0, Run ({ "-t", "none", "a.o", "-L", "libs", "e.lib" }));
            Assert::AreEqual (0, Run ({ "-t", "none", "a.o", "-L", "libs", "--lib", "e.data" }));
            Assert::AreEqual (2, Run ({ "-t", "none", "a.o", "-L", "libs", "e.data" }));
            Assert::AreEqual (2, Run ({ "-t", "none", "a.o", "-L", "libs", "x.o" }));
            Assert::AreEqual (0, Run ({ "-t", "none", "a.o", "-L", "libs", "--lib", "x.o" }));

            m_environment.library = "libs";

            Assert::AreEqual (0, Run ({ "-t", "none", "a.o", "e.lib" }));
        }



        TEST_METHOD (AFormatWithAnAddressEndsAtFFFF)
        {
            m_files["high.cfg"] = "MEMORY { M: start=$FFFE, size=9; }\nSEGMENTS { CODE: load=M; }";

            Assert::AreEqual (0, Run ({ "-C", "high.cfg", "a.o" }));
            Assert::AreEqual (2, Run ({ "-C", "high.cfg", "--dos-bin", "a.o" }));
            Assert::IsTrue (m_messages.find ("ends after $FFFF") != std::string::npos, Widen (m_messages).c_str());
        }



        TEST_METHOD (TheMapLabelAndDebugFilesAreWritten)
        {
            Assert::AreEqual (0, Run ({ "-C", "apple2-asm.cfg", "-m", "game.map", "-Lngame.lbl", "--dbgfile", "game.dbg", "a.o" }));
            Assert::IsTrue (m_texts["game.map"].starts_with ("Modules list:\n-------------\na.o:\n    CODE "), Widen (m_texts["game.map"]).c_str());
            Assert::IsTrue (m_texts.contains ("game.lbl"));
            Assert::IsTrue (m_texts["game.dbg"].starts_with ("version\tmajor=2,minor=0\n"));

            Assert::AreEqual (2, Run ({ "-C", "apple2-asm.cfg", "-m", "A.O", "a.o" }));
            Assert::IsTrue (m_messages.find ("The output file \"A.O\" is also an input file") != std::string::npos, Widen (m_messages).c_str());
            Assert::IsFalse (m_sink.isWritten);

            Assert::AreEqual (2, Run ({ "-C", "apple2-asm.cfg", "--dbgfile", "locked", "a.o" }));
            Assert::IsTrue (m_messages.find ("The debug file \"locked\" can't be written") != std::string::npos, Widen (m_messages).c_str());
        }



        TEST_METHOD (AProgramThatIsTooLargeHasAShortMap)
        {
            m_files["small.cfg"] = "MEMORY { M: start=$1000, size=2; }\nSEGMENTS { CODE: load=M; }";

            Assert::AreEqual (3, Run ({ "-C", "small.cfg", "-m", "game.map", "a.o" }));
            Assert::IsFalse (m_sink.isWritten);
            Assert::IsTrue (m_texts["game.map"].find ("CODE                  001000  001002  000003  00001") != std::string::npos, Widen (m_texts["game.map"]).c_str());
            Assert::IsTrue (m_texts["game.map"].find ("Exports") == std::string::npos);
        }



        TEST_METHOD (LinkErrorsAndWarningsSetTheExitCode)
        {
            m_objects["b.o"] = AssembleBytes (" .import missing\n jsr missing\n");
            m_objects["c.o"] = AssembleBytes (" .assert * = 0, ldwarning, \"no\"\n nop\n");

            Assert::AreEqual (3, Run ({ "-C", "apple2-asm.cfg", "b.o" }));
            Assert::IsFalse (m_sink.isWritten);
            Assert::AreEqual (5, Run ({ "-C", "apple2-asm.cfg", "c.o" }));
            Assert::IsTrue (m_sink.isWritten);
        }



        TEST_METHOD (WarningsCanBeErrors)
        {
            m_objects["c.o"] = AssembleBytes (" .assert * = 0, ldwarning, \"no\"\n nop\n");

            Assert::AreEqual (3, Run ({ "-C", "apple2-asm.cfg", "--warnings-as-errors", "-m", "game.map", "c.o" }));
            Assert::IsFalse  (m_sink.isWritten);
            Assert::IsTrue   (m_texts.empty());
            Assert::IsTrue   (m_messages.starts_with ("Warning: Assertion failed: no\n"), Widen (m_messages).c_str());
            Assert::IsTrue   (m_messages.ends_with ("Error: Warnings are treated as errors\n"), Widen (m_messages).c_str());

            Assert::AreEqual (0, Run ({ "-C", "apple2-asm.cfg", "--warnings-as-errors", "a.o" }));
            Assert::IsTrue   (m_sink.isWritten);
        }



        TEST_METHOD (TheFirstOfSeveralDefinitionsCanBeUsed)
        {
            m_objects["b.o"] = AssembleBytes (" .import far\n .byte <far\n");
            m_objects["c.o"] = AssembleBytes (" .export far\nfar = $1234\n .byte 3\n");
            m_objects["d.o"] = AssembleBytes (" .export far\nfar = $5678\n .byte 4\n");

            Assert::AreEqual (3, Run ({ "-C", "apple2-asm.cfg", "b.o", "c.o", "d.o" }));
            Assert::AreEqual (0, Run ({ "-C", "apple2-asm.cfg", "--allow-multiple-definition", "b.o", "c.o", "d.o" }));
            Assert::IsTrue   (m_messages.empty(), Widen (m_messages).c_str());
            Assert::IsTrue   (m_sink.bytes == std::vector<Byte> { 0x34, 3, 4 });
        }



        TEST_METHOD (AlignmentWarningsHaveOptions)
        {
            m_objects["b.o"] = AssembleBytes (" .byte 1\n");
            m_objects["c.o"] = AssembleBytes (" .align 4\n .byte 2\n");
            m_objects["d.o"] = AssembleBytes (" .align 16\n");
            m_objects["e.o"] = AssembleBytes (" .align 17\n");

            Run ({ "-C", "apple2-asm.cfg", "b.o", "c.o" });
            Assert::IsTrue   (m_messages.find ("Aligning the segment") == std::string::npos, Widen (m_messages).c_str());
            Assert::AreEqual (5, Run ({ "-C", "apple2-asm.cfg", "--warn-align-waste", "b.o", "c.o" }));
            Assert::IsTrue   (m_messages.starts_with ("Warning: Aligning the segment \"CODE\" adds 3 bytes\n       Before c.o\n"), Widen (m_messages).c_str());

            Run ({ "-C", "apple2-asm.cfg", "d.o", "e.o" });
            Assert::IsTrue   (m_messages.find ("needs an alignment of $110") != std::string::npos, Widen (m_messages).c_str());
            Run ({ "-C", "apple2-asm.cfg", "--large-alignment", "d.o", "e.o" });
            Assert::IsTrue   (m_messages.find ("needs an alignment of") == std::string::npos, Widen (m_messages).c_str());
        }



        TEST_METHOD (BadCommandLinesAreRefused)
        {
            struct Case
            {
                std::vector<std::string>  args;
                const char              * message;
            };

            const Case  cases[] =
            {
                { { "a.o" },                                 "no linker configuration" },
                { { "-t", "c64", "a.o" },                    "-t c64 is not supported" },
                { { "-t", "none", "-C", "b.cfg", "a.o" },    "the linker configuration is set twice" },
                { { "-t", "none", "-S", "$10x", "a.o" },     "-S $10x is not an address" },
                { { "-t", "none", "-D", "size", "a.o" },     "-D size does not define a symbol" },
                { { "-t", "none", "-Dsize=x", "a.o" },       "-D size=x has a value that is not a number" },
                { { "-t", "none", "-u", "1a", "a.o" },       "-u 1a is not a symbol" },
                { { "-t", "none", "-u", "a:x", "a.o" },      "-u a:x has an unknown address size" },
                { { "-t", "none", "--on-change", "x", "a.o" }, "unknown value for --on-change" },
                { { "-t", "none", "a.o", "-o" },             "-o needs a value" },
                { { "-t", "none", "--module-id", "$10000", "a.o" }, "--module-id $10000 is not a module ID" },
                { { "-t", "none", "--color", "red", "a.o" }, "--color red is not supported" },
                { { "-t", "none", "a.o", "-(" },             "--start-group has no --end-group" },
                { { "-t", "none", "a.o", "-)" },             "--end-group has no --start-group" },
                { { "-t", "none", "a.o", "-(", "-(", "-)" }, "Groups can't be nested" },
            };



            for (const Case & one : cases)
            {
                CommandLineOptions  options = Parse (one.args);

                Assert::IsTrue (options.parseVerdict == CommandLineOptions::ParseVerdict::Refused, Widen (one.message).c_str());
                Assert::IsTrue (options.refusalMessage.find (one.message) != std::string::npos, Widen (one.message + std::string (" / ") + options.refusalMessage).c_str());
            }

            Assert::AreEqual (std::string ("--wrong"), Parse ({ "-t", "none", "a.o", "--wrong" }).unrecognizedFlag);
        }



        TEST_METHOD (NumbersHaveTheRealToolsForms)
        {
            CommandLineOptions  options = Parse ({ "-t", "none", "-Da=$10", "-D", "b=0x10", "--define", "c=010", "-Dd=10", "-De=-1", "-u", "f", "-ug:zp", "a.o" });



            Assert::AreEqual ((size_t) 5, options.ld65.definitions.size());
            Assert::AreEqual (16, options.ld65.definitions[0].second);
            Assert::AreEqual (16, options.ld65.definitions[1].second);
            Assert::AreEqual (8,  options.ld65.definitions[2].second);
            Assert::AreEqual (10, options.ld65.definitions[3].second);
            Assert::AreEqual (-1, options.ld65.definitions[4].second);
            Assert::AreEqual (Cc65Format::kAddressAbsolute, options.ld65.forcedImports.at (0).second);
            Assert::AreEqual (Cc65Format::kAddressZeroPage, options.ld65.forcedImports.at (1).second);
        }



    private:

        class MemorySink : public ArtifactSink
        {
        public:
            HRESULT WriteBinary (const AssemblyResult & result, const CommandLineOptions & options) override
            {
                isWritten    = true;
                path         = options.outputFile;
                bytes        = result.bytes;
                startAddress = result.startAddress;

                return S_OK;
            }

            HRESULT WriteListing (const AssemblyResult &, const CommandLineOptions &, const std::vector<DialectReportLine> &) override
            {
                return S_OK;
            }

            bool               isWritten    = false;
            std::string        path;
            std::vector<Byte>  bytes;
            Word               startAddress = 0;
        };



        static CommandLineOptions Parse (const std::vector<std::string> & args)
        {
            std::vector<std::string>  words = { "CassoCli", "ld65" };
            std::vector<char *>       argv;



            words.insert (words.end(), args.begin(), args.end());

            for (std::string & word : words)
            {
                argv.push_back (word.data());
            }

            return CommandLineParser::Parse ((int) argv.size(), argv.data(), [] (const std::string &) { return false; });
        }



        int Run (const std::vector<std::string> & args)
        {
            CommandLineOptions  options  = Parse (args);
            Ld65Mode::Host      host;
            int                 exitCode = 0;



            m_objects.try_emplace ("a.o", AssembleBytes ("start: jmp start\n"));

            for (const auto & [path, bytes] : m_objects)
            {
                m_files[path] = std::string (bytes.begin(), bytes.end());
            }

            m_messages.clear();
            m_texts.clear();
            m_sink           = MemorySink();
            host.environment = m_environment;
            host.artifacts   = &m_sink;
            host.fileExists  = [this] (const std::string & path) { return m_files.contains (path); };
            host.readFile    = [this] (const std::string & path, std::string & contents) { contents = m_files[path]; return true; };
            host.writeText   = [this] (const std::string & path, const std::string & text) { m_texts[path] = text; return path != "locked"; };

            Ld65Mode::Run (options, host, exitCode, m_messages);

            return exitCode;
        }



        MemorySink                                m_sink;
        Cc65SearchPaths::Environment              m_environment;
        std::map<std::string, std::string>        m_files;
        std::map<std::string, std::string>        m_texts;        // the text files written
        std::map<std::string, std::vector<Byte>>  m_objects;
        std::string                               m_messages;
    };
}
