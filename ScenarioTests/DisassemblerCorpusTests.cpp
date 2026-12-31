#include "Pch.h"

#include "EhmTestHelper.h"
#include "MockFileReader.h"
#include "Cli/Cl65Mode.h"
#include "Cli/DisasmCommandRunner.h"
#include "Cli/SourceAssembler.h"
#include "CommandLineParser.h"
#include "Core/TextEncoding.h"
#include "Cpu.h"
#include "Core/Cpu65C02Table.h"
#include "InstructionSetProvider.h"
#include "Assembler.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
namespace fs = std::filesystem;





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblerCorpusTests
//
//  Every .a65 file in the repository assembled, disassembled with the `disasm`
//  subcommand's runner to each assembler's source, and assembled again. The two
//  sets of bytes must be the same.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DisassemblerCorpusTests)
{
public:

    static constexpr const char  * kFolders[] = { "Apple2", "CassoEmuCore", "UnitTest", "specs" };



    static fs::path GetRepoRoot()
    {
        return fs::path (__FILE__).parent_path().parent_path();
    }



    static std::vector<fs::path> FindSources (const fs::path & folder)
    {
        std::vector<fs::path>  sources;



        for (const fs::directory_entry & entry : fs::recursive_directory_iterator (folder))
        {
            if (entry.is_regular_file() && entry.path().extension() == ".a65")
            {
                sources.push_back (entry.path());
            }
        }

        return sources;
    }



    static AssemblyResult AssembleFile (const fs::path & path, bool isCmos)
    {
        Cpu                      cpu;
        AssemblerOptions         options;
        DefaultFileReader        reader;
        SourceAssembler::Result  assembled;



        options.dialectSelection = DialectSelection::Stated;
        options.warningMode      = WarningMode::NoWarn;

        options.fileReader       = &reader;
        options.baseDir          = path.parent_path().string();

        assembled = SourceAssembler::Assemble (path.string(), InstructionSetProvider (isCmos ? GetCpu65C02InstructionSet() : cpu.GetInstructionSet()), options);
        SourceAssembler::ReportDiagnostics (assembled);

        return assembled.result;
    }



    //  A ca65 source built with the command in its second line.
    static AssemblyResult BuildCa65 (const std::string & source)
    {
        constexpr std::string_view  kCommand = "; Assemble with: ";
        constexpr std::string_view  kSource  = "<source>";
        HRESULT                     hr       = S_OK;
        AssemblyResult              result;
        std::string                 command  = source.substr (source.find (kCommand) + kCommand.size());
        std::istringstream          text;
        std::string                 word;
        std::vector<std::string>    words;
        std::vector<char *>         argv;
        CommandLineOptions          options;
        MockFileReader              reader;
        std::string                 messages;
        Ld65LinkOutput              output;
        int                         exitCode = 0;



        command.resize (command.find ('\n'));
        std::erase (command, '"');
        command.replace (command.find (kSource), kSource.size(), "prog.s");
        text.str (command);

        while (text >> word)
        {
            words.push_back (word);
        }

        for (std::string & each : words)
        {
            argv.push_back (each.data());
        }

        options                = CommandLineParser::Parse ((int) argv.size(), argv.data(), [] (const std::string &) { return false; });
        reader.files["prog.s"] = source;

        {
            Ld65Mode::FileHost  host (options);

            host.environment = {};
            hr               = Cl65Mode::Build (options, host, &reader, exitCode, messages, output);
            result.success   = SUCCEEDED (hr) && !output.files.empty();
        }

        Assert::IsTrue (result.success, TextEncoding::NarrowToWide (command + "\n" + messages).c_str());

        result.bytes        = output.files[0].bytes;
        result.startAddress = (Word) output.files[0].address;

        return result;
    }



    //  The source is assembled here and not only by the runner, so the test
    //  doesn't depend on the comparison in the runner.
    static void AssertRoundTrip (const fs::path & path, DialectId dialect)
    {
        Cpu                                cpu;
        bool                               isCmos      = false;
        AssemblyResult                     first       = AssembleFile (path, false);
        AssemblyResult                     second;
        AssemblerOptions                   assembly;
        CommandLineOptions::DisasmOptions  options;
        DisasmCommandResult                disassembly;
        std::wstring                       name        = path.wstring();



        if (!first.success)
        {
            isCmos = true;
            first  = AssembleFile (path, true);
        }

        Assert::IsTrue (first.success,        (name + L" does not assemble").c_str());
        Assert::IsFalse (first.bytes.empty(), (name + L" assembles to nothing").c_str());

        options.inputFile = path.filename().string();
        options.hasOrigin = true;
        options.origin    = first.startAddress;
        options.isCmos    = isCmos;
        options.dialect   = dialect;
        disassembly       = DisasmCommandRunner::Run (options, first.bytes, nullptr, '-');

        Assert::AreEqual (DisasmCommandResult::kDone, disassembly.exitStatus, (name + L"\n" + TextEncoding::NarrowToWide (disassembly.diagnostics)).c_str());

        //  as65 has its processor from the command line, and Merlin from XC.
        assembly.dialect          = dialect;
        assembly.dialectSelection = DialectSelection::Stated;
        second                    = (dialect == DialectId::Ca65) ? BuildCa65 (disassembly.source) :
                                    Assembler ((isCmos && dialect == DialectId::As65) ? GetCpu65C02InstructionSet() : cpu.GetInstructionSet(),
                                               GetCpu65C02InstructionSet(), assembly).Assemble (disassembly.source);

        Assert::IsTrue   (second.success, name.c_str());
        Assert::AreEqual (first.startAddress, second.startAddress, name.c_str());
        Assert::IsTrue   (first.bytes == second.bytes, (name + L" has different bytes after the round trip").c_str());

        Logger::WriteMessage ((path.string() + ": " + disassembly.diagnostics).c_str());
    }



    TEST_METHOD (EverySourceInTheRepository_RoundTrips)
    {
        for (const char * folder : kFolders)
        {
            std::vector<fs::path>  sources = FindSources (GetRepoRoot() / folder);

            Assert::IsFalse (sources.empty(), TextEncoding::NarrowToWide (std::string ("no .a65 files in ") + folder).c_str());

            for (const fs::path & source : sources)
            {
                AssertRoundTrip (source, DialectId::As65);
                AssertRoundTrip (source, DialectId::Merlin);
                AssertRoundTrip (source, DialectId::Ca65);
            }
        }
    }



    //  LDX #2, a table of two addresses, and a routine at each. The program
    //  runs on a Cpu with its trace on, and the trace file adds the routine
    //  that ran and not the other one.
    TEST_METHOD (TraceFileFromTheCpu_AddsTheRoutineThatRan)
    {
        constexpr Word                     kOrigin     = 0x6000;
        constexpr int                      kSteps      = 6;
        const std::vector<Byte>            program     = { 0xA2, 0x02, 0xBD, 0x0C, 0x60, 0x48, 0xBD, 0x0B, 0x60, 0x48, 0x60,
                                                           0x0F, 0x60, 0x12, 0x60, 0xEA,
                                                           0xA9, 0x01, 0x60, 0xA9, 0x02, 0x60 };
        Cpu                                cpu;
        CommandLineOptions::DisasmOptions  options;
        DisasmCommandResult                result;
        fs::path                           path        = fs::temp_directory_path() / "casso-disasm-trace-test.txt";
        std::ifstream                      trace;



        cpu.Reset();

        for (size_t i = 0; i < program.size(); i++)
        {
            cpu.PokeByte ((Word) (kOrigin + i), program[i]);
        }

        cpu.GetTrace().Enable (kSteps + 1);
        cpu.SetPC (kOrigin);

        for (int step = 0; step <= kSteps; step++)
        {
            cpu.StepOne();
        }

        AssertSucceeded (cpu.GetTrace().DumpToFile (path.wstring(), "", nullptr));

        options.inputFile = "prog.bin";
        options.traceFile = "trace.txt";
        options.hasOrigin = true;
        options.origin    = kOrigin;

        trace.open (path);
        result = DisasmCommandRunner::Run (options, program, &trace, '-');
        trace.close();
        fs::remove (path);

        Logger::WriteMessage (result.source.c_str());

        Assert::AreEqual (DisasmCommandResult::kDone, result.exitStatus, TextEncoding::NarrowToWide (result.diagnostics).c_str());
        Assert::IsTrue   (result.source.find ("LDA   #$02") != std::string::npos, L"The routine that ran is code");
        Assert::IsTrue   (result.source.find ("LDA   #$01") == std::string::npos, L"and the other one is not");
        Assert::IsTrue   (result.diagnostics.find ("which went to $6013 in the trace") != std::string::npos, TextEncoding::NarrowToWide (result.diagnostics).c_str());
    }
};
