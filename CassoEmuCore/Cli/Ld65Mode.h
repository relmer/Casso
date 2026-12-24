#pragma once

#include "ArtifactWriter.h"
#include "CommandLineOptions.h"
#include "ImageArtifactSink.h"
#include "Cc65/Cc65SearchPaths.h"
#include "Cc65/Ld65LinkInput.h"
#include "Cc65/Ld65Outputs.h"
#include "Seams/Win32DiskFileIo.h"
#include "Seams/Win32IntentChannel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Mode
//
//  The `ld65` subcommand: link cc65 object files and libraries with a linker
//  configuration and write the program.
//
////////////////////////////////////////////////////////////////////////////////

class Ld65Mode
{
public:
    //  An object file that was assembled in this process.
    struct Module
    {
        std::vector<Byte>                bytes;
        std::map<std::string, uint32_t>  segmentOrigins;     // as in AssemblyResult
    };

    //  Where the files and the environment come from. A test sets each one.
    struct Host
    {
        using ReadFileFn  = std::function<bool (const std::string & path, std::string & contents)>;
        using WriteTextFn = std::function<bool (const std::string & path, const std::string & text)>;

        Cc65SearchPaths::Environment   environment;
        Cc65SearchPaths::FileExistsFn  fileExists;
        ReadFileFn                     readFile;
        WriteTextFn                    writeText;               // the map, label and debug files
        ArtifactSink                 * artifacts = nullptr;
        std::map<std::string, Module>  modules;                 // by the path of the source
    };

    //  The host's files and environment. The program is written to a file, or
    //  into the disk image of the options.
    class FileHost : public Host
    {
    public:
        explicit FileHost (const CommandLineOptions & options);

        FileHost             (const FileHost &) = delete;
        FileHost & operator= (const FileHost &) = delete;

    private:
        FileArtifactSink    m_fileSink;
        Win32DiskFileIo     m_diskFileIo;
        Win32IntentChannel  m_intentChannel;
        ImageArtifactSink   m_imageSink;
    };

    static HRESULT  Run (const CommandLineOptions & options, int & exitCode);
    static HRESULT  Run (const CommandLineOptions & options, const Host & host, int & exitCode, std::string & messages);

    //  Links without writing a file.
    static HRESULT  Build (const CommandLineOptions & options, const Host & host, int & exitCode, std::string & messages, Ld65LinkOutput & output);

private:
    explicit Ld65Mode (const CommandLineOptions & options, const Host & host, std::string & messages);

    HRESULT  Link               (int & exitCode, Ld65LinkOutput & output);
    HRESULT  LinkAndWrite       (int & exitCode);
    HRESULT  ReadConfig         (std::string & text, std::string & title);
    HRESULT  ReadInputs         (int & exitCode);
    HRESULT  FindInput          (const CommandLineOptions::Ld65Input & input, std::string & path);
    HRESULT  ReadModule         (const std::string & source);
    HRESULT  ReadTargetLibrary  (int & exitCode);
    HRESULT  ReadInput          (const CommandLineOptions::Ld65Input & input, const std::string & path, int & exitCode);
    HRESULT  CheckTextFiles     ();
    HRESULT  CheckOutputs       (const std::vector<Ld65OutputFile> & files);
    HRESULT  WriteOutputs       (const std::vector<Ld65OutputFile> & files);
    HRESULT  WriteTextFile      (const char * kind, const std::string & path, const std::string & text);
    HRESULT  WriteTextFiles     (const Ld65LinkOutput & output);
    void     DescribeOutputs    (const std::vector<Ld65OutputFile> & files);
    void     AddError           (const std::string & text, const std::vector<std::string> & details = {});

    static CommandLineOptions::Ld65Input::Kind  GetFileKind  (const CommandLineOptions::Ld65Input & input);
    static const char *                         DescribeKind (CommandLineOptions::Ld65Input::Kind kind);
    bool                                        IsInput      (const std::string & path) const;
    static bool                                 IsSameFile   (const std::string & left, const std::string & right);

    const CommandLineOptions  & m_options;
    const Host                & m_host;
    std::string               & m_messages;
    Cc65SearchPaths             m_paths;
    std::string                 m_outputFile;
    std::vector<std::string>    m_inputPaths;          // of every file read
    Ld65LinkInput               m_input;
    bool                        m_hasTargetLibrary = true;     // false when the target's library is not found
};
