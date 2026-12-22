#pragma once

#include "DialectProfile.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Dialect
//
//  ca65, the assembler of the cc65 tools, for one source file with no linker.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65Dialect : public DialectProfile
{
public:
    DialectId           GetId() const override { return DialectId::Ca65; }
    const char        * GetName() const override { return "ca65"; }

    CpuSelectionSource  GetCpuSelectionSource() const override { return CpuSelectionSource::InSource; }
    const char        * GetCpuDirectiveName() const override { return ".setcpu"; }
    Word                GetDefaultOrigin() const override;

    //  The fields of one line, for a caller that displays source. The assembly
    //  itself reads tokens, because a ca65 macro can replace any part of a line.
    ParsedLine          ParseLine     (const std::string & line, int lineNumber) const override;

    std::optional<AssemblyResult>  TryAssemble (const std::string            & source,
                                                const InstructionSetProvider & instructionSets,
                                                const AssemblerOptions       & options) const override;
};
