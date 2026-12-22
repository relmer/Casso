#pragma once

#include "Cc65/Cc65SearchPaths.h"
#include "CommandLineOptions.h"
#include "Cc65/Ld65LinkInput.h"
#include "Cc65/Ld65Outputs.h"

struct AssemblyResult;
class  ArtifactSink;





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
    //  Where the files and the environment come from. A test sets each one.
    struct Host
    {
        using ReadFileFn  = std::function<bool (const std::string & path, std::string & contents)>;
        using WriteTextFn = std::function<bool (const std::string & path, const std::string & text)>;

        Cc65SearchPaths::Environment   environment;
        Cc65SearchPaths::FileExistsFn  fileExists;
        ReadFileFn                     readFile;
        WriteTextFn                    writeText;               // the map, label and debug files
        ArtifactSink                 * artifacts = nullptr;     // null writes files, or the disk image
    };

    static HRESULT  Run (const CommandLineOptions & options, int & exitCode);
    static HRESULT  Run (const CommandLineOptions & options, const Host & host, int & exitCode, std::string & messages);

private:
    explicit Ld65Mode (const CommandLineOptions & options, const Host & host, std::string & messages);

    HRESULT  Link               (int & exitCode);
    HRESULT  ReadConfig         (std::string & text, std::string & title);
    HRESULT  ReadInputs         (int & exitCode);
    HRESULT  FindInput          (const CommandLineOptions::Ld65Input & input, std::string & path);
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
};
