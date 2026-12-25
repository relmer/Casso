#include "Pch.h"

#include "Ar65Mode.h"
#include "As65ExitStatus.h"
#include "AssemblerTypes.h"
#include "CliOutput.h"
#include "HostFile.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ar65Mode::Run
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ar65Mode::Run (const CommandLineOptions & options, int & exitCode)
{
    HRESULT      hr   = S_OK;
    Host         host = MakeFileHost();
    std::string  output;
    std::string  messages;



    hr = Run (options, host, exitCode, output, messages);

    CliOutput::Print (stdout, "{}", output);
    std::fflush (stdout);
    std::cerr << messages;

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ar65Mode::Run
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ar65Mode::Run (const CommandLineOptions & options, const Host & host, int & exitCode, std::string & output, std::string & messages)
{
    HRESULT   hr   = S_OK;
    Ar65Mode  mode (options, host, output);



    hr = mode.RunOperation (exitCode);

    messages = mode.m_report.GetText();

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ar65Mode::Ar65Mode
//
////////////////////////////////////////////////////////////////////////////////

Ar65Mode::Ar65Mode (const CommandLineOptions & options, const Host & host, std::string & output) :
    m_options (options.ar65),
    m_host    (host),
    m_output  (output)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ar65Mode::MakeFileHost
//
////////////////////////////////////////////////////////////////////////////////

Ar65Mode::Host Ar65Mode::MakeFileHost()
{
    using namespace std::chrono;

    Host  host;



    host.fileExists  = HostFile::Exists;
    host.readFile    = [] (const std::string & path, std::string & contents)
    {
        HRESULT  hrRead = HostFile::ReadAll (path, contents);

        return SUCCEEDED (hrRead);
    };
    host.writeFile   = [] (const std::string & path, std::span<const Byte> bytes)
    {
        std::ofstream  file (path, std::ios::binary);

        file.write (reinterpret_cast<const char *> (bytes.data()), (std::streamsize) bytes.size());
        file.close();

        return !file.fail();
    };
    host.getModified = [] (const std::string & path)
    {
        uint32_t  size     = 0;
        uint32_t  modified = 0;

        DefaultFileReader::ReadFileFacts (path, size, modified);

        return modified;
    };
    host.setModified = [] (const std::string & path, uint32_t modified)
    {
        std::error_code  error;

        std::filesystem::last_write_time (path, clock_cast<file_clock> (sys_seconds (seconds (modified))), error);

        return !error;
    };

    return host;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ar65Mode::GetModuleTitle
//
//  The path without its folders.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ar65Mode::GetModuleTitle (const std::string & path)
{
    return path.substr (path.find_last_of ("/\\") + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ar65Mode::RunOperation
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ar65Mode::RunOperation (int & exitCode)
{
    using Operation = CommandLineOptions::Ar65Options::Operation;

    HRESULT  hr = S_OK;



    exitCode = As65ExitStatus::kNoOutput;

    hr = ReadLibrary (exitCode);
    CHR (hr);

    if (m_options.operation == Operation::Add)
    {
        hr = AddFiles (exitCode);
        CHR (hr);
    }
    else if (m_options.operation == Operation::Delete)
    {
        hr = DeleteModules (exitCode);
        CHR (hr);
    }
    else if (m_options.operation == Operation::Extract)
    {
        hr = ExtractModules (exitCode);
        CHR (hr);
    }
    else
    {
        ListModules();
    }

    exitCode = m_report.HasWarnings() ? As65ExitStatus::kWarned : As65ExitStatus::kClean;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ar65Mode::ReadLibrary
//
//  Only an add can start without a library.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ar65Mode::ReadLibrary (int & exitCode)
{
    HRESULT      hr       = S_OK;
    bool         isAdd    = m_options.operation == CommandLineOptions::Ar65Options::Operation::Add;
    bool         isFound  = m_host.fileExists (m_options.library);
    bool         isRead   = false;
    std::string  contents;
    std::string  problem;



    if (!isFound && isAdd && m_options.verbosity > 0)
    {
        m_output += std::format ("New library: {}\n", m_options.library);
    }

    BAIL_OUT_IF (!isFound && isAdd, S_OK);

    CBRFEx (isFound, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND), m_report.AddError (std::format ("The library \"{}\" is not found", m_options.library)));

    isRead = m_host.readFile (m_options.library, contents);
    CBRFEx (isRead, HRESULT_FROM_WIN32 (ERROR_OPEN_FAILED), m_report.AddError (std::format ("The library \"{}\" can't be read", m_options.library)));

    exitCode = As65ExitStatus::kAssemblyErrors;
    isRead   = m_library.TryRead (std::span<const Byte> (reinterpret_cast<const Byte *> (contents.data()), contents.size()), problem);
    CBRFEx (isRead, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), m_report.AddError (std::format ("The library \"{}\" can't be used", m_options.library), { problem + "." }));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ar65Mode::AddFiles
//
//  Every file is read, so each one with a problem is reported. With a problem,
//  the library is not written.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ar65Mode::AddFiles (int & exitCode)
{
    HRESULT  hr     = S_OK;
    HRESULT  hrFile = S_OK;



    exitCode = As65ExitStatus::kNoOutput;

    for (const std::string & path : m_options.files)
    {
        hrFile = AddFile (path, exitCode);
        hr     = FAILED (hr) ? hr : hrFile;
    }

    CHR (hr);

    hr = WriteLibrary (exitCode);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ar65Mode::AddFile
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ar65Mode::AddFile (const std::string & path, int & exitCode)
{
    HRESULT                             hr       = S_OK;
    std::string                         title    = GetModuleTitle (path);
    const Cc65LibraryEditor::Module   * old      = m_library.Find (title);
    uint32_t                            replaced = old != nullptr ? old->modified : 0;
    uint32_t                            modified = 0;
    bool                                isFound  = m_host.fileExists (path);
    bool                                isRead   = false;
    std::string                         contents;
    std::string                         problem;



    CBRFEx (isFound, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND), m_report.AddError (std::format ("The object file \"{}\" is not found", path)));

    isRead = m_host.readFile (path, contents);
    CBRFEx (isRead, HRESULT_FROM_WIN32 (ERROR_OPEN_FAILED), m_report.AddError (std::format ("The object file \"{}\" can't be read", path)));

    modified = m_host.getModified (path);
    isRead   = m_library.TryAdd (title, modified, std::span<const Byte> (reinterpret_cast<const Byte *> (contents.data()), contents.size()), problem);

    if (!isRead)
    {
        m_report.AddError (std::format ("\"{}\" can't be added", path), { problem + "." });
    }

    CBRFEx (isRead, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), exitCode = As65ExitStatus::kAssemblyErrors);

    if (replaced > modified)
    {
        m_report.AddWarning (std::format ("\"{}\" is older than the module it replaces in \"{}\"", path, m_options.library));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ar65Mode::DeleteModules
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ar65Mode::DeleteModules (int & exitCode)
{
    HRESULT  hr = S_OK;



    for (const std::string & title : m_options.files)
    {
        if (!m_library.TryRemove (title))
        {
            m_report.AddWarning (std::format ("The module \"{}\" is not in \"{}\"", title, m_options.library));
        }
    }

    hr = WriteLibrary (exitCode);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ar65Mode::ExtractModules
//
//  Every module is extracted that can be, and each problem is reported.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ar65Mode::ExtractModules (int & exitCode)
{
    HRESULT  hr       = S_OK;
    HRESULT  hrModule = S_OK;



    exitCode = As65ExitStatus::kNoOutput;

    for (const std::string & path : m_options.files)
    {
        hrModule = ExtractModule (path, exitCode);
        hr       = FAILED (hr) ? hr : hrModule;
    }

    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ar65Mode::ExtractModule
//
//  `path` is the module after an optional folder for the output file. The file
//  has the time of the module, as with ar65.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ar65Mode::ExtractModule (const std::string & path, int & exitCode)
{
    HRESULT                             hr        = S_OK;
    std::string                         title     = GetModuleTitle (path);
    const Cc65LibraryEditor::Module   * module    = m_library.Find (title);
    bool                                isWritten = false;



    if (module == nullptr)
    {
        m_report.AddError (std::format ("The module \"{}\" is not in \"{}\"", title, m_options.library));
        exitCode = As65ExitStatus::kAssemblyErrors;
    }

    CBREx (module != nullptr, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    isWritten = m_host.writeFile (path, module->bytes);
    CBRFEx (isWritten, HRESULT_FROM_WIN32 (ERROR_WRITE_FAULT), m_report.AddError (std::format ("The object file \"{}\" can't be written", path)));

    isWritten = m_host.setModified (path, module->modified);
    CBRFEx (isWritten, HRESULT_FROM_WIN32 (ERROR_WRITE_FAULT), m_report.AddError (std::format ("The time of \"{}\" can't be set", path)));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ar65Mode::WriteLibrary
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ar65Mode::WriteLibrary (int & exitCode)
{
    HRESULT  hr        = S_OK;
    bool     isWritten = false;



    exitCode = As65ExitStatus::kNoOutput;

    for (const Cc65LibraryEditor::Duplicate & each : m_library.FindDuplicates())
    {
        m_report.AddWarning (std::format ("The modules \"{}\" and \"{}\" both export \"{}\"", each.firstModule, each.secondModule, each.symbol));
    }

    if (m_options.verbosity > 1)
    {
        ListExports();
    }

    isWritten = m_host.writeFile (m_options.library, m_library.Write());
    CBRFEx (isWritten, HRESULT_FROM_WIN32 (ERROR_WRITE_FAULT), m_report.AddError (std::format ("The library \"{}\" can't be written", m_options.library)));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ar65Mode::ListModules
//
//  In the format of ar65, because scripts read it.
//
////////////////////////////////////////////////////////////////////////////////

void Ar65Mode::ListModules()
{
    for (const Cc65LibraryEditor::Module & module : m_library.GetModules())
    {
        m_output += m_options.verbosity > 0 ? std::format ("{:5} {}\n", module.bytes.size(), module.title) : module.title + "\n";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ar65Mode::ListExports
//
//  In the format of ar65.
//
////////////////////////////////////////////////////////////////////////////////

void Ar65Mode::ListExports()
{
    for (const Cc65LibraryEditor::Module & module : m_library.GetModules())
    {
        m_output += std::format ("Module '{}' ({} exports):\n", module.title, module.exports.size());

        for (const std::string & symbol : module.exports)
        {
            m_output += "  " + symbol + "\n";
        }
    }
}
