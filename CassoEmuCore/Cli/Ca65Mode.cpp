#include "Pch.h"

#include "Ca65Mode.h"
#include "ArtifactWriter.h"
#include "Ca65DependencyFile.h"
#include "Cc65EnvironmentReader.h"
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
//  Ca65Mode::AddSearchFolders
//
//  The folders of CA65_INC and CC65_HOME, after those of -I.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Mode::AddSearchFolders (AssemblerOptions & asmOptions) const
{
    Cc65SearchPaths  paths (Cc65EnvironmentReader::Read());



    for (const std::string & folder : paths.GetFolders (Cc65SearchPaths::Kind::Include))
    {
        asmOptions.includeFolders.push_back (folder);
    }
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
                                       : CommandLineParser::StripExtension (options.inputFile) + ".o";
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Mode::WriteDependencies
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ca65Mode::WriteDependencies (const CommandLineOptions & options, const AssemblyResult & result, ArtifactSink & sink) const
{
    HRESULT  hr = S_OK;



    for (const std::string & path : { options.ca65.dependencyFile, options.ca65.fullDependencyFile })
    {
        if (!path.empty())
        {
            hr = sink.WriteText (path, Ca65DependencyFile::Compose (ResolveOutputName (options, result), result.sourceFiles));
            CHR (hr);
        }
    }

Error:
    return hr;
}
