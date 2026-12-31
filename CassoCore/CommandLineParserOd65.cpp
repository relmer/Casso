#include "Pch.h"

#include "CommandLineParser.h"

#include "Cc65/Cc65ObjectDumper.h"



//
//  The od65 grammar's options, with od65's names.
//
static constexpr CommandLineParser::Od65Option  s_kOd65Options[] =
{
    { "H", "--dump-header",   Cc65ObjectDumper::kHeader,       "Print the header"               },
    { "S", "--dump-segsize",  Cc65ObjectDumper::kSegmentSizes, "Print the size of each segment" },
    { "",  "--dump-all",      Cc65ObjectDumper::kAll,          "Print everything"               },
    { "",  "--dump-dbgsyms",  Cc65ObjectDumper::kDebugSymbols, "Print the debug symbols"        },
    { "",  "--dump-exports",  Cc65ObjectDumper::kExports,      "Print the exported symbols"     },
    { "",  "--dump-files",    Cc65ObjectDumper::kFiles,        "Print the source files"         },
    { "",  "--dump-imports",  Cc65ObjectDumper::kImports,      "Print the imported symbols"     },
    { "",  "--dump-lineinfo", Cc65ObjectDumper::kLineInfos,    "Print the source lines"         },
    { "",  "--dump-options",  Cc65ObjectDumper::kOptions,      "Print the object file options"  },
    { "",  "--dump-scopes",   Cc65ObjectDumper::kScopes,       "Print the scopes"               },
    { "",  "--dump-segments", Cc65ObjectDumper::kSegments,     "Print the segments"             },
};





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::GetOd65Options
//
////////////////////////////////////////////////////////////////////////////////

std::span<const CommandLineParser::Od65Option> CommandLineParser::GetOd65Options()
{
    return std::span<const Od65Option> (s_kOd65Options);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::ParseOd65Options
//
//      od65 <options> <object files>
//
//  An option is for the files after it, as with od65.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::ParseOd65Options (int argc, char * argv[], int startIndex, CommandLineOptions & options)
{
    int       argIndex = 0;
    uint32_t  tables   = 0;
    bool      isDone   = false;



    options.subcommand = CommandLineOptions::Subcommand::Od65;

    for (argIndex = startIndex; argIndex < argc && !isDone; argIndex++)
    {
        std::string  arg (argv[argIndex]);

        if (IsHelpRequest (arg) || IsLoneQuestionMark (argc, argv, startIndex))
        {
            NoteFlagPrefix (arg[0] == '/' ? '/' : '-', options);

            options.showHelp = true;
            options.helpPage = CommandLineOptions::HelpPage::Od65;
        }
        else if (arg.starts_with ('-') || arg.starts_with ('/'))
        {
            NoteFlagPrefix  (arg[0], options);
            ApplyOd65Option (arg, tables, options);
        }
        else if (arg.starts_with ('@'))
        {
            RefuseLd65 (arg + " is not supported", "Casso does not read arguments from a file. Put them on the command line.", options);
        }
        else
        {
            options.od65.inputs.push_back ({ arg, tables });
        }

        isDone = options.showHelp || options.showVersion || options.parseVerdict == CommandLineOptions::ParseVerdict::Refused;
    }

    //  Without a file, the caller prints the page.
    options.inputFile = options.od65.inputs.empty() ? "" : options.od65.inputs.front().path;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::ApplyOd65Option
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::ApplyOd65Option (const std::string & arg, uint32_t & tables, CommandLineOptions & options)
{
    std::string         word  = arg.substr (1);
    const Od65Option  * found = nullptr;



    for (const Od65Option & each : s_kOd65Options)
    {
        if ((word == each.flag && !word.empty()) || arg == each.name || (arg[0] == '/' && word == each.name + 2))
        {
            found = &each;
        }
    }

    if (found != nullptr)
    {
        tables |= found->tables;
    }
    else if (word == "V" || arg == "--version" || arg == "/version")
    {
        options.subcommand  = CommandLineOptions::Subcommand::Version;
        options.showVersion = true;
    }
    else
    {
        RecordUnrecognizedFlag (arg, options);
    }
}
