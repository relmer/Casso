#pragma once

#include "AssemblerMode.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Mode
//
//  The `ca65` subcommand: assemble one ca65 source and write its binary.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65Mode : public AssemblerMode
{
public:
    InstructionSetProvider  CreateInstructionSetProvider (const CommandLineOptions & options, const Cpu & cpu) const override;

protected:
    void                    AddSearchFolders             (AssemblerOptions & asmOptions) const override;
    std::string             ResolveOutputName            (const CommandLineOptions & options, const AssemblyResult & result) const override;

    //  The files of --create-dep and --create-full-dep. They have the same text,
    //  because ca65's differ only for the C compiler's output.
    HRESULT                 WriteDependencies            (const CommandLineOptions & options, const AssemblyResult & result, ArtifactSink & sink) const override;
};
