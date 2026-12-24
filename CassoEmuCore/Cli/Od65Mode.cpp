#include "Pch.h"

#include "Od65Mode.h"
#include "As65ExitStatus.h"
#include "CliOutput.h"
#include "HostFile.h"
#include "Cc65/Ld65Report.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Od65Mode::Run
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Od65Mode::Run (const CommandLineOptions & options, int & exitCode)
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
//  Od65Mode::Run
//
//  A file with a problem is reported, and the files after it are printed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Od65Mode::Run (const CommandLineOptions & options, const Host & host, int & exitCode, std::string & output, std::string & messages)
{
    HRESULT     hr = S_OK;
    Ld65Report  report;



    exitCode = As65ExitStatus::kClean;

    for (const CommandLineOptions::Od65Options::Input & input : options.od65.inputs)
    {
        std::string            contents;
        std::string            text;
        std::string            problem;
        bool                   isRead = host.readFile (input.path, contents);
        std::span<const Byte>  data (reinterpret_cast<const Byte *> (contents.data()), contents.size());

        if (!isRead)
        {
            report.AddError (std::format ("The object file \"{}\" can't be read", input.path));

            exitCode = As65ExitStatus::kNoOutput;
        }
        else if (!Cc65ObjectDumper::IsObject (data))
        {
            output += input.path + ": (no xo65 object file)\n";
        }
        else if (input.tables == 0)
        {
            output += input.path + ": (no information requested)\n";
        }
        else if (Cc65ObjectDumper::TryDump (data, input.tables, host.formatTime, text, problem))
        {
            output += input.path + ":\n" + text;
        }
        else
        {
            report.AddError (std::format ("The object file \"{}\" can't be used", input.path), { problem + "." });

            exitCode = As65ExitStatus::kAssemblyErrors;
        }
    }

    CBREx (exitCode == As65ExitStatus::kClean, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    messages = report.GetText();

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Od65Mode::MakeFileHost
//
////////////////////////////////////////////////////////////////////////////////

Od65Mode::Host Od65Mode::MakeFileHost()
{
    Host  host;



    host.readFile   = [] (const std::string & path, std::string & contents)
    {
        HRESULT  hrRead = HostFile::ReadAll (path, contents);

        return SUCCEEDED (hrRead);
    };
    host.formatTime = [] (uint32_t time)
    {
        constexpr size_t  kSize       = 26;     // of the text of asctime_s
        __time64_t        value       = time;
        tm                local       = {};
        char              text[kSize] = {};

        _localtime64_s (&local, &value);
        asctime_s (text, &local);

        return std::string (text).substr (0, strcspn (text, "\n"));
    };

    return host;
}
