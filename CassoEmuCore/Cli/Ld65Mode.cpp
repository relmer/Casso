#include "Pch.h"

#include "Ld65Mode.h"
#include "As65ExitStatus.h"
#include "Assembler.h"
#include "Cc65EnvironmentReader.h"
#include "CliOutput.h"
#include "CommandLineParser.h"
#include "HostFile.h"
#include "Cc65/Cc65ObjectReader.h"
#include "Cc65/Configs/Ld65BuiltInConfigs.h"
#include "Cc65/Ld65ConfigParser.h"
#include "Cc65/Ld65Linker.h"
#include "Cc65/Ld65Report.h"



static constexpr const char *  s_kpszDefaultOutput = "a.out";





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::Run
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ld65Mode::Run (const CommandLineOptions & options, int & exitCode)
{
    HRESULT      hr       = S_OK;
    FileHost     host     (options);
    std::string  messages;



    hr = Run (options, host, exitCode, messages);

    CliOutput::PrintMessage (messages);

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



    return mode.LinkAndWrite (exitCode);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::Build
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ld65Mode::Build (
    const CommandLineOptions & options,
    const Host               & host,
    int                      & exitCode,
    std::string              & messages,
    Ld65LinkOutput           & output)
{
    Ld65Mode  mode (options, host, messages);



    return mode.Link (exitCode, output);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::FileHost::FileHost
//
////////////////////////////////////////////////////////////////////////////////

Ld65Mode::FileHost::FileHost (const CommandLineOptions & options) :
    m_imageSink (m_diskFileIo)
{
    m_imageSink.SetIntentChannel (&m_intentChannel);

    environment = Cc65EnvironmentReader::Read();
    fileExists  = HostFile::Exists;
    readFile    = [] (const std::string & path, std::string & contents)
    {
        HRESULT  hrRead = HostFile::ReadAll (path, contents);

        return SUCCEEDED (hrRead);
    };
    writeText   = [] (const std::string & path, const std::string & text)
    {
        std::ofstream  file (path);

        file << text;
        file.close();

        return !file.fail();
    };
    artifacts   = options.imagePath.empty() ? static_cast<ArtifactSink *> (&m_fileSink) : static_cast<ArtifactSink *> (&m_imageSink);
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

    for (const std::string & folder : options.ld65.libraryFolders)
    {
        m_paths.AddFolder (Cc65SearchPaths::Kind::Library, folder);
    }

    for (const auto & [name, value] : options.ld65.definitions)
    {
        m_input.definitions.push_back ({ name, value });
    }

    for (const auto & [name, addressSize] : options.ld65.forcedImports)
    {
        m_input.forcedImports.push_back ({ name, addressSize });
    }

    m_input.hasMapFile           = !options.ld65.mapFile.empty();
    m_input.hasLabelFile         = !options.ld65.labelFile.empty();
    m_input.hasDebugFile         = !options.ld65.debugFile.empty();
    m_input.isVerboseMap         = options.ld65.isVerboseMap;
    m_input.allowsDuplicates     = options.ld65.allowsDuplicates;
    m_input.allowsLargeAlignment = options.ld65.allowsLargeAlignment;
    m_input.warnsAlignWaste      = options.ld65.warnsAlignWaste;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::Link
//
//  The output has the files and texts, and none of them is written, except for
//  the map of a program that is too large.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ld65Mode::Link (int & exitCode, Ld65LinkOutput & output)
{
    HRESULT                     hr       = S_OK;
    bool                        isParsed = false;
    bool                        isLinked = false;
    std::string                 text;
    Ld65ConfigParser::Settings  settings;
    Ld65Config                  config;
    Ld65Report                  report;



    exitCode = As65ExitStatus::kNoOutput;

    hr = ReadConfig (text, settings.title);
    CHR (hr);

    hr = ReadInputs (exitCode);
    CHR (hr);

    hr = CheckTextFiles();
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
    isLinked    = isParsed && Ld65Linker::TryLink (m_input, config, output, report);
    m_messages += report.GetText();

    if (!isLinked && !output.map.empty())
    {
        //  A program that is too large has a map, to help with its segments.
        WriteTextFile ("map", m_options.ld65.mapFile, output.map);
    }

    if (output.hasUndefinedSymbols && !m_hasTargetLibrary)
    {
        AddError (std::format ("The library \"{}\" is not found", m_options.ld65.targetLibrary), m_paths.DescribeSearch (Cc65SearchPaths::Kind::Library));
    }

    if (isLinked && m_options.ld65.warningsAsErrors && report.HasWarnings())
    {
        AddError ("Warnings are treated as errors");
        isLinked = false;
    }

    CBREx (isLinked, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    exitCode = report.HasWarnings() ? As65ExitStatus::kWarned : As65ExitStatus::kClean;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::LinkAndWrite
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ld65Mode::LinkAndWrite (int & exitCode)
{
    HRESULT         hr         = S_OK;
    int             linkStatus = As65ExitStatus::kClean;
    Ld65LinkOutput  output;



    hr = Link (linkStatus, output);
    CHRF (hr, exitCode = linkStatus);

    exitCode = As65ExitStatus::kNoOutput;

    hr = CheckOutputs (output.files);
    CHR (hr);

    hr = WriteOutputs (output.files);
    CHR (hr);

    hr = WriteTextFiles (output);
    CHR (hr);

    if (m_options.verbose)
    {
        DescribeOutputs (output.files);
    }

    exitCode = linkStatus;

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
        isRead             = m_host.readFile (path, text);
        m_input.configPath = path;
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
//  Ld65Mode::ReadInputs
//
//  Every file is read, so each one with a problem is reported.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ld65Mode::ReadInputs (int & exitCode)
{
    using Kind = CommandLineOptions::Ld65Input::Kind;

    HRESULT      hr         = S_OK;
    HRESULT      hrRead     = S_OK;
    bool         hasObjects = false;
    std::string  path;



    for (const CommandLineOptions::Ld65Input & input : m_options.ld65.inputs)
    {
        if (input.kind == Kind::StartGroup)
        {
            m_input.StartGroup();
        }
        else if (input.kind == Kind::EndGroup)
        {
            m_input.EndGroup();
        }
        else if (input.kind == Kind::Source)
        {
            hrRead = ReadModule (input.path);
            hr     = FAILED (hr) ? hr : hrRead;
        }
        else
        {
            hrRead = FindInput (input, path);
            hrRead = SUCCEEDED (hrRead) ? ReadInput (input, path, exitCode) : hrRead;
            hr     = FAILED (hr) ? hr : hrRead;
        }
    }

    CHR (hr);

    hasObjects = !m_input.objects.empty();

    if (!hasObjects)
    {
        AddError ("There is no object file to link", { "The modules of a library are linked only when an object file needs them." });
        exitCode = As65ExitStatus::kAssemblyErrors;
    }

    CBREx (hasObjects, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = ReadTargetLibrary (exitCode);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::ReadModule
//
//  The object file of a source that was assembled in this process. Its title
//  is the file that `cl65 -c` writes.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ld65Mode::ReadModule (const std::string & source)
{
    HRESULT                                        hr      = S_OK;
    std::map<std::string, Module>::const_iterator  found   = m_host.modules.find (source);
    bool                                           isRead  = found != m_host.modules.end();
    std::string                                    problem;
    Cc65Object                                     object;



    CBREx (isRead, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

    isRead = Cc65ObjectReader::TryRead (found->second.bytes, object, problem);
    CBRFEx (isRead, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), AddError (std::format ("\"{}\" can't be linked", source), { problem + "." }));

    for (Cc65Section & section : object.sections)
    {
        std::map<std::string, uint32_t>::const_iterator  origin = found->second.segmentOrigins.find (object.GetString (section.name));

        if (origin != found->second.segmentOrigins.end())
        {
            section.originAddress = origin->second;
        }
    }

    object.title = std::filesystem::path (source).stem().string() + ".o";

    m_input.AddObject (std::move (object));
    m_inputPaths.push_back (source);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::ReadTargetLibrary
//
//  The library that cl65 adds after the other files. A program that does not
//  use it links without it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ld65Mode::ReadTargetLibrary (int & exitCode)
{
    using Kind = CommandLineOptions::Ld65Input::Kind;

    HRESULT                        hr   = S_OK;
    CommandLineOptions::Ld65Input  library;
    std::string                    path;



    if (!m_options.ld65.targetLibrary.empty())
    {
        library            = { Kind::Library, m_options.ld65.targetLibrary };
        path               = m_paths.Find (Cc65SearchPaths::Kind::Library, library.path, m_host.fileExists);
        m_hasTargetLibrary = !path.empty();

        if (m_hasTargetLibrary)
        {
            hr = ReadInput (library, path, exitCode);
            CHR (hr);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::FindInput
//
//  ld65 searches folders only for the extensions of objects and libraries.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ld65Mode::FindInput (const CommandLineOptions::Ld65Input & input, std::string & path)
{
    using Kind = CommandLineOptions::Ld65Input::Kind;

    HRESULT                   hr       = S_OK;
    Kind                      kind     = GetFileKind (input);
    bool                      isFound  = false;
    std::vector<std::string>  searched;



    if (kind == Kind::File)
    {
        path = m_host.fileExists (input.path) ? input.path : std::string();
    }
    else
    {
        path     = m_paths.Find           (kind == Kind::Library ? Cc65SearchPaths::Kind::Library : Cc65SearchPaths::Kind::Object, input.path, m_host.fileExists);
        searched = m_paths.DescribeSearch (kind == Kind::Library ? Cc65SearchPaths::Kind::Library : Cc65SearchPaths::Kind::Object);
    }

    isFound = !path.empty();
    CBRFEx (isFound, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND),
            AddError (std::format ("The {} \"{}\" is not found", DescribeKind (kind), input.path), searched));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::ReadInput
//
//  The first bytes select an object or a library, whichever option or
//  extension the file has.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ld65Mode::ReadInput (const CommandLineOptions::Ld65Input & input, const std::string & path, int & exitCode)
{
    HRESULT                hr       = S_OK;
    std::string            contents;
    std::string            problem;
    Cc65Object             object;
    Cc65Library            library;
    bool                   isRead   = m_host.readFile (path, contents);
    std::span<const Byte>  bytes;
    uint32_t               magic    = 0;



    CBRFEx (isRead, HRESULT_FROM_WIN32 (ERROR_OPEN_FAILED),
            AddError (std::format ("The {} \"{}\" can't be read", DescribeKind (GetFileKind (input)), path)));

    m_inputPaths.push_back (path);
    bytes = std::span<const Byte> (reinterpret_cast<const Byte *> (contents.data()), contents.size());

    if (contents.size() >= sizeof (magic))
    {
        memcpy (&magic, contents.data(), sizeof (magic));
    }

    if (magic == Cc65Format::kLibraryMagic)
    {
        isRead = Cc65LibraryReader::TryRead (bytes, library, problem);
    }
    else if (magic == Cc65Format::kObjectMagic)
    {
        isRead = Cc65ObjectReader::TryRead (bytes, object, problem);
    }
    else
    {
        isRead  = false;
        problem = "The file is not a cc65 object file or library";
    }

    if (!isRead)
    {
        AddError (std::format ("\"{}\" can't be linked", path), { problem + "." });
    }

    CBRFEx (isRead, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), exitCode = As65ExitStatus::kAssemblyErrors);

    if (magic == Cc65Format::kLibraryMagic)
    {
        library.path = path;
        m_input.AddLibrary (std::move (library));
    }
    else
    {
        object.title = std::filesystem::path (path).filename().string();
        m_input.AddObject (std::move (object));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::GetFileKind
//
//  From the extension when no option sets it. The extensions are ld65's.
//
////////////////////////////////////////////////////////////////////////////////

CommandLineOptions::Ld65Input::Kind Ld65Mode::GetFileKind (const CommandLineOptions::Ld65Input & input)
{
    CommandLineOptions::Ld65Input::Kind  kind      = input.kind;
    std::string                          extension = std::filesystem::path (input.path).extension().string();



    if (kind == CommandLineOptions::Ld65Input::Kind::File)
    {
        if (extension == ".o" || extension == ".O" || extension == ".obj" || extension == ".OBJ")
        {
            kind = CommandLineOptions::Ld65Input::Kind::Object;
        }
        else if (extension == ".lib" || extension == ".LIB" || extension == ".a" || extension == ".A")
        {
            kind = CommandLineOptions::Ld65Input::Kind::Library;
        }
    }

    return kind;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::DescribeKind
//
////////////////////////////////////////////////////////////////////////////////

const char * Ld65Mode::DescribeKind (CommandLineOptions::Ld65Input::Kind kind)
{
    const char * text = "file";



    if (kind == CommandLineOptions::Ld65Input::Kind::Object)
    {
        text = "object file";
    }
    else if (kind == CommandLineOptions::Ld65Input::Kind::Library)
    {
        text = "library";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::CheckTextFiles
//
//  A map, label or debug file can't replace an input file.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ld65Mode::CheckTextFiles()
{
    HRESULT  hr      = S_OK;
    bool     isValid = true;



    for (const std::string * path : { &m_options.ld65.mapFile, &m_options.ld65.labelFile, &m_options.ld65.debugFile })
    {
        if (!path->empty() && IsInput (*path))
        {
            AddError (std::format ("The output file \"{}\" is also an input file", *path));
            isValid = false;
        }
    }

    CBREx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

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
        if (!isToDisk && IsInput (file.path))
        {
            AddError (std::format ("The output file \"{}\" is also an input file", file.path), { std::format ("Use {}o to write to another file.", m_options.flagPrefix) });
            isValid = false;
        }

        if (hasAddress && file.address + (uint64_t) file.bytes.size() > kAddressSpace)
        {
            AddError (std::format ("The program in \"{}\" ends after $FFFF", file.path), { "This output format has 16-bit addresses." });
            isValid = false;
        }
    }

    if (files.size() > 1 && !m_options.onDiskName.empty())
    {
        AddError (CommandLineParser::FormatLongOption ("--as", m_options.flagPrefix) + " can be used only when the configuration writes one file");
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
//  Ld65Mode::WriteTextFiles
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ld65Mode::WriteTextFiles (const Ld65LinkOutput & output)
{
    HRESULT  hr = S_OK;



    hr = WriteTextFile ("map", m_options.ld65.mapFile, output.map);
    CHR (hr);

    hr = WriteTextFile ("label", m_options.ld65.labelFile, output.labels);
    CHR (hr);

    hr = WriteTextFile ("debug", m_options.ld65.debugFile, output.debug);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode::WriteTextFile
//
//  An empty path is for a file that the command line does not have.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ld65Mode::WriteTextFile (const char * kind, const std::string & path, const std::string & text)
{
    HRESULT  hr        = S_OK;
    bool     isWritten = path.empty() || m_host.writeText (path, text);



    CBRFEx (isWritten, HRESULT_FROM_WIN32 (ERROR_WRITE_FAULT),
            AddError (std::format ("The {} file \"{}\" can't be written", kind, path)));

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
//  Ld65Mode::IsInput
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65Mode::IsInput (const std::string & path) const
{
    return std::ranges::any_of (m_inputPaths, [&] (const std::string & input) { return IsSameFile (path, input); });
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
