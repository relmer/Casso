#pragma once

#include "CommandLineOptions.h"
#include "Cc65/Cc65LibraryEditor.h"
#include "Cc65/Ld65Report.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ar65Mode
//
//  The `ar65` subcommand: create, change, and list cc65 libraries.
//
////////////////////////////////////////////////////////////////////////////////

class Ar65Mode
{
public:
    //  Where the files come from. A test sets each one.
    struct Host
    {
        using FileExistsFn  = std::function<bool     (const std::string & path)>;
        using ReadFileFn    = std::function<bool     (const std::string & path, std::string & contents)>;
        using WriteFileFn   = std::function<bool     (const std::string & path, std::span<const Byte> bytes)>;
        using GetModifiedFn = std::function<uint32_t (const std::string & path)>;                            // seconds since 1970
        using SetModifiedFn = std::function<bool     (const std::string & path, uint32_t modified)>;

        FileExistsFn   fileExists;
        ReadFileFn     readFile;
        WriteFileFn    writeFile;
        GetModifiedFn  getModified;
        SetModifiedFn  setModified;
    };

    //  `output` is for standard output, and `messages` is for the error stream.
    static HRESULT  Run (const CommandLineOptions & options, int & exitCode);
    static HRESULT  Run (const CommandLineOptions & options, const Host & host, int & exitCode, std::string & output, std::string & messages);

private:
    Ar65Mode (const CommandLineOptions & options, const Host & host, std::string & output);

    static Host         MakeFileHost   ();
    static std::string  GetModuleTitle (const std::string & path);

    HRESULT  RunOperation   (int & exitCode);
    HRESULT  ReadLibrary    (int & exitCode);
    HRESULT  AddFiles       (int & exitCode);
    HRESULT  AddFile        (const std::string & path, int & exitCode);
    HRESULT  DeleteModules  (int & exitCode);
    HRESULT  ExtractModules (int & exitCode);
    HRESULT  ExtractModule  (const std::string & path, int & exitCode);
    HRESULT  WriteLibrary   (int & exitCode);
    void     ListModules    ();
    void     ListExports    ();

    const CommandLineOptions::Ar65Options  & m_options;
    const Host                             & m_host;
    std::string                            & m_output;
    Cc65LibraryEditor                        m_library;
    Ld65Report                               m_report;
};
