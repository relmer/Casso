#include "Pch.h"

#include "Ca65Fixture.h"
#include "Cc65/Cc65ObjectReader.h"
#include "Cc65/Ld65ConfigParser.h"
#include "Cc65/Ld65LinkInput.h"
#include "Cc65/Ld65Linker.h"
#include "Cc65/Ld65Report.h"
#include "Cc65Tests/Cc65SampleObjects.h"
#include "Core/TextEncoding.h"
#include "Debugger/DebugFile.h"
#include "Debugger/DebugFileReader.h"
#include "Debugger/LineTable.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Ld65OutputTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Ld65OutputTests
    //
    //  The map, label and debug files of a program with two modules. The text
    //  of each file is that of the real ld65 for the same objects.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Ld65OutputTests)
    {
    public:

        TEST_METHOD (TheMapHasModulesSegmentsAndSymbols)
        {
            Assert::AreEqual (Widen ("Modules list:\n"
                                     "-------------\n"
                                     "main.o:\n"
                                     "    CODE              Offs=000000  Size=000007  Align=00001  Fill=0000\n"
                                     "sub.o:\n"
                                     "    CODE              Offs=000008  Size=000003  Align=00004  Fill=0001\n"
                                     "    BSS               Offs=000000  Size=000002  Align=00001  Fill=0000\n"
                                     "\n\nSegment list:\n"
                                     "-------------\n"
                                     "Name                   Start     End    Size  Align\n"
                                     "----------------------------------------------------\n"
                                     "CODE                  001000  00100A  00000B  00004\n"
                                     "BSS                   00100B  00100C  000002  00001\n"
                                     "\n\nExports list by name:\n"
                                     "---------------------\n"
                                     "limit                     000005 REZ    sub                       001008 RLA    \n"
                                     "\n"
                                     "\n\nExports list by value:\n"
                                     "----------------------\n"
                                     "limit                     000005 REZ    sub                       001008 RLA    \n"
                                     "\n"
                                     "\n\nImports list:\n"
                                     "-------------\n"
                                     "limit (sub.o):\n"
                                     "    main.o                    main.s:2\n"
                                     "sub (sub.o):\n"
                                     "    main.o                    main.s:1\n"
                                     "\n"),
                              Widen (Link ({ .hasMapFile = true }).map));
        }



        //  ld65 has this error too. Nothing in the program uses the exports, so
        //  a link that writes only the program succeeds.
        TEST_METHOD (UnusedExportsThatDependOnEachOtherAreAnErrorInAMap)
        {
            static constexpr const char  * kOne = " .import two\n .export one = two + 1\n nop\n";
            static constexpr const char  * kTwo = " .import one\n .export two = one + 1\n";



            for (bool hasTexts : { false, true })
            {
                Ld65LinkInput   input  = { .hasMapFile = hasTexts, .hasLabelFile = hasTexts };
                Ld65LinkOutput  output;
                Ld65Report      report;

                for (const char * source : { kOne, kTwo })
                {
                    Cc65Object   object;
                    std::string  problem;

                    Assert::IsTrue (Cc65ObjectReader::TryRead (Assemble (source, "game.s"), object, problem), Widen (problem).c_str());

                    input.AddObject (std::move (object));
                }

                Assert::AreEqual (!hasTexts, TryLink (input, output, report), Widen (report.GetText()).c_str());
                Assert::AreEqual (hasTexts, report.GetText().find ("Circular reference: ") != std::string::npos, Widen (report.GetText()).c_str());
            }
        }



        TEST_METHOD (AVerboseMapHasUnusedSymbolsAndEmptySegments)
        {
            std::string  text = Link ({ .hasMapFile = true, .isVerboseMap = true }).map;



            AssertContains (text, "    DATA              Offs=000000  Size=000000  Align=00001  Fill=0000\n");
            AssertContains (text, "start                     001000  LA    ");
        }



        TEST_METHOD (TheLabelFileHasExportsThenLabels)
        {
            Assert::AreEqual (Widen ("al 000005 .limit\n"
                                     "al 001000 .start\n"
                                     "al 001008 .sub\n"
                                     "al 001003 .@loop\n"
                                     "al 001000 .start\n"
                                     "al 00100B .buffer\n"
                                     "al 001008 .sub\n"),
                              Widen (Link ({ .hasLabelFile = true }).labels));
        }



        TEST_METHOD (TheDebugFileHasTheRecordsOfLd65)
        {
            std::string  text = Link ({ .hasDebugFile = true }).debug;



            Assert::IsTrue (text.starts_with ("version\tmajor=2,minor=0\ninfo\tcsym=0,file=2,lib=0,"), Widen (text).c_str());

            AssertContains (text, "mod\tid=0,name=\"main.o\",file=0\nmod\tid=1,name=\"sub.o\",file=1\n");
            AssertContains (text, "name=\"CODE\",start=0x001000,size=0x000B,addrsize=absolute,type=rw,oname=\"game\",ooffs=0\n");
            AssertContains (text, "name=\"BSS\",start=0x00100B,size=0x0002,addrsize=absolute,type=rw\n");
            AssertContains (text, "name=\"limit\",addrsize=zeropage,scope=0,");
        }



        TEST_METHOD (TheDebuggerReadsLinesAndSymbolsOfBothModules)
        {
            DebugFile    file;
            LineTable    lines;
            std::string  error;



            Assert::AreEqual (S_OK, DebugFileReader::Read (Link ({ .hasDebugFile = true }).debug, file, error), Widen (error).c_str());
            Assert::AreEqual ((size_t) 2, file.modules.size());

            lines.Build (file);

            AssertLine (file, lines, 0x1000, "main.s", 4);
            AssertLine (file, lines, 0x1005, "main.s", 6);
            AssertLine (file, lines, 0x1008, "sub.s",  4);
            AssertLine (file, lines, 0x100A, "sub.s",  5);

            Assert::AreEqual ((uint32_t) 0x1000, GetSymbol (file, "start").value);
            Assert::AreEqual ((uint32_t) 0x1008, GetSymbol (file, "sub").value);
            Assert::AreEqual ((uint32_t) 0x100B, GetSymbol (file, "buffer").value);
            Assert::AreEqual (std::string ("equ"), GetSymbol (file, "limit").type);
        }



        TEST_METHOD (APathWithBackslashesIsReadAsWritten)
        {
            DebugFile    file;
            std::string  error;



            Assert::AreEqual (S_OK, DebugFileReader::Read ("version\tmajor=2,minor=0\nfile\tid=0,name=\"src\\main.s\",size=1,mtime=0x0,mod=0\n", file, error));
            Assert::AreEqual (std::string ("src\\main.s"), file.files.at (0).name);
        }



        TEST_METHOD (AnIndexOutsideItsTableIsAnError)
        {
            std::vector<Byte>  bytes  = Assemble (kMain, "main.s");
            Ld65Config         config = GetConfig();



            //  Any byte can be wrong. A link either works or has a message.
            for (size_t offset : Cc65SampleObjects::GetOffsetsToDamage (bytes))
            {
                std::vector<Byte>  damaged  = bytes;
                Cc65Object         object;
                std::string        problem;
                Ld65Report         report;
                bool               isLinked = false;
                Ld65LinkOutput     output;
                Ld65LinkInput      input    = { .hasMapFile = true, .hasLabelFile = true, .hasDebugFile = true, .isVerboseMap = true };

                damaged[offset] ^= 0x55;

                if (Cc65ObjectReader::TryRead (damaged, object, problem))
                {
                    input.definitions = { { "sub", 0 }, { "limit", 0 } };
                    input.AddObject (std::move (object));

                    isLinked = Ld65Linker::TryLink (input, config, output, report);

                    Assert::AreNotEqual (isLinked, report.HasErrors());
                }
                else
                {
                    Assert::IsFalse (problem.empty());
                }
            }
        }



    private:

        static constexpr const char  * kMain = " .import sub\n"
                                               " .importzp limit\n"
                                               " .export start\n"
                                               "start: jsr sub\n"
                                               "@loop: ldx #limit\n"
                                               " bne @loop\n";
        static constexpr const char  * kSub  = " .export sub\n"
                                               " .exportzp limit = 5\n"
                                               " .align 4\n"
                                               "sub: lda (limit),y\n"
                                               " rts\n"
                                               " .bss\n"
                                               "buffer: .res 2\n";



        static std::wstring Widen (const std::string & text)
        {
            return TextEncoding::NarrowToWide (text);
        }



        static std::vector<Byte> Assemble (const std::string & source, const std::string & title)
        {
            AssemblerOptions  options = {};
            AssemblyResult    result;



            options.ca65.sourceName  = title;
            options.debugInfo        = true;

            result = Ca65Fixture::AssembleObject (source, options);

            Assert::IsTrue (result.success, Widen (Ca65Fixture::FormatErrors (result)).c_str());

            return result.bytes;
        }



        static Ld65Config GetConfig()
        {
            Ld65ConfigParser::Settings  settings;
            Ld65Config                  config;
            Ld65Report                  report;



            settings.title      = "game.cfg";
            settings.outputFile = "game";

            Assert::IsTrue (Ld65ConfigParser::TryParse ("MEMORY { M: start=$1000, size=$100; Z: file=\"\", start=0, size=$100; }\n"
                                                        "SEGMENTS { CODE: load=M, align=4; DATA: load=M, optional=yes; BSS: load=M, type=bss, optional=yes; ZEROPAGE: load=Z, type=zp, optional=yes; }\n",
                                                        settings, config, report), Widen (report.GetText()).c_str());

            return config;
        }



        static bool TryLink (const Ld65LinkInput & input, Ld65LinkOutput & output, Ld65Report & report)
        {
            return Ld65Linker::TryLink (input, GetConfig(), output, report);
        }



        static Ld65LinkOutput Link (Ld65LinkInput input)
        {
            Ld65LinkOutput  output;
            Ld65Report      report;
            bool            isLinked = false;



            for (const auto & [source, title] : { std::pair (kMain, "main"), std::pair (kSub, "sub") })
            {
                Cc65Object   object;
                std::string  problem;

                Assert::IsTrue (Cc65ObjectReader::TryRead (Assemble (source, title + std::string (".s")), object, problem), Widen (problem).c_str());

                object.title = title + std::string (".o");
                input.AddObject (std::move (object));
            }

            isLinked = TryLink (input, output, report);

            Assert::IsTrue (isLinked, Widen (report.GetText()).c_str());

            return output;
        }



        static void AssertContains (const std::string & text, const std::string & part)
        {
            Assert::IsTrue (text.find (part) != std::string::npos, Widen (part + "\nis not in\n" + text).c_str());
        }



        static void AssertLine (const DebugFile & file, const LineTable & lines, Word address, const std::string & source, int line)
        {
            const std::vector<SourcePosition> & positions = lines.GetPositionsAt (address);



            Assert::AreEqual ((size_t) 1, positions.size());
            Assert::AreEqual (line, positions[0].line);
            Assert::AreEqual (source, file.files.at ((size_t) positions[0].file).name);
        }



        static const DebugSymbol & GetSymbol (const DebugFile & file, const std::string & name)
        {
            auto  found = std::ranges::find_if (file.symbols, [&] (const DebugSymbol & symbol) { return symbol.name == name && symbol.type != "imp"; });



            Assert::IsTrue (found != file.symbols.end(), Widen (name).c_str());

            return *found;
        }
    };
}
