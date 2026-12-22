#pragma once

#include "Pch.h"

#include "CommandLineOptions.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DisasmCommand
//
//  The console entry point of the `disasm` subcommand: read the input file and
//  the trace, call DisasmCommandRunner, and write the source to a file or to
//  standard output.
//
////////////////////////////////////////////////////////////////////////////////

class DisasmCommand
{
public:
    //  Returns the process exit status: 0 done, 2 nothing was written.
    static int  Run (const CommandLineOptions & options);
};
