#include "Pch.h"

#include "DisasmCommandRunner.h"
#include "Ca65Processor.h"
#include "CommandLineParser.h"
#include "Cpu.h"
#include "Cpu65C02Table.h"
#include "DialectProfile.h"
#include "DialectRegistry.h"
#include "FileTypes/ExecutionTrace.h"
#include "FileTypes/SourceDisassembler.h"
#include "InstructionSetProvider.h"
#include "OpcodeTable.h"
#include "Parser.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DisasmCommandRunner::Run
//
////////////////////////////////////////////////////////////////////////////////

DisasmCommandResult DisasmCommandRunner::Run (
    const CommandLineOptions::DisasmOptions & options,
    std::span<const Byte>                     input,
    std::istream                            * trace,
    char                                      flagPrefix)
{
    HRESULT                   hr       = S_OK;
    Cpu                       cpu;
    const Microcode         * table    = options.isCmos ? GetCpu65C02InstructionSet() : cpu.GetInstructionSet();
    std::optional<Word>       header   = options.hasOrigin ? std::nullopt : ReadHeaderAddress (input);
    std::string               problem  = CheckLabels (options, table);
    ExecutionTrace            executed;
    SourceDisassemblyRequest  request;
    SourceDisassembly         disassembly;
    DisasmCommandResult       result;



    if (!problem.empty())
    {
        return Fail (problem);
    }

    if (!options.hasOrigin && !header.has_value())
    {
        return Fail ("Error: load address missing\n"
                     "       " + options.inputFile + " has no DOS 3.3 header with its address. Pass the address with "
                     + CommandLineParser::FormatLongOption ("--org", flagPrefix) + ".\n");
    }

    request.bytes  = header.has_value() ? input.subspan (kHeaderSize) : input;
    request.origin = header.value_or (options.origin);

    if (request.bytes.empty())
    {
        return Fail ("Error: " + options.inputFile + " is empty\n");
    }

    if (request.origin + request.bytes.size() > kMemorySize)
    {
        return Fail (std::format ("Error: program too large\n       {} bytes at ${:04X} go past the end of memory at $FFFF.\n",
                                  request.bytes.size(), request.origin));
    }

    if (trace != nullptr)
    {
        hr = executed.Read (*trace);

        if (FAILED (hr))
        {
            return Fail ("Error: no instructions in " + options.traceFile + "\n"
                         "       The trace is a file written by Casso's " + CommandLineParser::FormatLongOption ("--trace", flagPrefix) + " option.\n");
        }

        request.trace = &executed;
    }

    request.instructionSet = table;
    request.isCmos         = options.isCmos;
    request.dialect        = options.dialect;
    request.entryPoints    = options.entryPoints;
    request.dataRanges     = options.dataRanges;
    request.labels         = options.labels;
    request.title          = fs::path (options.inputFile).filename().string();
    disassembly            = SourceDisassembler::Disassemble (request);

    //  A bug in the disassembler. The source is not written, since its bytes
    //  aren't the program's.
    if (!disassembly.matches)
    {
        return Fail ("Error: the source does not assemble to the same bytes (" + disassembly.problem + ")\n");
    }

    result.source      = std::move (disassembly.source);
    result.diagnostics = BuildReport (options, disassembly, request.bytes.size());

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisasmCommandRunner::ReadHeaderAddress
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> DisasmCommandRunner::ReadHeaderAddress (std::span<const Byte> input)
{
    size_t  length = 0;



    if (input.size() <= kHeaderSize)
    {
        return std::nullopt;
    }

    length = (size_t) (input[2] | (input[3] << 8));

    return (length == input.size() - kHeaderSize) ? std::optional<Word> ((Word) (input[0] | (input[1] << 8))) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisasmCommandRunner::CheckLabels
//
//  An instruction can't be a label. ca65 has it in either case, and has the
//  undocumented ones when the program does.
//
////////////////////////////////////////////////////////////////////////////////

std::string DisasmCommandRunner::CheckLabels (const CommandLineOptions::DisasmOptions & options, const Microcode * instructionSet)
{
    const char              * extraCharacters = DialectRegistry::Get (options.dialect).GetExtraSymbolCharacters();
    InstructionSetProvider    instructionSets (instructionSet);
    Ca65Processor             processor       (instructionSets);
    bool                      isCa65          = options.dialect == DialectId::Ca65;



    processor.Select (options.isCmos ? Ca65Processor::Model::Cmos65C02 : Ca65Processor::Model::Nmos6502X);

    for (const auto & [address, label] : options.labels)
    {
        std::string  reason;
        HRESULT      hr     = Parser::ValidateLabel (label, instructionSets.GetBase(), reason, extraCharacters);

        if (SUCCEEDED (hr) && isCa65 && processor.IsInstruction (label))
        {
            hr     = E_INVALIDARG;
            reason = "Label name conflicts with mnemonic: " + label;
        }

        if (FAILED (hr))
        {
            return "Error: illegal label\n       " + reason + "\n";
        }
    }

    return "";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisasmCommandRunner::BuildReport
//
//  The size of the code and the data, what the trace added, and each jump the
//  walk couldn't follow.
//
////////////////////////////////////////////////////////////////////////////////

std::string DisasmCommandRunner::BuildReport (const CommandLineOptions::DisasmOptions & options, const SourceDisassembly & disassembly, size_t size)
{
    std::string  text = std::format ("{}: {} bytes of code, {} of data\n", options.inputFile, disassembly.codeBytes, size - disassembly.codeBytes);



    if (!options.traceFile.empty())
    {
        text += std::format ("{}: {} instructions in the program ran\n", options.traceFile, disassembly.tracedInProgram);

        if (disassembly.tracedDifferent > 0)
        {
            text += std::format ("  {} addresses ran with other bytes in memory and were not used\n", disassembly.tracedDifferent);
        }
    }

    if (!disassembly.unfollowed.empty())
    {
        text += "Jumps not followed:\n";
    }

    for (const std::string & jump : disassembly.unfollowed)
    {
        text += "  " + jump + "\n";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisasmCommandRunner::Fail
//
////////////////////////////////////////////////////////////////////////////////

DisasmCommandResult DisasmCommandRunner::Fail (const std::string & message)
{
    DisasmCommandResult  result;



    result.exitStatus  = DisasmCommandResult::kNoOutput;
    result.diagnostics = message;

    return result;
}
