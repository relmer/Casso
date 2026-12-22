#include "Pch.h"

#include "DisasmCommand.h"
#include "CommandLine.h"
#include "Core/TextEncoding.h"
#include "DisasmCommandRunner.h"
#include "Seams/Win32DiskFileIo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DisasmCommand::Run
//
//  The output file is written only when the command succeeded, so a failed
//  command does not replace an existing file.
//
////////////////////////////////////////////////////////////////////////////////

int DisasmCommand::Run (const CommandLineOptions & options)
{
    const CommandLineOptions::DisasmOptions  & disasm   = options.disasm;
    HRESULT                                    hr       = S_OK;
    Win32DiskFileIo                            hostIo;
    DisasmCommandResult                        result;
    std::vector<Byte>                          input;
    std::ifstream                              trace;
    bool                                       hasTrace = !disasm.traceFile.empty();



    hr = hostIo.ReadAllBytes (disasm.inputFile, input);

    if (hasTrace)
    {
        trace.open (disasm.traceFile);
    }

    if (FAILED (hr))
    {
        result.diagnostics = "Error: cannot read " + disasm.inputFile + "\n";
        result.exitStatus  = DisasmCommandResult::kNoOutput;
    }
    else if (hasTrace && !trace.is_open())
    {
        result.diagnostics = "Error: cannot read " + disasm.traceFile + "\n";
        result.exitStatus  = DisasmCommandResult::kNoOutput;
    }
    else
    {
        result = DisasmCommandRunner::Run (disasm, input, hasTrace ? &trace : nullptr, options.flagPrefix);
    }

    if (result.exitStatus == DisasmCommandResult::kDone && !disasm.outputFile.empty())
    {
        hr = hostIo.WriteAllBytes (disasm.outputFile, std::vector<Byte> (result.source.begin(), result.source.end()));

        if (FAILED (hr))
        {
            result.diagnostics = "Error: cannot write " + disasm.outputFile + "\n";
            result.exitStatus  = DisasmCommandResult::kNoOutput;
        }
    }
    else if (result.exitStatus == DisasmCommandResult::kDone)
    {
        std::cout << result.source;
        CommandLine::FlushOutput();
    }

    std::cerr << TextEncoding::NarrowToConsole (result.diagnostics);
    std::cerr.flush();

    return result.exitStatus;
}
