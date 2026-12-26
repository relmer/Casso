#include "Pch.h"

#include "Ca65Fixture.h"
#include "CommandLineParser.h"
#include "MockFileReader.h"
#include "Cli/Cl65Mode.h"
#include "Core/TextEncoding.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Cl65Tests
{
    static std::wstring Widen (const std::string & text)
    {
        return TextEncoding::NarrowToWide (text);
    }





    static CommandLineOptions Parse (const std::string & mode, const std::vector<std::string> & args)
    {
        std::vector<std::string>  words = { "CassoCli", mode };
        std::vector<char *>       argv;



        words.insert (words.end(), args.begin(), args.end());

        for (std::string & word : words)
        {
            argv.push_back (word.data());
        }

        return CommandLineParser::Parse ((int) argv.size(), argv.data(), [] (const std::string &) { return false; });
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Cl65ParserTests
    //
    //  The command lines of cl65, and of run with a ca65 source.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Cl65ParserTests)
    {
    public:

        using Kind = CommandLineOptions::Ld65Input::Kind;



        TEST_METHOD (TheDefaultIsAnAssemblyProgramForTheApple2)
        {
            CommandLineOptions  options = Parse ("cl65", { "a.s" });



            Assert::AreEqual (std::string ("apple2"),         options.ca65.target);
            Assert::AreEqual (std::string ("apple2-asm.cfg"), options.ld65.configFile);
            Assert::AreEqual (std::string ("apple2.lib"),     options.ld65.targetLibrary);
            Assert::IsTrue   (options.ld65.target.empty());
        }



        TEST_METHOD (ATargetAloneSelectsItsConfiguration)
        {
            CommandLineOptions  options = Parse ("cl65", { "-t", "apple2enh", "a.s" });



            Assert::AreEqual (std::string ("apple2enh"),     options.ld65.target);
            Assert::AreEqual (std::string ("apple2enh.lib"), options.ld65.targetLibrary);
            Assert::IsTrue   (options.ld65.configFile.empty());
        }



        TEST_METHOD (TheExtensionSelectsTheFileType)
        {
            CommandLineOptions  options = Parse ("cl65", { "a.s", "b.ASM", "c.a65", "d.o", "e.lib" });



            Assert::AreEqual ((size_t) 5, options.ld65.inputs.size());
            Assert::IsTrue   (options.ld65.inputs[0].kind == Kind::Source);
            Assert::IsTrue   (options.ld65.inputs[1].kind == Kind::Source);
            Assert::IsTrue   (options.ld65.inputs[2].kind == Kind::Source);
            Assert::IsTrue   (options.ld65.inputs[3].kind == Kind::File);
            Assert::IsTrue   (options.ld65.inputs[4].kind == Kind::File);
        }



        TEST_METHOD (BadCommandLinesAreErrors)
        {
            struct Case
            {
                std::vector<std::string>  args;
                const char              * message;
            };

            const Case  cases[] =
            {
                { { "a.c" },                        "\"a.c\" is a C source, and Casso has no C compiler" },
                { { "a.C" },                        "\"a.C\" is a C source, and Casso has no C compiler" },
                { { "a.grc" },                      "\"a.grc\" is a resource file" },
                { { "a.txt" },                      "\"a.txt\" has an unknown file type" },
                { { "game" },                       "\"game\" has an unknown file type" },
                { { "-O", "a.s" },                  "-O is not supported\n       This is an option of the C compiler" },
                { { "-Oirs", "a.s" },               "-Oirs is not supported\n       This is an option of the C compiler" },
                { { "-S", "a.s" },                  "-S is not supported\n       This is an option of the C compiler" },
                { { "-Cl", "a.s" },                 "-Cl is not supported\n       This is an option of the C compiler" },
                { { "-W", "error", "a.s" },         "-W is not supported\n       This is an option of the C compiler" },
                { { "--module", "a.s" },            "--module is not supported\n" },
                { { "a.s", "-t", "c64" },           "-t c64 is not supported" },
                { { "a.s", "-o" },                  "-o needs a value" },
                { { "a.s", "-Wa", "-o,x" },         "-o is not an assembler option for cl65" },
                { { "a.s", "-Wa", "b.s" },          "b.s is not an assembler option for cl65" },
                { { "a.s", "-Wa", "--cpu" },        "--cpu needs a value" },
                { { "a.s", "-Wl", "--bogus" },      "--bogus is not a linker option for cl65" },
                { { "a.s", "-Wl", "--module-id" },  "--module-id needs a value" },
                { { "a.s", "--color", "red" },      "--color red is not supported\n       use on, off, or auto" },
                { { "a.s", "-Wl", "-m" },           "-m needs a value" },
                { { "a.s", "-Wl", "-(" },           "--start-group has no --end-group" },
                { { "a.s", "-c", "--flat" },        "-c stops before linking, so --disk, --dos-bin and --flat can't be used with it\n" },
                { { "a.s", "--as", "GAME" },        "--as" },
            };



            for (const Case & one : cases)
            {
                CommandLineOptions  options = Parse ("cl65", one.args);

                Assert::IsTrue (options.parseVerdict == CommandLineOptions::ParseVerdict::Refused, Widen (one.message).c_str());
                Assert::IsTrue (options.refusalMessage.find (one.message) != std::string::npos, Widen (one.message + std::string (" / ") + options.refusalMessage).c_str());
            }
        }



        TEST_METHOD (TheMessageColorIsAutoUnlessAnOptionSetsIt)
        {
            using Color = CommandLineOptions::MessageColor;

            for (const char * command : { "ca65", "ld65", "cl65" })
            {
                std::string  input = std::string (command) == "ld65" ? "a.o" : "a.s";

                Assert::IsTrue (Parse (command, { input, "-t", "none" }).messageColor                                    == Color::Auto);
                Assert::IsTrue (Parse (command, { input, "-t", "none", "--color", "on" }).messageColor                   == Color::On);
                Assert::IsTrue (Parse (command, { input, "-t", "none", "--color", "true" }).messageColor                 == Color::On);
                Assert::IsTrue (Parse (command, { input, "-t", "none", "--color", "off" }).messageColor                  == Color::Off);
                Assert::IsTrue (Parse (command, { input, "-t", "none", "--color", "false" }).messageColor                == Color::Off);
                Assert::IsTrue (Parse (command, { input, "-t", "none", "--color", "on", "--color", "auto" }).messageColor == Color::Auto);
            }
        }



        TEST_METHOD (RunBuildsCa65SourceAsCl65Does)
        {
            CommandLineOptions  plain  = Parse ("run", { "a.s", "--ca65", "--load", "$4000" });
            CommandLineOptions  target = Parse ("run", { "-t", "apple2enh", "-Cmy.cfg", "a.s", "--ca65" });



            Assert::AreEqual ((size_t) 1, plain.ld65.inputs.size());
            Assert::IsTrue   (plain.ld65.inputs[0].kind == Kind::Source);
            Assert::AreEqual (std::string ("apple2-asm.cfg"), plain.ld65.configFile);
            Assert::IsTrue   (plain.ld65.hasStartAddress);
            Assert::AreEqual ((uint32_t) 0x4000, plain.ld65.startAddress);
            Assert::AreEqual (std::string ("apple2enh"), target.ca65.target);
            Assert::AreEqual (std::string ("my.cfg"), target.ld65.configFile);
        }



        TEST_METHOD (RunHasLinkOptionsForCa65SourceOnly)
        {
            CommandLineOptions  other = Parse ("run", { "a.s", "--as65", "-t", "apple2" });
            CommandLineOptions  bare  = Parse ("run", { "a.s", "--ca65", "-C" });



            Assert::IsTrue (other.refusalMessage.find ("-t and -C can be used only with --ca65\n") != std::string::npos, Widen (other.refusalMessage).c_str());
            Assert::IsTrue (bare.refusalMessage.find ("-C needs a value after it") != std::string::npos, Widen (bare.refusalMessage).c_str());
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Cl65ModeTests
    //
    //  The cl65 command from its command line to its output, on files that are
    //  in memory.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Cl65ModeTests)
    {
    public:

        TEST_METHOD (SourcesLinkInOneStep)
        {
            m_reader.files["a.s"] = " .import there\n jsr there\n";
            m_reader.files["b.s"] = " .export there\nthere: rts\n";

            Assert::AreEqual (0, Run ({ "a.s", "b.s" }));
            Assert::AreEqual (std::string ("a"), m_sink.paths.at (0));
            Assert::AreEqual (0x0803, (int) m_sink.startAddress);
            Assert::IsTrue   (m_sink.bytes == std::vector<Byte> { 0x20, 0x06, 0x08, 0x60 });
        }



        TEST_METHOD (AnObjectFileLinksWithASource)
        {
            m_reader.files["a.s"] = " .import there\n jsr there\n";
            m_files["b.o"] = AssembleToFile (" .export there\nthere: rts\n");

            Assert::AreEqual (0, Run ({ "a.s", "b.o", "-o", "game" }));
            Assert::AreEqual (std::string ("game"), m_sink.paths.at (0));
            Assert::IsTrue   (m_sink.bytes == std::vector<Byte> { 0x20, 0x06, 0x08, 0x60 });
        }



        TEST_METHOD (ObjectsOfTheLinkerArgumentsAreFirst)
        {
            m_reader.files["a.s"] = " .byte 1\n";
            m_files["b.o"] = AssembleToFile (" .byte 2\n");

            Assert::AreEqual (0, Run ({ "a.s", "--obj", "b.o" }));
            Assert::IsTrue   (m_sink.bytes == std::vector<Byte> { 2, 1 });
        }



        TEST_METHOD (OnlyObjectsAreWrittenWithC)
        {
            m_reader.files["a.s"] = " nop\n";
            m_reader.files["src/b.s"] = " .import far\n jsr far\n";

            Assert::AreEqual (0, Run ({ "-c", "a.s", "src/b.s" }));
            Assert::IsTrue   (m_sink.paths == std::vector<std::string> { "a.o", "src/b.o" });
            Assert::AreEqual ((Byte) 0x55, m_sink.bytes.at (0));
        }



        TEST_METHOD (EverySourceIsAssembledBeforeTheCommandFails)
        {
            m_reader.files["a.s"] = " bogus\n";
            m_reader.files["b.s"] = " nop\n";

            Assert::AreEqual (3, Run ({ "a.s", "b.s" }));
            Assert::AreEqual (2, Run ({ "missing.s", "b.s" }));
            Assert::IsTrue   (m_sink.paths.empty());
        }



        TEST_METHOD (TheTargetIsDefinedForTheAssembler)
        {
            m_reader.files["a.s"] = " .ifdef __APPLE2ENH__\n .byte 2\n .elseif .defined (__APPLE2__)\n .byte 1\n .endif\n .byte SIZE\n";

            Assert::AreEqual (0, Run ({ "a.s", "-DSIZE=9" }));
            Assert::IsTrue   (m_sink.bytes == std::vector<Byte> { 1, 9 });
            Assert::AreEqual (0, Run ({ "a.s", "-t", "apple2enh", "-C", "apple2enh-asm.cfg", "-Wa", "-D,SIZE=9" }));
            Assert::IsTrue   (m_sink.bytes == std::vector<Byte> { 2, 9 });
        }



        TEST_METHOD (OrgSetsTheLoadAddressOfTheProgram)
        {
            m_reader.files["a.s"] = " .org $2000\nstart: jmp start\n";

            Assert::AreEqual (0, Run ({ "a.s", "--dos-bin" }));
            Assert::AreEqual (0x2000, (int) m_sink.startAddress);
            Assert::IsTrue   (m_sink.bytes == std::vector<Byte> { 0x4C, 0x00, 0x20 });
        }



        TEST_METHOD (TheTargetsLibraryIsOptional)
        {
            m_reader.files["a.s"] = " nop\n";
            m_reader.files["b.s"] = " .import _exit\n jmp _exit\n";
            m_environment.home = "C:/cc65";

            Assert::AreEqual (0, Run ({ "a.s" }));
            Assert::IsTrue   (m_messages.empty(), Widen (m_messages).c_str());

            Assert::AreEqual (3, Run ({ "b.s" }));
            Assert::IsTrue   (m_messages.find ("The symbol \"_exit\" is not defined") != std::string::npos, Widen (m_messages).c_str());
            Assert::IsTrue   (m_messages.find ("The library \"apple2.lib\" is not found\n       These folders were searched: the current folder, C:/cc65/lib.") != std::string::npos, Widen (m_messages).c_str());

            Assert::AreEqual (3, Run ({ "b.s", "--no-target-lib" }));
            Assert::IsTrue   (m_messages.find ("apple2.lib") == std::string::npos, Widen (m_messages).c_str());

            m_files["C:/cc65/lib/apple2.lib"] = "not a library";

            Assert::AreEqual (3, Run ({ "a.s" }));
            Assert::IsTrue   (m_messages.find ("\"C:/cc65/lib/apple2.lib\" can't be linked") != std::string::npos, Widen (m_messages).c_str());
        }



        TEST_METHOD (TheOutputCannotReplaceASource)
        {
            m_reader.files["a.s"] = " nop\n";

            Assert::AreEqual (2, Run ({ "a.s", "-o", "A.S" }));
            Assert::IsTrue   (m_messages.find ("The output file \"A.S\" is also an input file") != std::string::npos, Widen (m_messages).c_str());
            Assert::IsTrue   (m_sink.paths.empty());
        }



        TEST_METHOD (AWarningOfTheAssemblerSetsTheExitCode)
        {
            m_reader.files["a.s"] = " .warning \"old\"\n nop\n";

            Assert::AreEqual (5, Run ({ "a.s" }));
            Assert::IsTrue   (m_sink.bytes == std::vector<Byte> { 0xEA });
        }



        TEST_METHOD (TheTextFilesMatchAnObjectLinkedAlone)
        {
            std::string  source = " .zeropage\nptr: .res 2\n .code\nstart: lda ptr\n jmp start\n";
            std::string  map;



            m_reader.files["a.s"] = source;
            m_files["a.o"] = AssembleToFile (source);

            Assert::AreEqual (0, Run ({ "a.s", "-m", "a.map", "-Ln", "a.lbl" }));
            map = m_texts.at ("a.map");
            Assert::AreEqual (0, Run ({ "a.o", "-m", "a.map" }));
            Assert::AreEqual (m_texts.at ("a.map"), map);
            Assert::IsTrue   (map.starts_with ("Modules list:\n-------------\na.o:\n"), Widen (map).c_str());
        }



        TEST_METHOD (WarningsOfBothStepsCanBeErrors)
        {
            m_reader.files["a.s"] = " .warning \"old\"\n nop\n";
            m_reader.files["b.s"] = " .assert * = 0, ldwarning, \"no\"\n nop\n";

            Assert::AreEqual (3, Run ({ "a.s", "--warnings-as-errors" }));
            Assert::IsTrue   (m_messages.empty(), Widen (m_messages).c_str());
            Assert::AreEqual (3, Run ({ "b.s", "--warnings-as-errors" }));
            Assert::IsTrue   (m_messages.ends_with ("Error: Warnings are treated as errors\n"), Widen (m_messages).c_str());
            Assert::IsTrue   (m_sink.paths.empty());
        }



        TEST_METHOD (DependencyFilesAreWritten)
        {
            std::string  expected = "src/a.o:\tsrc/a.s src/one.inc\n\nsrc/a.s src/one.inc:\n\n";



            m_reader.files["src/a.s"]     = " .include \"one.inc\"\n";
            m_reader.files["src/one.inc"] = " nop\n";

            Assert::AreEqual (0, Run ({ "src/a.s", "--create-dep", "a.d", "--create-full-dep", "full.d" }));
            Assert::AreEqual (expected, m_sink.texts["a.d"]);
            Assert::AreEqual (expected, m_sink.texts["full.d"]);
        }



        TEST_METHOD (AQueryHasAnAnswerWithoutFiles)
        {
            using Query = CommandLineOptions::Cl65Options::Query;

            std::string  text;



            Assert::IsTrue   (Parse ("cl65", { "--list-targets" }).cl65.query == Query::Targets);
            Assert::IsTrue   (Cl65Mode::TryAnswer (Query::Targets, "", text));
            Assert::AreEqual (std::string ("none\napple2\napple2enh\n"), text);

            Assert::IsTrue   (Cl65Mode::TryAnswer (Query::TargetFolder, "C:/my cc65/target", text));
            Assert::AreEqual (std::string ("C:/my\\ cc65/target\n"), text);

            Assert::IsFalse  (Cl65Mode::TryAnswer (Query::TargetFolder, "", text));
            Assert::AreEqual (std::string ("Error: The target folder is not found\n       Set CC65_HOME to the folder of a cc65 installation.\n"), text);
        }



        TEST_METHOD (AListingIsWritten)
        {
            m_reader.files["a.s"] = " nop\n";

            Assert::AreEqual (0, Run ({ "a.s", "-l", "a.lst" }));
            Assert::AreEqual (std::string ("a.lst"), m_sink.listing);
        }



        //  The program that `run` loads. A header is before the start address.
        TEST_METHOD (ABuildHasTheFilesAndTheStartAddress)
        {
            CommandLineOptions  options    = Parse ("run", { "a.s", "--ca65", "-C", "header.cfg" });
            Ld65Mode::Host      host       = MakeHost();
            Ld65LinkOutput      output;
            int                 exitCode   = 0;
            HRESULT             hr         = S_OK;



            m_reader.files["a.s"] = " .segment \"HEAD\"\n .byte 1, 2\n .code\n rts\n";
            m_files["header.cfg"] = "FEATURES { STARTADDRESS: default = $4000; }\n"
                                    "MEMORY { H: file = %O, start = %S - 2, size = 2; M: file = %O, start = %S, size = $100; }\n"
                                    "SEGMENTS { HEAD: load = H; CODE: load = M; }\n";

            hr = Cl65Mode::Build (options, host, &m_reader, exitCode, m_messages, output);

            Assert::IsTrue   (SUCCEEDED (hr), Widen (m_messages).c_str());
            Assert::AreEqual (0, exitCode);
            Assert::AreEqual ((size_t) 1, output.files.size());
            Assert::AreEqual ((uint32_t) 0x3FFE, output.files[0].address);
            Assert::AreEqual ((uint32_t) 0x4000, output.startAddress);
            Assert::IsTrue   (m_sink.paths.empty());
        }



    private:

        class MemorySink : public ArtifactSink
        {
        public:
            HRESULT WriteBinary (const AssemblyResult & result, const CommandLineOptions & options) override
            {
                paths.push_back (options.outputFile);
                bytes        = result.bytes;
                startAddress = result.startAddress;

                return S_OK;
            }

            HRESULT WriteListing (const AssemblyResult &, const CommandLineOptions & options, const std::vector<DialectReportLine> &) override
            {
                listing = options.listingFile;

                return S_OK;
            }

            HRESULT WriteText (const std::string & path, const std::string & text) override
            {
                texts[path] = text;

                return S_OK;
            }

            std::vector<std::string>  paths;
            std::vector<Byte>         bytes;
            std::string               listing;
            Word                      startAddress = 0;

            std::map<std::string, std::string>  texts;
        };



        static std::string AssembleToFile (const std::string & source)
        {
            AssemblerOptions  options = {};
            AssemblyResult    result;



            options.ca65.sourceName = "a.s";
            result                  = Ca65Fixture::AssembleObject (source, options);

            Assert::IsTrue (result.success, Widen (Ca65Fixture::FormatErrors (result)).c_str());

            return std::string (result.bytes.begin(), result.bytes.end());
        }



        Ld65Mode::Host MakeHost()
        {
            Ld65Mode::Host  host;



            host.environment = m_environment;
            host.artifacts   = &m_sink;
            host.fileExists  = [this] (const std::string & path) { return m_files.contains (path); };
            host.readFile    = [this] (const std::string & path, std::string & contents) { contents = m_files[path]; return true; };
            host.writeText   = [this] (const std::string & path, const std::string & text) { m_texts[path] = text; return true; };

            return host;
        }



        int Run (const std::vector<std::string> & args)
        {
            CommandLineOptions  options  = Parse ("cl65", args);
            Ld65Mode::Host      host     = MakeHost();
            int                 exitCode = 0;



            Assert::IsTrue (options.parseVerdict != CommandLineOptions::ParseVerdict::Refused, Widen (options.refusalMessage).c_str());

            m_messages.clear();
            m_texts.clear();
            m_sink = MemorySink();

            Cl65Mode::Run (options, host, &m_reader, exitCode, m_messages);

            return exitCode;
        }



        MemorySink                          m_sink;
        MockFileReader                      m_reader;
        Cc65SearchPaths::Environment        m_environment;
        std::map<std::string, std::string>  m_files;
        std::map<std::string, std::string>  m_texts;
        std::string                         m_messages;
    };
}
