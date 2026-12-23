#pragma once

#include "CommandLineOptions.h"
#include "Cc65/Cc65ObjectDumper.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Od65Mode
//
//  The `od65` subcommand: print the contents of cc65 object files.
//
////////////////////////////////////////////////////////////////////////////////

class Od65Mode
{
public:
    //  Where the files come from. A test sets each one.
    struct Host
    {
        using ReadFileFn = std::function<bool (const std::string & path, std::string & contents)>;

        ReadFileFn                      readFile;
        Cc65ObjectDumper::FormatTimeFn  formatTime;
    };

    //  `output` is for standard output, and `messages` is for the error stream.
    static HRESULT  Run (const CommandLineOptions & options, int & exitCode);
    static HRESULT  Run (const CommandLineOptions & options, const Host & host, int & exitCode, std::string & output, std::string & messages);

private:
    static Host     MakeFileHost();
};
