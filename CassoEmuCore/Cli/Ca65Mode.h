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
};
