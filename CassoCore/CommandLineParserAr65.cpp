#include "Pch.h"

#include "CommandLineParser.h"



//
//  The ar65 grammar's operations, with ar65's letters.
//
static constexpr CommandLineParser::Ar65Operation  s_kAr65Operations[] =
{
    { 'a', "<library> <files>",   CommandLineOptions::Ar65Options::Operation::Add,     "Add object files to the library. A file replaces the module with the same name, and a new library is created if needed" },
    { 'r', "<library> <files>",   CommandLineOptions::Ar65Options::Operation::Add,     "Same as a" },
    { 'd', "<library> <modules>", CommandLineOptions::Ar65Options::Operation::Delete,  "Delete modules from the library" },
    { 'x', "<library> <modules>", CommandLineOptions::Ar65Options::Operation::Extract, "Extract modules to object files. A module can have a folder before it, for the output file" },
    { 't', "<library>",           CommandLineOptions::Ar65Options::Operation::List,    "List the modules in the library. tv adds their sizes" },
    { 'l', "<library>",           CommandLineOptions::Ar65Options::Operation::List,    "Same as t" },
    { 'v', "",                    CommandLineOptions::Ar65Options::Operation::None,    "Verbose. Put it before the other operation. Use it twice to list the exports of each module in a changed library" },
    { 'V', "",                    CommandLineOptions::Ar65Options::Operation::None,    "Print the version" },
};





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::GetAr65Operations
//
////////////////////////////////////////////////////////////////////////////////

std::span<const CommandLineParser::Ar65Operation> CommandLineParser::GetAr65Operations()
{
    return std::span<const Ar65Operation> (s_kAr65Operations);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::ParseAr65Options
//
//      ar65 [v] <operation> <library> [files]
//
//  Everything after the library is a file or a module, whatever its first
//  character is.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::ParseAr65Options (int argc, char * argv[], int startIndex, CommandLineOptions & options)
{
    using Operation = CommandLineOptions::Ar65Options::Operation;

    CommandLineOptions::Ar65Options & ar65     = options.ar65;
    int                               argIndex = 0;
    bool                              isDone   = false;



    options.subcommand = CommandLineOptions::Subcommand::Ar65;

    for (argIndex = startIndex; argIndex < argc && !isDone; argIndex++)
    {
        std::string  arg (argv[argIndex]);

        if (IsHelpRequest (arg) || IsLoneQuestionMark (argc, argv, startIndex))
        {
            NoteFlagPrefix (arg[0] == '/' ? '/' : '-', options);

            options.showHelp = true;
            options.helpPage = CommandLineOptions::HelpPage::Ar65;
        }
        else if (arg.starts_with ('@'))
        {
            RefuseLd65 (arg + " is not supported", "Casso does not read arguments from a file. Put them on the command line.", options);
        }
        else if (ar65.operation == Operation::None)
        {
            ApplyAr65Operation (arg, options);
        }
        else if (ar65.library.empty())
        {
            ar65.library = arg;
        }
        else
        {
            ar65.files.push_back (arg);
        }

        isDone = options.showHelp || options.showVersion || options.parseVerdict == CommandLineOptions::ParseVerdict::Refused;
    }

    //  With no operation, the caller prints the page.
    options.inputFile = ar65.library;

    if (!isDone && ar65.operation != Operation::None)
    {
        CheckAr65Operands (options);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::FindAr65Operation
//
//  ar65 uses the first letter, so `rv` is `r`.
//
////////////////////////////////////////////////////////////////////////////////

const CommandLineParser::Ar65Operation * CommandLineParser::FindAr65Operation (const std::string & arg)
{
    const Ar65Operation  * found = nullptr;



    for (const Ar65Operation & each : s_kAr65Operations)
    {
        if (arg.starts_with (each.letter))
        {
            found = &each;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::ApplyAr65Operation
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::ApplyAr65Operation (const std::string & arg, CommandLineOptions & options)
{
    const Ar65Operation  * found = FindAr65Operation (arg);



    if (arg == "-V" || arg == "/V" || arg == "--version" || arg == "/version" || (found != nullptr && found->letter == 'V'))
    {
        options.subcommand  = CommandLineOptions::Subcommand::Version;
        options.showVersion = true;
    }
    else if (arg.starts_with ('-') || arg.starts_with ('/'))
    {
        NoteFlagPrefix (arg[0], options);
        RecordUnrecognizedFlag (arg, options);
    }
    else if (found == nullptr)
    {
        RefuseLd65 (std::format ("unknown operation \"{}\"", arg), "The operations are a, r, d, x, t, l, v, and V.", options);
    }
    else
    {
        options.ar65.operation  = found->operation;
        options.ar65.verbosity += (found->letter == 'v' || (found->operation == CommandLineOptions::Ar65Options::Operation::List && arg.substr (1).starts_with ('v'))) ? 1 : 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::CheckAr65Operands
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::CheckAr65Operands (CommandLineOptions & options)
{
    using Operation = CommandLineOptions::Ar65Options::Operation;

    const CommandLineOptions::Ar65Options & ar65   = options.ar65;
    bool                                    isList = ar65.operation == Operation::List;



    if (ar65.library.empty())
    {
        RefuseLd65 ("no library", "Put the library after the operation.", options);
    }
    else if (isList && !ar65.files.empty())
    {
        RefuseLd65 (std::format ("unexpected argument \"{}\"", ar65.files.front()), "A list has every module of one library.", options);
    }
    else if (!isList && ar65.files.empty())
    {
        RefuseLd65 (ar65.operation == Operation::Add ? "no object files" : "no modules",
                    ar65.operation == Operation::Add ? "Put the object files after the library." : "Put the modules after the library.",
                    options);
    }
}
