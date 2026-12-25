#include "Pch.h"

#include "As65ExitStatus.h"
#include "Ca65Fixture.h"
#include "CommandLineParser.h"
#include "DialectHelp.h"
#include "Cli/Ar65Mode.h"
#include "Core/TextEncoding.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Ar65Tests
{
    static std::wstring Widen (const std::string & text)
    {
        return TextEncoding::NarrowToWide (text);
    }





    static CommandLineOptions Parse (const std::vector<std::string> & args)
    {
        std::vector<std::string>  words = { "CassoCli", "ar65" };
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
    //  Ar65ParserTests
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Ar65ParserTests)
    {
    public:

        using Operation = CommandLineOptions::Ar65Options::Operation;



        TEST_METHOD (EachOperationIsRead)
        {
            struct Case
            {
                std::vector<std::string>  args;
                Operation                 operation;
                int                       verbosity;
                size_t                    fileCount;
            };

            const Case  cases[] =
            {
                { { "a", "x.lib", "a.o", "b.o" },      Operation::Add,     0, 2 },
                { { "r", "x.lib", "a.o" },             Operation::Add,     0, 1 },
                { { "rv", "x.lib", "a.o" },            Operation::Add,     0, 1 },
                { { "d", "x.lib", "a.o" },             Operation::Delete,  0, 1 },
                { { "x", "x.lib", "out/a.o" },         Operation::Extract, 0, 1 },
                { { "t", "x.lib" },                    Operation::List,    0, 0 },
                { { "l", "x.lib" },                    Operation::List,    0, 0 },
                { { "tv", "x.lib" },                   Operation::List,    1, 0 },
                { { "v", "lv", "x.lib" },              Operation::List,    2, 0 },
                { { "v", "v", "a", "x.lib", "-a.o" },  Operation::Add,     2, 1 },
            };



            for (const Case & each : cases)
            {
                CommandLineOptions  options = Parse (each.args);

                Assert::IsTrue   (options.refusalMessage.empty(), Widen (options.refusalMessage).c_str());
                Assert::IsTrue   (options.subcommand == CommandLineOptions::Subcommand::Ar65);
                Assert::IsTrue   (options.ar65.operation == each.operation, Widen (each.args[0]).c_str());
                Assert::AreEqual (std::string ("x.lib"), options.ar65.library);
                Assert::AreEqual (each.verbosity, options.ar65.verbosity);
                Assert::AreEqual (each.fileCount, options.ar65.files.size());
            }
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
                { { "q", "x.lib" },             "Error: unknown operation \"q\"\n       The operations are a, r, d, x, t, l, v, and V.\n" },
                { { "a" },                      "Error: no library\n       Put the library after the operation.\n" },
                { { "a", "x.lib" },             "Error: no object files\n       Put the object files after the library.\n" },
                { { "d", "x.lib" },             "Error: no modules\n       Put the modules after the library.\n" },
                { { "x", "x.lib" },             "Error: no modules\n       Put the modules after the library.\n" },
                { { "t", "x.lib", "a.o" },      "Error: unexpected argument \"a.o\"\n       A list has every module of one library.\n" },
                { { "a", "x.lib", "@files" },   "Error: @files is not supported\n       Casso does not read arguments from a file. Put them on the command line.\n" },
            };



            for (const Case & each : cases)
            {
                CommandLineOptions  options = Parse (each.args);

                Assert::IsTrue   (options.parseVerdict == CommandLineOptions::ParseVerdict::Refused, Widen (each.message).c_str());
                Assert::AreEqual (std::string (each.message), options.refusalMessage);
            }

            Assert::AreEqual (std::string ("--bogus"), Parse ({ "--bogus" }).unrecognizedFlag);
        }



        TEST_METHOD (NoOperationHasNoInputFile)
        {
            Assert::IsTrue (Parse ({}).inputFile.empty());
            Assert::IsTrue (Parse ({ "v" }).inputFile.empty());
            Assert::IsTrue (Parse ({ "v" }).refusalMessage.empty());
        }



        TEST_METHOD (EveryOperationIsOnThePage)
        {
            std::string  page = DialectHelp::ComposeAr65OperationLines();



            Assert::IsFalse (CommandLineParser::GetAr65Operations().empty());

            for (const CommandLineParser::Ar65Operation & each : CommandLineParser::GetAr65Operations())
            {
                Assert::IsTrue (page.find (std::format ("    {} ", each.letter)) != std::string::npos, Widen (each.description).c_str());
                Assert::IsTrue (page.find (each.description) != std::string::npos,                    Widen (each.description).c_str());
            }
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Ar65ModeTests
    //
    //  The files are in memory.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Ar65ModeTests)
    {
    public:

        struct File
        {
            std::string  contents;
            uint32_t     modified = 0;
        };

        struct Outcome
        {
            int          exitCode = 0;
            std::string  output;
            std::string  messages;
        };



        static constexpr const char *  kFirst  = " .export first\nfirst: rts\n";
        static constexpr const char *  kSecond = " .export second, third\nsecond: rts\nthird: rts\n";



        static File Assemble (const std::string & source, uint32_t modified)
        {
            AssemblerOptions  options = {};
            AssemblyResult    result;
            File              file;



            options.ca65.sourceName = "game.s";
            result                  = Ca65Fixture::AssembleObject (source, options);

            Assert::IsTrue (result.success, Widen (Ca65Fixture::FormatErrors (result)).c_str());

            file.contents = std::string (reinterpret_cast<const char *> (result.bytes.data()), result.bytes.size());
            file.modified = modified;

            return file;
        }



        static Outcome Run (std::map<std::string, File> & files, const std::vector<std::string> & args)
        {
            CommandLineOptions  options = Parse (args);
            Ar65Mode::Host      host;
            Outcome             outcome;
            HRESULT             hr      = S_OK;



            Assert::IsTrue (options.refusalMessage.empty(), Widen (options.refusalMessage).c_str());

            host.fileExists  = [&] (const std::string & path) { return files.contains (path); };
            host.getModified = [&] (const std::string & path) { return files[path].modified; };
            host.readFile    = [&] (const std::string & path, std::string & contents)
            {
                contents = files[path].contents;

                return true;
            };
            host.writeFile   = [&] (const std::string & path, std::span<const Byte> bytes)
            {
                files[path].contents = std::string (reinterpret_cast<const char *> (bytes.data()), bytes.size());

                return !path.starts_with ("readonly");
            };
            host.setModified = [&] (const std::string & path, uint32_t modified)
            {
                files[path].modified = modified;

                return true;
            };

            hr = Ar65Mode::Run (options, host, outcome.exitCode, outcome.output, outcome.messages);

            Assert::AreEqual (outcome.exitCode == As65ExitStatus::kClean || outcome.exitCode == As65ExitStatus::kWarned, SUCCEEDED (hr));

            return outcome;
        }



        static std::map<std::string, File> MakeFiles()
        {
            std::map<std::string, File>  files;



            files["obj/a.o"] = Assemble (kFirst,  1000);
            files["b.o"]     = Assemble (kSecond, 2000);

            Assert::AreEqual (0, Run (files, { "a", "x.lib", "obj/a.o", "b.o" }).exitCode);

            return files;
        }



        TEST_METHOD (AddCreatesALibraryAndListPrintsIt)
        {
            std::map<std::string, File>  files = MakeFiles();
            Outcome                      list  = Run (files, { "t", "x.lib" });
            Outcome                      sizes = Run (files, { "tv", "x.lib" });



            Assert::AreEqual (0, list.exitCode);
            Assert::AreEqual (std::string ("a.o\nb.o\n"), list.output);
            Assert::AreEqual (std::format ("{:5} a.o\n{:5} b.o\n", files["obj/a.o"].contents.size(), files["b.o"].contents.size()), sizes.output);
        }



        TEST_METHOD (VerboseAddPrintsTheExports)
        {
            std::map<std::string, File>  files = MakeFiles();
            Outcome                      added = Run (files, { "v", "v", "a", "new.lib", "obj/a.o", "b.o" });



            Assert::AreEqual (std::string ("New library: new.lib\nModule 'a.o' (1 exports):\n  first\nModule 'b.o' (2 exports):\n  second\n  third\n"), added.output);
        }



        TEST_METHOD (AnOlderFileReplacesAModuleWithAWarning)
        {
            std::map<std::string, File>  files = MakeFiles();
            Outcome                      added;



            files["a.o"] = Assemble (kFirst, 999);
            added        = Run (files, { "r", "x.lib", "a.o" });

            Assert::AreEqual (As65ExitStatus::kWarned, added.exitCode);
            Assert::AreEqual (std::string ("Warning: \"a.o\" is older than the module it replaces in \"x.lib\"\n"), added.messages);
            Assert::AreEqual (std::string ("a.o\nb.o\n"), Run (files, { "t", "x.lib" }).output);
        }



        TEST_METHOD (ASymbolOfTwoModulesIsAWarning)
        {
            std::map<std::string, File>  files = MakeFiles();
            Outcome                      added;



            files["c.o"] = Assemble (kFirst, 1000);
            added        = Run (files, { "a", "x.lib", "c.o" });

            Assert::AreEqual (As65ExitStatus::kWarned, added.exitCode);
            Assert::AreEqual (std::string ("Warning: The modules \"a.o\" and \"c.o\" both export \"first\"\n"), added.messages);
        }



        TEST_METHOD (DeleteReportsAMissingModuleAndDeletesTheOthers)
        {
            std::map<std::string, File>  files   = MakeFiles();
            Outcome                      deleted = Run (files, { "d", "x.lib", "c.o", "a.o" });



            Assert::AreEqual (As65ExitStatus::kWarned, deleted.exitCode);
            Assert::AreEqual (std::string ("Warning: The module \"c.o\" is not in \"x.lib\"\n"), deleted.messages);
            Assert::AreEqual (std::string ("b.o\n"), Run (files, { "t", "x.lib" }).output);
        }



        TEST_METHOD (ExtractWritesTheObjectAndItsTime)
        {
            std::map<std::string, File>  files     = MakeFiles();
            Outcome                      extracted = Run (files, { "x", "x.lib", "out/a.o", "c.o", "b.o" });



            Assert::AreEqual (As65ExitStatus::kAssemblyErrors, extracted.exitCode);
            Assert::AreEqual (std::string ("Error: The module \"c.o\" is not in \"x.lib\"\n"), extracted.messages);
            Assert::IsTrue   (files["out/a.o"].contents == files["obj/a.o"].contents);
            Assert::AreEqual ((uint32_t) 1000, files["out/a.o"].modified);
            Assert::AreEqual ((uint32_t) 2000, files["b.o"].modified);
            Assert::IsFalse  (files.contains ("c.o"));
        }



        TEST_METHOD (AFileWithAProblemLeavesTheLibraryAsItIs)
        {
            std::map<std::string, File>  files = MakeFiles();
            std::string                  old   = files["x.lib"].contents;
            Outcome                      added;



            files["bad.o"].contents = "not an object";
            files["c.o"]            = Assemble (" .export other\nother: rts\n", 0);
            added                   = Run (files, { "a", "x.lib", "none.o", "bad.o", "c.o" });

            Assert::AreEqual (As65ExitStatus::kAssemblyErrors, added.exitCode);
            Assert::IsTrue   (added.messages.starts_with ("Error: The object file \"none.o\" is not found\nError: \"bad.o\" can't be added\n       "), Widen (added.messages).c_str());
            Assert::IsTrue   (old == files["x.lib"].contents);
        }



        TEST_METHOD (AMissingOrDamagedLibraryIsAnError)
        {
            std::map<std::string, File>  files = MakeFiles();
            Outcome                      missing;
            Outcome                      damaged;
            Outcome                      unwritten;



            missing   = Run (files, { "t", "none.lib" });
            unwritten = Run (files, { "a", "readonly.lib", "b.o" });

            files["x.lib"].contents.resize (files["x.lib"].contents.size() / 2);

            damaged = Run (files, { "a", "x.lib", "b.o" });

            Assert::AreEqual (As65ExitStatus::kNoOutput, missing.exitCode);
            Assert::AreEqual (std::string ("Error: The library \"none.lib\" is not found\n"), missing.messages);
            Assert::AreEqual (As65ExitStatus::kNoOutput, unwritten.exitCode);
            Assert::AreEqual (std::string ("Error: The library \"readonly.lib\" can't be written\n"), unwritten.messages);
            Assert::AreEqual (As65ExitStatus::kAssemblyErrors, damaged.exitCode);
            Assert::AreEqual (std::string ("Error: The library \"x.lib\" can't be used\n       The library is damaged.\n"), damaged.messages);
        }
    };
}
