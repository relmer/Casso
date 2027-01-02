#include "Pch.h"

#include "Cli/DisasmCommandRunner.h"
#include "CommandLineHelp.h"
#include "CommandLineParser.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DisasmCommandTests
//
//  The `disasm` subcommand: the parser on argument lists, and the runner on the
//  bytes of an input file.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DisasmCommandTests)
{
public:

    static CommandLineOptions Parse (std::vector<std::string> words)
    {
        std::vector<char *>  argv;



        words.insert (words.begin(), { "CassoCli", "disasm" });

        for (std::string & word : words)
        {
            argv.push_back (word.data());
        }

        return CommandLineParser::Parse ((int) argv.size(), argv.data(), [] (const std::string &) { return false; });
    }


    static void AssertNotParsed (std::vector<std::string> words, const std::string & fragment)
    {
        CommandLineOptions  options = Parse (words);



        Assert::IsTrue (options.parseVerdict == CommandLineOptions::ParseVerdict::Refused, TextEncoding::NarrowToWide (fragment).c_str());
        Assert::IsTrue (options.refusalMessage.find (fragment) != std::string::npos, TextEncoding::NarrowToWide (options.refusalMessage).c_str());
    }


    static DisasmCommandResult RunCommand (std::vector<std::string> words, const std::vector<Byte> & input, const std::string & traceText = "")
    {
        CommandLineOptions  options = Parse (words);
        std::istringstream  trace   { traceText };



        Assert::IsTrue (options.parseVerdict == CommandLineOptions::ParseVerdict::Clean, TextEncoding::NarrowToWide (options.refusalMessage).c_str());

        return DisasmCommandRunner::Run (options.disasm, input, options.disasm.traceFile.empty() ? nullptr : &trace, options.flagPrefix);
    }


    static void AssertHas (const std::string & text, const std::string & fragment)
    {
        Assert::IsTrue (text.find (fragment) != std::string::npos, TextEncoding::NarrowToWide ("missing: " + fragment + "\n" + text).c_str());
    }


    TEST_METHOD (Parse_ReadsEveryOption)
    {
        CommandLineOptions  options = Parse ({ "prog.bin", "--org", "$6000", "--out", "prog.a65", "-x", "--entry", "6040", "--entry", "$6050",
                                               "--data", "6100-$61FF", "--data", "6300", "--label", "COUT=$FDED", "--trace", "run.txt" });



        Assert::IsTrue   (options.subcommand == CommandLineOptions::Subcommand::Disasm);
        Assert::IsTrue   (options.parseVerdict == CommandLineOptions::ParseVerdict::Clean);
        Assert::AreEqual (std::string ("prog.bin"), options.disasm.inputFile);
        Assert::AreEqual (std::string ("prog.a65"), options.disasm.outputFile);
        Assert::AreEqual (std::string ("run.txt"),  options.disasm.traceFile);
        Assert::IsTrue   (options.disasm.hasOrigin);
        Assert::AreEqual ((Word) 0x6000, options.disasm.origin);
        Assert::IsTrue   (options.disasm.isCmos);
        Assert::IsTrue   (options.disasm.entryPoints == std::vector<Word> { 0x6040, 0x6050 });
        Assert::IsTrue   (options.disasm.dataRanges == std::vector<std::pair<Word, Word>> { { 0x6100, 0x61FF }, { 0x6300, 0x6300 } });
        Assert::AreEqual (std::string ("COUT"), options.disasm.labels.at (0xFDED));
    }


    TEST_METHOD (Parse_SelectsTheAssembler)
    {
        Assert::IsTrue (Parse ({ "prog.bin" }).disasm.dialect                         == DialectId::As65);
        Assert::IsTrue (Parse ({ "prog.bin", "--as65" }).disasm.dialect               == DialectId::As65);
        Assert::IsTrue (Parse ({ "prog.bin", "--merlin" }).disasm.dialect             == DialectId::Merlin);
        Assert::IsTrue (Parse ({ "prog.bin", "--ca65" }).disasm.dialect               == DialectId::Ca65);
        Assert::IsTrue (Parse ({ "/ca65", "prog.bin" }).disasm.dialect                == DialectId::Ca65);
        Assert::IsTrue (Parse ({ "/merlin", "prog.bin" }).disasm.dialect              == DialectId::Merlin);
        Assert::IsTrue (Parse ({ "prog.bin", "--merlin", "--as65" }).disasm.dialect   == DialectId::As65, L"The last one applies");
    }


    TEST_METHOD (Parse_ReadsSlashesAndAttachedValues)
    {
        CommandLineOptions  options = Parse ({ "/org", "0", "/x", "/label=PTR=6", "--entry=10", "prog.bin" });



        Assert::IsTrue   (options.parseVerdict == CommandLineOptions::ParseVerdict::Clean, TextEncoding::NarrowToWide (options.refusalMessage).c_str());
        Assert::AreEqual ('/', options.flagPrefix);
        Assert::IsTrue   (options.disasm.hasOrigin, L"$0000 is an address");
        Assert::AreEqual (std::string ("PTR"), options.disasm.labels.at (6));
        Assert::AreEqual ((Word) 0x10, options.disasm.entryPoints.at (0));
    }


    TEST_METHOD (Parse_ReportsEachMistake)
    {
        AssertNotParsed ({},                                                     "required parameter <binary> missing");
        AssertNotParsed ({ "a.bin", "b.bin" },                                   "unexpected argument 'b.bin'");
        AssertNotParsed ({ "a.bin", "--orgin", "6000" },                         "unknown option '--orgin'");
        AssertNotParsed ({ "a.bin", "--org" },                                   "illegal --org value");
        AssertNotParsed ({ "a.bin", "--org", "10000" },                          "illegal --org value");
        AssertNotParsed ({ "a.bin", "/entry", "here" },                          "illegal /entry value");
        AssertNotParsed ({ "a.bin", "--data", "61FF-6100" },                     "illegal --data value");
        AssertNotParsed ({ "a.bin", "--label", "COUT" },                         "illegal --label value");
        AssertNotParsed ({ "a.bin", "--label", "A1=1", "--label", "A1=2" },      "duplicate --label value");
        AssertNotParsed ({ "a.bin", "--label", "A1=1", "--label", "A2=1" },      "duplicate --label value");
        AssertNotParsed ({ "a.bin", "--out" },                                   "--out requires a file name");
        AssertNotParsed ({ "a.bin", "--trace" },                                 "--trace requires a file name");
    }


    TEST_METHOD (Run_WithNoHeaderAndNoOrigin_WritesNothing)
    {
        DisasmCommandResult  result = RunCommand ({ "prog.bin" }, { 0xA9, 0x01, 0x60 });



        Assert::AreEqual (DisasmCommandResult::kNoOutput, result.exitStatus);
        Assert::IsTrue   (result.source.empty());
        AssertHas (result.diagnostics, "load address missing");
        AssertHas (result.diagnostics, "--org");
    }


    TEST_METHOD (Run_ReadsTheAddressFromADos33Header)
    {
        DisasmCommandResult  result = RunCommand ({ "prog.bin" }, { 0x00, 0x08, 0x03, 0x00, 0xA9, 0x01, 0x60 });



        Assert::AreEqual (DisasmCommandResult::kDone, result.exitStatus);
        AssertHas (result.source, ".org  $0800");
        AssertHas (result.source, "LDA   #$01");
        AssertHas (result.diagnostics, "prog.bin: 3 bytes of code, 0 of data");
    }


    TEST_METHOD (Run_WithAnOrigin_DisassemblesTheWholeFile)
    {
        DisasmCommandResult  result = RunCommand ({ "prog.bin", "--org", "2000" }, { 0x00, 0x08, 0x03, 0x00, 0xA9, 0x01, 0x60 });



        AssertHas (result.source, ".org  $2000");
        AssertHas (result.diagnostics, "prog.bin: 1 bytes of code, 6 of data");
    }


    TEST_METHOD (Run_WritesTheFileNameWithoutItsFolder)
    {
        DisasmCommandResult  result = RunCommand ({ "games/prog.bin", "--org", "6000" }, { 0x60 });



        AssertHas (result.source, "; prog.bin, $6000-$6000\n");
    }


    TEST_METHOD (Run_WithMerlin_WritesMerlinSource)
    {
        DisasmCommandResult  result = RunCommand ({ "prog.bin", "--org", "6000", "--merlin", "-x", "--label", "DONE?=6002" }, { 0x80, 0x00, 0x60 });



        Assert::AreEqual (DisasmCommandResult::kDone, result.exitStatus, TextEncoding::NarrowToWide (result.diagnostics).c_str());
        AssertHas (result.source, "\n         XC\n");
        AssertHas (result.source, "\nDONE?    RTS\n");
    }


    TEST_METHOD (Run_WithCa65_WritesCa65Source)
    {
        DisasmCommandResult  result = RunCommand ({ "prog.bin", "--org", "6000", "--ca65", "--label", "START=6000" }, { 0xA7, 0x12, 0x4C, 0x00, 0x60 });



        Assert::AreEqual (DisasmCommandResult::kDone, result.exitStatus, TextEncoding::NarrowToWide (result.diagnostics).c_str());
        AssertHas (result.source, "\n        .setcpu \"6502X\"\n");
        AssertHas (result.source, "\nSTART:\n        LAX   $12\n        JMP   START\n");
    }


    //  ca65 has its instructions in either case, and more of them than as65.
    TEST_METHOD (Run_WithCa65_ReportsALabelThatIsAnInstruction)
    {
        AssertHas (RunCommand ({ "a.bin", "--org", "6000", "--ca65", "--label", "lda=6000" }, { 0x60 }).diagnostics,       "Label name conflicts with mnemonic: lda");
        AssertHas (RunCommand ({ "a.bin", "--org", "6000", "--ca65", "--label", "SLO=6000" }, { 0x60 }).diagnostics,       "Label name conflicts with mnemonic: SLO");
        AssertHas (RunCommand ({ "a.bin", "--org", "6000", "--ca65", "-x", "--label", "STZ=6000" }, { 0x60 }).diagnostics, "Label name conflicts with mnemonic: STZ");
        Assert::AreEqual (DisasmCommandResult::kDone, RunCommand ({ "a.bin", "--org", "6000", "--ca65", "-x", "--label", "SLO=6000" }, { 0x60 }).exitStatus);
    }


    TEST_METHOD (Run_ListsTheJumpsItCouldNotFollow)
    {
        DisasmCommandResult  result = RunCommand ({ "prog.bin", "--org", "6000" }, { 0x6C, 0x06, 0x00 });



        AssertHas (result.diagnostics, "Jumps not followed:\n  $6000  JMP ($0006)\n");
    }


    TEST_METHOD (Run_PassesTheHintsAndTheTrace)
    {
        const std::vector<Byte>  program = { 0x6C, 0x06, 0x00, 0xA9, 0x01, 0x60, 0xA9, 0x02, 0x60, 0xEA };
        DisasmCommandResult      result  = RunCommand ({ "prog.bin", "--org", "6000", "--entry", "6003", "--data", "6009", "--label", "SECOND=6006", "--trace", "run.txt" }, program,
                                                       "00000000  PC=$6006  op=$A9 OPS=$02 $60 (LDA)\n");



        Assert::AreEqual (DisasmCommandResult::kDone, result.exitStatus);
        AssertHas (result.source, "L6003:\n        LDA   #$01\n");
        AssertHas (result.source, "SECOND:\n        LDA   #$02\n");
        AssertHas (result.source, ".byte $EA\n");
        AssertHas (result.diagnostics, "run.txt: 1 instructions in the program ran\n");
    }


    TEST_METHOD (Run_ReportsWhatItCannotUse)
    {
        AssertHas (RunCommand ({ "a.bin", "--org", "FFFF" }, { 0xEA, 0x60 }).diagnostics,                      "program too large");
        AssertHas (RunCommand ({ "a.bin", "--org", "6000" }, {}).diagnostics,                                  "a.bin is empty");
        AssertHas (RunCommand ({ "a.bin", "--org", "6000", "--label", "LDA=6000" }, { 0x60 }).diagnostics,     "illegal label");
        AssertHas (RunCommand ({ "a.bin", "--org", "6000", "--label", "DONE?=6000" }, { 0x60 }).diagnostics,   "illegal label");
        AssertHas (RunCommand ({ "a.bin", "--org", "6000", "--trace", "t.txt" }, { 0x60 }, "text").diagnostics, "no instructions in t.txt");
    }


    TEST_METHOD (Help_ListsEveryOptionWithTheTypedPrefix)
    {
        std::string  dashes  = CommandLineHelp::BuildDisasmHelp ("banner\n", '-');
        std::string  slashes = CommandLineHelp::BuildDisasmHelp ("banner\n", '/');
        std::string  general = CommandLineHelp::BuildGeneralHelp ("banner\n", '-');



        for (const char * option : { "--org", "--out", "--as65", "--merlin", "--ca65", "-x", "--entry", "--data", "--label", "--trace" })
        {
            AssertHas (dashes, option);
        }

        AssertHas (slashes, "/entry");
        AssertHas (general, "CassoCli disasm --help");
        Assert::IsTrue (slashes.find ("--") == std::string::npos);
        Assert::IsTrue (Parse ({ "--help" }).disasm.isHelp);
        Assert::IsTrue (Parse ({ "?" }).disasm.isHelp);
    }
};
