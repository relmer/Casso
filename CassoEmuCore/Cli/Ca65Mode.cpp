#include "Pch.h"

#include "Ca65Mode.h"
#include "CommandLineParser.h"
#include "Cpu65C02Table.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Mode::CreateInstructionSetProvider
//
//  Both sets, because .setcpu in the source selects between them.
//
////////////////////////////////////////////////////////////////////////////////

InstructionSetProvider Ca65Mode::CreateInstructionSetProvider (const CommandLineOptions & options, const Cpu & cpu) const
{
    (void) options;

    return InstructionSetProvider (cpu.GetInstructionSet(), GetCpu65C02InstructionSet());
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Mode::ResolveOutputName
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65Mode::ResolveOutputName (const CommandLineOptions & options, const AssemblyResult & result) const
{
    (void) result;

    return !options.outputFile.empty() ? options.outputFile
                                       : CommandLineParser::StripExtension (options.inputFile) + ".bin";
}
