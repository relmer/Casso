#include "Pch.h"

#include "Cl65Mode.h"
#include "As65ExitStatus.h"
#include "Ca65Mode.h"
#include "CommandLineParser.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cl65Mode::Run
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Cl65Mode::Run (const CommandLineOptions & options, int & exitCode)
{
    HRESULT             hr       = S_OK;
    Ld65Mode::FileHost  host     (options);
    std::string         messages;



    hr = Run (options, host, nullptr, exitCode, messages);

    std::cerr << messages;

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cl65Mode::Run
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Cl65Mode::Run (const CommandLineOptions & options, Ld65Mode::Host & host, FileReader * sourceReader, int & exitCode, std::string & messages)
{
    HRESULT             hr             = S_OK;
    int                 assemblyStatus = As65ExitStatus::kClean;
    int                 linkStatus     = As65ExitStatus::kClean;
    CommandLineOptions  linkOptions    = options;



    hr = Assemble (options, host, sourceReader, assemblyStatus);
    CHRF (hr, exitCode = assemblyStatus);

    if (!options.cl65.isObjectOnly)
    {
        if (options.outputFile.empty())
        {
            linkOptions.outputFile = GetDefaultOutput (options.inputFile);
        }

        hr = Ld65Mode::Run (linkOptions, host, linkStatus, messages);
    }

    exitCode = GetCombinedStatus (assemblyStatus, linkStatus);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cl65Mode::Build
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Cl65Mode::Build (
    const CommandLineOptions & options,
    Ld65Mode::Host           & host,
    FileReader               * sourceReader,
    int                      & exitCode,
    std::string              & messages,
    Ld65LinkOutput           & output)
{
    HRESULT  hr             = S_OK;
    int      assemblyStatus = As65ExitStatus::kClean;
    int      linkStatus     = As65ExitStatus::kClean;



    hr = Assemble (options, host, sourceReader, assemblyStatus);
    CHRF (hr, exitCode = assemblyStatus);

    hr       = Ld65Mode::Build (options, host, linkStatus, messages, output);
    exitCode = GetCombinedStatus (assemblyStatus, linkStatus);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cl65Mode::Assemble
//
//  Every source is assembled, so the errors of all of them are reported.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Cl65Mode::Assemble (const CommandLineOptions & options, Ld65Mode::Host & host, FileReader * sourceReader, int & exitCode)
{
    HRESULT             hr            = S_OK;
    HRESULT             hrSource      = S_OK;
    int                 status        = As65ExitStatus::kClean;
    CommandLineOptions  sourceOptions = options;



    exitCode                   = As65ExitStatus::kClean;
    sourceOptions.outputFormat = CommandLineOptions::OutputFormat::Raw;
    sourceOptions.verbose      = options.verbose && options.cl65.isObjectOnly;
    sourceOptions.imagePath.clear();
    sourceOptions.onDiskName.clear();

    if (!options.cl65.isObjectOnly)
    {
        sourceOptions.outputFile.clear();
    }

    for (const CommandLineOptions::Ld65Input & input : options.ld65.inputs)
    {
        ModuleSink  sink (*host.artifacts);

        if (input.kind != CommandLineOptions::Ld65Input::Kind::Source)
        {
            continue;
        }

        sourceOptions.inputFile = input.path;

        hrSource = Ca65Mode().Run (sourceOptions, status, sourceReader, options.cl65.isObjectOnly ? host.artifacts : &sink);

        if (SUCCEEDED (hrSource))
        {
            host.modules[input.path] = sink.GetModule();
        }

        if (SUCCEEDED (hr) && (FAILED (hrSource) || status != As65ExitStatus::kClean))
        {
            hr       = hrSource;
            exitCode = status;
        }
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cl65Mode::GetDefaultOutput
//
//  The first file without its extension, as cl65 has it. Empty for a file with
//  no extension, so that the linker's default is used.
//
////////////////////////////////////////////////////////////////////////////////

std::string Cl65Mode::GetDefaultOutput (const std::string & firstInput)
{
    std::string  output = CommandLineParser::StripExtension (firstInput);



    return output == firstInput ? std::string() : output;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cl65Mode::GetCombinedStatus
//
//  Both steps ran, so the assembly has warnings at most.
//
////////////////////////////////////////////////////////////////////////////////

int Cl65Mode::GetCombinedStatus (int assemblyStatus, int linkStatus)
{
    return linkStatus != As65ExitStatus::kClean ? linkStatus : assemblyStatus;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cl65Mode::ModuleSink::WriteBinary
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Cl65Mode::ModuleSink::WriteBinary (const AssemblyResult & result, const CommandLineOptions & options)
{
    (void) options;

    m_module.bytes          = result.bytes;
    m_module.segmentOrigins = result.segmentOrigins;

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cl65Mode::ModuleSink::WriteListing
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Cl65Mode::ModuleSink::WriteListing (
    const AssemblyResult                 & result,
    const CommandLineOptions             & options,
    const std::vector<DialectReportLine> & reports)
{
    return m_listings.WriteListing (result, options, reports);
}
