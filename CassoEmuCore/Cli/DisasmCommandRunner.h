#pragma once

#include "Pch.h"

#include "CommandLineOptions.h"


class Microcode;
struct SourceDisassembly;





////////////////////////////////////////////////////////////////////////////////
//
//  DisasmCommandResult
//
//  What the `disasm` subcommand produced. The source is empty unless the exit
//  status is kDone.
//
////////////////////////////////////////////////////////////////////////////////

struct DisasmCommandResult
{
    static constexpr int  kDone     = 0;
    static constexpr int  kNoOutput = 2;

    int          exitStatus = kDone;
    std::string  source;
    std::string  diagnostics;                   // text for the error stream
};





////////////////////////////////////////////////////////////////////////////////
//
//  DisasmCommandRunner
//
//  The `disasm` subcommand on the bytes of its input file and the text of its
//  trace. No file is opened here, so a test can run the whole command.
//
//  --org is optional for a file with a DOS 3.3 binary header: a load address
//  and a length that is exactly the rest of the file. With --org the whole
//  file is the program, header included.
//
////////////////////////////////////////////////////////////////////////////////

class DisasmCommandRunner
{
public:
    static DisasmCommandResult  Run (const CommandLineOptions::DisasmOptions & options,
                                     std::span<const Byte>                     input,
                                     std::istream                            * trace,
                                     char                                      flagPrefix);

private:
    //  The DOS 3.3 header's load address, or none when the file has no header.
    static std::optional<Word>  ReadHeaderAddress (std::span<const Byte> input);

    //  Why a label can't be used, or an empty string.
    static std::string          CheckLabels       (const CommandLineOptions::DisasmOptions & options, const Microcode * instructionSet);
    static std::string          BuildReport       (const CommandLineOptions::DisasmOptions & options, const SourceDisassembly & disassembly, size_t size);
    static DisasmCommandResult  Fail              (const std::string & message);

    static constexpr size_t  kHeaderSize = 4;
    static constexpr size_t  kMemorySize = 0x10000;
};
