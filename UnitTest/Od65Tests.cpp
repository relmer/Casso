#include "Pch.h"

#include "As65ExitStatus.h"
#include "CommandLineParser.h"
#include "DialectHelp.h"
#include "Cc65/Cc65ObjectDumper.h"
#include "Cc65/Cc65ObjectWriter.h"
#include "Cc65Tests/Cc65SampleObjects.h"
#include "Cli/Od65Mode.h"
#include "Core/TextEncoding.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Od65Tests
{
    //  The real od65's output for Cc65SampleObjects::kFull, with (time) in
    //  place of each time.
    static constexpr const char *  s_kTables = R"(  Header:
    Magic:                 0x616E7A55
    Version:                       17
    Flags:                     0x0001  (OBJ_FLAGS_DBGINFO)
    Options:
      Offset:                      96
      Size:                         9
    Files:
      Offset:                     105
      Size:                         8
    Segments:
      Offset:                     113
      Size:                       185
    Imports:
      Offset:                     298
      Size:                        21
    Exports:
      Offset:                     319
      Size:                        57
    Debug symbols:
      Offset:                     376
      Size:                       447
    Line infos:
      Offset:                     844
      Size:                       124
    String pool:
      Offset:                     968
      Size:                       524
    Assertions:
      Offset:                    1492
      Size:                        42
    Scopes:
      Offset:                     823
      Size:                        21
  Options:
    Count:                          2
    Index:                          0
      Type:                      0x02  (OPT_TRANSLATOR)
      Data:              "ca65 V2.19"
    Index:                          1
      Type:                      0x40  (OPT_DATETIME)
      Data:                1797920239  (time)
  Files:
    Count:                          1
    Index:                          0
      Name:                  "full.s"
      Size:                       601
      Modification time:   1797920238  (time)
  Segments:
    Count:                          6
    Index:                          0
      Name:                    "CODE"
      Flags:                        0
      Size:                        14
      Alignment:                    1
      Address size:              0x02  (absolute)
      Fragment count:              12
    Index:                          1
      Name:                  "RODATA"
      Flags:                        0
      Size:                        16
      Alignment:                    4
      Address size:              0x02  (absolute)
      Fragment count:               7
    Index:                          2
      Name:                     "BSS"
      Flags:                        0
      Size:                        16
      Alignment:                    1
      Address size:              0x02  (absolute)
      Fragment count:               1
    Index:                          3
      Name:                    "DATA"
      Flags:                        0
      Size:                         0
      Alignment:                    1
      Address size:              0x02  (absolute)
      Fragment count:               0
    Index:                          4
      Name:                "ZEROPAGE"
      Flags:                        0
      Size:                         2
      Alignment:                    1
      Address size:              0x01  (zeropage)
      Fragment count:               1
    Index:                          5
      Name:                    "NULL"
      Flags:                        0
      Size:                         0
      Alignment:                    1
      Address size:              0x02  (absolute)
      Fragment count:               0
  Imports:
    Count:                          3
    Index:                          0
      Address size:              0x02  (absolute)
      Name:                   "table"
    Index:                          1
      Address size:              0x02  (absolute)
      Name:                    "cout"
    Index:                          2
      Address size:              0x01  (zeropage)
      Name:                     "ptr"
  Exports:
    Count:                          4
    Index:                          0
      Type:                      0xB9  (SYM_STD,SYM_LABEL,SYM_EXPR,SYM_SIZE,SYM_CONDES=[0,5])
      Address size:              0x02  (absolute)
      Name:                    "init"
      Size:                0x0001  (1)
    Index:                          1
      Type:                      0xB8  (SYM_STD,SYM_LABEL,SYM_EXPR,SYM_SIZE)
      Address size:              0x01  (zeropage)
      Name:                     "zp1"
      Size:                0x0002  (2)
    Index:                          2
      Type:                      0x80  (SYM_STD,SYM_EQUATE,SYM_CONST)
      Address size:              0x02  (absolute)
      Name:                   "limit"
      Value:               0x00001234  (4660)
    Index:                          3
      Type:                      0xB8  (SYM_STD,SYM_LABEL,SYM_EXPR,SYM_SIZE)
      Address size:              0x02  (absolute)
      Name:                   "start"
      Size:                0x000D  (13)
  Scopes:
    Count:                          2
    Index:                          0
      Parent id:                    0
      Lexical level:                0
      Flags:                     0x01
      Type:                File scope
      Name:                        ""
      Size:                    0x000E  (14)
    Index:                          1
      Parent id:                    0
      Lexical level:                1
      Flags:                     0x03
      Type:           .SCOPE or .PROC
      Name:                   "start"
      Size:                    0x000D  (13)
      Label id:                     6
  Segment sizes:
    CODE:                        14
    RODATA:                      16
    BSS:                         16
    DATA:                         0
    ZEROPAGE:                     2
    NULL:                         0
)";

    static constexpr const char *  s_kDebugSymbols = R"(  Debug symbols:
    Count:                         38
    Index:                          0
      Type:                      0x38  (SYM_STD,SYM_LABEL,SYM_EXPR,SYM_SIZE)
      Address size:              0x02  (absolute)
      Owner:                        0
      Name:                     "buf"
      Size:                    0x0010  (16)
    Index:                          1
      Type:                      0x38  (SYM_STD,SYM_LABEL,SYM_EXPR,SYM_SIZE)
      Address size:              0x02  (absolute)
      Owner:                        0
      Name:                     "msg"
      Size:                    0x0003  (3)
    Index:                          2
      Type:                      0x38  (SYM_STD,SYM_LABEL,SYM_EXPR,SYM_SIZE)
      Address size:              0x02  (absolute)
      Owner:                        1
      Name:                    "skip"
      Size:                    0x0001  (1)
    Index:                          3
      Type:                      0xB8  (SYM_STD,SYM_LABEL,SYM_EXPR,SYM_SIZE)
      Address size:              0x02  (absolute)
      Owner:                        0
      Name:                    "init"
      Size:                    0x0001  (1)
      Export:                       0
    Index:                          4
      Type:                      0xB8  (SYM_STD,SYM_LABEL,SYM_EXPR,SYM_SIZE)
      Address size:              0x01  (zeropage)
      Owner:                        0
      Name:                     "zp1"
      Size:                    0x0002  (2)
      Export:                       1
    Index:                          5
      Type:                      0x80  (SYM_STD,SYM_EQUATE,SYM_CONST)
      Address size:              0x02  (absolute)
      Owner:                        0
      Name:                   "limit"
      Value:               0x00001234  (4660)
      Export:                       2
    Index:                          6
      Type:                      0xB8  (SYM_STD,SYM_LABEL,SYM_EXPR,SYM_SIZE)
      Address size:              0x02  (absolute)
      Owner:                        0
      Name:                   "start"
      Size:                    0x000D  (13)
      Export:                       3
    Index:                          7
      Type:                      0x110  (SYM_STD,SYM_EQUATE,SYM_EXPR)
      Address size:              0x02  (absolute)
      Owner:                        0
      Name:                   "table"
      Import:                       0
    Index:                          8
      Type:                      0x110  (SYM_STD,SYM_EQUATE,SYM_EXPR)
      Address size:              0x02  (absolute)
      Owner:                        0
      Name:                    "cout"
      Import:                       1
    Index:                          9
      Type:                      0x110  (SYM_STD,SYM_EQUATE,SYM_EXPR)
      Address size:              0x01  (zeropage)
      Owner:                        0
      Name:                     "ptr"
      Import:                       2
    Index:                         10
      Type:                      0x00  (SYM_STD,SYM_EQUATE,SYM_CONST)
      Address size:              0x02  (absolute)
      Owner:                        0
      Name:              "CPU_65CE02"
      Value:               0x00002022  (8226)
)";

    static constexpr const char *  s_kLines = R"(  Line info:
    Count:                         22
    Index:                          0
      Type:                         0
      Count:                        0
      Line:                        11
      Col:                          8
      Name:                         0
    Index:                          1
      Type:                         0
      Count:                        0
      Line:                         0
      Col:                          0
      Name:                         0
    Index:                          2
      Type:                         0
      Count:                        0
      Line:                         1
      Col:                          8
      Name:                         0
)";





    static std::wstring Widen (const std::string & text)
    {
        return TextEncoding::NarrowToWide (text);
    }





    static CommandLineOptions Parse (const std::vector<std::string> & args)
    {
        std::vector<std::string>  words = { "CassoCli", "od65" };
        std::vector<char *>       argv;



        words.insert (words.end(), args.begin(), args.end());

        for (std::string & word : words)
        {
            argv.push_back (word.data());
        }

        return CommandLineParser::Parse ((int) argv.size(), argv.data(), [] (const std::string &) { return false; });
    }





    static std::string FormatTime (uint32_t)
    {
        return "time";
    }





    static std::string Dump (std::span<const Byte> data, uint32_t tables)
    {
        std::string  text;
        std::string  error;



        Assert::IsTrue (Cc65ObjectDumper::TryDump (data, tables, FormatTime, text, error), Widen (error).c_str());

        return text;
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Cc65ObjectDumperTests
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Cc65ObjectDumperTests)
    {
    public:

        TEST_METHOD (TheTextIsThatOfOd65)
        {
            constexpr uint32_t  kLong  = Cc65ObjectDumper::kDebugSymbols | Cc65ObjectDumper::kLineInfos;
            std::string         tables = Dump (Cc65SampleObjects::kFull, Cc65ObjectDumper::kAll & ~kLong);
            std::string         debug  = Dump (Cc65SampleObjects::kFull, Cc65ObjectDumper::kDebugSymbols);
            std::string         lines  = Dump (Cc65SampleObjects::kFull, Cc65ObjectDumper::kLineInfos);



            Assert::AreEqual (std::string (s_kTables), tables);
            Assert::AreEqual (std::string (s_kDebugSymbols), debug.substr (0, strlen (s_kDebugSymbols)));
            Assert::AreEqual (std::string (s_kLines),        lines.substr (0, strlen (s_kLines)));
        }



        TEST_METHOD (WithoutDebugDataItsTablesAreEmpty)
        {
            std::string  text = Dump (Cc65SampleObjects::kPlain, Cc65ObjectDumper::kDebugSymbols | Cc65ObjectDumper::kLineInfos | Cc65ObjectDumper::kScopes);



            Assert::AreEqual (std::string ("  Debug symbols:\n    Count:                          0\n"
                                           "  Line info:\n    Count:                          0\n"
                                           "  Scopes:\n    Count:                          0\n"), text);
        }



        //  od65 pads a long name too.
        TEST_METHOD (NamesAreAlignedAsInOd65)
        {
            Cc65Object   object;
            Cc65Section  section;



            object.files.push_back ({ object.AddString ("a.s") });

            for (size_t length : { 23, 24, 27 })
            {
                section.name = object.AddString (std::string (length, 'n'));
                object.sections.push_back (section);
            }

            Assert::AreEqual ("  Segment sizes:\n    " + std::string (23, 'n') + ":      0\n    "
                                                       + std::string (24, 'n') + ":     0\n    "
                                                       + std::string (27, 'n') + ":        0\n",
                              Dump (Cc65ObjectWriter::Write (object), Cc65ObjectDumper::kSegmentSizes));
        }



        TEST_METHOD (ADamagedObjectIsAnError)
        {
            std::vector<Byte>  bytes (std::begin (Cc65SampleObjects::kFull), std::end (Cc65SampleObjects::kFull));
            std::string        text;
            std::string        error;



            bytes.resize (bytes.size() / 2);

            Assert::IsTrue  (Cc65ObjectDumper::IsObject (bytes));
            Assert::IsFalse (Cc65ObjectDumper::TryDump (bytes, Cc65ObjectDumper::kAll, FormatTime, text, error));
            Assert::IsTrue  (text.empty());
            Assert::IsFalse (error.empty());
            Assert::IsFalse (Cc65ObjectDumper::IsObject (std::span<const Byte>()));
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Od65ModeTests
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Od65ModeTests)
    {
    public:

        static std::string Run (const std::vector<std::string> & args, int expectedExitCode, std::string & messages)
        {
            CommandLineOptions  options  = Parse (args);
            Od65Mode::Host      host;
            std::string         output;
            int                 exitCode = 0;
            HRESULT             hr       = S_OK;



            Assert::IsTrue (options.refusalMessage.empty(), Widen (options.refusalMessage).c_str());

            host.formatTime = FormatTime;
            host.readFile   = [] (const std::string & path, std::string & contents)
            {
                contents = path == "text.o" ? "text" : std::string (reinterpret_cast<const char *> (Cc65SampleObjects::kPlain), std::size (Cc65SampleObjects::kPlain));
                contents.resize (path == "cut.o" ? contents.size() / 2 : contents.size());

                return path != "none.o";
            };

            hr = Od65Mode::Run (options, host, exitCode, output, messages);

            Assert::AreEqual (expectedExitCode, exitCode);
            Assert::AreEqual (expectedExitCode == As65ExitStatus::kClean, SUCCEEDED (hr));

            return output;
        }



        TEST_METHOD (AnOptionIsForTheFilesAfterIt)
        {
            std::string  messages;
            std::string  output = Run ({ "a.o", "-S", "b.o", "--dump-imports", "c.o" }, As65ExitStatus::kClean, messages);
            std::string  sizes  = Dump (Cc65SampleObjects::kPlain, Cc65ObjectDumper::kSegmentSizes);
            std::string  both   = Dump (Cc65SampleObjects::kPlain, Cc65ObjectDumper::kSegmentSizes | Cc65ObjectDumper::kImports);



            Assert::AreEqual ("a.o: (no information requested)\nb.o:\n" + sizes + "c.o:\n" + both, output);
            Assert::AreEqual (std::string(), messages);
        }



        TEST_METHOD (AnotherFileIsNotAnObject)
        {
            std::string  messages;



            Assert::AreEqual (std::string ("text.o: (no xo65 object file)\n"), Run ({ "-H", "text.o" }, As65ExitStatus::kClean, messages));
        }



        TEST_METHOD (AProblemFileIsReportedAndTheNextIsPrinted)
        {
            std::string  messages;
            std::string  output = Run ({ "-S", "none.o", "cut.o", "a.o" }, As65ExitStatus::kAssemblyErrors, messages);



            Assert::AreEqual ("a.o:\n" + Dump (Cc65SampleObjects::kPlain, Cc65ObjectDumper::kSegmentSizes), output);
            Assert::AreEqual (std::string ("Error: The object file \"none.o\" can't be read\n"
                                           "Error: The object file \"cut.o\" can't be used\n       The object file is damaged.\n"), messages);
        }



        TEST_METHOD (EveryOptionIsOnThePageAndIsRead)
        {
            std::string  page = DialectHelp::ComposeOd65OptionLines ('-');



            for (const CommandLineParser::Od65Option & each : CommandLineParser::GetOd65Options())
            {
                CommandLineOptions  options = Parse ({ each.name, "a.o" });

                Assert::AreEqual (each.tables, options.od65.inputs.at (0).tables);
                Assert::IsTrue   (page.find (each.name) != std::string::npos, Widen (each.name).c_str());

                if (each.flag[0] != '\0')
                {
                    Assert::AreEqual (each.tables, Parse ({ std::string ("-") + each.flag, "a.o" }).od65.inputs.at (0).tables);
                }
            }

            Assert::AreEqual (std::string ("--bogus"), Parse ({ "--bogus" }).unrecognizedFlag);
            Assert::AreEqual (std::string ("Error: @files is not supported\n       Casso does not read arguments from a file. Put them on the command line.\n"),
                              Parse ({ "@files" }).refusalMessage);
            Assert::IsTrue   (Parse ({ "--dump-all" }).inputFile.empty());
        }
    };
}
