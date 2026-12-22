#include "Pch.h"

#include "Ld65Mode.h"
#include "ArtifactWriter.h"
#include "As65ExitStatus.h"
#include "Assembler.h"
#include "Cc65EnvironmentReader.h"
#include "CommandLineParser.h"
#include "HostFile.h"
#include "ImageArtifactSink.h"
#include "Cc65/Cc65ObjectReader.h"
#include "Cc65/Configs/Ld65BuiltInConfigs.h"
#include "Cc65/Ld65ConfigParser.h"
#include "Cc65/Ld65Report.h"
#include "Seams/Win32DiskFileIo.h"
#include "Seams/Win32IntentChannel.h"



static constexpr const char *  s_kpszDefaultOutput = "a.out";





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::Run
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ld65Mode::Run (const CommandLineOptions & options, int & exitCode)
{
    HRESULT             hr            = S_OK;
    Host                host;
    std::string         messages;
    FileArtifactSink    fileSink;
    Win32DiskFileIo     diskFileIo;
    Win32IntentChannel  intentChannel;
    ImageArtifactSink   imageSink (diskFileIo);



    imageSink.SetIntentChannel (&intentChannel);

    host.environment = Cc65EnvironmentReader::Read();
    host.fileExists  = HostFile::Exists;
    host.readFile    = [] (const std::string & path, std::string & contents)
    {
        HRESULT  hrRead = HostFile::ReadAll (path, contents);

        return SUCCEEDED (hrRead);
    };
    host.artifacts   = options.imagePath.empty() ? static_cast<ArtifactSink *> (&fileSink) : static_cast<ArtifactSink *> (&imageSink);

    hr = Run (options, host, exitCode, messages);

    std::cerr << messages;

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::Run
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ld65Mode::Run (const CommandLineOptions & options, const Host & host, int & exitCode, std::string & messages)
{
    Ld65Mode  mode (options, host, messages);



    return mode.Link (exitCode);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::Ld65Mode
//
////////////////////////////////////////////////////////////////////////////////

Ld65Mode::Ld65Mode (const CommandLineOptions & options, const Host & host, std::string & messages) :
    m_options    (options),
    m_host       (host),
    m_messages   (messages),
    m_paths      (host.environment),
    m_outputFile (options.outputFile.empty() ? s_kpszDefaultOutput : options.outputFile)
{
    for (const std::string & folder : options.ld65.configFolders)
    {
        m_paths.AddFolder (Cc65SearchPaths::Kind::Config, folder);
    }

    for (const std::string & folder : options.ld65.objectFolders)
    {
        m_paths.AddFolder (Cc65SearchPaths::Kind::Object, folder);
    }

    for (const auto & [name, value] : options.ld65.definitions)
    {
        m_input.definitions.push_back ({ name, value });
    }

    for (const auto & [name, addressSize] : options.ld65.forcedImports)
    {
        m_input.forcedImports.push_back ({ name, addressSize });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::Link
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ld65Mode::Link (int & exitCode)
{
    HRESULT                      hr       = S_OK;
    bool                         isParsed = false;
    bool                         isLinked = false;
    std::string                  text;
    Ld65ConfigParser::Settings   settings;
    Ld65Config                   config;
    Ld65Report                   report;
    std::vector<Ld65OutputFile>  files;



    exitCode = As65ExitStatus::kNoOutput;

    hr = ReadConfig (text, settings.title);
    CHR (hr);

    hr = ReadObjects (exitCode);
    CHR (hr);

    exitCode                 = As65ExitStatus::kAssemblyErrors;
    settings.outputFile      = m_outputFile;
    settings.hasStartAddress = m_options.ld65.hasStartAddress;
    settings.startAddress    = m_options.ld65.startAddress;

    for (const Ld65SymbolValue & definition : m_input.definitions)
    {
        settings.constants.emplace (definition.name, definition.value);
    }

    isParsed    = Ld65ConfigParser::TryParse (text, settings, config, report);
    isLinked    = isParsed && Ld65Linker::TryLink (m_input, config, files, report);
    m_messages += report.GetText();

    CBREx (isLinked, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    exitCode = As65ExitStatus::kNoOutput;

    hr = CheckOutputs (files);
    CHR (hr);

    hr = WriteOutputs (files);
    CHR (hr);

    if (m_options.verbose)
    {
        DescribeOutputs (files);
    }

    exitCode = report.HasWarnings() ? As65ExitStatus::kWarned : As65ExitStatus::kClean;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::ReadConfig
//
//  A file in the search folders is used before the built-in configuration of
//  the same title.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ld65Mode::ReadConfig (std::string & text, std::string & title)
{
    HRESULT              hr       = S_OK;
    std::string          file     = m_options.ld65.configFile.empty() ? m_options.ld65.target + ".cfg" : m_options.ld65.configFile;
    std::string          path     = m_paths.Find (Cc65SearchPaths::Kind::Config, file, m_host.fileExists);
    const std::string  * builtIn  = Ld65BuiltInConfigs::Find (file);
    bool                 isRead   = false;



    title = std::filesystem::path (file).filename().string();

    if (!path.empty())
    {
        isRead = m_host.readFile (path, text);
        m_inputPaths.push_back (path);

        if (!isRead)
        {
            AddError (std::format ("The linker configuration \"{}\" can't be read", path));
        }
    }
    else if (builtIn != nullptr)
    {
        text   = *builtIn;
        isRead = true;
    }
    else
    {
        AddError (std::format ("The linker configuration \"{}\" is not found", file), m_paths.DescribeSearch (Cc65SearchPaths::Kind::Config));
    }

    CBREx (isRead, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::ReadObjects
//
//  Every file is read, so each one with a problem is reported.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ld65Mode::ReadObjects (int & exitCode)
{
    HRESULT  hr     = S_OK;
    HRESULT  hrRead = S_OK;



    for (const std::string & file : m_options.ld65.inputs)
    {
        std::string  path = m_paths.Find (Cc65SearchPaths::Kind::Object, file, m_host.fileExists);

        if (path.empty())
        {
            AddError (std::format ("The object file \"{}\" is not found", file), m_paths.DescribeSearch (Cc65SearchPaths::Kind::Object));
            hrRead = HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
        }
        else
        {
            hrRead = ReadObject (path, exitCode);
        }

        hr = FAILED (hr) ? hr : hrRead;
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::ReadObject
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ld65Mode::ReadObject (const std::string & path, int & exitCode)
{
    HRESULT                hr       = S_OK;
    std::string            contents;
    std::string            problem;
    Cc65Object             object;
    bool                   isRead   = m_host.readFile (path, contents);
    std::span<const Byte>  bytes;
    uint32_t               magic    = 0;



    if (!isRead)
    {
        AddError (std::format ("The object file \"{}\" can't be read", path));
    }

    CBREx (isRead, HRESULT_FROM_WIN32 (ERROR_OPEN_FAILED));

    m_inputPaths.push_back (path);
    bytes = std::span<const Byte> (reinterpret_cast<const Byte *> (contents.data()), contents.size());

    if (contents.size() >= sizeof (magic))
    {
        memcpy (&magic, contents.data(), sizeof (magic));
    }

    if (magic == Cc65Format::kLibraryMagic)
    {
        AddError (std::format ("\"{}\" is a library", path), { "Casso does not link libraries." });
        isRead = false;
    }
    else
    {
        isRead = Cc65ObjectReader::TryRead (bytes, object, problem);

        if (!isRead)
        {
            AddError (std::format ("\"{}\" can't be linked", path), { problem + "." });
        }
    }

    CBRFEx (isRead, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), exitCode = As65ExitStatus::kAssemblyErrors);

    object.title = std::filesystem::path (path).filename().string();
    m_input.objects.push_back (std::move (object));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::CheckOutputs
//
//  An output file can't replace an input file, and the formats with a 16-bit
//  address need the program below $10000.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ld65Mode::CheckOutputs (const std::vector<Ld65OutputFile> & files)
{
    constexpr uint64_t  kAddressSpace = 0x10000;
    HRESULT             hr            = S_OK;
    bool                isValid       = true;
    bool                isToDisk      = !m_options.imagePath.empty();
    bool                hasAddress    = isToDisk || m_options.outputFormat != CommandLineOptions::OutputFormat::Raw;



    for (const Ld65OutputFile & file : files)
    {
        for (const std::string & input : m_inputPaths)
        {
            if (!isToDisk && IsSameFile (file.path, input))
            {
                AddError (std::format ("The output file \"{}\" is an input file too", file.path), { std::format ("Use {}o to write to another file.", m_options.flagPrefix) });
                isValid = false;
            }
        }

        if (hasAddress && file.address + (uint64_t) file.bytes.size() > kAddressSpace)
        {
            AddError (std::format ("The program in \"{}\" ends after $FFFF", file.path), { "This output format has 16-bit addresses." });
            isValid = false;
        }
    }

    if (files.size() > 1 && !m_options.onDiskName.empty())
    {
        AddError (std::format ("The configuration writes {} files, and {} is for one file", files.size(), CommandLineParser::FormatLongOption ("--as", m_options.flagPrefix)));
        isValid = false;
    }

    CBREx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::WriteOutputs
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ld65Mode::WriteOutputs (const std::vector<Ld65OutputFile> & files)
{
    HRESULT             hr           = S_OK;
    AssemblyResult      result;
    CommandLineOptions  writeOptions = m_options;



    result.success          = true;
    writeOptions.outputFile = m_outputFile;

    for (const Ld65OutputFile & file : files)
    {
        SavePoint  output;

        output.bytes          = file.bytes;
        output.loadAddress    = (Word) file.address;
        output.hasLoadAddress = true;
        output.name           = file.path;

        result.savePoints.push_back (std::move (output));
    }

    if (files.size() == 1)
    {
        result.bytes            = files.front().bytes;
        result.startAddress     = (Word) files.front().address;
        result.endAddress       = (Word) (files.front().address + files.front().bytes.size());
        writeOptions.outputFile = files.front().path;
    }

    //  There can be no output file, when every memory area has an empty path.
    if (!files.empty())
    {
        hr = m_host.artifacts->WriteBinary (result, writeOptions);
        CHRF (hr, m_messages += m_host.artifacts->GetDiagnostics());
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::DescribeOutputs
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Mode::DescribeOutputs (const std::vector<Ld65OutputFile> & files)
{
    m_messages += "Link successful\n";

    for (const Ld65OutputFile & file : files)
    {
        m_messages += std::format ("  Output:  {}\n", file.path);
        m_messages += std::format ("  Bytes:   {}\n", file.bytes.size());
        m_messages += std::format ("  Start:   ${:04X}\n", file.address);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::AddError
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Mode::AddError (const std::string & text, const std::vector<std::string> & details)
{
    Ld65Report  report;



    report.AddError (text, details);
    m_messages += report.GetText();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::IsSameFile
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65Mode::IsSameFile (const std::string & left, const std::string & right)
{
    std::error_code  code;
    std::string      first  = std::filesystem::absolute (left, code).lexically_normal().string();
    std::string      second = std::filesystem::absolute (right, code).lexically_normal().string();



    return _stricmp (first.c_str(), second.c_str()) == 0;
}
