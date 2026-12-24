#pragma once

#include "Ld65Mode.h"

class FileReader;





////////////////////////////////////////////////////////////////////////////////
//
//  Cl65Mode
//
//  The `cl65` subcommand: assemble ca65 sources and link them with object files
//  and libraries. The objects are in memory between the two steps. `run` builds
//  a ca65 source the same way.
//
////////////////////////////////////////////////////////////////////////////////

class Cl65Mode
{
public:
    static HRESULT  Run (const CommandLineOptions & options, int & exitCode);

    //  `sourceReader` reads the sources and the files they include. Null reads
    //  them from the disk.
    static HRESULT  Run (const CommandLineOptions & options, Ld65Mode::Host & host, FileReader * sourceReader, int & exitCode, std::string & messages);

    //  Assembles and links without writing the program.
    static HRESULT  Build (const CommandLineOptions & options, Ld65Mode::Host & host, FileReader * sourceReader, int & exitCode, std::string & messages, Ld65LinkOutput & output);

    //  The text for --list-targets or --print-target-path. False when there is no
    //  target folder, and `text` is then an error message.
    static bool     TryAnswer (CommandLineOptions::Cl65Options::Query query, const std::string & targetFolder, std::string & text);

private:
    //  The object file of one source, in memory. A listing goes to the sink of
    //  the host.
    class ModuleSink : public ArtifactSink
    {
    public:
        explicit ModuleSink (ArtifactSink & listings) : m_listings (listings) {}

        HRESULT  WriteBinary  (const AssemblyResult & result, const CommandLineOptions & options) override;
        HRESULT  WriteListing (const AssemblyResult & result, const CommandLineOptions & options, const std::vector<DialectReportLine> & reports) override;

        HRESULT  WriteText    (const std::string & path, const std::string & text) override { return m_listings.WriteText (path, text); }

        const std::string      &  GetDiagnostics () const override { return m_listings.GetDiagnostics(); }
        const Ld65Mode::Module &  GetModule      () const { return m_module; }

    private:
        ArtifactSink      & m_listings;
        Ld65Mode::Module    m_module;
    };

    static HRESULT      Answer            (CommandLineOptions::Cl65Options::Query query, int & exitCode);
    static HRESULT      Assemble          (const CommandLineOptions & options, Ld65Mode::Host & host, FileReader * sourceReader, int & exitCode);
    static std::string  GetDefaultOutput  (const std::string & firstInput);
    static int          GetCombinedStatus (int assemblyStatus, int linkStatus);
};
